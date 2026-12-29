#include "process_monitor.h"
#include "unique_handle.h"
#include <tlhelp32.h>
#include <stdexcept>

std::vector<ProcessInfo> ProcessMonitor::getProcesses() const {
    std::vector<ProcessInfo> processes;

    UniqueHandle snapshot(
        CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    );

    if (!snapshot.valid()) {
        throw std::runtime_error(
            "Failed to create process snapshot"
        );
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);

    if (!Process32FirstW(snapshot.get(), &entry)) {
        throw std::runtime_error(
            "Failed to enumerate processes"
        );
    }

    do {
        processes.push_back({
            entry.th32ProcessID,
            entry.th32ParentProcessID,
            entry.cntThreads,
            entry.szExeFile
        });
    } while (Process32NextW(snapshot.get(), &entry));

    if (GetLastError() != ERROR_NO_MORE_FILES) {
        throw std::runtime_error(
            "Process enumeration failed"
        );
    }

    return processes;
}