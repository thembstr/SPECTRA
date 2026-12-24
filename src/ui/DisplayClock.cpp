#include "DisplayClock.h"
#include "core/Deadline.h"
namespace spectra {
void DisplayClock::start() {
    thread = std::thread([this] { run(); });
}
void DisplayClock::stop() {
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
    const int rate = tick();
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
