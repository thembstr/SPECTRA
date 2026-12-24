#pragma once
#include <juce_events/juce_events.h>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace spectra {
// The timer only posts to the message loop. A slow window can never
// accumulate a backlog of render requests, nor a burst of catch-up frames.
class DisplayClock final : private juce::AsyncUpdater {
  public:
    explicit DisplayClock(std::function<int()> update) : tick(std::move(update)) {}
    ~DisplayClock() override { stop(); }
    void start();
    void stop();

  private:
    void run();
    void handleAsyncUpdate() override;
    std::function<int()> tick;
    std::mutex mutex;
    std::condition_variable wake;
    bool closing = false, sent = false;
    std::chrono::steady_clock::time_point due{};
    std::thread thread;
};
} // namespace spectra
