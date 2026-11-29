#include "game.hpp"

#include <algorithm>
#include <cstring>

namespace swiftpal::engine {

namespace {

constexpr Nanos kMillisecond = 1'000'000;

}

Nanos Game::now() const {
    return EngineClock::now().time_since_epoch().count();
}

void Game::checkStop() {
    if (stopRequested_.load()) {
        throw StopRequested{};
    }
}

void Game::sleepMs(int ms) {
    const Nanos end = now() + static_cast<Nanos>(ms) * kMillisecond;
    for (Nanos t = now(); t < end; t = now()) {
        checkStop();
        const Nanos remaining = (end - t) / kMillisecond * kMillisecond;
        EngineClock::sleep(std::chrono::nanoseconds(std::min<Nanos>(5 * kMillisecond, remaining)));
    }
    checkStop();
}

void Game::waitUntil(Nanos deadline) {
    while (now() < deadline) {
        checkStop();
        EngineClock::sleep(std::chrono::nanoseconds(2 * kMillisecond));
    }
    checkStop();
}

void Game::deadlineWait(Nanos &deadline) {
    waitUntil(deadline);
    deadline = now() + 100 * kMillisecond;
}

void Game::present() {
    canvas_.toBgra(displayPalette_, frame_.data());
    if (shakeFrames_ > 0) {
        if (shakeFrames_ & 1) {
            const int rows = std::clamp(shakeAmplitude_, 0, renderer::Surface::kHeight);
            const std::size_t width = renderer::Surface::kWidth;
            const std::size_t kept = static_cast<std::size_t>(renderer::Surface::kHeight - rows) * width;
            std::memmove(frame_.data(), frame_.data() + static_cast<std::size_t>(rows) * width,
                         kept * sizeof(std::uint32_t));
            std::fill(frame_.begin() + static_cast<std::ptrdiff_t>(kept), frame_.end(), 0xff000000u);
        }
        --shakeFrames_;
    }
    output_.publish(frame_.data());
}

void Game::publishVideoFrame(const std::uint32_t *pixels) {
    output_.publish(pixels);
}

int Game::random(int low, int high) {
    if (high <= low) {
        return low;
    }
    return std::uniform_int_distribution<int>(low, high)(generator_);
}

}
