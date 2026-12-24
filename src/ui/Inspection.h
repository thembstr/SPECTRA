#pragma once
#include "TraceGeometry.h"
#include <optional>

namespace spectra {
// Use the exact logarithmic centres that the analysis worker samples.
inline double bandFrequency(int band, double rate) {
    const auto high = std::clamp(rate * .5, 21., 20000.);
    return 20. * std::pow(high / 20., double(band) / (bands - 1));
}

struct SpectrumReference {
    Spectrum db{};
    double rate = 0;
    int fft = 0;
    bool capture(const Frame& frame) {
        if (!frame.position || *std::max_element(frame.spectrum.begin(), frame.spectrum.end()) <= -110.f)
            return false;
        db = frame.spectrum;
        rate = frame.rate;
        fft = frame.fft;
        return true;
    }
    bool matches(const Frame& frame) const { return rate > 0 && rate == frame.rate && fft == frame.fft; }
    void clear() { rate = 0; }
};

// The field uses horizontal Side and vertical Mid. Weight angular occupancy
// by squared radius, so many near-zero samples cannot dominate the outer ring.
struct DirectionEnergy {
    static constexpr int sectors = 72;
    std::array<float, sectors> energy{};
    void add(float side, float mid, float spread = 1.f) {
        const float power = side * side + mid * mid;
        if (power <= 1.e-8f)
            return;
        const auto index = int(std::lround(std::atan2(-mid, side * spread) * float(sectors / (2 * pi))));
        energy[(index + sectors) % sectors] += power;
    }
    float relative(int i, float maximum) const {
        if (maximum <= 1.e-6f)
            return 0;
        return std::sqrt(
            (energy[i] + .25f * (energy[(i + sectors - 1) % sectors] + energy[(i + 1) % sectors])) /
            (maximum * 1.5f));
    }
};

struct Pitch {
    int midi;
    int cents;
};
inline std::optional<Pitch> pitchFor(double hz) {
    if (!std::isfinite(hz) || hz < 1. || hz > 20000.)
        return {};
    const double exact = 69. + 12. * std::log2(hz / 440.);
    const int midi = int(std::round(exact));
    return Pitch{midi, int(std::round(100. * (exact - midi)))};
}

class DisplayRange {
  public:
    void reset() { *this = {}; }
    float update(const Frame& f, bool field, float peak, int view = 0, float spread = 1.f) {
        if (stream != f.stream || rate != f.rate || position > f.position || viewKey != view ||
            xScale != spread || (!field && span != f.scopeMs)) {
            reset();
            rate = f.rate;
            stream = f.stream;
            span = f.scopeMs;
            viewKey = view;
            xScale = spread;
        }
        if (position == f.position)
            return gain;
        const double dt = (f.position - position) / f.rate;
        position = f.position;
        // Never raise the noise floor during a gap. Reacquire after a half second of silence.
        if (peak < .00031623f) {
            quiet += dt;
            return gain;
        }
        const float target = std::clamp((field ? .89f : .86f) / peak, trace::minGain, trace::maxGain);
        if (!initialized || quiet > .5 || dt > .5 || target < gain) {
            gain = target;
            heldUntil = position + uint64_t(.18 * rate);
        } else if (position >= heldUntil) {
            const auto available = std::min(dt, (position - heldUntil) / rate);
            gain = std::min(target, gain * float(std::exp2(available * 1.65)));
        }
        quiet = 0;
        initialized = true;
        return gain;
    }

  private:
    uint64_t stream = 0, position = 0, heldUntil = 0;
    double rate = 0, quiet = 0;
    int viewKey = 0;
    float span = 0, gain = 1, xScale = 1;
    bool initialized = false;
};
} // namespace spectra
