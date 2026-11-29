#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace swiftpal::engine {

constexpr int kNoDirection = 4;

class Input {
public:
    void keyDown(std::uint32_t key);
    void keyUp(std::uint32_t key);

    void clear();
    std::uint32_t take();
    std::uint32_t peek();
    int walkingDirection();

private:
    std::mutex mutex_;
    std::uint32_t held_ = 0;
    std::uint32_t pressed_ = 0;
    std::uint32_t arrow_ = 0;
};

class FrameOutput {
public:
    FrameOutput();

    void publish(const std::uint32_t *pixels);
    void blackout();
    bool copy(std::uint32_t *out, std::uint64_t &serial);

private:
    std::mutex mutex_;
    std::vector<std::uint32_t> pixels_;
    std::uint64_t serial_ = 0;
};

}
