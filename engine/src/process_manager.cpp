#include "process_manager.h"

#include <filesystem>
#include <stdexcept>
#include <vector>

namespace {

std::runtime_error windowsError(
    const std::string& message
) {
    DWORD error = GetLastError();

    return std::runtime_error(
        message +
        " | Windows error: " +
        std::to_string(error)
    );
}

std::wstring getTestServicePath() {
    std::vector<wchar_t> buffer(32768);

    DWORD length = GetModuleFileNameW(
        nullptr,
        buffer.data(),
        static_cast<DWORD>(buffer.size())
    );

    if (length == 0 ||
        length >= buffer.size()) {
        throw std::runtime_error(
            "Unable to resolve executable path"
        );
    }

    std::filesystem::path current(
        std::wstring(buffer.data(), length)
    );

    auto path =
        current.parent_path() /
        L"devguard_test_service.exe";

    if (!std::filesystem::is_regular_file(path)) {
        throw std::runtime_error(
            "DevGuard test service not found"
        );
    }

    return path.wstring();
}

}

ProcessManager::~ProcessManager() {
    cleanup();
}

void ProcessManager::cleanup() noexcept {
    if (jobHandle) {
        CloseHandle(jobHandle);
        jobHandle = nullptr;
    }

    if (processHandle) {
        CloseHandle(processHandle);
        processHandle = nullptr;
    }

    processId = 0;
}

void ProcessManager::startTestService(
    bool cpuStress
) {
        if (isRunning()) {
        throw std::runtime_error(
            "Test service is already running"
        );
    }

    cleanup();

    executablePath = getTestServicePath();

    jobHandle = CreateJobObjectW(
        nullptr,
        nullptr
    );

    if (!jobHandle) {
        throw windowsError(
            "Failed to create Job Object"
        );
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION
        limits{};

    limits.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

    if (!SetInformationJobObject(
            jobHandle,
            JobObjectExtendedLimitInformation,
            &limits,
            sizeof(limits)
        )) {

        auto error = windowsError(
            "Failed to configure Job Object"
        );

        cleanup();

        throw error;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);

    PROCESS_INFORMATION process{};

    std::wstring commandLine =
    L"\"" + executablePath + L"\"";

    if (cpuStress) {
        commandLine += L" --cpu-stress";
    }

    BOOL created = CreateProcessW(
        executablePath.c_str(),
        commandLine.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_SUSPENDED,
        nullptr,
        nullptr,
        &startup,
        &process
    );

    if (!created) {
        auto error = windowsError(
            "Failed to create test process"
        );

        cleanup();

        throw error;
    }

    processHandle = process.hProcess;
    processId = process.dwProcessId;

    if (!AssignProcessToJobObject(
            jobHandle,
            processHandle
        )) {

        auto error = windowsError(
            "Failed to assign process to job"
        );

        TerminateProcess(processHandle, 1);

        WaitForSingleObject(
            processHandle,
            5000
        );

        CloseHandle(process.hThread);

        cleanup();

        throw error;
    }

    DWORD resumed = ResumeThread(
        process.hThread
    );

    if (resumed == static_cast<DWORD>(-1)) {
        auto error = windowsError(
            "Failed to resume test process"
        );

        CloseHandle(process.hThread);

        cleanup();

        throw error;
    }

    CloseHandle(process.hThread);
}

bool ProcessManager::isRunning() const {
    if (!processHandle) {
        return false;
    }

    DWORD result = WaitForSingleObject(
        processHandle,
        0
    );

    if (result == WAIT_TIMEOUT) {
        return true;
    }

    if (result == WAIT_OBJECT_0) {
        return false;
    }

    throw windowsError(
        "Failed to check process status"
    );
}

ProcessState ProcessManager::getState() const {
    if (!processHandle) {
        return ProcessState::NotStarted;
    }

    return isRunning()
        ? ProcessState::Running
        : ProcessState::Exited;
}

DWORD ProcessManager::getPid() const {
    return processId;
}

std::optional<DWORD>
ProcessManager::getExitCode() const {
    if (!processHandle || isRunning()) {
        return std::nullopt;
    }

    DWORD exitCode = 0;

    if (!GetExitCodeProcess(
            processHandle,
            &exitCode
        )) {

        throw windowsError(
            "Failed to retrieve exit code"
        );
    }

    return exitCode;
}

void ProcessManager::stop() {
    if (!jobHandle || !processHandle) {
        return;
    }

    if (!TerminateJobObject(
            jobHandle,
            100
        )) {

        throw windowsError(
            "Failed to terminate test job"
        );
    }

    DWORD result = WaitForSingleObject(
        processHandle,
        5000
    );

    if (result == WAIT_TIMEOUT) {
        throw std::runtime_error(
            "Test process termination timed out"
        );
    }

    if (result != WAIT_OBJECT_0) {
        throw windowsError(
            "Failed to wait for test process"
        );
    }
}

void ProcessManager::restart() {
    stop();
    startTestService();
}