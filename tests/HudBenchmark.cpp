/* Manual software paint benchmark after a Release Linux/Ninja build.
   Reuse the HudPreview compile/link commands with separate outputs.
   cd build
   ninja -t commands spectra_hud_preview | grep 'HudPreview.cpp' | \
     sed 's/HudPreview.cpp/HudBenchmark.cpp/g;s/spectra_hud_preview /spectra_hud_benchmark /g' | sh -e
   xvfb-run -a ./spectra_hud_benchmark
*/
#include "ui/Panel.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <numeric>

using namespace juce;
using namespace spectra;

namespace {
constexpr int warmup = 12, samples = 120;
struct View {
    const char* name;
    int width, height;
};
constexpr View views[]{{"Studio", 1440, 620}, {"Strip", 1588, 191}, {"Phone", 540, 960}, {"Orbit", 1280, 720}};

// Illustrative numeric telemetry only. No audio device, playback or DSP.
Frame telemetry(int n) {
    Frame f;
    f.stream = 1;
    f.position = uint64_t(n + 1) * 800;
    const auto t = n * .063f;
    f.peak[0] = f.held[0] = -9.f + std::sin(t);
    f.peak[1] = f.held[1] = -11.f + std::cos(t);
    f.rms[0] = f.mid = -20.f;
    f.rms[1] = -21.f;
    f.side = -28.f;
    f.momentary = -16.f + 2.f * std::sin(t * .7f);
    f.shortTerm = f.integrated = -16.f;
    f.truePeak = f.maxTruePeak = -8.f;
    f.correlation = .76f + .2f * std::sin(t);
    f.bassFast = .28f + .18f * std::cos(t * 1.3f);
    f.bassBed = .21f;
    f.bassDistribution = {.52f, .24f, .14f, .07f, .03f};
    f.bassCorrelation = .94f;
    f.bassShare = .24f;
    f.fundamental = 58.f;
    f.onset = .46f + .4f * std::sin(n * .52f);
    f.sustain = .32f;
    f.hf = .14f;
    f.vu[0] = .18f + .04f * std::sin(t);
    f.vu[1] = .15f + .03f * std::cos(t);
    for (int i = 0; i < bands; ++i) {
        const float x = float(i) / bands, u = x - .28f - .09f * std::sin(t);
        f.spectrum[i] = f.rawSpectrum[i] =
            -58.f - 8.f * x + 30.f * std::exp(-90.f * u * u) + 9.f * std::sin(i * .64f + t);
        f.spectrumHold[i] = f.spectrum[i] + 3.f;
    }
    for (int i = 0; i < traceSize; ++i) {
        const auto a = i * .074f + t;
        f.waveL[i] = f.fieldL[i] = .17f * std::sin(a) + .04f * std::sin(a * 3.1f);
        f.waveR[i] = f.fieldR[i] = .14f * std::sin(a + .3f) + .05f * std::cos(a * 1.3f);
    }
    return f;
}

double cpuMs() {
    timespec now{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now) != 0)
        std::abort();
    return 1000. * now.tv_sec + .000001 * now.tv_nsec;
}

// Check the Orbit tile itself, so an updating clock cannot mask a stale frame.
bool changed(const Panel& panel, const Image& before, const Image& after) {
    for (auto* c : panel.getChildren()) {
        auto* tile = dynamic_cast<Instrument*>(c);
        if (!tile || tile->id != Field || !tile->isVisible())
            continue;
        auto box = tile->getBounds().getIntersection(after.getBounds());
        Image::BitmapData a(before, Image::BitmapData::readOnly), b(after, Image::BitmapData::readOnly);
        for (int y = box.getY(); y < box.getBottom(); ++y)
            if (std::memcmp(a.getPixelPointer(box.getX(), y), b.getPixelPointer(box.getX(), y),
                            size_t(box.getWidth()) * a.pixelStride))
                return true;
    }
    return false;
}

void report(const char* name, std::array<double, samples>& values) {
    std::sort(values.begin(), values.end());
    std::printf("  %s ms mean %.3f median %.3f p95 %.3f\n", name,
                std::accumulate(values.begin(), values.end(), 0.) / samples,
                (values[samples / 2 - 1] + values[samples / 2]) * .5, values[samples * 95 / 100 - 1]);
}
} // namespace

int main() {
    ScopedJuceInitialiser_GUI gui;
    auto* messages = MessageManager::getInstance();
    // Keep isShowing() true for the real DisplayClock and FrameStore reader.
    // Clip the child outside its host to avoid an extra native paint per tick.
    Component host;
    host.setSize(1, 1);
    host.addToDesktop(0);
    host.setVisible(true);
    FrameStore frames;
    int n = 0;
    while (n < 480)
        frames.publish(telemetry(n++));
    Workspace w;
    w.gpu = w.adaptive = false;
    w.ring.colour = 1;
    w.fps = 60;
    Controls controls;
    controls.desktop = true;
    controls.source = [] { return String("SIMULATED SIGNAL"); };
    std::unique_ptr<Panel> panel;
    std::array<double, samples> cpu{}, wall{};
    size_t view = 0;
    int tick = -1;
    Image previous;
    controls.feed = [&]() -> FrameStore& {
        if (view == std::size(views))
            return frames;
        // Each feed request occurs before the next read. Snapshot the frame
        // consumed on the preceding tick, then supply exactly one new frame.
        if (tick >= 0) {
            const auto start = std::chrono::steady_clock::now();
            const auto threadStart = cpuMs();
            auto image = panel->createComponentSnapshot(panel->getLocalBounds(), true, 1.f);
            const auto elapsed = cpuMs() - threadStart;
            const auto duration = std::chrono::steady_clock::now() - start;
            if (image.getBounds() != panel->getLocalBounds() ||
                (tick >= warmup && !changed(*panel, previous, image))) {
                std::fprintf(stderr, "Missing or unchanged %s image at tick %d\n", views[view].name, tick);
                messages->stopDispatchLoop();
                return frames;
            }
            previous = image;
            if (tick >= warmup) {
                cpu[tick - warmup] = elapsed;
                wall[tick - warmup] = std::chrono::duration<double, std::milli>(duration).count();
            }
        }
        if (++tick == warmup + samples) {
            const auto& v = views[view];
            std::printf("%s %dx%d, %d warmups, %d changed snapshots\n", v.name, v.width, v.height, warmup,
                        samples);
            report("thread CPU", cpu);
            report("wall", wall);
            if (++view == std::size(views)) {
                messages->stopDispatchLoop();
                return frames;
            }
            tick = 0;
            w.layout = 1;
            panel->apply(w);
            panel->setPhoneView(view == 2);
            panel->setOrbitStage(view == 3);
            panel->setSize(views[view].width, views[view].height);
        }
        frames.publish(telemetry(n++));
        return frames;
    };
    panel = std::make_unique<Panel>(w, controls);
    panel->setBounds(2, 2, views[0].width, views[0].height);
    host.addAndMakeVisible(*panel);
    Timer::callAfterDelay(60000, [messages] { messages->stopDispatchLoop(); });
    messages->runDispatchLoop();
    panel.reset();
    host.removeFromDesktop();
    return view == std::size(views) ? 0 : 1;
}
