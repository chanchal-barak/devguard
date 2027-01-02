#include "port_analyzer.h"
#include "machine_cli.h"
#include "cli_options.h"
#include "json_reporter.h"
#include "config_loader.h"
#include "resource_monitor.h"
#include "experiment_runner.h"
#include "dependency_graph.h"
#include "health_checker.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdint>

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

DependencyGraph createGraph(
    const DevGuardConfig& config
) {
    DependencyGraph graph;

    for (const auto& service : config.services) {
        graph.addService({
            service.name,
            static_cast<std::uint16_t>(
                service.port.value_or(0)
            ),
            ""
        });
    }

    for (const auto& service : config.services) {
        for (
            const auto& dependency :
            service.dependsOn
        ) {
            graph.addDependency(
                service.name,
                dependency
            );
        }
    }

    return graph;
}

Json createHealthReport(
    const CliOptions& options,
    bool& success
) {
    require(
        options.arguments.size() == 1 ||
        options.arguments.size() == 2,
        "Usage: --health <config> [service] --json"
    );

    auto config = ConfigLoader::load(
        options.arguments[0]
    );

    std::string target;

    if (options.arguments.size() == 2) {
        target = options.arguments[1];
    }

    HealthChecker checker;

    Json services = Json::array();

    int healthy = 0;
    int unhealthy = 0;
    int unavailable = 0;
    int skipped = 0;

    bool found = false;

    for (const auto& service : config.services) {
        if (!target.empty() &&
            service.name != target) {

            continue;
        }

        found = true;

        if (!service.healthCheck) {
            services.push_back({
                {"name", service.name},
                {"status", "SKIPPED"},
                {
                    "message",
                    "No health check configured"
                }
            });

            skipped++;
            continue;
        }

        auto result = checker.check(
            *service.healthCheck
        );

        Json item = JsonReporter::health(result);

        item["name"] = service.name;
        item["port"] = service.healthCheck->port;

        item["type"] =
            service.healthCheck->type ==
                HealthType::TCP
            ? "tcp"
            : "http";

        services.push_back(item);

        if (result.status == HealthStatus::Healthy) {
            healthy++;
        }
        else if (
            result.status == HealthStatus::Unhealthy
        ) {
            unhealthy++;
        }
        else {
            unavailable++;
        }
    }

    require(found, "Unknown service: " + target);

    success =
        healthy > 0 &&
        unhealthy == 0 &&
        unavailable == 0;

    return {
        {"project", config.project},
        {"services", services},

        {"summary", {
            {"healthy", healthy},
            {"unhealthy", unhealthy},
            {"unavailable", unavailable},
            {"skipped", skipped}
        }}
    };
}

Json createExperimentReport(
    const CliOptions& options,
    bool& success
) {
    require(
        options.arguments.size() == 2,
        "Usage: --run <config> <scenario> --json"
    );

    auto config = ConfigLoader::load(
        options.arguments[0]
    );

    auto scenario = ConfigLoader::findScenario(
        config,
        options.arguments[1]
    );

    auto graph = createGraph(config);

    ExperimentRunner runner;

    ExperimentResult result;

    if (scenario.type == "crash") {
        result = runner.runCrashExperiment(
            graph,
            scenario.target,
            scenario.maxRecoveryTimeMs
        );
    }
    else if (scenario.type == "cpu-stress") {
        result = runner.runCpuStressExperiment(
            scenario.maxRecoveryTimeMs
        );
    }
    else {
        throw std::runtime_error(
            "Unsupported experiment type"
        );
    }

    Json assertion = {
        {"status", "SKIPPED"}
    };

    success = result.passed;

    if (result.passed) {
        for (
            const auto& service :
            config.services
        ) {
            if (service.name != scenario.target ||
                !service.healthCheck) {

                continue;
            }

            HealthChecker checker;

            auto health = checker.waitUntilHealthy(
                *service.healthCheck,
                scenario.maxRecoveryTimeMs
            );

            bool passed =
                health.status ==
                HealthStatus::Healthy;

            assertion = {
                {"status", passed ? "PASS" : "FAIL"},
                {"service", service.name},
                {"result", JsonReporter::health(health)}
            };

            success = passed;

            break;
        }
    }

    return {
        {"project", config.project},
        {"scenario", scenario.name},
        {"logicalTarget", scenario.target},

        {
            "executionMode",
            "dedicated-test-process"
        },

        {
            "recoveryLimitMs",
            scenario.maxRecoveryTimeMs
        },

        {
            "experiment",
            JsonReporter::experiment(result)
        },

        {
            "postExperimentHealth",
            assertion
        },

        {"overallPassed", success}
    };
}

