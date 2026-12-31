#include <iostream>
#include <thread>
#include <chrono>
#include <string>
#include <cstdint>
#include <windows.h>

void runCpuStress() {
    using Clock = std::chrono::steady_clock;

    auto deadline =
        Clock::now() + std::chrono::seconds(3);

    volatile std::uint64_t value = 1;

    while (Clock::now() < deadline) {
        auto busyUntil =
            Clock::now() +
            std::chrono::milliseconds(50);

        while (Clock::now() < busyUntil &&
               Clock::now() < deadline) {
            value = value * 1664525ULL +
                    1013904223ULL;
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(50)
        );
    }
}

int main(int argc, char* argv[]) {
    std::cout << "[TEST SERVICE] Started\n"
              << "[TEST SERVICE] PID: "
              << GetCurrentProcessId()
              << "\n" << std::flush;

    if (argc == 2 &&
        std::string(argv[1]) == "--cpu-stress") {

        std::cout
            << "[TEST SERVICE] CPU stress started\n"
            << std::flush;

        runCpuStress();

        std::cout
            << "[TEST SERVICE] CPU stress completed\n"
            << std::flush;

        return 0;
    }

    for (int i = 1; i <= 30; i++) {
        std::cout
            << "[TEST SERVICE] Heartbeat "
            << i << "\n"
            << std::flush;

        std::this_thread::sleep_for(
            std::chrono::seconds(1)
        );
    }

    std::cout << "[TEST SERVICE] Normal exit\n";

    return 0;
}