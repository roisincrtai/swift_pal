#include "clock.hpp"

#include <thread>

namespace swiftpal::engine {

namespace {

class RealTimeSource final : public TimeSource {
public:
    std::chrono::nanoseconds now() override {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
    }

    void sleep(std::chrono::nanoseconds duration) override {
        if (duration.count() > 0) {
            std::this_thread::sleep_for(duration);
        }
    }
};

thread_local TimeSource *current = nullptr;

TimeSource &source() {
    return current != nullptr ? *current : realTimeSource();
}

}

TimeSource &realTimeSource() {
    static RealTimeSource real;
    return real;
}

EngineClock::time_point EngineClock::now() {
    return time_point(source().now());
}

void EngineClock::sleep(duration amount) {
    source().sleep(amount);
}

void EngineClock::use(TimeSource *source) {
    current = source;
}

}
