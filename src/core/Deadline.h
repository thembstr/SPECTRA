#pragma once
#include "Types.h"
#include <chrono>
#include <thread>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace spectra {
using SteadyClock = std::chrono::steady_clock;

// Sleeping is confined to the producer-independent workers. On Windows use a
// per-thread waitable timer rather than changing the system-wide timer period.
class Deadline {
  public:
    Deadline() = default;
    Deadline(const Deadline&) = delete;
    Deadline& operator=(const Deadline&) = delete;
    ~Deadline() {
#if defined(_WIN32)
        if (timer)
            CloseHandle(timer);
#endif
    }
    void waitUntil(SteadyClock::time_point due) {
        for (;;) {
            auto remaining = due - SteadyClock::now();
            if (remaining <= SteadyClock::duration::zero())
                return;
#if defined(_WIN32)
            if (timer) {
                LARGE_INTEGER delay;
                delay.QuadPart = -std::max<long long>(
                    1, (std::chrono::ceil<std::chrono::nanoseconds>(remaining).count() + 99) / 100);
                if (SetWaitableTimer(timer, &delay, 0, nullptr, nullptr, FALSE) &&
                    WaitForSingleObject(timer, INFINITE) == WAIT_OBJECT_0)
                    continue;
            }
#endif
            std::this_thread::sleep_until(due);
        }
    }
    template <class Time> void waitFor(Time delay) { waitUntil(SteadyClock::now() + delay); }

  private:
#if defined(_WIN32)
    // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION is missing in some older SDKs.
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2, TIMER_MODIFY_STATE | SYNCHRONIZE);
#endif
};

struct FrameDeadline {
    static constexpr auto interval(int rate) {
        // Round up, never down. Even at 240 fps the next request cannot arrive too early.
        auto hz = boundFps(rate);
        return std::chrono::nanoseconds((1000000000LL + hz - 1) / hz);
    }
    SteadyClock::time_point due{};
    void advance(SteadyClock::time_point start, int rate) {
        due = start + std::chrono::ceil<SteadyClock::duration>(interval(rate));
    }
};
} // namespace spectra
