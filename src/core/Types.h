#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace spectra {
constexpr int maxLiveFps = 240;
constexpr int boundFps(int fps) {
    return std::clamp(fps, 15, maxLiveFps);
}
constexpr int bands = 240, traceSize = 384, bassBands = 5;
constexpr float floorDb = -120.0f;
constexpr double pi = 3.14159265358979323846;
using Trace = std::array<float, traceSize>;
using Spectrum = std::array<float, bands>;

inline float amplitudeDb(double x) {
    return x > 1e-6 ? static_cast<float>(20 * std::log10(x)) : floorDb;
}
inline float loudness(double p) {
    return p > 1e-12 ? static_cast<float>(-0.691 + 10 * std::log10(p)) : floorDb;
}
inline float clean(float x) {
    return std::isfinite(x) ? std::clamp(x, -32.0f, 32.0f) : 0.0f;
}
struct Options {
    int fft = 4096;
    float smoothOctaves = 0.125f, attackMs = 28, releaseMs = 220, scopeMs = 12;
    bool trigger = true, beatSync = false;
    float onsetThreshold = .38f;
    bool operator==(const Options&) const = default;
};
struct Frame {
    uint64_t position = 0, stream = 0, dropped = 0, onsets = 0, clips = 0;
    double rate = 48000;
    int32_t channels = 2, fft = 4096;
    float bpm = 0, scopeMs = 12, momentary = floorDb, shortTerm = floorDb, integrated = floorDb;
    float peak[2]{floorDb, floorDb}, held[2]{floorDb, floorDb}, rms[2]{floorDb, floorDb};
    float truePeak = floorDb, maxTruePeak = floorDb, crest = 0, correlation = 0, mid = floorDb, side = floorDb;
    float bassCorrelation = 0, bassShare = 0, fundamental = 0, bassFast = 0, bassBed = 0;
    float onset = 0, sustain = 0, density = 0, lastOnsetSeconds = -1, vu[2]{}, hf = 0;
    std::array<float, bassBands> bassDistribution{};
    Spectrum spectrum{}, spectrumHold{}, rawSpectrum{};
    Trace waveL{}, waveR{}, fieldL{}, fieldR{};
    Frame() {
        spectrum.fill(floorDb);
        spectrumHold.fill(floorDb);
        rawSpectrum.fill(floorDb);
    }
};
static_assert(std::is_trivially_copyable_v<Frame>);
} // namespace spectra
