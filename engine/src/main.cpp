#include "resource_monitor.h"
#include "process_monitor.h"
#include "port_analyzer.h"
#include "telemetry_engine.h"
#include "dependency_graph.h"
#include "process_manager.h"
#include "experiment_runner.h"
#include "config_loader.h"
#include <nlohmann/json.hpp>
#include "health_checker.h"
#include "machine_cli.h"

#include <optional>
#include <vector>
#include <cstdint>
#include <unordered_set>
#include <atomic>
#include <chrono>
#include <thread>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <string>
#include <sstream>
#include <exception>
#include <stdexcept>

std::wstring formatValue(
    const std::optional<double>& value
) {
    if (!value) {
        return L"N/A";
    }

    std::wostringstream output;

    output << std::fixed
           << std::setprecision(2)
           << *value;

    return output.str();
}

void printTelemetry(TelemetrySnapshot snapshot) {
    std::wcout
        << L"\n========================================\n"
        << L"      DEVGUARD CONCURRENT MONITOR\n"
        << L"========================================\n";

    if (snapshot.resources) {
        auto& processes =
            snapshot.resources->processes;

        std::sort(
            processes.begin(),
            processes.end(),
            [](const auto& a, const auto& b) {
                return a.cpuUsage.value_or(-1.0) >
                       b.cpuUsage.value_or(-1.0);
            }
        );

        std::wcout
            << L"\nTotal processes: "
            << processes.size() << L"\n";

        std::wcout
            << L"Resource snapshots: "
            << snapshot.resourceHistorySize
            << L"\n\n";

        std::wcout << std::left
            << std::setw(10) << L"PID"
            << std::setw(12) << L"CPU (%)"
            << std::setw(14) << L"RAM (MiB)"
            << L"Process Name\n";

        std::wcout
            << std::wstring(65, L'-')
            << L"\n";

        std::size_t limit =
            std::min<std::size_t>(
                5, processes.size()
            );

        for (std::size_t i = 0; i < limit; i++) {
            const auto& item = processes[i];

            std::wcout << std::left
                << std::setw(10)
                << item.process.pid

                << std::setw(12)
                << formatValue(item.cpuUsage)

                << std::setw(14)
                << formatValue(item.memoryMiB)

                << item.process.name
                << L"\n";
        }

    } else {
        std::wcout
            << L"\nWaiting for resource data...\n";
    }

    if (snapshot.network) {
        const auto& connections =
            snapshot.network->connections;

        std::size_t listening = 0;
        std::size_t established = 0;

        for (const auto& item : connections) {
            if (item.state == L"LISTENING") {
                listening++;
            }

            if (item.state == L"ESTABLISHED") {
                established++;
            }
        }

        std::wcout
            << L"\nNETWORK TELEMETRY\n"
            << L"-----------------------------\n"
            << L"Total TCP endpoints: "
            << connections.size() << L"\n"
            << L"Listening endpoints: "
            << listening << L"\n"
            << L"Established connections: "
            << established << L"\n"
            << L"Network snapshots: "
            << snapshot.networkHistorySize
            << L"\n";

    } else {
        std::wcout
            << L"\nWaiting for network data...\n";
    }

    if (!snapshot.resourceError.empty()) {
        std::cerr
            << "Resource error: "
            << snapshot.resourceError << "\n";
    }

    if (!snapshot.networkError.empty()) {
        std::cerr
            << "Network error: "
            << snapshot.networkError << "\n";
    }

    std::wcout
        << L"\nPress Ctrl+C to stop monitoring.\n"
        << std::flush;
}

