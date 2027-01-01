#include "config_loader.h"
#include <nlohmann/json.hpp>

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>
#include <queue>

namespace {

using Json = nlohmann::json;

void require(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string readString(
    const Json& object,
    const std::string& key
) {
    require(
        object.contains(key),
        "Missing field: " + key
    );

    require(
        object.at(key).is_string(),
        "Field must be a string: " + key
    );

    auto value =
        object.at(key).get<std::string>();

    require(
        value.find_first_not_of(" \t\r\n")
            != std::string::npos,
        "Field cannot be empty: " + key
    );

    return value;
}

int readInteger(
    const Json& object,
    const std::string& key,
    int minimum,
    int maximum
) {
    require(
        object.contains(key),
        "Missing field: " + key
    );

    const auto& value = object.at(key);

    require(
        value.is_number_integer(),
        "Field must be an integer: " + key
    );

    require(
        value >= minimum && value <= maximum,
        "Field out of range: " + key
    );

    return value.get<int>();
}

void validateCycles(
    const DevGuardConfig& config
) {
    std::unordered_map<
        std::string, int
    > indegree;

    std::unordered_map<
        std::string,
        std::vector<std::string>
    > reverseGraph;

    for (const auto& service :
         config.services) {

        indegree[service.name] =
            static_cast<int>(
                service.dependsOn.size()
            );

        for (const auto& dependency :
             service.dependsOn) {

            reverseGraph[dependency]
                .push_back(service.name);
        }
    }

    std::queue<std::string> q;

    for (const auto& entry : indegree) {
        if (entry.second == 0) {
            q.push(entry.first);
        }
    }

    std::size_t visited = 0;

    while (!q.empty()) {
        auto current = q.front();
        q.pop();

        visited++;

        for (const auto& dependent :
             reverseGraph[current]) {

            indegree[dependent]--;

            if (indegree[dependent] == 0) {
                q.push(dependent);
            }
        }
    }

    require(
        visited == config.services.size(),
        "Circular dependency detected"
    );
}

}

DevGuardConfig ConfigLoader::load(
    const std::string& filePath
) {
    std::ifstream file(filePath);

    require(
        file.is_open(),
        "Unable to open configuration: "
            + filePath
    );

    Json root;

    try {
        file >> root;
    }
    catch (const Json::exception& e) {
        throw std::runtime_error(
            std::string("Invalid JSON: ")
                + e.what()
        );
    }

    require(
        root.is_object(),
        "Configuration root must be an object"
    );

    DevGuardConfig config;

    config.version =
        readString(root, "version");

    require(
        config.version == "1.0",
        "Unsupported configuration version"
    );

    config.project =
        readString(root, "project");

    require(
        root.contains("services") &&
        root.at("services").is_array(),
        "services must be an array"
    );

    require(
        !root.at("services").empty(),
        "At least one service is required"
    );

    std::unordered_set<std::string>
        serviceNames;

    for (const auto& item :
         root.at("services")) {

        require(
            item.is_object(),
            "Each service must be an object"
        );

        ServiceConfig service;

        service.name =
            readString(item, "name");

        require(
            serviceNames.insert(
                service.name
            ).second,
            "Duplicate service: "
                + service.name
        );

        if (item.contains("port")) {
            service.port = readInteger(
                item, "port", 1, 65535
            );
        }

        if (item.contains("dependsOn")) {
            require(
                item.at("dependsOn").is_array(),
                "dependsOn must be an array"
            );

            std::unordered_set<std::string>
                dependencies;

            for (const auto& dependency :
                 item.at("dependsOn")) {

                require(
                    dependency.is_string(),
                    "Dependency must be a string"
                );

                auto name =
                    dependency.get<std::string>();

                require(
                    name != service.name,
                    "Self dependency: "
                        + service.name
                );

                require(
                    dependencies.insert(name).second,
                    "Duplicate dependency: " + name
                );

                service.dependsOn.push_back(name);
            }
        }
        if (item.contains("healthCheck")) {
            const auto& health = item.at("healthCheck");

            require(
                health.is_object(),
                "healthCheck must be an object"
            );

            require(
                service.port.has_value(),
                "Health check requires a configured port: "
                    + service.name
            );

            HealthCheckConfig check;

            check.port = static_cast<std::uint16_t>(
                *service.port
            );

            auto type = readString(health, "type");

            require(
                type == "tcp" || type == "http",
                "Unsupported health check type: " + type
            );

            check.type = type == "tcp"
                ? HealthType::TCP
                : HealthType::HTTP;

            if (health.contains("timeoutMs")) {
                check.timeoutMs = readInteger(
                    health,
                    "timeoutMs",
                    50,
                    10000
                );
            }

            if (health.contains("intervalMs")) {
                check.intervalMs = readInteger(
                    health,
                    "intervalMs",
                    50,
                    5000
                );
            }

            if (check.type == HealthType::HTTP) {
                if (health.contains("path")) {
                    check.path = readString(
                        health,
                        "path"
                    );
                }

                require(
                    !check.path.empty() &&
                    check.path.front() == '/' &&
                    check.path.find_first_not_of(
                        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                        "abcdefghijklmnopqrstuvwxyz"
                        "0123456789/-._~"
                    ) == std::string::npos,
                    "Invalid HTTP health path"
                );

                if (health.contains("expectedStatus")) {
                    check.expectedStatus = readInteger(
                        health,
                        "expectedStatus",
                        100,
                        599
                    );
                }
            }

            service.healthCheck = check;
        }
        config.services.push_back(service);
    }

    for (const auto& service :
         config.services) {

        for (const auto& dependency :
             service.dependsOn) {

            require(
                serviceNames.count(dependency) > 0,
                "Unknown dependency: "
                    + dependency
                    + " referenced by "
                    + service.name
            );
        }
    }

    validateCycles(config);

    require(
        root.contains("experiments") &&
        root.at("experiments").is_array(),
        "experiments must be an array"
    );

    std::unordered_set<std::string>
        scenarioNames;

    for (const auto& item :
         root.at("experiments")) {

        require(
            item.is_object(),
            "Each experiment must be an object"
        );

        ScenarioConfig scenario;

        scenario.name =
            readString(item, "name");

        scenario.type =
            readString(item, "type");

        scenario.target =
            readString(item, "target");

        require(
            scenarioNames.insert(
                scenario.name
            ).second,
            "Duplicate experiment: "
                + scenario.name
        );

        require(
            scenario.type == "crash" ||
            scenario.type == "cpu-stress",
            "Unsupported experiment type: "
                + scenario.type
        );

        require(
            serviceNames.count(
                scenario.target
            ) > 0,
            "Unknown experiment target: "
                + scenario.target
        );

        if (item.contains(
                "maxRecoveryTimeMs"
            )) {

            scenario.maxRecoveryTimeMs =
                readInteger(
                    item,
                    "maxRecoveryTimeMs",
                    1,
                    30000
                );
        }

        config.experiments.push_back(
            scenario
        );
    }

    return config;
}

ScenarioConfig ConfigLoader::findScenario(
    const DevGuardConfig& config,
    const std::string& name
) {
    for (const auto& scenario :
         config.experiments) {

        if (scenario.name == name) {
            return scenario;
        }
    }

    throw std::runtime_error(
        "Experiment not found: " + name
    );
}

void ConfigLoader::printSummary(
    const DevGuardConfig& config
) {
    std::cout
        << "\n========================================\n"
        << "       DEVGUARD CONFIGURATION\n"
        << "========================================\n\n";

    std::cout
        << "Project: " << config.project << "\n"
        << "Version: " << config.version << "\n"
        << "Services: "
        << config.services.size() << "\n"
        << "Experiments: "
        << config.experiments.size() << "\n";

    std::cout << "\nREGISTERED SERVICES\n";

    for (const auto& service :
         config.services) {

        std::cout << service.name;

        if (service.port) {
            std::cout
                << " | Port "
                << *service.port;
        }
        else {
            std::cout
                << " | No TCP port";
        }

        std::cout << "\n";
    }

    std::cout << "\nREGISTERED EXPERIMENTS\n";

    for (const auto& scenario :
         config.experiments) {

        std::cout
            << scenario.name
            << " | " << scenario.type
            << " | Target: "
            << scenario.target
            << " | Recovery limit: "
            << scenario.maxRecoveryTimeMs
            << " ms\n";
    }

    std::cout
        << "\nConfiguration validation: PASS\n";
}