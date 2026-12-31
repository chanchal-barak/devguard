#pragma once

#include <vector>
#include <optional>
#include <stdexcept>
#include <cstddef>
#include <utility>

template<typename T>
class CircularBuffer {
private:
    std::vector<T> buffer;
    std::size_t capacity;
    std::size_t head = 0;
    std::size_t count = 0;

public:
    explicit CircularBuffer(std::size_t size)
        : buffer(size), capacity(size) {
        if (size == 0) {
            throw std::invalid_argument(
                "Buffer capacity must be positive"
            );
        }
    }

    void push(T value) {
        buffer[head] = std::move(value);

        head = (head + 1) % capacity;

        if (count < capacity) {
            count++;
        }
    }

    std::optional<T> latest() const {
        if (count == 0) {
            return std::nullopt;
        }

        std::size_t index =
            (head + capacity - 1) % capacity;

        return buffer[index];
    }

    std::vector<T> history() const {
        std::vector<T> result;

        result.reserve(count);

        std::size_t start =
            (head + capacity - count) % capacity;

        for (std::size_t i = 0; i < count; i++) {
            result.push_back(
                buffer[(start + i) % capacity]
            );
        }

        return result;
    }

    std::size_t size() const {
        return count;
    }

    bool empty() const {
        return count == 0;
    }
};