Json createGraphReport(
    const CliOptions& options
) {
    require(
        options.arguments.size() <= 1,
        "Usage: --graph [config] --json"
    );

    std::string path =
        options.arguments.empty()
        ? "devguard.json"
        : options.arguments[0];

    auto config = ConfigLoader::load(path);

    auto graph = createGraph(config);

    Json result = JsonReporter::graph(graph);

    Json edges = Json::array();

    for (const auto& service : config.services) {
        for (
            const auto& dependency :
            service.dependsOn
        ) {
            edges.push_back({
                {"source", service.name},
                {"target", dependency}
            });
        }
    }

    result["project"] = config.project;
    result["edges"] = edges;

    if (!graph.hasCycle()) {
        result["startupOrder"] =
            graph.getStartupOrder();
    }
    else {
        result["startupOrder"] = nullptr;
    }

    return result;
}

}

bool MachineCli::requested(
    int argc,
    char* argv[]
) {
    for (int i = 2; i < argc; i++) {
        std::string argument = argv[i];

        if (argument == "--json" ||
            argument == "--output") {

            return true;
        }
    }

    return false;
}

int MachineCli::run(
    int argc,
    char* argv[]
) {
    std::string command =
        argc > 1 ? argv[1] : "";
    if (command.rfind("--", 0) == 0) {
        command.erase(0, 2);
    }
    try {
        auto options = CliParser::parse(
            argc,
            argv
        );

        Json data;

        bool success = true;

        if (options.command == "--health") {
            data = createHealthReport(
                options,
                success
            );
        }
        else if (options.command == "--run") {
            data = createExperimentReport(
                options,
                success
            );
        }
        else if (options.command == "--graph") {
            data = createGraphReport(options);
        }
        else if (options.command == "--ports") {
            require(
                options.arguments.empty(),
                "Usage: --ports --json"
            );

            PortAnalyzer analyzer;

            data = JsonReporter::ports(
                analyzer.getListeningPorts()
            );
        }
        else if (
            options.command == "--connections"
        ) {
            require(
                options.arguments.empty(),
                "Usage: --connections --json"
            );

            PortAnalyzer analyzer;

            data = JsonReporter::ports(
                analyzer.getConnections()
            );
        }
        else if (
            options.command == "--telemetry"
        ) {
            require(
                options.arguments.empty(),
                "Usage: --telemetry --json"
            );

            ResourceMonitor monitor;

            data = JsonReporter::resources(
                monitor.sample(1000)
            );
        }
        else if (
            options.command == "--version"
        ) {
            require(
                options.arguments.empty(),
                "Usage: --version --json"
            );

            data = {
                {"name", "DevGuard"},
                {"version", "0.10.0"},
                {"platform", "Windows"}
            };
        }
        else {
            throw std::runtime_error(
                "Unsupported JSON command: "
                + options.command
            );
        }

        Json document = JsonReporter::envelope(
            options.command.substr(2),
            success,
            data
        );

        if (options.outputPath) {
            JsonReporter::writeFile(
                document,
                *options.outputPath
            );

            std::cerr
                << "Report saved: "
                << *options.outputPath
                << '\n';
        }

        JsonReporter::print(document);

        return success ? 0 : 1;
    }
    catch (const std::exception& e) {
        Json document = JsonReporter::envelope(
            command,
            false,
            nullptr,
            {
                {"code", "COMMAND_ERROR"},
                {"message", e.what()}
            }
        );

        std::cerr << e.what() << '\n';

        JsonReporter::print(document);

        return 2;
    }
}