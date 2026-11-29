#include "io.hpp"

#include "engine.hpp"

#include <algorithm>
#include <cstring>

namespace swiftpal::engine {

namespace {

constexpr std::uint32_t kArrows = KeyUp | KeyDown | KeyLeft | KeyRight;

}

void Input::keyDown(std::uint32_t key) {
    std::lock_guard lock(mutex_);
    held_ |= key;
    pressed_ |= key;
    if (key & kArrows) {
        arrow_ = key & kArrows;
    }
}

void Input::keyUp(std::uint32_t key) {
    std::lock_guard lock(mutex_);
    held_ &= ~key;
    if (arrow_ & key) {
        const std::uint32_t still = held_ & kArrows;
        arrow_ = still & (~still + 1);
    }
}

void Input::clear() {
    std::lock_guard lock(mutex_);
    pressed_ = 0;
}

std::uint32_t Input::take() {
    std::lock_guard lock(mutex_);
    const std::uint32_t pressed = pressed_;
    pressed_ = 0;
    return pressed;
}

std::uint32_t Input::peek() {
    std::lock_guard lock(mutex_);
    return pressed_;
}

int Input::walkingDirection() {
    std::lock_guard lock(mutex_);
    switch (arrow_) {
    case KeyUp: return 2;
    case KeyDown: return 0;
    case KeyLeft: return 1;
    case KeyRight: return 3;
    default: return kNoDirection;
    }
}

FrameOutput::FrameOutput() : pixels_(Engine::kBufferPixels, 0xff000000u) {}

void FrameOutput::publish(const std::uint32_t *pixels) {
    std::lock_guard lock(mutex_);
    std::memcpy(pixels_.data(), pixels, pixels_.size() * sizeof(std::uint32_t));
    ++serial_;
}

void FrameOutput::blackout() {
    std::lock_guard lock(mutex_);
    std::fill(pixels_.begin(), pixels_.end(), 0xff000000u);
}

bool FrameOutput::copy(std::uint32_t *out, std::uint64_t &serial) {
    std::lock_guard lock(mutex_);
    if (serial == serial_) {
        return false;
    }
    std::memcpy(out, pixels_.data(), pixels_.size() * sizeof(std::uint32_t));
    serial = serial_;
    return true;
}

}
