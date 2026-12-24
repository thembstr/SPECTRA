#pragma once
#include "Analysis.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <memory>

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
    void publish(const Frame& f);
    void publishPreview(const Frame& f);
    bool readPreview(uint64_t& cursor, Frame& f) const;
    void clear();
    bool read(uint64_t& cursor, Frame& f, std::vector<HistoryLine>* rows = nullptr,
              uint64_t* previewCursor = nullptr) const;

  private:
    static constexpr size_t capacity = 1920;
    mutable std::mutex lock;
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
        const uint32_t generation = epoch.load(std::memory_order_relaxed);
        const double sampleRate = producerRate;
        while (count > 0) {
            const unsigned w = write.load(std::memory_order_relaxed);
            if (w - read.load(std::memory_order_acquire) >= slots) {
                lost.fetch_add(static_cast<uint64_t>(count), std::memory_order_relaxed);
                producerPosition += static_cast<uint64_t>(count);
                return;
            }
            Packet& p = (*packets)[w % slots];
            p.size = std::min(count, block);
            p.channels = producerChannels;
            p.rate = sampleRate;
            p.epoch = generation;
            p.start = producerPosition;
            p.bpm = bpm;
            p.ppq = ppq;
            for (int i = 0; i < p.size; ++i) {
                p.l[i] = static_cast<float>(l[i]);
                p.r[i] = r ? static_cast<float>(r[i]) : p.l[i];
            }
            const int copied = p.size; // The consumer owns the slot as soon as the index is published.
            write.store(w + 1, std::memory_order_release);
            l += copied;
            if (r)
                r += copied;
            count -= copied;
            producerPosition += copied;
            if (ppq >= 0 && bpm > 0)
                ppq += copied * bpm / (60 * sampleRate);
        }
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
        int size, channels;
    };
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);
    std::unique_ptr<std::array<Packet, slots>> packets;
    alignas(64) std::atomic<unsigned> write{0};
    alignas(64) std::atomic<unsigned> read{0};
    std::atomic<uint64_t> lost{0};
    std::atomic<uint32_t> epoch{1}, configuration{1};
    std::mutex optionLock;
    Options options;
    int liveRate = 60;
    double producerRate = 48000;
    int producerChannels = 2;
    uint64_t producerPosition = 0;
    std::atomic<bool> running{true};
    std::thread worker;
    void run();
};
} // namespace spectra
