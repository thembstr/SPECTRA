#include "core/Engine.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
using namespace spectra;
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}

void previews() {
    for (int rate : {22050, 44100, 48000, 96000}) {
        Analysis all, batched;
        for (auto* a : {&all, &batched}) {
            a->reset(rate, 2);
            a->setLiveRate(240);
            a->transport(123, 0);
        }
        int n = 0, full = 0, seen = 0, saved = 0;
        for (int rep = 0; rep < 12; ++rep)
            for (int block : {117, 128, 512, 2048, 17, 301}) {
                int fast = 0;
                uint64_t last = 0;
                for (int i = 0; i < block; ++i, ++n) {
                    float x = n < 100 ? .92f : n > 20000 ? ((n % 13) - 6) * .00006f : 0;
                    bool complete = all.push(x, -x);
                    check(complete == batched.push(x, -x, block - i - 1), "hop timing");
                    const auto& a = all.frame();
                    const auto& b = batched.frame();
                    if (complete || all.previewReady())
                        last = a.position;
                    if (all.previewReady() && !batched.previewReady())
                        ++saved;
                    if (batched.previewReady())
                        ++fast;
                    if (!complete && !batched.previewReady())
                        continue;
                    ++seen;
                    full += complete;
                    check(a.waveL == b.waveL && a.spectrum == b.spectrum && a.spectrumHold == b.spectrumHold &&
                              a.truePeak == b.truePeak && a.onset == b.onset && a.onsets == b.onsets &&
                              a.lastOnsetSeconds == b.lastOnsetSeconds && b.bpm == 123,
                          "coalescing changed measurements");
                    if (seen == 1)
                        check(b.onsets && b.lastOnsetSeconds >= 0, "stale preview onset");
                }
                check(fast <= 1 && (!last || fast || last % int(std::round(rate / 60.)) == 0),
                      "missing final observation");
            }
        check(saved && full == n / int(std::round(rate / 60.)), "no work saved or lost history");
    }
}
void history() {
    FrameStore store;
    Frame in, f, fast;
    in.stream = 42;
    for (int i = 1; i <= 2100; ++i) {
        in.position = i * 800;
        store.publish(in);
    }
    in.position += 200;
    store.publishPreview(in);
    uint64_t cursor = 0, live = 0;
    store.waitForLink(cursor, f, live, fast);
    check(f.position == 2100 * 800 && fast.position == f.position + 200, "link ordering");
    cursor = live = 0;
    std::vector<HistoryLine> rows;
    check(store.read(cursor, f, &rows, &live) && rows.size() == 1920 && f.position == in.position, "wrap");
    for (size_t i = 0; i < rows.size(); ++i)
        check(rows[i].position == (181 + i) * 800, "out-of-order history");
    store.clear();
    check(store.read(cursor, f, &rows, &live) && !f.position && rows.empty(), "reset");
}
void overload() {
    Engine e;
    e.begin(48000, 2);
    std::vector<double> data(512 * 256 + 5000, .17);
    const auto copy = data;
    e.tap(data.data(), data.data(), int(data.size()));
    check(e.dropped() == 5000 && copy == data, "queue bound or modified input");
    uint64_t cursor = 0;
    Frame f;
    auto wait = [&](double rate, uint64_t pos) {
        for (int i = 0; i < 3000; ++i) {
            if (e.store.read(cursor, f) && f.rate == rate && f.position == pos)
                return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("worker timeout");
    };
    wait(48000, 130400);
    auto stream = f.stream;
    e.tap(data.data(), data.data(), 800);
    wait(48000, 800);
    check(f.stream != stream && f.dropped == 5000, "unmarked gap");
    for (int i = 0; i < 16; ++i) {
        e.begin(44100, 1);
        e.tap(data.data(), static_cast<const double*>(nullptr), 735);
        wait(44100, 735);
        check(!f.dropped && f.channels == 1 && f.peak[0] == f.peak[1], "restart");
    }
}

void longSession() {
    MeterBank meters;
    meters.reset(8000, 1);
    Frame f;
    // Over an hour of qualifying 100 ms blocks exercises the older bins.
    for (int s = 0; s < 3610; ++s) {
        for (int i = 0; i < 8000; ++i)
            meters.tick(i % 2 ? .05f : -.05f, 0, f);
        if (s == 9)
            f.held[0] = f.integrated;
    }
    check(f.integrated > -70 && std::abs(f.held[0] - f.integrated) < .01f, "long-session gate");
}
} // namespace
int main() {
    try {
        previews();
        history();
        overload();
        longSession();
        std::cout << "PASS preview timing, onset, wrap, link, queue overflow, restart and long gate\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
