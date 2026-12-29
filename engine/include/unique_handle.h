#pragma once

#include <windows.h>

class UniqueHandle {
private:
    HANDLE handle;

public:
    explicit UniqueHandle(HANDLE h = nullptr)
        : handle(h) {}

    ~UniqueHandle() {
        if (valid()) {
            CloseHandle(handle);
        }
    }

    UniqueHandle(const UniqueHandle&) = delete;

    UniqueHandle& operator=(const UniqueHandle&) = delete;

    bool valid() const {
        return handle != nullptr &&
               handle != INVALID_HANDLE_VALUE;
    }

    HANDLE get() const {
        return handle;
    }
};