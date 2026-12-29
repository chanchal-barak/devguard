#include "resource_monitor.h"
#include "unique_handle.h"

#include <psapi.h>
#include <unordered_map>
#include <chrono>
#include <thread>
#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace {

using Clock = std::chrono::steady_clock;

struct CpuSample {
    uint64_t totalTime;
    uint64_t creationTime;
    Clock::time_point timestamp;
};

uint64_t toInteger(const FILETIME& time) {
    ULARGE_INTEGER value{};

    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;

    return value.QuadPart;
}

std::optional<CpuSample> readCpuTime(DWORD pid) {
    UniqueHandle process(
        OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION,
            FALSE,
            pid
        )
    );

    if (!process.valid()) {
        return std::nullopt;
    }

    FILETIME creation{}, exit{}, kernel{}, user{};

    if (!GetProcessTimes(
            process.get(),
            &creation,
            &exit,
            &kernel,
            &user
        )) {
        return std::nullopt;
    }

    return CpuSample{
        toInteger(kernel) + toInteger(user),
        toInteger(creation),
        Clock::now()
    };
}

std::optional<double> readMemory(DWORD pid) {
    UniqueHandle process(
        OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
            FALSE,
            pid
        )
    );

    if (!process.valid()) {
        return std::nullopt;
    }

    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);

    if (!GetProcessMemoryInfo(
            process.get(),
            &memory,
            sizeof(memory)
        )) {
        return std::nullopt;
    }

    return static_cast<double>(
        memory.WorkingSetSize
    ) / (1024.0 * 1024.0);
}

}

std::vector<ResourceInfo> ResourceMonitor::sample(
    unsigned int intervalMs
) const {
    if (intervalMs == 0) {
        throw std::invalid_argument(
            "Sampling interval must be positive"
        );
    }

    ProcessMonitor monitor;

    auto initialProcesses = monitor.getProcesses();

    std::unordered_map<DWORD, CpuSample> previous;

    for (const auto& process : initialProcesses) {
        auto cpu = readCpuTime(process.pid);

        if (cpu.has_value()) {
            previous.emplace(process.pid, *cpu);
        }
    }

    std::this_thread::sleep_for(
        std::chrono::milliseconds(intervalMs)
    );

    auto currentProcesses = monitor.getProcesses();

    DWORD cores = GetActiveProcessorCount(
        ALL_PROCESSOR_GROUPS
    );

    if (cores == 0) {
        throw std::runtime_error(
            "Unable to determine processor count"
        );
    }

    std::vector<ResourceInfo> result;

    for (const auto& process : currentProcesses) {
        ResourceInfo info{
            process,
            std::nullopt,
            readMemory(process.pid)
        };

        auto current = readCpuTime(process.pid);
        auto it = previous.find(process.pid);

        if (current && it != previous.end()) {
            const auto& old = it->second;

            if (current->creationTime == old.creationTime &&
                current->totalTime >= old.totalTime) {

                double cpuSeconds =
                    static_cast<double>(
                        current->totalTime - old.totalTime
                    ) / 10000000.0;

                double elapsed =
                    std::chrono::duration<double>(
                        current->timestamp - old.timestamp
                    ).count();

                if (elapsed > 0.0) {
                    double usage =
                        cpuSeconds / (elapsed * cores) * 100.0;

                    info.cpuUsage =
                        std::clamp(usage, 0.0, 100.0);
                }
            }
        }

        result.push_back(info);
    }

    return result;
}