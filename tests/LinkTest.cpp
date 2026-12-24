#include "runtime/Link.h"
#include <chrono>
#include <iostream>
#include <string_view>
namespace {
using namespace spectra;
using namespace std::chrono_literals;
void send(FrameStore& store) {
    Frame frame;
    frame.stream = 3;
    frame.integrated = -17.125f;
    frame.waveR[37] = .271828f;
    for (int i = 0; i < 70; ++i) {
        frame.position = (i + 1) * 800;
        store.publish(frame);
        std::this_thread::sleep_for(7ms);
        frame.position += 200;
        store.publishPreview(frame);
        std::this_thread::sleep_for(9ms);
    }
}
bool receive(FrameStore& store) {
    uint64_t cursor = 0;
    Frame frame;
    bool sawFull = false, sawPreview = false;
    uint64_t live = 0;
    for (int i = 0; i < 350; ++i) {
        if (store.read(cursor, frame) && frame.integrated == -17.125f && frame.waveR[37] == .271828f &&
            frame.position) {
            if (frame.position % 800)
                return false;
            sawFull = true;
        }
        if (store.readPreview(live, frame) && frame.position % 800 == 200 && frame.waveR[37] == .271828f)
            sawPreview = true;
        if (sawFull && sawPreview)
            return true;
        std::this_thread::sleep_for(6ms);
    }
    std::cerr << "Expected both a history frame and an intermediate measurement on slot D\n";
    return false;
}
bool receivePluginTone(FrameStore& store) {
    uint64_t cursor = 0;
    Frame f;
    const auto deadline = std::chrono::steady_clock::now() + 12s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (store.read(cursor, f) && f.rate == 48000 && f.channels == 2 && f.correlation < -.995f &&
            f.bassCorrelation < -.995f && std::abs(f.fundamental - 60) < 1.f &&
            std::abs(f.rms[0] + 15.05f) < .25f && f.integrated > -60.f) {
            std::cout << "PASS closed-editor VST3 link: " << f.fundamental << " Hz, " << f.rms[0]
                      << " dBFS RMS, correlation " << f.correlation << '\n';
            return true;
        }
        std::this_thread::sleep_for(20ms);
    }
    std::cerr << "Timed out waiting for the 60 Hz antiphase VST3 signal on slot D\n";
    return false;
}
} // namespace
int main(int argc, char** argv) {
    using namespace spectra;
    std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "--send") {
        FrameStore store;
        Link sender(store, false);
        sender.select(4);
        send(store);
        return 0;
    }
    FrameStore store;
    Link receiver(store, true);
    receiver.select(4);
    bool success = false;
    if (mode == "--receive-tone") {
        std::cout << "READY\n" << std::flush;
        return receivePluginTone(store) ? 0 : 1;
    } else if (mode == "--receive") {
        std::cout << "READY\n" << std::flush;
        success = receive(store);
    } else if (mode.empty()) {
        FrameStore from;
        Link sender(from, false);
        sender.select(4);
        std::thread producer([&] { send(from); });
        success = receive(store);
        producer.join();
    } else
        return 2;
    if (success)
        std::cout << "PASS loopback v1 history, v2 preview and stereo trace\n";
    return success ? 0 : 1;
}
