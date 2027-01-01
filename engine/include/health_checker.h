#pragma once

#include <string>
#include <optional>
#include <cstdint>

enum class HealthType {
    TCP,
    HTTP
};

enum class HealthStatus {
    Healthy,
    Unhealthy,
    Unavailable
};

struct HealthCheckConfig {
    HealthType type = HealthType::TCP;

    std::uint16_t port = 0;

    std::string path = "/health";

    int expectedStatus = 200;

    int timeoutMs = 1000;

    int intervalMs = 250;
};

struct HealthResult {
    HealthStatus status =
        HealthStatus::Unavailable;

    long long latencyMs = 0;

    std::optional<int> httpStatus;

    std::string message;
};

class HealthChecker {
public:
    HealthResult check(
        const HealthCheckConfig& config
    ) const;

    HealthResult checkTcp(
        const HealthCheckConfig& config
    ) const;

    HealthResult checkHttp(
        const HealthCheckConfig& config
    ) const;

    HealthResult waitUntilHealthy(
        const HealthCheckConfig& config,
        int maxWaitMs
    ) const;

    static std::string statusName(
        HealthStatus status
    );
};