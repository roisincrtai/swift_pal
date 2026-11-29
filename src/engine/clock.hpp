#pragma once

#include <chrono>

namespace swiftpal::engine {

class TimeSource {
public:
    virtual ~TimeSource() = default;
    virtual std::chrono::nanoseconds now() = 0;
    virtual void sleep(std::chrono::nanoseconds duration) = 0;
};

TimeSource &realTimeSource();

struct EngineClock {
    using duration = std::chrono::nanoseconds;
    using rep = duration::rep;
    using period = duration::period;
    using time_point = std::chrono::time_point<EngineClock>;
    static constexpr bool is_steady = true;

    static time_point now();
    static void sleep(duration amount);
    static void use(TimeSource *source);
};

}
