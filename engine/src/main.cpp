#include "resource_monitor.h"
#include "process_monitor.h"
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <string>
#include <sstream>
#include <exception>
#include "port_analyzer.h"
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

int main(int argc, char* argv[]) {
    try {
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