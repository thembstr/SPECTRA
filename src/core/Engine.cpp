#include "Engine.h"
#include "Deadline.h"
#include <chrono>

namespace spectra {
void FrameStore::publish(const Frame& f) {
    std::scoped_lock guard(lock);
    if (latest.stream != f.stream || latest.rate != f.rate || f.position <= latest.position)
        first = serial + 1;
    hasPreview = false;
    latest = f;
    ++serial;
    history[serial % capacity] = {f.rawSpectrum, f.position,  f.onset,      f.sustain,    f.bassFast,
                                  f.bassBed,     f.momentary, f.shortTerm,  f.integrated, f.truePeak,
                                  f.rms[0],      f.rms[1],    f.correlation};
}
void FrameStore::publishPreview(const Frame& f) {
    std::scoped_lock guard(lock);
    if (latest.stream != f.stream || latest.rate != f.rate || f.position < latest.position) {
        latest = Frame{};
        latest.rate = f.rate;
        latest.stream = f.stream;
        first = ++serial + 1;
    }
    hasPreview = true;
    preview = f;
    ++previewSerial;
}
bool FrameStore::readPreview(uint64_t& cursor, Frame& f) const {
    std::scoped_lock guard(lock);
    if (!hasPreview || cursor == previewSerial)
        return false;
    f = preview;
    cursor = previewSerial;
    return true;
}
void FrameStore::clear() {
    std::scoped_lock guard(lock);
    latest = Frame{};
    hasPreview = false;
    first = ++serial + 1;
}
bool FrameStore::read(uint64_t& cursor, Frame& f, std::vector<HistoryLine>* rows,
                      uint64_t* previewCursor) const {
    std::scoped_lock guard(lock);
    if (rows)
        rows->clear();
    const bool fast = previewCursor && hasPreview;
    if (cursor == serial && !(fast && *previewCursor != previewSerial))
        return false;
    f = fast ? preview : latest;
    if (previewCursor)
        *previewCursor = previewSerial;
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
void Engine::configure(Options o, int fps) {
    std::scoped_lock guard(optionLock);
    if (o == options && liveRate == boundFps(fps))
        return;
    liveRate = boundFps(fps);
    options = o;
    configuration.fetch_add(1);
}
void Engine::run() {
    Deadline wait;
    Analysis analyzer;
    int hz = 60;
    int idle = 0;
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
            // Back off when a host has stopped delivering audio.
            if (idle < 100)
                ++idle;
            wait.waitFor(std::chrono::microseconds(idle == 100 ? 4500 : hz > 60 ? 750 : 1800));
            continue;
        }
        idle = 0;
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
                if (optionVersion == 0 || analyzer.configuration() != options)
                    analyzer.configure(options);
                analyzer.setLiveRate(hz = liveRate);
                optionVersion = version;
            }
            analyzer.transport(p.bpm, p.ppq);
            for (int i = 0; i < p.size; ++i) {
                const bool full = analyzer.push(p.l[i], p.r[i]);
                if (full || analyzer.previewReady()) {
                    Frame f = analyzer.frame();
                    f.stream = stream;
                    f.dropped = lost.load(std::memory_order_relaxed);
                    if (full)
                        store.publish(f);
                    else
                        store.publishPreview(f);
                }
            }
            expected = p.start + p.size;
        }
        read.store(r + 1, std::memory_order_release);
    }
}
} // namespace spectra
