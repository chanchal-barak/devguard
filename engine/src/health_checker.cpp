#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>

#include "health_checker.h"
#include <cmath>
#include <chrono>
#include <thread>
#include <algorithm>
#include <stdexcept>

namespace {

using Clock = std::chrono::steady_clock;

long long elapsedMs(Clock::time_point start) {
    return std::chrono::duration_cast<
        std::chrono::milliseconds
    >(Clock::now() - start).count();
}

class WinsockSession {
public:
    WinsockSession() {
        WSADATA data{};

        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            throw std::runtime_error(
                "Winsock initialization failed"
            );
        }
    }

    ~WinsockSession() {
        WSACleanup();
    }

    WinsockSession(const WinsockSession&) = delete;

    WinsockSession& operator=(
        const WinsockSession&
    ) = delete;
};

class SocketHandle {
private:
    SOCKET handle;

public:
    explicit SocketHandle(SOCKET value)
        : handle(value) {}

    ~SocketHandle() {
        if (handle != INVALID_SOCKET) {
            closesocket(handle);
        }
    }

    SocketHandle(const SocketHandle&) = delete;

    SocketHandle& operator=(
        const SocketHandle&
    ) = delete;

    SOCKET get() const {
        return handle;
    }

    bool valid() const {
        return handle != INVALID_SOCKET;
    }
};

class HttpHandle {
private:
    HINTERNET handle;

public:
    explicit HttpHandle(HINTERNET value)
        : handle(value) {}

    ~HttpHandle() {
        if (handle) {
            WinHttpCloseHandle(handle);
        }
    }

    HttpHandle(const HttpHandle&) = delete;

    HttpHandle& operator=(
        const HttpHandle&
    ) = delete;

    HINTERNET get() const {
        return handle;
    }

    bool valid() const {
        return handle != nullptr;
    }
};

HealthResult makeResult(
    HealthStatus status,
    Clock::time_point start,
    const std::string& message,
    std::optional<int> httpStatus = std::nullopt
) {
    return {
        status,
        elapsedMs(start),
        httpStatus,
        message
    };
}

}

HealthResult HealthChecker::checkTcp(
    const HealthCheckConfig& config
) const {
    auto start = Clock::now();

    try {
        WinsockSession session;

        SocketHandle connection(
            socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)
        );

        if (!connection.valid()) {
            return makeResult(
                HealthStatus::Unavailable,
                start,
                "Socket creation failed"
            );
        }

        u_long nonBlocking = 1;

        if (ioctlsocket(
                connection.get(),
                FIONBIO,
                &nonBlocking
            ) == SOCKET_ERROR) {

            return makeResult(
                HealthStatus::Unavailable,
                start,
                "Unable to configure socket"
            );
        }

        sockaddr_in address{};

        address.sin_family = AF_INET;
        address.sin_port = htons(config.port);
        address.sin_addr.s_addr =
            htonl(INADDR_LOOPBACK);

        int result = connect(
            connection.get(),
            reinterpret_cast<sockaddr*>(&address),
            sizeof(address)
        );

        if (result == 0) {
            return makeResult(
                HealthStatus::Healthy,
                start,
                "TCP connection established"
            );
        }

        int error = WSAGetLastError();

        if (error != WSAEWOULDBLOCK &&
            error != WSAEINPROGRESS) {

            return makeResult(
                HealthStatus::Unhealthy,
                start,
                "TCP connection failed: "
                    + std::to_string(error)
            );
        }

        fd_set writable;
        fd_set exceptional;

        FD_ZERO(&writable);
        FD_ZERO(&exceptional);

        FD_SET(connection.get(), &writable);
        FD_SET(connection.get(), &exceptional);

        timeval timeout{};

        timeout.tv_sec =
            config.timeoutMs / 1000;

        timeout.tv_usec =
            (config.timeoutMs % 1000) * 1000;

        result = select(
            0,
            nullptr,
            &writable,
            &exceptional,
            &timeout
        );

        if (result == 0) {
            return makeResult(
                HealthStatus::Unhealthy,
                start,
                "TCP connection timed out"
            );
        }

        if (result == SOCKET_ERROR) {
            return makeResult(
                HealthStatus::Unavailable,
                start,
                "Socket polling failed"
            );
        }

        int socketError = 0;
        int length = sizeof(socketError);

        if (getsockopt(
                connection.get(),
                SOL_SOCKET,
                SO_ERROR,
                reinterpret_cast<char*>(&socketError),
                &length
            ) == SOCKET_ERROR) {

            return makeResult(
                HealthStatus::Unavailable,
                start,
                "Unable to inspect socket state"
            );
        }

        if (socketError != 0) {
            return makeResult(
                HealthStatus::Unhealthy,
                start,
                "TCP connection rejected: "
                    + std::to_string(socketError)
            );
        }

        return makeResult(
            HealthStatus::Healthy,
            start,
            "TCP connection established"
        );
    }
    catch (const std::exception& e) {
        return makeResult(
            HealthStatus::Unavailable,
            start,
            e.what()
        );
    }
}

