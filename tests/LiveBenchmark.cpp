#include "core/Engine.h"
#include <chrono>
#include <vector>
#include <random>
#include <cstdio>
#include <cstdlib>

using namespace spectra;
using Clock = std::chrono::steady_clock;

// Five seconds of real-time block delivery. The observer reads the newest available
// snapshot. Times include worker polling, DSP and reader polling but exclude display.
// The audio packet queue releases each send timestamp to the observing thread via
// its acquire/release indices and the FrameStore lock.
void measure(int fps, int block) {
    constexpr int sr = 48000, seconds = 5, count = sr * seconds;
    std::vector<float> left(count), right(count);
    std::vector<Clock::time_point> sent((count + block - 1) / block);
    std::mt19937 rng(932);
    for (int i = 0; i < count; ++i) {
        float u = .25f * std::sin(2 * pi * 57 * i / sr), v = .032f * std::sin(2 * pi * 324 * i / sr),
              z = .014f * (double(rng()) / rng.max() - .5);
        left[i] = u + v + z + (i % 24000 == 110 ? .46f : 0.f);
        right[i] = u - v + z;
    }
    Engine e;
    e.configure({}, fps);
    e.begin(sr, 2);
    std::vector<double> delays;
    std::vector<HistoryLine> lines;
    lines.reserve(seconds * 60);
    delays.reserve(fps * seconds);
    Frame f;
    uint64_t cursor = 0, fresh = 0, last = 0;
    int rows = 0;
    auto start = Clock::now();
    std::thread host([&] {
        for (int i = 0; i < count; i += block) {
            int n = std::min(count - i, block);
            std::this_thread::sleep_until(start + std::chrono::nanoseconds(int64_t(i + n) * 1000000000 / sr));
            sent[i / block] = Clock::now();
            e.tap(left.data() + i, right.data() + i, n);
        }
    });
    while (Clock::now() < start + std::chrono::seconds(seconds + 1)) {
        if (e.store.read(cursor, f, &lines, &fresh)) {
            auto now = Clock::now();
            rows += int(lines.size());
            if (f.position <= last)
                continue;
            delays.push_back(
                std::chrono::duration<double, std::milli>(now - sent[(f.position - 1) / block]).count());
            last = f.position;
            if (last == count)
                break;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(125));
    }
    host.join();
    if (delays.empty()) {
        std::fputs("No measurements produced.\n", stderr);
        std::exit(1);
    }
    std::sort(delays.begin(), delays.end());
    auto p = [&](double pct) { return delays[std::min(size_t(pct * delays.size()), delays.size() - 1)]; };
    std::printf("limit %d block %d observations %zu/%.1fs %.1f Hz, history rows %d lost %llu median %.3fms p95 "
                "%.3fms p99 %.3fms\n",
                fps, block, delays.size(), double(seconds), double(delays.size()) / seconds, rows,
                (unsigned long long)e.dropped(), p(.5), p(.95), p(.99));
    std::fflush(stdout);
}
int main() {
    measure(60, 128);
    measure(240, 128);
    measure(240, 512);
}
