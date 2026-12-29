#include "port_analyzer.h"
#include "process_monitor.h"

#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <unordered_map>
#include <algorithm>
#include <stdexcept>
#include <cstdlib>
#include <memory>

namespace {

std::wstring getState(DWORD state) {
    switch (state) {
        case MIB_TCP_STATE_CLOSED:
            return L"CLOSED";
        case MIB_TCP_STATE_LISTEN:
            return L"LISTENING";
        case MIB_TCP_STATE_SYN_SENT:
            return L"SYN_SENT";
        case MIB_TCP_STATE_SYN_RCVD:
            return L"SYN_RECEIVED";
        case MIB_TCP_STATE_ESTAB:
            return L"ESTABLISHED";
        case MIB_TCP_STATE_FIN_WAIT1:
            return L"FIN_WAIT_1";
        case MIB_TCP_STATE_FIN_WAIT2:
            return L"FIN_WAIT_2";
        case MIB_TCP_STATE_CLOSE_WAIT:
            return L"CLOSE_WAIT";
        case MIB_TCP_STATE_CLOSING:
            return L"CLOSING";
        case MIB_TCP_STATE_LAST_ACK:
            return L"LAST_ACK";
        case MIB_TCP_STATE_TIME_WAIT:
            return L"TIME_WAIT";
        case MIB_TCP_STATE_DELETE_TCB:
            return L"DELETE_TCB";
        default:
            return L"UNKNOWN";
    }
}

std::wstring formatAddress(
    int family,
    const void* address
) {
    wchar_t buffer[INET6_ADDRSTRLEN]{};

    if (!InetNtopW(
            family,
            address,
            buffer,
            INET6_ADDRSTRLEN
        )) {
        return L"N/A";
    }

    return buffer;
}

}

std::vector<PortInfo>
PortAnalyzer::getConnections() const {

    ProcessMonitor monitor;

    std::unordered_map<DWORD, std::wstring>
        processNames;

    for (const auto& process : monitor.getProcesses()) {
        processNames[process.pid] = process.name;
    }

    std::vector<PortInfo> result;

    auto findName = [&](DWORD pid) -> std::wstring {
        auto it = processNames.find(pid);

        if (it == processNames.end()) {
            return L"Unknown";
        }

        return it->second;
    };

    for (int family : {AF_INET, AF_INET6}) {
        DWORD size = 0;

        DWORD status = GetExtendedTcpTable(
            nullptr,
            &size,
            FALSE,
            family,
            TCP_TABLE_OWNER_PID_ALL,
            0
        );

        if (status != ERROR_INSUFFICIENT_BUFFER) {
            throw std::runtime_error(
                "Failed to determine TCP table size"
            );
        }

        std::unique_ptr<void, decltype(&std::free)>
            buffer(nullptr, &std::free);

        for (int attempt = 0; attempt < 5; attempt++) {
            buffer.reset(std::malloc(size));

            if (!buffer) {
                throw std::bad_alloc();
            }

            status = GetExtendedTcpTable(
                buffer.get(),
                &size,
                FALSE,
                family,
                TCP_TABLE_OWNER_PID_ALL,
                0
            );

            if (status != ERROR_INSUFFICIENT_BUFFER) {
                break;
            }
        }

        if (status != NO_ERROR) {
            throw std::runtime_error(
                "Failed to retrieve TCP table: " +
                std::to_string(status)
            );
        }

        if (family == AF_INET) {
            auto table = static_cast<PMIB_TCPTABLE_OWNER_PID>(
                buffer.get()
            );

            for (DWORD i = 0; i < table->dwNumEntries; i++) {
                const auto& row = table->table[i];

                result.push_back({
                    row.dwOwningPid,
                    ntohs(static_cast<u_short>(
                        row.dwLocalPort
                    )),
                    ntohs(static_cast<u_short>(
                        row.dwRemotePort
                    )),
                    formatAddress(
                        AF_INET,
                        &row.dwLocalAddr
                    ),
                    formatAddress(
                        AF_INET,
                        &row.dwRemoteAddr
                    ),
                    findName(row.dwOwningPid),
                    getState(row.dwState)
                });
            }
        } else {
            auto table = static_cast<PMIB_TCP6TABLE_OWNER_PID>(
                buffer.get()
            );

            for (DWORD i = 0; i < table->dwNumEntries; i++) {
                const auto& row = table->table[i];

                result.push_back({
                    row.dwOwningPid,
                    ntohs(static_cast<u_short>(
                        row.dwLocalPort
                    )),
                    ntohs(static_cast<u_short>(
                        row.dwRemotePort
                    )),
                    formatAddress(
                        AF_INET6,
                        row.ucLocalAddr
                    ),
                    formatAddress(
                        AF_INET6,
                        row.ucRemoteAddr
                    ),
                    findName(row.dwOwningPid),
                    getState(row.dwState)
                });
            }
        }
    }

    std::sort(
        result.begin(),
        result.end(),
        [](const auto& a, const auto& b) {
            if (a.localPort == b.localPort) {
                return a.pid < b.pid;
            }

            return a.localPort < b.localPort;
        }
    );

    return result;
}

std::vector<PortInfo>
PortAnalyzer::getListeningPorts() const {
    auto connections = getConnections();

    connections.erase(
        std::remove_if(
            connections.begin(),
            connections.end(),
            [](const auto& connection) {
                return connection.state != L"LISTENING";
            }
        ),
        connections.end()
    );

    return connections;
}

std::vector<PortInfo>
PortAnalyzer::findPort(uint16_t port) const {
    auto connections = getListeningPorts();

    connections.erase(
        std::remove_if(
            connections.begin(),
            connections.end(),
            [port](const auto& connection) {
                return connection.localPort != port;
            }
        ),
        connections.end()
    );

    return connections;
}