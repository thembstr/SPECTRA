#include "Engine.h"
#include <chrono>

namespace spectra {
void FrameStore::publish(const Frame& f) {
    std::scoped_lock guard(lock);
    if (latest.stream != f.stream || latest.rate != f.rate || f.position <= latest.position)
        first = serial + 1;
    latest = f;
    ++serial;
    history[serial % capacity] = {f.rawSpectrum, f.position,  f.onset,      f.sustain,    f.bassFast,
                                  f.bassBed,     f.momentary, f.shortTerm,  f.integrated, f.truePeak,
                                  f.rms[0],      f.rms[1],    f.correlation};
}
void FrameStore::clear() {
    std::scoped_lock guard(lock);
    latest = Frame{};
    first = ++serial + 1;
}
bool FrameStore::read(uint64_t& cursor, Frame& f, std::vector<HistoryLine>* rows) const {
    std::scoped_lock guard(lock);
    if (rows)
        rows->clear();
    if (cursor == serial)
        return false;
    f = latest;
    if (rows) {
        auto start = std::max(first, cursor + 1);
        if (serial >= capacity)
            start = std::max(start, serial - capacity + 1);
        for (uint64_t i = start; i <= serial; ++i)
            rows->push_back(history[i % capacity]);
    }
    cursor = serial;
    return true;
}
Engine::Engine() : packets(std::make_unique<std::array<Packet, slots>>()), worker([this] { run(); }) {
}
Engine::~Engine() {
    running.store(false);
    if (worker.joinable())
        worker.join();
}
void Engine::begin(double rate, int chans) {
    producerRate = std::isfinite(rate) ? std::clamp(rate, 8000., 384000.) : 48000.;
    producerChannels = std::clamp(chans, 1, 2);
    producerPosition = 0;
    lost = 0;
    restartMeasurement();
}
void Engine::restartMeasurement() {
    epoch.fetch_add(1, std::memory_order_release);
}
void Engine::configure(Options o) {
    std::scoped_lock guard(optionLock);
    if (o == options)
        return;
    options = o;
    configuration.fetch_add(1);
}
void Engine::run() {
    Analysis analyzer;
    uint32_t activeEpoch = 0, optionVersion = 0, seenReset = 0;
    uint64_t expected = 0, stream = 0;
    while (running.load(std::memory_order_acquire)) {
        auto currentEpoch = epoch.load(std::memory_order_acquire);
        if (currentEpoch != seenReset) {
            store.clear();
            seenReset = currentEpoch;
        }
        const unsigned r = read.load(std::memory_order_relaxed);
        if (r == write.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        auto& p = (*packets)[r % slots];
        if (p.epoch == currentEpoch) {
            if (p.epoch != activeEpoch || p.start != expected) {
                analyzer.reset(p.rate, p.channels);
                activeEpoch = p.epoch;
                optionVersion = 0;
                ++stream;
            }
            auto version = configuration.load();
            if (optionVersion != version) {
                std::scoped_lock guard(optionLock);
                analyzer.configure(options);
                optionVersion = version;
            }
            analyzer.transport(p.bpm, p.ppq);
            for (int i = 0; i < p.size; ++i)
                if (analyzer.push(p.l[i], p.r[i])) {
                    Frame f = analyzer.frame();
                    f.stream = stream;
                    f.dropped = lost.load(std::memory_order_relaxed);
                    store.publish(f);
                }
            expected = p.start + p.size;
        }
        read.store(r + 1, std::memory_order_release);
    }
}
} // namespace spectra
