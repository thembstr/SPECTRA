#pragma once
#include <juce_events/juce_events.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <thread>

namespace spectra {
// The timer only posts to the message loop. A slow window can never
// accumulate a backlog of render requests, nor a burst of catch-up frames.
class DisplayClock final : private juce::AsyncUpdater {
  public:
    using Tick = std::function<int(std::chrono::steady_clock::time_point)>;
    explicit DisplayClock(Tick update) : tick(std::move(update)) {}
    ~DisplayClock() override { stop(); }
    void start(bool standalone = false);
    void stop();

  private:
#if JUCE_LINUX
    // An event-loop callback may be retained until this poll batch ends.
    std::shared_ptr<int> descriptor;
    bool armTimer();
    void closeTimer();
#endif
    void run();
    void handleAsyncUpdate() override;
    Tick tick;
    std::mutex mutex;
    std::condition_variable wake;
    bool closing = false, sent = false;
    std::chrono::steady_clock::time_point due{};
    std::thread thread;
};
} // namespace spectra
