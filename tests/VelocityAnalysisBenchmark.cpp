// This fixture only feeds numeric test values into Analysis. Build this same file
// against either revision to compare CPU cost without I/O or a display thread.
#include "core/Analysis.h"
#include <cstdio>
#include <ctime>
#include <random>

namespace {
using namespace spectra;

enum class Input { zero, quiet, active, spikes };

struct Case {
    const char* name;
    Input input;
    int fft, fps, rate = 48000;
};

struct Sample {
    float l, r;
};

void run(Case c) {
    std::vector<Sample> data(c.rate);
    std::mt19937 rng(4938);
    const float scale = c.input == Input::quiet ? .00025f : .42f;
    auto randomValue = [&] { return (float(rng()) / rng.max() - .5f) * scale; };
    for (int i = 0; i < c.rate; ++i) {
        if (c.input == Input::zero)
            continue;
        data[i] = {randomValue(), randomValue()};
        if (c.input == Input::spikes && (i % 1033) < 4)
            data[i] = {1.05f, -.97f};
    }

    constexpr int seconds = 6;
    std::array<double, 7> elapsed{};
    double check = 0;
    int frames = 0;
    // One warmup, then seven timed trials with fresh state. Exclude configuration.
    for (int rep = -1; rep < int(elapsed.size()); ++rep) {
        Analysis a;
        a.reset(c.rate, 2);
        Options options;
        options.fft = c.fft;
        a.configure(options);
        a.setLiveRate(c.fps);
        frames = 0;
        check = 0;
        const auto start = std::clock();
        for (int j = 0; j < seconds; ++j) {
            for (auto s : data) {
                if (a.push(s.l, s.r) || a.previewReady()) {
                    const Frame& f = a.frame();
                    check += f.spectrum[192] + f.truePeak + f.onset + f.waveL[37] + f.integrated;
                    ++frames;
                }
            }
        }
        if (rep >= 0)
            elapsed[rep] = 1.e3 * (std::clock() - start) / (seconds * double(CLOCKS_PER_SEC));
    }
    std::sort(elapsed.begin(), elapsed.end());
    std::printf("%-8s %6d %5d %3d %6d %10.3f %10.3f %14.4f\n", c.name, c.rate, c.fft, c.fps, frames,
                elapsed[elapsed.size() / 2], elapsed[elapsed.size() / 2] * seconds * 1000 / frames, check);
    std::fflush(stdout);
}
} // namespace

int main() {
    std::puts("input      rate   fft fps frames      ms/s   us/frame       checksum");
    for (Case c : {Case{"active", Input::active, 4096, 60},
                   Case{"active", Input::active, 4096, 240},
                   Case{"silence", Input::zero, 4096, 240},
                   Case{"quiet", Input::quiet, 4096, 240},
                   Case{"peaks", Input::spikes, 4096, 240},
                   Case{"active", Input::active, 16384, 240},
                   Case{"silence", Input::zero, 16384, 240},
                   Case{"active", Input::active, 4096, 240, 96000}})
        run(c);
}