void printPorts(
    const std::vector<PortInfo>& ports
) {
    std::wcout
        << L"\n========================================\n"
        << L"       DEVGUARD PORT ANALYZER\n"
        << L"========================================\n\n";

    std::wcout << std::left
        << std::setw(9) << L"Port"
        << std::setw(9) << L"PID"
        << std::setw(42) << L"Local Address"
        << std::setw(18) << L"State"
        << L"Process Name\n";

    std::wcout << std::wstring(105, L'-')
               << L"\n";

    for (const auto& item : ports) {
        std::wcout << std::left
            << std::setw(9) << item.localPort
            << std::setw(9) << item.pid
            << std::setw(42) << item.localAddress
            << std::setw(18) << item.state
            << item.processName << L"\n";
    }

    std::wcout << L"\nTotal TCP endpoints: "
               << ports.size() << L"\n";
}

void printConnections(
    const std::vector<PortInfo>& connections
) {
    for (const auto& item : connections) {
        std::wcout
            << L"[" << item.localAddress << L"]:"
            << item.localPort
            << L" -> ["
            << item.remoteAddress << L"]:"
            << item.remotePort
            << L" | " << item.state
            << L" | PID: " << item.pid
            << L" | " << item.processName
            << L"\n";
    }

    std::wcout << L"\nTotal TCP endpoints: "
               << connections.size() << L"\n";
}

std::atomic<bool> monitorRunning{true};

BOOL WINAPI consoleHandler(DWORD signal) {
    if (signal == CTRL_C_EVENT ||
        signal == CTRL_BREAK_EVENT) {

        monitorRunning.store(false);
        return TRUE;
    }

    return FALSE;
}

void runTelemetryMonitor() {
    monitorRunning.store(true);

    if (!SetConsoleCtrlHandler(
            consoleHandler,
            TRUE
        )) {
        throw std::runtime_error(
            "Failed to register console handler"
        );
    }

    try {
        TelemetryEngine engine(1000, 60);

        engine.start();

        while (monitorRunning.load()) {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(1000)
            );

            if (!monitorRunning.load()) {
                break;
            }

            printTelemetry(engine.getSnapshot());
        }

        engine.stop();

    } catch (...) {
        SetConsoleCtrlHandler(
            consoleHandler,
            FALSE
        );

        throw;
    }

    SetConsoleCtrlHandler(
        consoleHandler,
        FALSE
    );

    std::wcout
        << L"\nDevGuard telemetry engine stopped safely.\n";
}

DependencyGraph createDemoGraph() {
    DependencyGraph graph;

    graph.addService({
        "frontend", 5173, "node.exe"
    });

    graph.addService({
        "backend", 8000, "python.exe"
    });

    graph.addService({
        "mongodb", 27017, "mongod.exe"
    });

    graph.addService({
        "redis", 6379, "redis-server.exe"
    });

    graph.addService({
        "worker", 0, "python.exe"
    });

    graph.addDependency("frontend", "backend");
    graph.addDependency("backend", "mongodb");
    graph.addDependency("backend", "redis");
    graph.addDependency("worker", "redis");
    

    return graph;
}

void printFailureImpact(
    const DependencyGraph& graph,
    const std::string& failedService
) {
    auto affected =
        graph.getAffectedServices(failedService);

    auto services = graph.getServices();

    double impact =
        100.0 * (affected.size() + 1) /
        services.size();

    std::cout
        << "\n========================================\n"
        << "       DEVGUARD FAILURE IMPACT\n"
        << "========================================\n\n";

    std::cout << "Simulated failure: "
              << failedService << "\n";

    std::cout << "Potentially affected services: "
              << affected.size() << "\n\n";

    for (const auto& service : affected) {
        std::cout << "[AT RISK] "
                  << service << "\n";
    }

    std::unordered_set<std::string> impacted(
        affected.begin(),
        affected.end()
    );

    impacted.insert(failedService);

    std::cout << "\nUnaffected by graph traversal:\n";

    for (const auto& service : services) {
        if (impacted.count(service.name) == 0) {
            std::cout << "[UNAFFECTED] "
                      << service.name << "\n";
        }
    }

    std::cout << "\nPotential impact scope: "
              << std::fixed
              << std::setprecision(2)
              << impact << "%\n";
}

