#pragma once

#include "health_checker.h"

#include <string>
#include <vector>
#include <optional>

struct ServiceConfig {
    std::string name;
    std::optional<int> port;
    std::vector<std::string> dependsOn;
    std::optional<HealthCheckConfig> healthCheck;
};

struct ScenarioConfig {
    std::string name;
    std::string type;
    std::string target;
    int maxRecoveryTimeMs = 5000;
};

struct DevGuardConfig {
    std::string version;
    std::string project;
    std::vector<ServiceConfig> services;
    std::vector<ScenarioConfig> experiments;
};

class ConfigLoader {
public:
    static DevGuardConfig load(
        const std::string& filePath
    );

    static ScenarioConfig findScenario(
        const DevGuardConfig& config,
        const std::string& name
    );

    static void printSummary(
        const DevGuardConfig& config
    );
};