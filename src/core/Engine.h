#pragma once
#include "Analysis.h"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace spectra {
struct HistoryLine {
    Spectrum db{};
    uint64_t position = 0;
    float onset = 0, sustain = 0, kick = 0, bass = 0;
    float momentary = floorDb, shortTerm = floorDb, integrated = floorDb, truePeak = floorDb;
    float rmsL = floorDb, rmsR = floorDb, correlation = 0;
};
class FrameStore {
  public:
    void publish(const Frame& f) { publish(f, true, f.stream, f.dropped); }
    void publishPreview(const Frame& f) { publish(f, false, f.stream, f.dropped); }
    void publish(const Frame& f, bool full, uint64_t stream, uint64_t dropped);
    bool readPreview(uint64_t& cursor, Frame& f) const;
    // The sender takes a coherent pair under one lock, then sends outside it.
    // A zero position means no new frame of that kind. Timeout allows shutdown.
    void waitForLink(uint64_t& cursor, Frame& full, uint64_t& previewCursor, Frame& fast) const;
    void clear();
    bool read(uint64_t& cursor, Frame& f, std::vector<HistoryLine>* rows = nullptr,
              uint64_t* previewCursor = nullptr) const;

  private:
    static constexpr size_t capacity = 1920;
    mutable std::mutex lock;
    mutable std::condition_variable changed;
    std::vector<HistoryLine> history = std::vector<HistoryLine>(capacity);
    Frame latest, preview;
    uint64_t previewSerial = 0;
    bool hasPreview = false;
    uint64_t serial = 0, first = 1;
};
class Engine {
  public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    void begin(double rate, int channels); // Only while the input producer is quiescent.
    void restartMeasurement();
    void configure(Options o, int fps = 60);
    template <class T> void tap(const T* l, const T* r, int count, double bpm = 0, double ppq = -1) noexcept {
        if (!l || count <= 0)
            return;
        const uint32_t generation = epoch.load(std::memory_order_acquire);
        const double sampleRate = producerRate;
        unsigned w = write.load(std::memory_order_relaxed);
        // Reserve only the space already available at entry. No retries if the
        // reader falls behind and at most 512 packets, even for offline hosts.
        const unsigned free = slots - (w - read.load(std::memory_order_acquire));
        int remaining = std::min(count, int(free) * block);
        const int skipped = count - remaining;
        while (remaining > 0) {
            Packet& p = (*packets)[w++ % slots];
            const int n = std::min(remaining, block);
            remaining -= n;
            p.size = n;
            p.after = remaining;
            p.channels = producerChannels;
            p.rate = sampleRate;
            p.epoch = generation;
            p.start = producerPosition;
            p.bpm = bpm;
            p.ppq = ppq;
            std::copy_n(l, n, p.l);
            if (producerChannels == 2)
                std::copy_n(r ? r : l, n, p.r);
            l += n;
            if (r)
                r += n;
            producerPosition += n;
            if (ppq >= 0 && bpm > 0)
                ppq += n * bpm / (60 * sampleRate);
        }
        if (skipped) {
            lost.fetch_add(static_cast<uint64_t>(skipped), std::memory_order_relaxed);
            producerPosition += static_cast<uint64_t>(skipped);
        }
        // One release per host callback. All 'after' samples are now available.
        if (count != skipped)
            write.store(w, std::memory_order_release);
    }
    FrameStore store;
    uint64_t dropped() const { return lost.load(std::memory_order_relaxed); }

  private:
    static constexpr int block = 256;
    static constexpr unsigned slots = 512;
    struct Packet {
        float l[block], r[block];
        double rate, bpm, ppq;
        uint64_t start;
        uint32_t epoch;
        int size, channels, after;
    };
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);
    std::unique_ptr<std::array<Packet, slots>> packets;
    alignas(64) std::atomic<unsigned> write{0};
    double producerRate = 48000;
    int producerChannels = 2;
    uint64_t producerPosition = 0;
    alignas(64) std::atomic<unsigned> read{0};
    alignas(64) std::atomic<uint64_t> lost{0};
    std::atomic<uint32_t> epoch{1}, configuration{1};
    std::mutex optionLock;
    Options options;
    int liveRate = 60;
    std::atomic<bool> running{true};
    std::thread worker;
    void run();
};
} // namespace spectra
