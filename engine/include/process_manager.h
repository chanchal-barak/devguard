#pragma once

#include <windows.h>
#include <string>
#include <optional>

enum class ProcessState {
    NotStarted,
    Running,
    Exited
};

class ProcessManager {
private:
    HANDLE jobHandle = nullptr;
    HANDLE processHandle = nullptr;

    DWORD processId = 0;

    std::wstring executablePath;

    void cleanup() noexcept;

public:
    ProcessManager() = default;

    ~ProcessManager();

    ProcessManager(
        const ProcessManager&
    ) = delete;

    ProcessManager& operator=(
        const ProcessManager&
    ) = delete;

    void startTestService(bool cpuStress = false);

    void stop();

    void restart();

    bool isRunning() const;

    DWORD getPid() const;

    ProcessState getState() const;

    std::optional<DWORD>
    getExitCode() const;
};