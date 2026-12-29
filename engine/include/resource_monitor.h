#pragma once

#include "process_monitor.h"
#include <vector>
#include <optional>

struct ResourceInfo {
    ProcessInfo process;
    std::optional<double> cpuUsage;
    std::optional<double> memoryMiB;
};

class ResourceMonitor {
public:
    std::vector<ResourceInfo> sample(
        unsigned int intervalMs = 1000
    ) const;
};