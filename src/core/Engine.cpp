#include "Engine.h"
#include "Deadline.h"
#include <chrono>

namespace spectra {
void FrameStore::publish(const Frame& f, bool full, uint64_t stream, uint64_t dropped) {
    {
        std::scoped_lock guard(lock);
        const bool discontinuity = latest.stream != stream || latest.rate != f.rate ||
                                   f.position < latest.position;
        if (full) {
            if (discontinuity || f.position == latest.position)
                first = serial + 1;
            ++serial;
            history[serial % capacity] = {f.rawSpectrum, f.position, f.onset, f.sustain, f.bassFast,
                                          f.bassBed, f.momentary, f.shortTerm, f.integrated, f.truePeak,
                                          f.rms[0], f.rms[1], f.correlation};
        } else {
            if (discontinuity) {
                latest = Frame{};
                latest.rate = f.rate;
                latest.stream = stream;
                first = ++serial + 1;
            }
            ++previewSerial;
        }
        hasPreview = !full;
        auto& destination = full ? latest : preview;
        destination = f;
        destination.stream = stream;
        destination.dropped = dropped;
    }
    changed.notify_all();
}
void FrameStore::waitForLink(uint64_t& cursor, Frame& full, uint64_t& previewCursor, Frame& fast) const {
    std::unique_lock guard(lock);
    changed.wait_for(guard, std::chrono::milliseconds(20), [&] {
        return cursor != serial || (hasPreview && previewCursor != previewSerial);
    });
    full.position = fast.position = 0;
    if (cursor != serial)
        full = latest;
    if (hasPreview && previewCursor != previewSerial)
        fast = preview;
    cursor = serial;
    previewCursor = previewSerial;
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
    if (rows) {
        rows->clear();
        if (rows->capacity() < 8)
            rows->reserve(8);
    }
    std::unique_lock guard(lock);
    auto available = [&] {
        const auto start = std::max(first, cursor + 1);
        return start <= serial ? size_t(std::min<uint64_t>(capacity, serial - start + 1)) : size_t(0);
    };
    if (rows && rows->capacity() < available()) {
        // A resumed/late reader can need the whole ring. Grow once outside
        // the critical section and recompute against the new snapshot.
        guard.unlock();
        rows->reserve(capacity);
        guard.lock();
    }
    const bool fast = previewCursor && hasPreview;
    if (cursor == serial && !(fast && *previewCursor != previewSerial))
        return false;
    f = fast ? preview : latest;
    if (previewCursor)
        *previewCursor = previewSerial;
    if (rows && available()) {
        const auto count = available();
        const auto start = size_t((serial - count + 1) % capacity);
        const auto head = std::min(count, capacity - start);
        rows->insert(rows->end(), history.begin() + start, history.begin() + start + head);
        if (head < count)
            rows->insert(rows->end(), history.begin(), history.begin() + (count - head));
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
    using namespace std::chrono_literals;
    SteadyClock::time_point nextBlock{};
    bool firstPacket = true;
    int idle = 0;
    uint32_t activeEpoch = 0, optionVersion = 0, seenReset = 0;
    uint64_t expected = 0, stream = 0;
    while (running.load(std::memory_order_acquire)) {
        // Acquire the producer publication before checking its generation.
        // Otherwise a simultaneous begin() could discard the first fresh block.
        const unsigned r = read.load(std::memory_order_relaxed);
        const unsigned end = write.load(std::memory_order_acquire);
        const auto currentEpoch = epoch.load(std::memory_order_acquire);
        if (currentEpoch != seenReset) {
            store.clear();
            seenReset = currentEpoch;
        }
        if (r == end) {
            // Aim just ahead of the next block without a clock call or wakeup
            // on the audio thread. Cap prediction error for irregular callbacks.
            idle = std::min(idle + 1, 30);
            auto pause = idle == 30 ? 4500us : idle > 6 ? 1800us : 300us;
            if (idle <= 6) {
                auto lead = std::chrono::duration_cast<std::chrono::microseconds>(
                    nextBlock - SteadyClock::now()) - 180us;
                pause = std::clamp(lead, pause, 2500us);
            }
            wait.waitFor(pause);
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
                firstPacket = true;
                nextBlock = {};
            }
            if (firstPacket) {
                auto now = SteadyClock::now();
                if (nextBlock > now || now - nextBlock > 1ms)
                    nextBlock = now;
                nextBlock += std::chrono::microseconds(
                    std::min(20000, int(1000000. * (p.size + p.after) / p.rate)));
            }
            firstPacket = p.after == 0;
            auto version = configuration.load();
            if (optionVersion != version) {
                std::scoped_lock guard(optionLock);
                if (analyzer.configuration() != options)
                    analyzer.configure(options);
                analyzer.setLiveRate(liveRate);
                optionVersion = version;
            }
            analyzer.transport(p.bpm, p.ppq);
            for (int i = 0; i < p.size; ++i) {
                const bool full = analyzer.push(p.l[i], p.channels == 1 ? p.l[i] : p.r[i],
                                                p.after + p.size - i - 1);
                if ((full || analyzer.previewReady()) && epoch.load(std::memory_order_acquire) == p.epoch)
                    store.publish(analyzer.frame(), full, stream, dropped());
            }
            expected = p.start + p.size;
        }
        read.store(r + 1, std::memory_order_release);
    }
}
} // namespace spectra
