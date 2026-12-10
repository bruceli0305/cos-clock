#pragma once

#include <chrono>
#include <future>
#include <optional>
#include <thread>

#include "Clock.h"

namespace cos_clock {
using Monotonic = std::chrono::steady_clock;

struct ServerSample {
    std::chrono::sys_seconds utc;
    Monotonic::time_point anchor;

    std::optional<DateTime> At(Monotonic::time_point now) const;
};

std::optional<ServerSample> FetchOfficialTime(std::stop_token stop = {});

class ServerClock {
public:
    std::optional<DateTime> Current();
    void Reset();

private:
    Monotonic::time_point retryAt_{};
    std::optional<ServerSample> sample_;
    std::future<std::optional<ServerSample>> pending_;
    std::jthread worker_;
};
}
