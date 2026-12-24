#pragma once
#include "Types.h"
#include <vector>

namespace spectra {
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double tick(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void flushTinyState() {
        if (std::abs(z1) + std::abs(z2) < 1.e-25)
            z1 = z2 = 0;
    }
    static Biquad pass(double rate, double hz, bool high);
};
class MeterBank {
  public:
    void reset(double rate, int channels);
    void tick(float l, float r, Frame& f);
    void publish(Frame& f, bool complete = true);

  private:
    static constexpr int taps = 32;
    // Store the fractional phases side by side for independent accumulators.
    std::array<std::array<double, 3>, taps> frac{};
    int tail[2]{};
    std::array<std::array<float, taps * 2>, 2> delay{};
    int delayAt = 0, channelCount = 2, segmentSamples = 4800, segmentAt = 0, segmentIndex = 0;
    uint64_t completed = 0;
    double sr = 48000, meanA = 0, vuW = 0, vuD = 0, release = 0, holdDecay = 0, segmentEnergy = 0;
    Biquad shelf[2], rlb[2];
    std::array<double, 30> energy{};
    // Retain at least one hour exactly. Older qualifying blocks keep
    // their count and actual energy sum in hundredth-LU bins.
    static constexpr size_t exactBlocks = 36000;
    struct Bin {
        double sum = 0;
        uint64_t count = 0;
    };
    std::vector<Bin> older;
    std::vector<double> gates;
    uint64_t qualified = 0;
    double gateSum = 0;
    double ll = 0, rr = 0, lr = 0, vuPosition[2]{}, vuVelocity[2]{};
    double peak[2]{}, hold[2]{}, peakTimer[2]{}, truePeak = 0, maxTP = 0;
    uint64_t clipped = 0;
    void completeSegment(Frame& f);
};
} // namespace spectra
