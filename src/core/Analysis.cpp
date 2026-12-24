#include "Analysis.h"

namespace spectra {
static double coefficient(double seconds, double rate) {
    return 1 - std::exp(-1 / (seconds * rate));
}
Analysis::Analysis() {
    reset(48000, 2);
}
void Analysis::reset(double rate, int chan) {
    sr = std::isfinite(rate) ? std::clamp(rate, 8000., 384000.) : 48000.;
    f = Frame{};
    f.rate = sr;
    f.channels = std::clamp(chan, 1, 2);
    hop = std::max(1, int(std::round(sr / 60)));
    until = hop;
    preview = false;
    schedulePreview();
    left.assign(std::max(32768, int(sr * 0.5) + 16), 0);
    right = left;
    write = 0;
    lowL.fill(0);
    lowR.fill(0);
    lowWrite = lowCount = lowFilled = 0;
    lowStep = std::max(1, int(std::round(sr / 1600)));
    lowFFT.resize(512);
    meters.reset(sr, f.channels);
    fastA = coefficient(0.0015, sr);
    fastR = coefficient(0.015, sr);
    bedA = coefficient(0.090, sr);
    bassA = coefficient(0.008, sr);
    bassR = coefficient(0.036, sr);
    corrA = coefficient(0.25, sr);
    fast = bed = lfFast = lfBed = lfLL = lfRR = lfLR = totalP = 0;
    lastStrength = onsetPeak = 0;
    lastOnset = lastSignal = 0;
    armed = true;
    recent.clear();
    tempo = 0;
    ppq = -1;
    for (int c = 0; c < 2; ++c) {
        hp[c] = Biquad::pass(sr, 20, true);
        lp[c] = Biquad::pass(sr, 200, false);
        antiAlias[c] = Biquad::pass(sr, 250, false);
    }
    configure(cfg);
}
void Analysis::configure(Options o) {
    if (o.fft != 1024 && o.fft != 2048 && o.fft != 4096 && o.fft != 8192 && o.fft != 16384)
        o.fft = 4096;
    o.smoothOctaves = std::clamp(o.smoothOctaves, 0.f, 1.f);
    o.attackMs = std::clamp(o.attackMs, 1.f, 500.f);
    o.releaseMs = std::clamp(o.releaseMs, 10.f, 2000.f);
    o.scopeMs = std::clamp(o.scopeMs, 2.f, 100.f);
    o.onsetThreshold = std::clamp(o.onsetThreshold, .15f, .8f);
    const bool changed = f.fft != o.fft || powers.empty();
    cfg = o;
    f.fft = o.fft;
    fft.resize(o.fft);
    powers.resize(o.fft / 2 + 1);
    prefix.resize(powers.size() + 1);
    if (changed) {
        f.spectrum.fill(floorDb);
        f.spectrumHold.fill(floorDb);
        holdTime.fill(0);
    }
    const double end = std::min(20000., sr / 2);
    const double width = std::max(double(cfg.smoothOctaves), std::log2(end / 20) / (bands - 1));
    for (int i = 0; i < bands; ++i) {
        const double freq = 20 * std::pow(end / 20, double(i) / (bands - 1)), bin = freq * cfg.fft / sr;
        binPosition[i] = float(bin);
        firstBin[i] = std::clamp(int(std::ceil(bin * std::exp2(-0.5 * width))), 0, cfg.fft / 2);
        lastBin[i] = std::clamp(int(std::floor(bin * std::exp2(0.5 * width))), 0, cfg.fft / 2);
    }
}
void Analysis::setLiveRate(int fps) {
    slices = (boundFps(fps) + 59) / 60;
    schedulePreview();
}
void Analysis::schedulePreview() {
    nextSlice = 1;
    while (nextSlice < slices && hop * nextSlice / slices <= hop - until)
        ++nextSlice;
    previewAt = hop - hop * nextSlice / slices;
}
void Analysis::transport(double bpm, double beat) {
    tempo = (std::isfinite(bpm) && bpm >= 20 && bpm <= 400) ? bpm : 0;
    ppq = std::isfinite(beat) ? beat : -1;
}
bool Analysis::push(float l, float r, int queuedAfter) {
    l = clean(l);
    r = f.channels == 1 ? l : clean(r);
    left[write] = l;
    right[write] = r;
    write = (write + 1) % int(left.size());
    ++f.position;
    if (l != 0 || r != 0)
        lastSignal = f.position;
    meters.tick(l, r, f);
    const double x = std::max(std::abs(l), std::abs(r));
    fast += (x > fast ? fastA : fastR) * (x - fast);
    bed += bedA * (x - bed);
    const float strength = float(std::clamp((fast - 1.45 * bed) / (0.018 + bed), 0., 1.));
    onsetPeak = std::max(onsetPeak, strength);
    if (strength < cfg.onsetThreshold * .4f)
        armed = true;
    if (armed && strength > cfg.onsetThreshold && strength >= lastStrength &&
        (f.onsets == 0 || f.position - lastOnset > sr * 0.055)) {
        armed = false;
        lastOnset = f.position;
        recent.push_back(lastOnset);
        ++f.onsets;
    }
    lastStrength = strength;
    const double a = lp[0].tick(hp[0].tick(l)), b = lp[1].tick(hp[1].tick(r));
    const float al = float(antiAlias[0].tick(a)), ar = float(antiAlias[1].tick(b));
    lfLL += corrA * (a * a - lfLL);
    lfRR += corrA * (b * b - lfRR);
    lfLR += corrA * (a * b - lfLR);
    totalP += corrA * (double(l) * l + double(r) * r - totalP);
    const double bass = std::max(std::abs(a), std::abs(b));
    lfFast += (bass > lfFast ? bassA : bassR) * (bass - lfFast);
    lfBed += bedA * (bass - lfBed);
    if (++lowCount >= lowStep) {
        lowCount = 0;
        lowL[lowWrite] = al;
        lowR[lowWrite] = ar;
        lowWrite = (lowWrite + 1) % 512;
        lowFilled = std::min(512, lowFilled + 1);
    }
    if (ppq >= 0 && tempo > 0)
        ppq += tempo / (60 * sr);
    preview = false;
    if (--until) {
        if (until == previewAt) {
            previewAt = hop - hop * (++nextSlice) / slices;
            if (queuedAfter >= until - previewAt)
                return false;
            meters.publish(f, false);
            traces();
            f.bassFast = float(lfFast);
            f.bassBed = float(lfBed);
            f.onset = onsetPeak;
            f.sustain = float(bed);
            f.lastOnsetSeconds = f.onsets ? float((f.position - lastOnset) / sr) : -1;
            f.bpm = float(tempo);
            preview = true;
        }
        return false;
    }
    until = hop;
    schedulePreview();
    for (int c = 0; c < 2; ++c) {
        hp[c].flushTinyState();
        lp[c].flushTinyState();
        antiAlias[c].flushTinyState();
    }
    for (auto* state : {&fast, &bed, &lfFast, &lfBed, &lfLL, &lfRR, &lfLR, &totalP})
        if (std::abs(*state) < 1.e-25)
            *state = 0;
    meters.publish(f);
    transform();
    traces();
    if ((f.position / hop) % 4 == 0)
        bassTransform();
    f.bassCorrelation = lfLL * lfRR > 1e-20 ? float(std::clamp(lfLR / std::sqrt(lfLL * lfRR), -1., 1.)) : 0;
    f.bassShare = totalP > 1e-14 ? float(std::clamp((lfLL + lfRR) / totalP, 0., 1.)) : 0;
    f.bassFast = float(lfFast);
    f.bassBed = float(lfBed);
    f.onset = onsetPeak;
    onsetPeak = 0;
    f.sustain = float(bed);
    while (!recent.empty() && f.position - recent.front() > 3 * sr)
        recent.pop_front();
    f.density = float(recent.size() / std::min(3., std::max(0.1, f.position / sr)));
    f.lastOnsetSeconds = f.onsets ? float((f.position - lastOnset) / sr) : -1;
    f.bpm = float(tempo);
    return true;
}
void Analysis::transform() {
    const int n = cfg.fft, size = int(left.size()), start = (write + size - n) % size;
    auto index = [&](int i) { return start + i < size ? start + i : start + i - size; };
    // Only exact digital silence can bypass the transform. Never gate a
    // quiet stem. Keep the release and peak-hold clock moving below.
    const bool silent = !lastSignal || f.position - lastSignal >= uint64_t(n);
    if (silent) {
        f.rawSpectrum.fill(floorDb);
        f.hf = 0;
    } else {
        if (f.channels == 2)
            fft.stereoPower(
                [&](int i) {
                    const int k = index(i);
                    return std::complex<float>{left[k], right[k]};
                },
                powers);
        else
            fft.power([&](int i) { return left[index(i)]; }, powers);
        prefix[0] = 0;
        double high = 0;
        for (int k = 0; k <= n / 2; ++k) {
            prefix[k + 1] = prefix[k] + powers[k];
            if (k * sr / n >= 6000)
                high += powers[k];
        }
        f.hf = prefix.back() > 1e-12 ? float(high / prefix.back()) : 0;
        for (int i = 0; i < bands; ++i) {
            int lo = firstBin[i], hi = lastBin[i];
            double p;
            if (cfg.smoothOctaves == 0 && hi >= lo)
                p = *std::max_element(powers.begin() + lo, powers.begin() + hi + 1);
            else if (hi > lo)
                p = (prefix[hi + 1] - prefix[lo]) / (hi - lo + 1);
            else {
                const float b = binPosition[i];
                const int k = std::min(n / 2, int(b));
                p = std::lerp(powers[k], powers[std::min(n / 2, k + 1)], b - k);
            }
            const float db = amplitudeDb(std::sqrt(std::max(0., p)));
            f.rawSpectrum[i] = db;
        }
    }
    const float dt = float(hop / sr);
    const float attack = float(1 - std::exp(-dt * 1000 / cfg.attackMs)),
                release = float(1 - std::exp(-dt * 1000 / cfg.releaseMs));
    for (int i = 0; i < bands; ++i) {
        const float db = f.rawSpectrum[i];
        auto& v = f.spectrum[i];
        v += (db > v ? attack : release) * (db - v);
        if (v >= f.spectrumHold[i]) {
            f.spectrumHold[i] = v;
            holdTime[i] = 0.9f;
        } else if (holdTime[i] > 0)
            holdTime[i] -= dt;
        else
            f.spectrumHold[i] = std::max(v, f.spectrumHold[i] - 18 * dt);
    }
}
void Analysis::bassTransform() {
    lowFFT.stereoPower(
        [&](int i) {
            const int k = (lowWrite + i) % 512;
            return std::complex<float>{lowL[k], lowR[k]};
        },
        lowPower);
    const double hz = sr / (lowStep * 512.);
    const double edges[]{20, 35, 55, 85, 130, 200};
    double total = 0, peak = 0;
    int strongest = 0;
    f.bassDistribution.fill(0);
    for (int k = 1; k < 256; ++k) {
        const double freq = k * hz;
        if (freq < 20 || freq > 200)
            continue;
        const double p = lowPower[k];
        total += p;
        const int slot = int(std::upper_bound(edges, edges + 6, freq) - edges) - 1;
        f.bassDistribution[std::clamp(slot, 0, 4)] += float(p);
        if (p > peak) {
            peak = p;
            strongest = k;
        }
    }
    f.fundamental = 0;
    if (total > 1e-12)
        for (auto& v : f.bassDistribution)
            v = float(v / total);
    // Only report a dominant periodic component with concentrated energy and little competing pitch.
    if (lowFilled < 512 || peak < 1e-7 || peak < 0.40 * total || strongest < 2)
        return;
    auto logPower = [&](int k) { return std::log(std::max(1e-16, double(lowPower[k]))); };
    const double a = logPower(strongest - 1), b = logPower(strongest), c = logPower(strongest + 1);
    const double den = a - 2 * b + c,
                 delta = std::abs(den) > 1e-9 ? std::clamp(0.5 * (a - c) / den, -0.5, 0.5) : 0.;
    const double est = (strongest + delta) * hz;
    if (est >= 20 && est <= 200)
        f.fundamental = float(est);
}
void Analysis::traces() {
    const bool synced = cfg.beatSync && tempo > 0 && ppq >= 0;
    const double ms = synced ? 60000. / tempo / 8 : cfg.scopeMs;
    f.scopeMs = float(ms);
    const int size = int(left.size()), span = std::clamp(int(sr * ms / 1000), 2, size / 2 - 2);
    auto at = [&](int behind) { return (write + size - 1 - behind) % size; };
    int end = 0;
    if (synced)
        end = std::clamp(int(std::fmod(ppq, 0.125) * 60 * sr / tempo), 0, span);
    else if (cfg.trigger) {
        for (int d = 0; d < span; ++d)
            if (left[at(d + span)] <= 0 && left[at(d + span - 1)] > 0) {
                end = d;
                break;
            }
    }
    const int vectorSpan = std::clamp(int(sr * 0.024), traceSize, size - 1);
    for (int i = 0; i < traceSize; ++i) {
        const int t = at(end + span - int(double(i) * span / (traceSize - 1)));
        f.waveL[i] = left[t];
        f.waveR[i] = right[t];
        const int v = at((traceSize - 1 - i) * vectorSpan / (traceSize - 1));
        f.fieldL[i] = left[v];
        f.fieldR[i] = right[v];
    }
}
} // namespace spectra
