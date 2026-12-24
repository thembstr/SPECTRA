#include "Link.h"
#include <chrono>
#include "core/Deadline.h"
#include <bit>
namespace spectra {
namespace {
struct Message {
    uint32_t magic = 0x53504354, version = 1, bytes = sizeof(Frame), reserved = 0;
    uint64_t sender = 0, sequence = 0;
    Frame data;
};
static_assert(std::endian::native == std::endian::little && sizeof(Message) < 14000);
bool valid(const Frame& f) {
    if (!std::isfinite(f.rate) || f.rate < 8000 || f.rate > 384000 || f.channels < 1 || f.channels > 2 ||
        f.fft < 1024 || f.fft > 16384)
        return false;
    // A malformed or incompatible local peer must never pass NaNs to drawing code.
    auto traceOK = [](const auto& xs) {
        for (float x : xs)
            if (!std::isfinite(x) || std::abs(x) > 1e4f)
                return false;
        return true;
    };
    const float values[] = {f.bpm,      f.scopeMs,         f.momentary, f.shortTerm,   f.integrated,
                            f.truePeak, f.maxTruePeak,     f.crest,     f.correlation, f.mid,
                            f.side,     f.bassCorrelation, f.bassShare, f.fundamental, f.bassFast,
                            f.bassBed,  f.onset,           f.sustain,   f.density,     f.lastOnsetSeconds,
                            f.hf};
    return traceOK(values) && traceOK(f.peak) && traceOK(f.held) && traceOK(f.rms) && traceOK(f.vu) &&
           traceOK(f.bassDistribution) && traceOK(f.spectrum) && traceOK(f.spectrumHold) &&
           traceOK(f.rawSpectrum) && traceOK(f.waveL) && traceOK(f.waveR) && traceOK(f.fieldL) &&
           traceOK(f.fieldR);
}
} // namespace
Link::Link(FrameStore& s, bool r) : store(s), receiver(r), thread([this] { work(); }) {
}
Link::~Link() {
    run = false;
    if (thread.joinable())
        thread.join();
}
void Link::select(int s) {
    channel = std::clamp(s, 0, 4);
}
void Link::work() {
    using namespace std::chrono_literals;
    std::unique_ptr<juce::DatagramSocket> socket;
    uint64_t cursor = 0, previewCursor = 0, sequence = 0, last = 0, peer = 0, epoch = 0;
    double lastSeen = 0;
    const auto identity = uint64_t(juce::Random::getSystemRandom().nextInt64());
    int active = -1;
    Deadline delay;
    Message packet, fast;
    while (run) {
        const int want = channel.load();
        if (want != active) {
            socket.reset();
            active = want;
            cursor = previewCursor = last = peer = 0;
            error = false;
            if (receiver)
                store.clear();
            if (active) {
                socket = std::make_unique<juce::DatagramSocket>(false);
                if (!socket->bindToPort(receiver ? 39450 + active : 0, "127.0.0.1")) {
                    socket.reset();
                    error = true;
                }
            }
        }
        if (!socket) {
            std::this_thread::sleep_for(20ms);
            continue;
        }
        if (receiver) {
            if (socket->waitUntilReady(true, 12) <= 0)
                continue;
            juce::String address;
            int port = 0;
            const int size = socket->read(&packet, sizeof(packet), false, address, port);
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (size != sizeof(packet) || address != "127.0.0.1" || packet.magic != 0x53504354 ||
                (packet.version != 1 && packet.version != 2) || packet.bytes != sizeof(Frame) ||
                !valid(packet.data))
                continue;
            if (packet.sender != peer) {
                if (peer && now - lastSeen < 1000)
                    continue;
                peer = packet.sender;
                last = 0;
                ++epoch;
                store.clear();
            }
            if (packet.sequence <= last)
                continue;
            lastSeen = now;
            last = packet.sequence;
            packet.data.stream ^= epoch << 32;
            if (packet.version == 2)
                store.publishPreview(packet.data);
            else
                store.publish(packet.data);
        } else {
            // Preserve v1 history at the original cadence. Older clients ignore v2 previews.
            auto send = [&](Message& packet, uint32_t version) {
                packet.version = version;
                packet.sender = identity;
                packet.sequence = ++sequence;
                error = socket->write("127.0.0.1", 39450 + active, &packet, sizeof(packet)) != sizeof(packet);
            };
            store.waitForLink(cursor, packet.data, previewCursor, fast.data);
            if (!run || channel.load() != active || (!packet.data.position && !fast.data.position))
                continue;
            if (packet.data.position)
                send(packet, 1);
            if (fast.data.position)
                send(fast, 2);
            // Preserve the send-rate ceiling even during an offline bounce.
            delay.waitFor(1ms);
        }
    }
}
} // namespace spectra
