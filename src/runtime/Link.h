#pragma once
#include "core/Engine.h"
#include <juce_core/juce_core.h>
namespace spectra {
// Each slot uses one IPv4 loopback UDP port. Only completed measurements cross processes.
class Link {
  public:
    Link(FrameStore& store, bool receive);
    ~Link();
    void select(int slot); // 0 = off, 1..4 = A..D
    int selected() const { return channel.load(); }
    bool failed() const { return error.load(); }

  private:
    FrameStore& store;
    bool receiver;
    std::atomic<int> channel{0};
    std::atomic<bool> run{true}, error{false};
    std::thread thread;
    void work();
};
} // namespace spectra
