#include "Meters.h"
#include <numeric>

namespace spectra {
Biquad Biquad::pass(double rate, double hz, bool high) {
    const double k = std::tan(pi * hz / rate), norm = 1 / (1 + std::sqrt(2.0) * k + k * k);
    const double b = high ? norm : k * k * norm;
    return {b, (high ? -2 : 2) * b, b, 2 * (k * k - 1) * norm, (1 - std::sqrt(2.0) * k + k * k) * norm};
}
void MeterBank::reset(double rate, int channels) {
    *this = MeterBank{};
    gates.reserve(exactBlocks);
    sr = rate;
    channelCount = channels;
    segmentSamples = std::max(1, int(std::llround(sr / 10)));
    meanA = 1 - std::exp(-1 / (0.3 * sr));
    release = std::exp(-1 / (0.20 * sr));
    holdDecay = std::exp(-1 / (2.0 * sr));
    // A slightly underdamped second-order rectifier reaches 99% in about 300 ms.
    const double omega = 13.4;
    vuW = omega * omega / sr;
    vuD = 2 * 0.71 * omega / sr;
    const double k = std::tan(pi * 1681.974450955533 / sr), q = 0.7071752369554196;
    const double vh = std::pow(10., 3.999843853973347 / 20), vb = std::pow(vh, 0.4996667741545416);
    const double a = 1 + k / q + k * k;
    Biquad s{(vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a,
             2 * (k * k - 1) / a, (1 - k / q + k * k) / a};
    const double h = std::tan(pi * 38.13547087602444 / sr), rh = 0.5003270373238773, d = 1 + h / rh + h * h;
    // BS.1770's RLB numerator is exactly [1,-2,1] at the reference rate.
    Biquad hp{1, -2, 1, 2 * (h * h - 1) / d, (1 - h / rh + h * h) / d};
    for (int c = 0; c < 2; ++c) {
        shelf[c] = s;
        rlb[c] = hp;
    }
    for (int p = 0; p < 3; ++p) {
        double sum = 0;
        for (int t = 0; t < taps; ++t) {
            const double x = t - (taps / 2 - 1) - (p + 1) * 0.25;
            const double win =
                0.42 - 0.5 * std::cos(2 * pi * t / (taps - 1)) + 0.08 * std::cos(4 * pi * t / (taps - 1));
            frac[t][p] = std::sin(pi * x) / (pi * x) * win;
            sum += frac[t][p];
        }
        for (auto& tap : frac)
            tap[p] /= sum;
    }
}
void MeterBank::tick(float l, float r, Frame& f) {
    ll += meanA * (double(l) * l - ll);
    rr += meanA * (double(r) * r - rr);
    lr += meanA * (double(l) * r - lr);
    const float input[2]{l, r};
    double e = 0, tp = 0;
    bool clip = false;
    for (int c = 0; c < channelCount; ++c) {
        const double x = input[c], ax = std::abs(x);
        const double k = rlb[c].tick(shelf[c].tick(x));
        e += k * k;
        peak[c] = std::max(ax, peak[c] * release);
        if (ax >= hold[c]) {
            hold[c] = ax;
            peakTimer[c] = sr * 1.5;
        } else if (peakTimer[c] > 0)
            --peakTimer[c];
        else
            hold[c] *= holdDecay;
        vuVelocity[c] += (1.110720735 * ax - vuPosition[c]) * vuW - vuD * vuVelocity[c];
        vuPosition[c] += vuVelocity[c] / sr;
        auto& buf = delay[c];
        buf[delayAt] = buf[delayAt + taps] = input[c];
        const float* samples = buf.data() + delayAt + 1;
        tp = std::max(tp, ax);
        if (ax != 0)
            tail[c] = taps;
        if (tail[c]) {
            --tail[c];
            double a = 0, b = 0, d = 0;
            for (int i = 0; i < taps; ++i) {
                const double sample = samples[i];
                a += frac[i][0] * sample;
                b += frac[i][1] * sample;
                d += frac[i][2] * sample;
            }
            tp = std::max({tp, std::abs(a), std::abs(b), std::abs(d)});
        }
        clip |= (ax >= 1.0);
    }
    if (clip)
        ++clipped;
    truePeak = std::max(tp, truePeak * release);
    maxTP = std::max(tp, maxTP);
    delayAt = (delayAt + 1) % taps;
    segmentEnergy += e;
    if (++segmentAt == segmentSamples)
        completeSegment(f);
}
void MeterBank::completeSegment(Frame& f) {
    energy[segmentIndex] = segmentEnergy / segmentSamples;
    segmentIndex = (segmentIndex + 1) % 30;
    ++completed;
    segmentEnergy = 0;
    segmentAt = 0;
    if (completed < 4)
        return;
    double sum = 0;
    for (int i = 1; i <= 4; ++i)
        sum += energy[(segmentIndex + 30 - i) % 30];
    double p = sum / 4;
    f.momentary = loudness(p);
    if (completed >= 30)
        f.shortTerm = loudness(std::accumulate(energy.begin(), energy.end(), 0.0) / 30);
    if (f.momentary > -70) {
        if (qualified < exactBlocks)
            gates.push_back(p);
        else {
            if (older.empty())
                older.resize(12001);
            auto& old = gates[qualified % exactBlocks];
            auto& bin = older[std::clamp(int((loudness(old) + 70) * 100), 0, 12000)];
            bin.sum += old;
            ++bin.count;
            old = p;
        }
        ++qualified;
        gateSum += p;
    }
    if (!gates.empty() && (completed <= 10 || completed % 10 == 0)) {
        const double relative = 0.1 * gateSum / double(qualified);
        double gated = 0;
        uint64_t count = 0;
        for (const auto& bin : older)
            if (bin.count && bin.sum > relative * bin.count) {
                gated += bin.sum;
                count += bin.count;
            }
        for (double block : gates)
            if (block > relative) {
                gated += block;
                ++count;
            }
        if (count)
            f.integrated = loudness(gated / double(count));
    }
}
void MeterBank::publish(Frame& f, bool complete) {
    if (complete) {
        // Remove inaudible tails once per frame, without changing the host's FP flags.
        for (int c = 0; c < channelCount; ++c) {
            shelf[c].flushTinyState();
            rlb[c].flushTinyState();
            if (peak[c] < 1.e-25)
                peak[c] = 0;
            if (hold[c] < 1.e-25)
                hold[c] = 0;
            if (std::abs(vuVelocity[c]) + std::abs(vuPosition[c]) < 1.e-25)
                vuVelocity[c] = vuPosition[c] = 0;
        }
        if (truePeak < 1.e-25)
            truePeak = 0;
        for (auto* state : {&ll, &rr, &lr})
            if (std::abs(*state) < 1.e-25)
                *state = 0;
    }
    for (int c = 0; c < 2; ++c) {
        const int src = std::min(c, channelCount - 1);
        f.peak[c] = amplitudeDb(peak[src]);
        f.held[c] = amplitudeDb(hold[src]);
        f.rms[c] = amplitudeDb(std::sqrt(std::max(0., c ? rr : ll)));
        f.vu[c] = float(std::max(0., vuPosition[src]));
    }
    f.correlation = ll * rr > 1e-20 ? float(std::clamp(lr / std::sqrt(ll * rr), -1., 1.)) : 0;
    f.mid = amplitudeDb(0.5 * std::sqrt(std::max(0., ll + rr + 2 * lr)));
    f.side = amplitudeDb(0.5 * std::sqrt(std::max(0., ll + rr - 2 * lr)));
    f.crest = std::max(0.f, std::max(f.peak[0], f.peak[1]) - std::max(f.rms[0], f.rms[1]));
    f.truePeak = amplitudeDb(truePeak);
    f.maxTruePeak = amplitudeDb(maxTP);
    f.clips = clipped;
}
} // namespace spectra