void printServiceStatus(
    const DependencyGraph& graph
) {
    PortAnalyzer analyzer;

    auto ports = analyzer.getListeningPorts();

    std::cout
        << "\n========================================\n"
        << "       DEVGUARD SERVICE STATUS\n"
        << "========================================\n\n";

    for (const auto& service : graph.getServices()) {
        std::cout << service.name << " | ";

        if (service.port == 0) {
            std::cout
                << "No configured TCP port\n";
            continue;
        }

        bool found = false;
        bool matched = false;

        std::wstring expectedName(
            service.processName.begin(),
            service.processName.end()
        );

        for (const auto& port : ports) {
            if (port.localPort != service.port) {
                continue;
            }

            found = true;

            if (port.processName == expectedName) {
                matched = true;
            }
        }

        std::cout << "Port "
                  << service.port << " | ";

        if (matched) {
            std::cout << "EXPECTED LISTENER FOUND";
        } else if (found) {
            std::cout << "UNEXPECTED PORT OWNER";
        } else {
            std::cout << "NO TCP LISTENER";
        }

        std::cout << "\n";
    }
}

void runLifecycleDemo() {
    using Clock = std::chrono::steady_clock;

    ProcessManager manager;

    std::cout
        << "\n========================================\n"
        << "      DEVGUARD PROCESS LIFECYCLE\n"
        << "========================================\n"
        << std::flush;

    auto startTime = Clock::now();

    manager.startTestService();

    auto launchTime =
        std::chrono::duration_cast<
            std::chrono::milliseconds
        >(
            Clock::now() - startTime
        ).count();

    DWORD originalPid = manager.getPid();

    std::cout
        << "\n[DEVGUARD] Process launched\n"
        << "[DEVGUARD] PID: "
        << originalPid << "\n"
        << "[DEVGUARD] Launch time: "
        << launchTime << " ms\n"
        << std::flush;

    std::this_thread::sleep_for(
        std::chrono::seconds(3)
    );

    if (!manager.isRunning()) {
        throw std::runtime_error(
            "Test service exited unexpectedly"
        );
    }

    std::cout
        << "\n[DEVGUARD] State: RUNNING\n"
        << "[DEVGUARD] Stopping owned test service\n"
        << std::flush;

    auto stopTime = Clock::now();

    manager.stop();

    auto terminationTime =
        std::chrono::duration_cast<
            std::chrono::milliseconds
        >(
            Clock::now() - stopTime
        ).count();

    std::cout
        << "[DEVGUARD] State: EXITED\n"
        << "[DEVGUARD] Termination time: "
        << terminationTime << " ms\n";

    auto exitCode = manager.getExitCode();

    if (exitCode) {
        std::cout
            << "[DEVGUARD] Exit code: "
            << *exitCode << "\n";
    }

    std::cout
        << "\n[DEVGUARD] Restarting test service\n"
        << std::flush;

    auto restartTime = Clock::now();

    manager.restart();

    auto restartDuration =
        std::chrono::duration_cast<
            std::chrono::milliseconds
        >(
            Clock::now() - restartTime
        ).count();

    std::cout
        << "[DEVGUARD] Previous PID: "
        << originalPid << "\n"
        << "[DEVGUARD] Current PID: "
        << manager.getPid() << "\n"
        << "[DEVGUARD] Restart time: "
        << restartDuration << " ms\n"
        << std::flush;

    std::this_thread::sleep_for(
        std::chrono::seconds(3)
    );

    if (!manager.isRunning()) {
        throw std::runtime_error(
            "Restarted test service is not running"
        );
    }

    std::cout
        << "[DEVGUARD] Restart verified\n"
        << "[DEVGUARD] Cleaning up test service\n"
        << std::flush;

    manager.stop();

    std::cout
        << "[DEVGUARD] Lifecycle demo completed\n";
}

