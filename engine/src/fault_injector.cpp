#include "fault_injector.h"
#include <stdexcept>

void FaultInjector::injectCrash(
    ProcessManager& manager
) const {
    if (!manager.isRunning()) {
        throw std::runtime_error(
            "Cannot inject fault: test process is not running"
        );
    }

    manager.stop();
}

void FaultInjector::injectCpuStress(
    ProcessManager& manager
) const {
    if (manager.isRunning()) {
        throw std::runtime_error(
            "Stop the baseline process before starting stress"
        );
    }

    manager.startTestService(true);
}