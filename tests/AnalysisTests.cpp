#include "core/Engine.h"
#include <bit>
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string_view>
using namespace spectra;
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
void near(double a, double b, double tolerance, const char* message) {
    if (!std::isfinite(a) || std::abs(a - b) > tolerance) {
        std::cerr << message << " measured " << a << " expected " << b << '\n';
        throw std::runtime_error(message);
    }
}
template <class Generate> Frame feed(Analysis& a, int samples, Generate generate) {
    for (int i = 0; i < samples; ++i) {
        auto [l, r] = generate(i);
        a.push(l, r);
    }
    return a.frame();
}
auto sine(double rate, double freq, double amp, double sign = 1) {
    return [=](int i) {
        float s = float(amp * std::sin(2 * pi * freq * i / rate));
        return std::pair{s, float(sign * s)};
    };
}
void silence() {
    Analysis a;
    auto f = feed(a, 192000, [](int) { return std::pair{0.f, 0.f}; });
    require(f.integrated == floorDb && f.truePeak == floorDb && f.fundamental == 0 && f.onsets == 0,
            "silence floor");
    require(f.correlation == 0 && f.bassShare == 0, "silence ratios");
    f = feed(a, 1600, [](int) {
        return std::pair{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
    });
    require(std::isfinite(f.rms[1]) && f.rms[0] == floorDb, "nonfinite input isolation");
}
void calibration() {
    for (double sr : {44100., 48000., 96000.}) {
        Analysis a;
        a.reset(sr, 2);
        auto f = feed(a, int(sr * 4), sine(sr, 1000, .1));
        near(f.momentary, -20., .08, "1 kHz stereo M");
        near(f.shortTerm, -20, .08, "1 kHz stereo S");
        near(f.integrated, -20, .08, "1 kHz stereo I");
        near(f.rms[0], -23.0103, .06, "RMS");
        near(f.truePeak, -20, .06, "true peak");
        near(f.crest, 3.0103, .08, "crest");
        near(amplitudeDb(f.vu[0]), -23.0103, .09, "VU sine RMS calibration");
        a.reset(sr, 1);
        f = feed(a, int(sr * 2), sine(sr, 1000, .1));
        near(f.integrated, -23.01, .08, "true mono channel weighting");
    }
}
void spectrum() {
    Analysis a;
    Options o;
    o.smoothOctaves = 0;
    for (int n : {1024, 2048, 4096, 8192, 16384}) {
        o.fft = n;
        a.configure(o);
        auto f = feed(a, 48000, sine(48000, 937.5, .5, -1));
        auto it = std::max_element(f.spectrum.begin(), f.spectrum.end());
        double hz = 20 * std::pow(1000., double(it - f.spectrum.begin()) / (bands - 1));
        near(hz, 937.5, 30, "log axis frequency");
        require(*it > -10 && *it < -5, "FFT normalization");
        require(f.spectrumHold[it - f.spectrum.begin()] >= *it - .001f, "spectrum peak hold");
    }
    auto f = feed(a, 48000, sine(48000, 60, .3, -1));
    near(f.fundamental, 60, 1, "LF pitch");
    near(f.bassCorrelation, -1, .01, "LF phase");
    require(f.bassDistribution[2] > .80 && f.bassShare > .80, "sub bands and share");
}
void packed() {
    std::mt19937 gen(173);
    std::uniform_real_distribution<float> noise(-.35f, .35f);
    RealFFT fft;
    std::vector<float> l, r, pl, pr, mean;
    for (int n : {512, 1024, 2048, 4096, 8192, 16384}) {
        fft.resize(n);
        l.resize(n);
        r.resize(n);
        for (int i = 0; i < n; ++i) {
            l[i] = noise(gen) + .17f;
            r[i] = noise(gen) + (i % 2 ? -.35f : .35f);
        }
        fft.power([&](int i) { return l[i]; }, pl);
        fft.power([&](int i) { return r[i]; }, pr);
        fft.stereoPower([&](int i) { return std::complex<float>{l[i], r[i]}; }, mean);
        for (size_t k = 0; k < mean.size(); ++k)
            near(mean[k], .5 * (pl[k] + pr[k]), 1.e-8 + 2.e-5 * (pl[k] + pr[k]), "packed FFT channel power");
    }
}
void stereo() {
    Analysis a;
    auto f = feed(a, 48000, sine(48000, 375, .25, 1));
    near(f.correlation, 1, .001, "mono");
    require(f.side <= -100, "mono side");
    a.reset(48000, 2);
    f = feed(a, 48000, sine(48000, 375, .25, -1));
    near(f.correlation, -1, .001, "opposite polarity");
    require(f.mid <= -100 && f.side > -17, "side only");
    std::mt19937 rng(71);
    std::uniform_real_distribution<float> noise(-.4, .4);
    f = feed(a, 192000, [&](int) { return std::pair{noise(rng), noise(rng)}; });
    near(f.correlation, 0, .04, "independent stereo noise");
    require(!f.fundamental, "noise pitch rejection");
}
void intersample() {
    Analysis a;
    auto f = feed(a, 96000, [](int i) {
        float s = float(1.08 * std::sin(0.5 * pi * i + pi / 4));
        return std::pair{s, s};
    });
    near(f.held[0], amplitudeDb(1.08 / std::sqrt(2.)), .03, "sample peak");
    near(f.truePeak, amplitudeDb(1.08), .15, "intersample peak");
    require(f.clips == 0 && f.maxTruePeak > 0, "sample and reconstructed overs");
    f = feed(a, 800, [](int i) { return std::pair{i == 20 ? 1.1f : 0.f, 0.f}; });
    require(f.clips == 1, "clip latch");
}
void gate() {
    Analysis a;
    auto hi = feed(a, 3 * 48000, sine(48000, 1000, .1));
    auto f = feed(a, 5 * 48000, sine(48000, 1000, .001));
    near(f.momentary, -60, .1, "quiet M");
    near(f.integrated, hi.integrated, .45, "relative gate excludes quiet section");
    a.reset(48000, 2);
    f = feed(a, 96000, sine(48000, 1000, .0001));
    require(f.integrated == floorDb, "absolute gate");
}
void transients() {
    Analysis a;
    auto f = feed(a, 144000, [](int i) {
        int t = i % 24000;
        float s = float(.8 * std::exp(-t / 520.) * std::sin(t * .15));
        return std::pair{s, s};
    });
    require(f.onsets == 6, "six separated onsets");
    near(f.density, 2, .1, "density");
    near(f.lastOnsetSeconds, .5, .015, "timing");
    a.reset(48000, 2);
    // The same quiet strikes should register only with the sensitive detector.
    auto countQuiet = [](float threshold) {
        Analysis meter;
        Options settings;
        settings.onsetThreshold = threshold;
        meter.configure(settings);
        auto result = feed(meter, 96000, [](int i) {
            const int t = i % 24000;
            const float sample = float(.007 * std::exp(-t / 520.) * std::sin(.15 * t));
            return std::pair{sample, sample};
        });
        return result.onsets;
    };
    require(countQuiet(.18f) == 4 && countQuiet(.55f) == 0, "quiet detector threshold");
    a.transport(120, 0);
    Options o;
    o.beatSync = true;
    a.configure(o);
    f = feed(a, 48000, sine(48000, 200, .2));
    near(f.scopeMs, 62.5, .001, "host beat subdivision");
}
void queue() {
    Engine engine;
    engine.begin(44100, 1);
    std::vector<double> x(4410);
    for (int i = 0; i < int(x.size()); ++i)
        x[i] = .4 * std::sin(i * .17);
    auto before = x;
    size_t pos = 0;
    for (int n : {1, 17, 64, 511, 2048, 1769}) {
        engine.tap(x.data() + pos, (double*)nullptr, n);
        pos += n;
    }
    require(x == before, "tap altered host samples");
    uint64_t seq = 0;
    Frame f;
    std::vector<HistoryLine> history;
    for (int i = 0; i < 250 && f.position < 4410; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        engine.store.read(seq, f, &history);
    }
    require(f.channels == 1 && f.rate == 44100 && f.position == 4410, "irregular block sizes");
    engine.begin(96000, 2);
    std::vector<float> z(6400);
    engine.tap(z.data(), z.data(), int(z.size()));
    for (int i = 0; i < 250 && f.rate != 96000; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        engine.store.read(seq, f);
    }
    require(f.rate == 96000 && f.channels == 2 && f.integrated == floorDb, "format change resets window");
}
} // namespace
int main(int argc, char** argv) {
    struct Test {
        std::string_view name;
        void (*run)();
    };
    Test cases[] = {{"silence", silence}, {"calibration", calibration}, {"spectrum", spectrum},
                    {"packed", packed},   {"stereo", stereo},           {"intersample", intersample},
                    {"gate", gate},       {"transients", transients},   {"queue", queue}};
    int ran = 0, bad = 0;
    for (auto t : cases)
        if (argc == 1 || t.name == argv[1]) {
            ++ran;
            try {
                t.run();
                std::cout << "PASS " << t.name << '\n';
            } catch (const std::exception& e) {
                ++bad;
                std::cerr << "FAIL " << t.name << " - " << e.what() << '\n';
            }
        }
    return bad || !ran ? 1 : 0;
}