DependencyGraph createConfiguredGraph(
    const DevGuardConfig& config
) {
    DependencyGraph graph;

    for (const auto& service : config.services) {
        int port = service.port.value_or(0);

        if (port < 0 || port > 65535) {
            throw std::runtime_error(
                "Invalid port for service: " + service.name
            );
        }

        graph.addService({
            service.name,
            static_cast<uint16_t>(port),
            ""
        });
    }

    for (const auto& service : config.services) {
        for (const auto& dependency : service.dependsOn) {
            graph.addDependency(
                service.name,
                dependency
            );
        }
    }

    return graph;
}

int runHealthChecks(
    const DevGuardConfig& config,
    const std::string& target = ""
) {
    HealthChecker checker;

    int healthy = 0;
    int unhealthy = 0;
    int unavailable = 0;
    int skipped = 0;

    bool found = false;

    std::cout
        << "\n========================================\n"
        << "       DEVGUARD HEALTH MONITOR\n"
        << "========================================\n\n";

    std::cout
        << "Project: "
        << config.project
        << "\n\n";

    for (const auto& service : config.services) {
        if (!target.empty() &&
            service.name != target) {

            continue;
        }

        found = true;

        if (!service.healthCheck) {
            std::cout
                << "[SKIPPED] "
                << service.name
                << " | No health check configured\n";

            skipped++;

            continue;
        }

        auto result = checker.check(
            *service.healthCheck
        );

        std::cout
            << "["
            << HealthChecker::statusName(
                result.status
            )
            << "] "
            << service.name
            << " | Port "
            << service.healthCheck->port
            << " | "
            << result.latencyMs
            << " ms";

        if (result.httpStatus) {
            std::cout
                << " | HTTP "
                << *result.httpStatus;
        }

        std::cout
            << " | "
            << result.message
            << "\n";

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

    if (!found) {
        std::cerr
            << "Unknown service: "
            << target
            << "\n";

        return 1;
    }

    std::cout
        << "\nHEALTH SUMMARY\n"
        << "Healthy: " << healthy << "\n"
        << "Unhealthy: " << unhealthy << "\n"
        << "Unavailable: " << unavailable << "\n"
        << "Skipped: " << skipped << "\n";

    return unhealthy == 0 &&
           unavailable == 0 &&
           healthy > 0 ? 0 : 1;
}

void printHelp() {
    std::cout << R"(
========================================
         DEVGUARD CLI v0.10.0
========================================

SYSTEM MONITORING

  --all
  --memory
  --live
  --monitor
  --ports
  --connections
  --port <number>

DEPENDENCY ANALYSIS

  --graph
  --impact <service>
  --dependencies <service>
  --startup-order
  --check-cycles
  --service-status

CONFIGURATION

  --validate-config <file>
  --config <file> --graph
  --config <file> --impact <service>

RELIABILITY

  --lifecycle-demo
  --experiment <crash|cpu-stress>
  --run <config> <scenario>

HEALTH MONITORING

  --health <config> [service]
  --wait-health <config> <service>

JSON COMMANDS

  --health <config> [service] --json
  --run <config> <scenario> --json
  --graph [config] --json
  --ports --json
  --connections --json
  --telemetry --json
  --version --json

REPORT EXPORT

  --run <config> <scenario> --output <file.json>

GENERAL

  --help
  --version

========================================
)";
}

