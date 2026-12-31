#pragma once

#include "process_manager.h"

enum class FaultType {
    ProcessCrash,
    CpuStress
};

class FaultInjector {
public:
    void injectCrash(
        ProcessManager& manager
    ) const;

    void injectCpuStress(
        ProcessManager& manager
    ) const;
};