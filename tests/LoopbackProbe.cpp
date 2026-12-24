#include "app/Sources.h"
#include <chrono>
#include <iostream>
// Optional capture check for a known tone played by a separate application.
// This executable only listens. It does not create audio or alter device settings.
int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: spectra_loopback_probe.exe <expected frequency in Hz>\n";
        return 2;
    }
    double target = std::stod(argv[1]);
    if (!(target >= 20 && target <= 15000))
        return 2;
    juce::ScopedJuceInitialiser_GUI initialise;
    spectra::Sources source;
    source.select(spectra::Sources::System);
    uint64_t cursor = 0;
    spectra::Frame frame;
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    int consecutive = 0;
    while (std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        if (!source.feed().read(cursor, frame) || frame.rms[0] < -65)
            continue;
        const auto top =
            std::max_element(frame.rawSpectrum.begin(), frame.rawSpectrum.end()) - frame.rawSpectrum.begin();
        const double upper = std::min(20000.0, frame.rate / 2);
        const double hz = 20 * std::pow(upper / 20, double(top) / (spectra::bands - 1));
        if (std::abs(hz - target) < .07 * target) {
            if (++consecutive >= 4) {
                std::cout << "PASS render-endpoint loopback: " << source.label() << ", " << frame.rate
                          << " Hz, measured " << hz << " Hz, L RMS " << frame.rms[0] << " dBFS\n";
                return 0;
            }
        } else
            consecutive = 0;
    }
    std::cerr << "No matching tone captured. Source: " << source.label() << ", RMS " << frame.rms[0]
              << " dBFS\n";
    return 1;
}
