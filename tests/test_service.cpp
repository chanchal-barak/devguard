#include <iostream>
#include <thread>
#include <chrono>
#include <windows.h>

int main() {
    std::cout << "[TEST SERVICE] Started\n"
              << "[TEST SERVICE] PID: "
              << GetCurrentProcessId()
              << "\n" << std::flush;

    for (int i = 1; i <= 30; i++) {
        std::cout << "[TEST SERVICE] Heartbeat "
                  << i << "\n" << std::flush;

        std::this_thread::sleep_for(
            std::chrono::seconds(1)
        );
    }

    std::cout << "[TEST SERVICE] Normal exit\n";

    return 0;
}