int main(int argc, char* argv[]) {
    if (MachineCli::requested(argc, argv)) {
        return MachineCli::run(argc, argv);
    }
    try {
        if (argc == 2 &&
            std::string(argv[1]) == "--help") {

            printHelp();

            return 0;
        }

        if (argc == 2 &&
            std::string(argv[1]) == "--version") {

            std::cout << "DevGuard v0.10.0\n";

            return 0;
        }
        if (argc > 1 &&
            std::string(argv[1]) == "--health") {

            if (argc != 3 && argc != 4) {
                std::cerr
                    << "Usage: devguard --health "
                    << "<config> [service]\n";

                return 1;
            }

            auto config = ConfigLoader::load(argv[2]);

            std::string target =
                argc == 4 ? argv[3] : "";

            return runHealthChecks(
                config,
                target
            );
        }

        if (argc > 1 &&
            std::string(argv[1]) == "--wait-health") {

            if (argc != 4) {
                std::cerr
                    << "Usage: devguard --wait-health "
                    << "<config> <service>\n";

                return 1;
            }

            auto config = ConfigLoader::load(argv[2]);

            for (const auto& service : config.services) {
                if (service.name != argv[3]) {
                    continue;
                }

                if (!service.healthCheck) {
                    throw std::runtime_error(
                        "No health check configured"
                    );
                }

                HealthChecker checker;

                auto result = checker.waitUntilHealthy(
                    *service.healthCheck,
                    5000
                );

                std::cout
                    << "Service: " << service.name << "\n"
                    << "Status: "
                    << HealthChecker::statusName(
                        result.status
                    )
                    << "\n"
                    << "Readiness latency: "
                    << result.latencyMs
                    << " ms\n"
                    << "Message: "
                    << result.message
                    << "\n";

                return result.status ==
                    HealthStatus::Healthy ? 0 : 1;
            }

            throw std::runtime_error(
                "Unknown service"
            );
        }

        if (argc > 1 &&
            std::string(argv[1]) == "--run") {

            if (argc != 4) {
                std::cerr
                    << "Usage: devguard --run "
                    << "<config> <experiment-name>\n";

                return 1;
            }

            auto config =
                ConfigLoader::load(argv[2]);

            auto scenario =
                ConfigLoader::findScenario(
                    config,
                    argv[3]
                );

            auto graph =
                createConfiguredGraph(config);

            ExperimentRunner runner;
            ExperimentResult result;

            std::cout
                << "\nProject: "
                << config.project << "\n"
                << "Scenario: "
                << scenario.name << "\n"
                << "Logical target: "
                << scenario.target << "\n"
                << "Recovery limit: "
                << scenario.maxRecoveryTimeMs
                << " ms\n"
                << "Execution mode: "
                << "Dedicated test process only\n"
                << std::flush;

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

            ExperimentRunner::printReport(result);

            if (!result.passed) {
                return 1;
            }

            for (const auto& service : config.services) {
                if (service.name != scenario.target ||
                    !service.healthCheck) {

                    continue;
                }

                HealthChecker checker;

                auto health = checker.waitUntilHealthy(
                    *service.healthCheck,
                    scenario.maxRecoveryTimeMs
                );

                std::cout
                    << "\nPOST-EXPERIMENT HEALTH ASSERTION\n"
                    << "Logical target: "
                    << service.name
                    << "\n"
                    << "Status: "
                    << HealthChecker::statusName(
                        health.status
                    )
                    << "\n"
                    << "Readiness wait: "
                    << health.latencyMs
                    << " ms\n"
                    << "Assertion: "
                    << (
                        health.status == HealthStatus::Healthy
                            ? "PASS"
                            : "FAIL"
                    )
                    << "\n";

                bool passed =
                    health.status == HealthStatus::Healthy;

                std::cout
                    << "Overall scenario result: "
                    << (passed ? "PASS" : "FAIL")
                    << "\n";

                return passed ? 0 : 1;
            }

            std::cout
                << "Post-experiment health assertion: SKIPPED\n"
                << "Overall scenario result: PASS\n";

            return 0;
        }
        if (argc > 1 &&
            std::string(argv[1]) ==
                "--validate-config") {

            if (argc != 3) {
                std::cerr
                    << "Usage: devguard "
                    << "--validate-config <file>\n";

                return 1;
            }

            auto config =
                ConfigLoader::load(argv[2]);

            ConfigLoader::printSummary(config);

            return 0;
        }
        if (argc > 1 &&
            std::string(argv[1]) == "--config") {

            if (argc < 4) {
                std::cerr
                    << "Usage: devguard --config "
                    << "<file> --graph|--impact <service>\n";

                return 1;
            }

            auto config =
                ConfigLoader::load(argv[2]);

            auto graph =
                createConfiguredGraph(config);

            std::string command = argv[3];

            if (command == "--graph" &&
                argc == 4) {

                std::cout
                    << "\nProject: "
                    << config.project << "\n\n";

                for (const auto& service :
                    config.services) {

                    std::cout
                        << service.name << " -> ";

                    if (service.dependsOn.empty()) {
                        std::cout
                            << "No dependencies";
                    }

                    for (std::size_t i = 0;
                        i < service.dependsOn.size();
                        i++) {

                        if (i > 0) {
                            std::cout << ", ";
                        }

                        std::cout
                            << service.dependsOn[i];
                    }

                    std::cout << "\n";
                }

                return 0;
            }

            if (command == "--impact" &&
                argc == 5) {

                std::string target = argv[4];

                bool found = false;

                for (const auto& service :
                    config.services) {

                    if (service.name == target) {
                        found = true;
                        break;
                    }
                }

                if (!found) {
                    throw std::runtime_error(
                        "Unknown service: " + target
                    );
                }

                auto affected =
                    graph.getAffectedServices(target);

                std::cout
                    << "\nSimulated failure: "
                    << target << "\n";

                std::cout
                    << "Potentially affected services: "
                    << affected.size() << "\n\n";

                for (const auto& service :
                    affected) {

                    std::cout
                        << "[AT RISK] "
                        << service << "\n";
                }

                double scope =
                    100.0 * (affected.size() + 1)
                    / config.services.size();

                std::cout
                    << std::fixed
                    << std::setprecision(2)
                    << "\nPotential impact scope: "
                    << scope << "%\n";

                return 0;
            }

            std::cerr
                << "Invalid configuration command\n";

            return 1;
        }
        if (argc > 1 &&
            std::string(argv[1]) == "--experiment") {

            if (argc != 3) {
                std::cerr
                    << "Usage: devguard --experiment "
                    << "<crash|cpu-stress>\n";

                return 1;
            }

            ExperimentRunner runner;
            ExperimentResult result;

            std::string type = argv[2];

            if (type == "crash") {
                auto graph = createDemoGraph();

                result =
                    runner.runCrashExperiment(graph);
            }

            else if (type == "cpu-stress") {
                result =
                    runner.runCpuStressExperiment();
            }

            else {
                std::cerr
                    << "Unknown experiment: "
                    << type << "\n";

                return 1;
            }

            ExperimentRunner::printReport(result);

            return result.passed ? 0 : 1;
        }
        if (argc == 2 &&
            std::string(argv[1]) == "--lifecycle-demo") {

            runLifecycleDemo();

            return 0;
        }
        if (argc > 1) {
            std::string command = argv[1];

            if (command == "--graph" ||
                command == "--impact" ||
                command == "--dependencies" ||
                command == "--startup-order" ||
                command == "--check-cycles" ||
                command == "--service-status") {

                bool requiresService =
                    command == "--impact" ||
                    command == "--dependencies";

                if (argc != (requiresService ? 3 : 2)) {
                    std::cerr
                        << "Invalid command arguments\n";
                    return 1;
                }

                auto graph = createDemoGraph();

                if (command == "--graph") {
                    graph.printGraph();
                }

                else if (command == "--impact") {
                    printFailureImpact(graph, argv[2]);
                }

                else if (command == "--dependencies") {
                    auto dependencies =
                        graph.getDependencies(argv[2]);

                    std::cout << "Dependencies of "
                            << argv[2] << ":\n";

                    if (dependencies.empty()) {
                        std::cout << "No dependencies\n";
                    }

                    for (const auto& service : dependencies) {
                        std::cout << service << "\n";
                    }
                }

                else if (command == "--startup-order") {
                    auto order = graph.getStartupOrder();

                    std::cout << "Service startup order:\n";

                    for (std::size_t i = 0;
                        i < order.size(); i++) {

                        std::cout << i + 1 << ". "
                                << order[i] << "\n";
                    }
                }

                else if (command == "--check-cycles") {
                    if (graph.hasCycle()) {
                        std::cout
                            << "Circular dependency detected\n";
                        return 1;
                    }

                    std::cout
                        << "No circular dependencies detected\n";
                }

                else if (command == "--service-status") {
                    printServiceStatus(graph);
                }

                return 0;
            }
        }
        if (argc == 2 &&
            std::string(argv[1]) == "--monitor") {

            runTelemetryMonitor();

            return 0;
        }
        if (argc > 1) {
            std::string command = argv[1];

            PortAnalyzer analyzer;

            if (command == "--ports" && argc == 2) {
                printPorts(analyzer.getListeningPorts());
                return 0;
            }

            if (command == "--connections" && argc == 2) {
                printConnections(analyzer.getConnections());
                return 0;
            }

            if (command == "--port") {
                if (argc != 3) {
                    std::cerr
                        << "Usage: devguard --port <number>\n";
                    return 1;
                }

                std::string value = argv[2];

                if (value.empty() ||
                    value.find_first_not_of("0123456789")
                        != std::string::npos) {
                    std::cerr << "Invalid port number\n";
                    return 1;
                }

                int port = std::stoi(value);

                if (port < 1 || port > 65535) {
                    std::cerr << "Invalid port number\n";
                    return 1;
                }

                auto owners = analyzer.findPort(
                    static_cast<uint16_t>(port)
                );

                if (owners.empty()) {
                    std::wcout
                        << L"No TCP listener found on port "
                        << port << L"\n";
                } else {
                    std::wcout
                        << L"Potential port conflict: "
                        << port << L"\n";

                    printPorts(owners);
                }

                return 0;
            }
        }
        bool live = false;
        bool sortByMemory = false;
        bool showAll = false;

        for (int i = 1; i < argc; i++) {
            std::string arg = argv[i];

            if (arg == "--live") {
                live = true;
            } else if (arg == "--memory") {
                sortByMemory = true;
            } else if (arg == "--all") {
                showAll = true;
            } else {
                std::cerr << "Unknown option: "
                          << arg << "\n";
                return 1;
            }
        }

        ResourceMonitor monitor;

        do {
            auto processes = monitor.sample(1000);

            std::sort(
                processes.begin(),
                processes.end(),
                [sortByMemory](const auto& a, const auto& b) {
                    double x = sortByMemory
                        ? a.memoryMiB.value_or(-1.0)
                        : a.cpuUsage.value_or(-1.0);

                    double y = sortByMemory
                        ? b.memoryMiB.value_or(-1.0)
                        : b.cpuUsage.value_or(-1.0);

                    if (x == y) {
                        return a.process.pid < b.process.pid;
                    }

                    return x > y;
                }
            );

            std::wcout
                << L"\n========================================"
                << L"\n       DEVGUARD RESOURCE MONITOR"
                << L"\n========================================\n\n";

            std::wcout << std::left
                       << std::setw(10) << L"PID"
                       << std::setw(12) << L"CPU (%)"
                       << std::setw(14) << L"RAM (MiB)"
                       << std::setw(10) << L"Threads"
                       << L"Process Name\n";

            std::wcout << std::wstring(75, L'-')
                       << L"\n";

            size_t limit = showAll
                ? processes.size()
                : std::min<size_t>(10, processes.size());

            for (size_t i = 0; i < limit; i++) {
                const auto& item = processes[i];

                std::wcout << std::left
                    << std::setw(10) << item.process.pid
                    << std::setw(12) << formatValue(item.cpuUsage)
                    << std::setw(14) << formatValue(item.memoryMiB)
                    << std::setw(10) << item.process.threadCount
                    << item.process.name << L"\n";
            }

            std::wcout << L"\nTotal processes: "
                       << processes.size() << L"\n";

            std::wcout << L"Showing: "
                       << limit << L"\n";

            if (live) {
                std::wcout
                    << L"Live monitoring | Ctrl+C to stop\n";
            }

        } while (live);

    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }

    return 0;
}