#include "ui/Instrument.h"
#include <ctime>
#include <cstdio>
using namespace spectra;
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    Workspace w;
    w.gpu = false;
    auto h = std::make_unique<VisualHistory>();
    Frame f;
    f.position = 800;
    f.rms[0] = f.rms[1] = -18;
    for (int i = 0; i < traceSize; ++i) {
        const double t = 9. * i / (traceSize - 1);
        f.waveL[i] = f.fieldL[i] = .135f * std::sin(t * 2);
        f.waveR[i] = f.fieldR[i] = .11f * std::sin(t * 2.45);
    }
    for (int i = 0; i < bands; i++)
        f.spectrum[i] = f.rawSpectrum[i] = f.spectrumHold[i] = -53 + 22 * std::sin(i * .2);
    juce::Image im(juce::Image::RGB, 350, 235, true, juce::SoftwareImageType{});
    juce::Graphics g(im);
    for (auto id : {Scope, Field, SpectrumView, Waterfall}) {
        Instrument tile(id, w, f, *h);
        tile.setBounds(im.getBounds());
        for (int rep = 0; rep < 4; ++rep) {
            auto start = std::clock();
            for (int j = 0; j < 120; ++j) {
                f.position += 800;
                if (id == Waterfall)
                    h->update({HistoryLine{f.rawSpectrum, f.position}}, w, palette(0), 48000);
                tile.paint(g);
            }
            if (rep)
                std::printf("%d %.3f\n", int(id), 1000. * (std::clock() - start) / (CLOCKS_PER_SEC * 120.));
        }
    }
}
