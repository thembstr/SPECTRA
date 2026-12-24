#pragma once
#include "FFT.h"
#include "Meters.h"
#include <deque>

namespace spectra {
class Analysis {
  public:
    Analysis();
    void reset(double sampleRate, int channelCount);
    void configure(Options options);
    const Options& configuration() const { return cfg; }
    // Call on the analysis worker. A true return marks one complete display frame.
    // queuedAfter counts contiguous samples already available after this one.
    // Skip superseded previews only, preserving all sample and full-frame timing.
    bool push(float left, float right, int queuedAfter = 0);
    // Preview samples are additional real observations. They never advance
    // spectral smoothing, history time, LUFS windows or the full-frame clock.
    void setLiveRate(int fps);
    bool previewReady() const { return preview; }
    void transport(double bpm, double ppq);
    const Frame& frame() const { return f; }

  private:
    void schedulePreview();
    int slices = 1, nextSlice = 1, previewAt = 0;
    bool preview = false;
    void transform();
    void bassTransform();
    void traces();
    Options cfg;
    Frame f;
    MeterBank meters;
    RealFFT fft, lowFFT;
    std::vector<float> left, right, powers;
    std::vector<double> prefix;
    std::array<int, bands> firstBin{}, lastBin{};
    std::array<float, bands> binPosition{}, holdTime{};
    std::array<float, 512> lowL{}, lowR{};
    std::vector<float> lowPower;
    Biquad hp[2], lp[2], antiAlias[2];
    int write = 0, hop = 800, until = 800, lowStep = 32, lowCount = 0, lowWrite = 0, lowFilled = 0;
    double sr = 48000, tempo = 0, ppq = -1, fast = 0, bed = 0, lfFast = 0, lfBed = 0;
    double fastA = 0, fastR = 0, bedA = 0, bassA = 0, bassR = 0, corrA = 0, lfLL = 0, lfRR = 0, lfLR = 0,
           totalP = 0;
    float lastStrength = 0, onsetPeak = 0;
    bool armed = true;
    uint64_t lastOnset = 0, lastSignal = 0;
    std::deque<uint64_t> recent;
};
} // namespace spectra