HealthResult HealthChecker::checkHttp(
    const HealthCheckConfig& config
) const {
    auto start = Clock::now();

    HttpHandle session(
        WinHttpOpen(
            L"DevGuard/0.9",
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0
        )
    );

    if (!session.valid()) {
        return makeResult(
            HealthStatus::Unavailable,
            start,
            "HTTP session initialization failed"
        );
    }

    if (!WinHttpSetTimeouts(
            session.get(),
            config.timeoutMs,
            config.timeoutMs,
            config.timeoutMs,
            config.timeoutMs
        )) {

        return makeResult(
            HealthStatus::Unavailable,
            start,
            "Unable to configure HTTP timeouts"
        );
    }

    HttpHandle connection(
        WinHttpConnect(
            session.get(),
            L"127.0.0.1",
            config.port,
            0
        )
    );

    if (!connection.valid()) {
        return makeResult(
            HealthStatus::Unavailable,
            start,
            "HTTP connection initialization failed"
        );
    }

    std::wstring path(
        config.path.begin(),
        config.path.end()
    );

    HttpHandle request(
        WinHttpOpenRequest(
            connection.get(),
            L"GET",
            path.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            0
        )
    );

    if (!request.valid()) {
        return makeResult(
            HealthStatus::Unavailable,
            start,
            "HTTP request creation failed"
        );
    }
    DWORD responseTimeout =
        static_cast<DWORD>(config.timeoutMs);

    if (!WinHttpSetOption(
            request.get(),
            WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT,
            &responseTimeout,
            sizeof(responseTimeout)
        )) {

        return makeResult(
            HealthStatus::Unavailable,
            start,
            "Unable to configure response timeout"
        );
    }
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS;

    if (!WinHttpSetOption(
            request.get(),
            WINHTTP_OPTION_DISABLE_FEATURE,
            &disabled,
            sizeof(disabled)
        )) {

        return makeResult(
            HealthStatus::Unavailable,
            start,
            "Unable to disable redirects"
        );
    }

    if (!WinHttpSendRequest(
            request.get(),
            WINHTTP_NO_ADDITIONAL_HEADERS,
            0,
            WINHTTP_NO_REQUEST_DATA,
            0,
            0,
            0
        )) {

        DWORD error = GetLastError();

        return makeResult(
            HealthStatus::Unhealthy,
            start,
            "HTTP request failed: "
                + std::to_string(error)
        );
    }

    if (!WinHttpReceiveResponse(
            request.get(),
            nullptr
        )) {

        DWORD error = GetLastError();

        return makeResult(
            HealthStatus::Unhealthy,
            start,
            "HTTP response failed: "
                + std::to_string(error)
        );
    }

    DWORD statusCode = 0;
    DWORD size = sizeof(statusCode);

    if (!WinHttpQueryHeaders(
            request.get(),
            WINHTTP_QUERY_STATUS_CODE |
                WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &size,
            WINHTTP_NO_HEADER_INDEX
        )) {

        return makeResult(
            HealthStatus::Unavailable,
            start,
            "Unable to read HTTP status"
        );
    }

    int actualStatus =
        static_cast<int>(statusCode);
    if (elapsedMs(start) > config.timeoutMs) {
        return makeResult(
            HealthStatus::Unhealthy,
            start,
            "HTTP response exceeded latency budget of "
                + std::to_string(config.timeoutMs)
                + " ms",
            actualStatus
        );
    }

    if (actualStatus == config.expectedStatus) {
        return makeResult(
            HealthStatus::Healthy,
            start,
            "Expected HTTP status received",
            actualStatus
        );
    }

    return makeResult(
        HealthStatus::Unhealthy,
        start,
        "Unexpected HTTP status",
        actualStatus
    );
}

HealthResult HealthChecker::check(
    const HealthCheckConfig& config
) const {
    if (config.port == 0 ||
        config.timeoutMs <= 0) {

        return {
            HealthStatus::Unavailable,
            0,
            std::nullopt,
            "Invalid health check configuration"
        };
    }

    if (config.type == HealthType::TCP) {
        return checkTcp(config);
    }

    return checkHttp(config);
}

HealthResult HealthChecker::waitUntilHealthy(
    const HealthCheckConfig& config,
    int maxWaitMs
) const {
    auto start = Clock::now();

    HealthResult result;

    if (maxWaitMs <= 0 ||
        config.intervalMs <= 0) {

        result.message =
            "Invalid readiness polling configuration";

        return result;
    }

    while (elapsedMs(start) < maxWaitMs) {
        auto remaining =
            maxWaitMs - elapsedMs(start);

        if (remaining <= 0) {
            break;
        }

        auto attempt = config;

        attempt.timeoutMs = (std::min)(
            config.timeoutMs,
            static_cast<int>(remaining)
        );

        result = check(attempt);

        if (result.status == HealthStatus::Healthy &&
            elapsedMs(start) <= maxWaitMs) {

            result.latencyMs = elapsedMs(start);

            return result;
        }

        remaining =
            maxWaitMs - elapsedMs(start);

        if (remaining <= 0) {
            break;
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(
                std::min<long long>(
                    config.intervalMs,
                    remaining
                )
            )
        );
    }

    result.status = HealthStatus::Unhealthy;

    result.latencyMs = elapsedMs(start);

    result.message =
        "Readiness deadline exceeded: "
        + result.message;

    return result;
}

std::string HealthChecker::statusName(
    HealthStatus status
) {
    switch (status) {
        case HealthStatus::Healthy:
            return "HEALTHY";

        case HealthStatus::Unhealthy:
            return "UNHEALTHY";

        case HealthStatus::Unavailable:
            return "UNAVAILABLE";
    }

    return "UNKNOWN";
}