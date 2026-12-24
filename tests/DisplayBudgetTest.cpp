#include "core/DisplayBudget.h"
#include "core/Deadline.h"
#include <iostream>
#include <stdexcept>

using namespace spectra;
static void check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}
int main() {
    try {
        DisplayBudget budget;
        double t = 0.;
        auto step = [&](double dt, int ceiling = 240, bool adaptive = true, bool active = true) {
            t += dt;
            const int rate = budget.observe(ceiling, adaptive, active, t);
            check(rate >= 15 && rate <= boundFps(ceiling), "hard cap violated");
            return rate;
        };
        for (int i = 0; i < 1000; ++i)
            check(step(4.3) == 240, "healthy high refresh throttled");
        check(!budget.reducedEffects(), "healthy effects reduced");
        step(38.);
        for (int i = 0; i < 150; ++i)
            check(step(4.3) == 240, "single stall changed budget");
        // A sustained 60 Hz message/render bottleneck with 240 requested.
        for (int i = 0; i < 400; ++i)
            step(16.8);
        const int limited = budget.rate();
        check(limited < 120 && limited >= 30 && budget.reducedEffects(), "overloaded view did not back off");
        // Once headroom returns, the scheduler should probe back up gradually.
        for (int i = 0; i < 25; ++i)
            check(step(1000. / budget.rate() + .1) == limited, "premature recovery");
        const int beforeRecovery = budget.rate();
        for (int i = 0; i < 5000; ++i)
            step(1000. / budget.rate() + .1);
        check(budget.rate() == 240 && !budget.reducedEffects(), "healthy renderer did not recover");
        check(beforeRecovery < 240, "test did not exercise backoff");

        for (int i = 0; i < 250; ++i)
            check(step(40., 60, false) == 60 && !budget.reducedEffects(), "fixed mode throttled");
        check(step(5., 25) == 25, "new user limit delayed");
        for (int i = 0; i < 400; ++i)
            check(step(100., 25) == 25, "low ceiling not preserved");
        check(step(5., 240, true, false) == 240 && !budget.reducedEffects(), "inactive view retained stale load");
        check(step(5.) == 240, "resume used stale load");
        budget.reset();
        check(step(6000., 144) == 144 && !budget.reducedEffects(), "hidden window gap degraded rendering");

        // Existing monotonic scheduler interval still rounds up.
        for (int hz = 15; hz <= 240; ++hz)
            check(FrameDeadline::interval(hz).count() * hz >= 1000000000LL, "early deadline");
        std::cout << "Display budget checks passed; synthetic 240 Hz overload settled to "
                  << limited << " Hz; recovery returned to 240 Hz.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
