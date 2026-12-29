#pragma once

#include <windows.h>
#include <string>
#include <vector>

struct ProcessInfo {
    DWORD pid;
    DWORD parentPid;
    DWORD threadCount;
    std::wstring name;
};

class ProcessMonitor {
public:
    std::vector<ProcessInfo> getProcesses() const;
};