#include "ui/DisplayClock.h"
#include "core/Deadline.h"
#include <iostream>
int main() {
    using namespace spectra;
    juce::ScopedJuceInitialiser_GUI gui;
    auto* messages = juce::MessageManager::getInstance();
    int ticks = 0;
    SteadyClock::time_point first{}, previous{};
    auto smallest = SteadyClock::duration::max();
    // Deliberately request a rate above the hard limit and stall once midway.
    // The message loop must never drain a backlog at full speed.
    DisplayClock clock([&] {
        auto now = SteadyClock::now();
        if (ticks == 0)
            first = now;
        else
            smallest = std::min(smallest, now - previous);
        previous = now;
        if (++ticks == 121)
            messages->stopDispatchLoop();
        if (ticks == 60)
            std::this_thread::sleep_for(std::chrono::milliseconds(38));
        return 2000;
    });
    clock.start();
    messages->runDispatchLoop();
    clock.stop();
    auto dt = std::chrono::duration<double>(previous - first).count();
    std::cout << "Message callbacks including one 38 ms stall: " << (ticks - 1) / dt << " Hz, shortest gap "
              << std::chrono::duration<double, std::milli>(smallest).count() << " ms\n";
    // Allow 10 us measurement jitter between entry to the scheduler and recording this sample.
    return ticks == 121 && smallest + std::chrono::microseconds(10) >= FrameDeadline::interval(240) && dt >= .5
               ? 0
               : 1;
}
