#pragma once
#include "Types.h"
#include <complex>
#include <vector>

namespace spectra {
// Iterative radix-2 DIT. Window, permutation and twiddles are cached per transform size.
class RealFFT {
  public:
    void resize(int n) {
        if (n == n_)
            return;
        n_ = n;
        window.resize(n);
        reverse.resize(n);
        twiddleR.resize(n);
        twiddleI.resize(n);
        real.resize(n);
        imag.resize(n);
        int bits = 0;
        while ((1 << bits) < n)
            ++bits;
        for (int i = 0; i < n; ++i) {
            unsigned v = unsigned(i), r = 0;
            for (int k = 0; k < bits; ++k) {
                r = (r << 1) | (v & 1);
                v >>= 1;
            }
            reverse[i] = r;
            window[i] = float(0.5 - 0.5 * std::cos(2 * pi * i / n));
        }
        // Stage-major tables keep both twiddle streams contiguous in the hot loop.
        for (int half = 1; half < n; half *= 2)
            for (int j = 0; j < half; ++j) {
                const float phase = float(-pi * j / half);
                twiddleR[half + j] = std::cos(phase);
                twiddleI[half + j] = std::sin(phase);
            }
    }
    template <class Sample> void power(Sample sample, std::vector<float>& out) {
        for (int i = 0; i < n_; ++i)
            real[reverse[i]] = sample(i) * window[i];
        std::fill(imag.begin(), imag.end(), 0.f);
        transform();
        out.resize(n_ / 2 + 1);
        const float scale = 4.f / n_;
        for (int k = 0; k <= n_ / 2; ++k)
            out[k] = norm(k) * (scale * scale);
        out.front() *= .25f;
        out.back() *= .25f;
    }

    // Window L + iR together. Conjugate symmetry of the two real inputs makes
    // (|Z[k]|² + |Z[-k]|²) / 4 exactly the mean of the two channel powers.
    // This retains side-only energy without reconstructing either complex spectrum.
    template <class Sample> void stereoPower(Sample sample, std::vector<float>& out) {
        for (int i = 0; i < n_; ++i) {
            const auto value = sample(i);
            real[reverse[i]] = value.real() * window[i];
            imag[reverse[i]] = value.imag() * window[i];
        }
        transform();
        out.resize(n_ / 2 + 1);
        const float scale = 4.f / n_;
        const float pairScale = .25f * scale * scale;
        for (int k = 1; k < n_ / 2; ++k)
            out[k] = (norm(k) + norm(n_ - k)) * pairScale;
        out.front() = norm(0) * (.5f * pairScale);
        out.back() = norm(n_ / 2) * (.5f * pairScale);
    }

  private:
    float norm(int k) const { return real[k] * real[k] + imag[k] * imag[k]; }
    void transform() {
        // Separate real and imaginary arrays let compilers vectorize the butterflies
        // without enabling fast-math or sacrificing finite-value checks in the meters.
        for (int half = 1; half < n_; half *= 2) {
            for (int i = 0; i < n_; i += 2 * half) {
                float* re = real.data() + i;
                float* im = imag.data() + i;
                const auto* wr = twiddleR.data() + half;
                const auto* wi = twiddleI.data() + half;
                for (int j = 0; j < half; ++j) {
                    const float r = re[j + half], q = im[j + half];
                    const float br = r * wr[j] - q * wi[j], bi = r * wi[j] + q * wr[j];
                    const float ar = re[j], ai = im[j];
                    re[j] = ar + br;
                    im[j] = ai + bi;
                    re[j + half] = ar - br;
                    im[j + half] = ai - bi;
                }
            }
        }
    }

    int n_ = 0;
    std::vector<float> window, twiddleR, twiddleI, real, imag;
    std::vector<unsigned> reverse;
};
} // namespace spectra
