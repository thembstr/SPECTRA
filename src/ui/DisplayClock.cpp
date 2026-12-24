#include "DisplayClock.h"
#include "core/Deadline.h"
#if JUCE_LINUX
#include <sys/timerfd.h>
#include <unistd.h>
#endif
namespace spectra {
#if JUCE_LINUX
bool DisplayClock::armTimer() {
    itimerspec spec{};
    // One-shot. Leave the message loop between frames, even after a stall.
    const auto remaining = std::chrono::ceil<std::chrono::nanoseconds>(due - SteadyClock::now());
    spec.it_value.tv_nsec = static_cast<long>(std::max<int64_t>(100000, remaining.count()));
    return timerfd_settime(*descriptor, 0, &spec, nullptr) == 0;
}
void DisplayClock::closeTimer() {
    if (descriptor) {
        juce::LinuxEventLoop::unregisterFdCallback(*descriptor);
        ::close(*descriptor);
        descriptor.reset();
    }
}
#endif
void DisplayClock::start(bool standalone) {
#if JUCE_LINUX
    // Posting to the same queue that JUCE drains while painting can starve
    // X11 keyboard input on slow displays. A timer fd shares the input poll.
    // Plugin hosts keep ownership of their own event-loop integration.
    if (standalone) {
        const int fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        if (fd >= 0) {
            descriptor = std::make_shared<int>(fd);
            juce::LinuxEventLoop::registerFdCallback(
                fd, [this, alive = std::weak_ptr<int>(descriptor)](int source) {
                    if (alive.expired())
                        return;
                    uint64_t count;
                    if (::read(source, &count, sizeof(count)) != sizeof(count)) {
                        // Do not leave a consumed one-shot timer disarmed after an interrupted read.
                        if (!armTimer()) {
                            closeTimer();
                            this->start(false);
                        }
                        return;
                    }
                    if (SteadyClock::now() < due && armTimer())
                        return;
                    FrameDeadline frame;
                    const auto start = SteadyClock::now();
                    frame.advance(start, tick(start));
                    if (alive.expired())
                        return;
                    due = frame.due;
                    if (!armTimer()) {
                        closeTimer();
                        this->start(false);
                    }
                });
            if (armTimer())
                return;
            closeTimer();
        }
    }
#else
    (void)standalone;
#endif
    thread = std::thread([this] { run(); });
}
void DisplayClock::stop() {
#if JUCE_LINUX
    closeTimer();
#endif
    {
        std::scoped_lock guard(mutex);
        closing = true;
    }
    wake.notify_one();
    if (thread.joinable())
        thread.join();
    cancelPendingUpdate();
}
void DisplayClock::run() {
    Deadline timer;
    std::unique_lock guard(mutex);
    while (!closing) {
        wake.wait(guard, [this] { return closing || !sent; });
        if (closing)
            break;
        const auto deadline = due;
        // Allow shutdown to interrupt long idle periods.
        if (deadline > SteadyClock::now() + std::chrono::milliseconds(18))
            wake.wait_until(guard, deadline - std::chrono::milliseconds(12), [this] { return closing; });
        if (closing)
            break;
        guard.unlock();
        timer.waitUntil(deadline);
        guard.lock();
        if (closing)
            break;
        sent = true;
        guard.unlock();
        triggerAsyncUpdate();
        guard.lock();
    }
}
void DisplayClock::handleAsyncUpdate() {
    const auto start = SteadyClock::now();
    const int rate = tick(start);
    FrameDeadline frame;
    frame.advance(start, rate);
    {
        std::scoped_lock guard(mutex);
        due = frame.due;
        sent = false;
    }
    wake.notify_one();
}
} // namespace spectra
