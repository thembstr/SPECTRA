#include "ui/Instrument.h"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string_view>

namespace {
using namespace spectra;
using namespace juce;

// Illustrative visual state only. No device, decoded tracks or audio generation.
enum Load { Silent, Quiet, Peaks, Held };
Frame telemetry(int step, Load load) {
    Frame f;
    f.stream = 1;
    f.position = uint64_t(step + 1) * 200; // 240 Hz observations at 48 kHz
    if (load == Silent)
        return f;
    const float level = load == Quiet ? .002f : .89f;
    for (int i = 0; i < traceSize; ++i) {
        f.fieldL[i] = level * ((i + 5 * step) % 71 - 35) / 35.f;
        f.fieldR[i] = level * ((i + 2 * step) % 91 - 45) / 60.f;
    }
    for (int i = 0; i < bands; ++i)
        f.rawSpectrum[i] = (load == Quiet ? -82.f : -37.f) + (i + step / 4) % 22;
    f.bassFast = .67f * level;
    f.bassBed = .48f * level;
    f.hf = .024f * level;
    f.onset = step % 32 < 6 ? 1.f : 0.f;
    return f;
}

template <class Work>
void measure(const char* name, int width, int iterations, Work work) {
    using Clock = std::chrono::steady_clock;
    for (int i = 0; i < 5; ++i)
        work(i);
    std::vector<double> times(iterations);
    const auto start = std::clock();
    for (int i = 0; i < iterations; ++i) {
        const auto before = Clock::now();
        work(i + 5);
        times[i] = std::chrono::duration<double, std::micro>(Clock::now() - before).count();
    }
    const auto elapsed = std::clock() - start;
    std::sort(times.begin(), times.end());
    std::printf("%-16s %4d  %4d runs   clock %.2f us   wall p50 %.2f us   p95 %.2f us\n", name, width,
                iterations, 1.e6 * elapsed / CLOCKS_PER_SEC / iterations, times[iterations / 2],
                times[(iterations * 95 - 1) / 100]);
}

void benchmark() {
    Workspace w;
    w.gpu = false;
    auto h = std::make_unique<VisualHistory>();
    const char* names[] = {"Orbit silence", "Orbit quiet", "Orbit peaks", "Orbit held"};
    for (int width : {180, 720}) {
        for (Load load : {Silent, Quiet, Peaks, Held}) {
            const int iterations = width == 180 ? 180 : 40;
            std::vector<Frame> frames;
            for (int i = 0; i < iterations + 5; ++i)
                frames.push_back(telemetry(load == Held ? 0 : i, load));
            Frame f;
            Instrument tile(Field, w, f, *h);
            tile.stage = true;
            tile.setSize(width, width);
            Image image(Image::RGB, width, width, true, SoftwareImageType{});
            Graphics g(image);
            measure(names[load], width, iterations, [&](int step) {
                f = frames[step];
                tile.paint(g);
            });
        }
    }
    std::vector<HistoryLine> rows(VisualHistory::length);
    for (int i = 0; i < int(rows.size()); ++i) {
        rows[i].position = (i + 1) * 800;
        rows[i].db = telemetry(i, Peaks).rawSpectrum;
    }
    w.waterBins = bands;
    measure("Recolour", w.waterBins, 24, [&](int step) {
        w.accent = step % 3;
        h->update(rows, w, activePalette(w), 48000);
    });
    for (auto& row : rows)
        row.position *= VisualHistory::length;
    measure("History seeks", int(rows.size()), 4, [&](int) {
        h->update(rows, w, activePalette(w), 48000, false);
    });
}

void checks() {
    Workspace w;
    w.gpu = false;
    auto h = std::make_unique<VisualHistory>();
    Frame f = telemetry(0, Silent);
    Instrument tile(Field, w, f, *h);
    tile.stage = true;
    auto paint = [&](int side) {
        tile.setSize(side, side);
        Image image(Image::RGB, side, side, true, SoftwareImageType{});
        Graphics g(image);
        tile.paint(g);
        uint64_t hash = 0;
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
                hash = hash * 131 + image.getPixelAt(x, y).getARGB();
        return hash;
    };
    auto quiet = paint(180);
    f = telemetry(1, Silent);
    if (paint(180) != quiet)
        throw std::runtime_error("unstable digital silence");
    f = telemetry(2, Peaks);
    auto active = paint(180);
    if (active == quiet || paint(180) != active)
        throw std::runtime_error("missed onset or unstable held frame");
    w.ring.colour = (w.ring.colour + 1) % 5;
    auto palette = paint(180);
    if (palette == active || paint(210) == palette || paint(180) != palette)
        throw std::runtime_error("stale palette or size");

    auto reference = std::make_unique<VisualHistory>();
    std::vector<HistoryLine> rows(1820);
    uint64_t position = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        position += (i % 260 == 0 ? 23 : 1) * 800;
        rows[i].position = position;
        reference->update({rows[i]}, w, activePalette(w), 48000, false);
    }
    h->update(rows, w, activePalette(w), 48000, false);
    if (h->count != reference->count || h->csv(48000) != reference->csv(48000))
        throw std::runtime_error("history suffix changed");
    for (int i = 0; i < h->count; ++i)
        if (h->ago(i).position != reference->ago(i).position)
            throw std::runtime_error("history gap mismatch");
}
} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--benchmark")
            benchmark();
        else
            checks();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
