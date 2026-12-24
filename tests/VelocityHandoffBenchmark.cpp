// Build this file against both revisions. Only synthetic numerical buffers
// cross the worker boundary. Nothing is played or written to disk.
#include "core/Engine.h"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <type_traits>

namespace {
using namespace spectra;
using Clock = std::chrono::steady_clock;

template <class T> void tapCost(int block, bool stereo) {
    constexpr int batches = 41;
    const int calls = block < 256 ? 200 : 50;
    std::vector<T> a(block, T(.00012)), b(block, T(-.014));
    Engine e;
    e.begin(48000, stereo ? 2 : 1);
    e.configure({}, 240);
    std::vector<double> times;
    uint64_t cursor = 0;
    Frame f;
    auto cpu = std::clock();
    for (int i = 1; i <= batches; ++i) {
        auto start = Clock::now();
        for (int j = 0; j < calls; ++j)
            e.tap(a.data(), stereo ? b.data() : nullptr, block, 120., .25);
        const auto elapsed = Clock::now() - start;
        if (i > 1)
            times.push_back(std::chrono::duration<double, std::nano>(elapsed).count() / calls);
        const auto goal = uint64_t(i) * calls * block;
        while (!e.store.read(cursor, f) || f.position != goal) {
            if (e.dropped() || Clock::now() - start > std::chrono::seconds(3))
                throw std::runtime_error("Worker failed to drain the complete batch");
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        if (i == 1)
            cpu = std::clock();
    }
    const auto seconds = double((batches - 1) * calls * block) / 48000;
    const auto cost = 1000. * (std::clock() - cpu) / CLOCKS_PER_SEC / seconds;
    std::sort(times.begin(), times.end());
    std::printf("%s %s %4d   median tap %7.1f ns/call   process CPU %7.3f ms/s\n",
                std::is_same_v<T, float> ? "f32" : "f64", stereo ? "stereo" : "mono  ", block,
                times[times.size() / 2], cost);
}

void historyCost() {
    FrameStore store;
    Frame f;
    std::vector<HistoryLine> rows;
    for (int j = 1; j <= 2100; ++j) {
        f.position = j * 800;
        store.publish(f);
    }
    uint64_t check = 0;
    for (int n : {1, 8, 1920}) {
        int iters = 960000 / n;
        rows.reserve(n);
        auto cpu = std::clock();
        for (int i = 0; i < iters; ++i) {
            uint64_t cursor = 2100 - n;
            if (!store.read(cursor, f, &rows) || rows.size() != size_t(n))
                throw std::runtime_error("History size mismatch");
            check += rows.front().position;
        }
        std::printf("history %4d  %.1f ns/read   checksum %llu\n", n,
                    1.e9 * (std::clock() - cpu) / CLOCKS_PER_SEC / iters, (unsigned long long)check);
    }
}
} // namespace

int main() {
    historyCost();
    tapCost<float>(128, true);
    tapCost<float>(512, true);
    tapCost<float>(2048, true);
    tapCost<double>(128, true);
    tapCost<double>(512, false);
}
