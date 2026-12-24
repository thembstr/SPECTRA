#include "core/Deadline.h"
#include "core/Engine.h"
#include <iostream>
#include <stdexcept>
namespace {
using namespace spectra;
void check(bool b, const char* msg) {
    if (!b)
        throw std::runtime_error(msg);
}

void run(double sr, int fps, int channels) {
    Analysis fast, regular;
    regular.reset(sr, channels);
    fast.reset(sr, channels);
    fast.setLiveRate(fps);
    const int hop = int(std::round(sr / 60.0)), slices = (boundFps(fps) + 59) / 60;
    int full = 0, previews = 0, last = 0;
    FrameStore store;
    uint64_t cursor = 0, live = 0;
    Frame f;
    std::vector<HistoryLine> rows;
    for (int i = 1; i <= hop * 60; ++i) {
        float l = .29f * float(std::sin(2 * pi * i * 71 / sr)) + (i % 14231 == 11 ? .52f : 0.f);
        float r = -.23f * float(std::cos(2 * pi * i * 1471 / sr));
        bool publish = fast.push(l, r);
        check(regular.push(l, r) == publish, "FFT cadence changed");
        if (!(publish || fast.previewReady()))
            continue;
        check((i - last) == hop / slices || (i - last) == (hop + slices - 1) / slices,
              "uneven sample interval");
        last = i;
        auto& a = fast.frame();
        auto& b = regular.frame();
        if (publish) {
            ++full;
            check(a.spectrum == b.spectrum && a.spectrumHold == b.spectrumHold &&
                      a.rawSpectrum == b.rawSpectrum,
                  "FFT changed");
            check(a.peak[0] == b.peak[0] && a.rms[1] == b.rms[1] && a.truePeak == b.truePeak &&
                      a.correlation == b.correlation && a.integrated == b.integrated && a.vu[1] == b.vu[1] &&
                      a.onset == b.onset && a.onsets == b.onsets && a.fundamental == b.fundamental &&
                      a.waveL == b.waveL,
                  "full meter frame changed");
            store.publish(a);
        } else {
            ++previews;
            check(a.peak[0] > -90 && a.position == uint64_t(i) && a.rawSpectrum == b.rawSpectrum,
                  "stale preview");
            store.publishPreview(a);
        }
        check(store.read(cursor, f, &rows, &live) && f.position == uint64_t(i) &&
                  rows.size() == size_t(publish),
              "preview mixed into history");
        check(!store.read(cursor, f, &rows, &live), "duplicate observation");
    }
    check(full == 60 && previews == (slices - 1) * 60, "cadence mismatch");
    cursor = 0;
    check(store.read(cursor, f, &rows) && rows.size() == 60 && rows.front().position == uint64_t(hop),
          "history lost");
    store.clear();
    check(store.read(cursor, f, &rows, &live) && !f.position && rows.empty(), "restart retained data");
    std::cout << sr << " Hz at " << fps << " limit, " << full << " full + " << previews
              << " intermediate samples\n";
}

void worker() {
    Engine engine;
    engine.configure({}, 9999);
    engine.begin(48000, 2);
    std::vector<float> x(48200, .12f);
    for (int i = 0; i < 48200; i += 301)
        engine.tap(x.data() + i, x.data() + i, std::min(301, 48200 - i));
    uint64_t cursor = 0, live = 0;
    Frame f;
    std::vector<HistoryLine> rows;
    int observations = 0;
    const auto end = SteadyClock::now() + std::chrono::seconds(4);
    while (SteadyClock::now() < end) {
        if (engine.store.read(cursor, f, &rows, &live)) {
            observations += int(rows.size());
            if (f.position == 48200)
                break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(f.position == 48200 && !engine.dropped() && observations == 60,
          "worker failed to coalesce with retained history");
    cursor = 0;
    check(engine.store.read(cursor, f, &rows) && f.position == 48000 && rows.size() == 60,
          "legacy reader received preview");
}
} // namespace
int main() {
    using namespace spectra;
    try {
        static_assert(boundFps(10000) == 240 && boundFps(-1) == 15);
        for (int fps : {-1, 24, 60, 90, 120, 144, 165, 180, 240, 100000}) {
            auto t = FrameDeadline::interval(fps).count() * boundFps(fps);
            check(t >= 1000000000LL && t < 1000000000LL + boundFps(fps), "deadline rounded early");
        }
        run(44100, 240, 2);
        run(48000, 240, 2);
        run(96000, 240, 1);
        run(22050, 144, 2);
        run(48000, 120, 2);
        run(48000, 24, 2);
        worker();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
