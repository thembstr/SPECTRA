#pragma once
#include "Types.h"

namespace spectra {
// A per-view scheduler budget, not a GPU utilization meter. Dispatch intervals
// include platform scheduling, compositing and rendering delays. Back off only
// when those intervals remain slow, and probe upward after a stable period.
class DisplayBudget {
  public:
    int observe(int requested, bool adaptive, bool active, double nowMs) {
        requested = boundFps(requested);
        if (!adaptive || !active || requested != ceiling || !observing ||
            !std::isfinite(nowMs) || nowMs <= previousMs) {
            ceiling = effective = requested;
            pressure = 1.;
            slowMs = healthyMs = 0.;
            reduced = false;
            observing = adaptive && active && std::isfinite(nowMs);
            previousMs = nowMs;
            return effective;
        }

        const double gap = nowMs - previousMs;
        previousMs = nowMs;
        // A single blocked dispatch (e.g. window dragging) should not alter
        // the sustained budget; bound its influence and require persistence.
        const double elapsed = std::min(gap, 100.);
        const double ratio = std::clamp(gap * effective / 1000., 0.0, 4.0);
        pressure += (1. - std::exp(-elapsed / 180.)) * (ratio - pressure);

        if (pressure > 1.30) {
            slowMs += elapsed;
            healthyMs = 0.;
            if (!reduced && slowMs >= 350.) {
                // First reduce visual work; keep the high rate if that helps.
                reduced = true;
                slowMs = 0.;
            } else if (reduced && slowMs >= 800.) {
                effective = std::max(std::min(ceiling, 30), effective * 3 / 4);
                slowMs = 0.;
                pressure = 1.;
            }
        } else {
            slowMs = 0.;
            if (pressure <= 1.15) {
                healthyMs += elapsed;
                if (healthyMs >= 2500.) {
                    if (effective < ceiling)
                        effective = std::min(ceiling, std::max(effective + 1, (effective * 5 + 3) / 4));
                    else
                        reduced = false;
                    healthyMs = 0.;
                    pressure = 1.;
                }
            } else
                healthyMs = 0.;
        }
        return effective;
    }

    int rate() const { return effective; }
    bool reducedEffects() const { return reduced; }
    void reset() { observing = false; }

  private:
    int ceiling = 120, effective = 120;
    double previousMs = 0., pressure = 1., slowMs = 0., healthyMs = 0.;
    bool observing = false, reduced = false;
};
} // namespace spectra
