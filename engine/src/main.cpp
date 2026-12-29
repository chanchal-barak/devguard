#include "resource_monitor.h"

#include <iostream>
#include <iomanip>
#include <algorithm>
#include <string>
#include <sstream>
#include <exception>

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

int main(int argc, char* argv[]) {
    try {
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