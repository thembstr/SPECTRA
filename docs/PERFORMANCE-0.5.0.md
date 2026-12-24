# SPECTRA 0.5.0 performance

## Analysis worker

| FFT length | 0.4.1 | 0.5.0 | CPU time saved |
| --- | ---: | ---: | ---: |
| 4,096 | 141.03 ms | 97.59 ms | 30.8% |
| 16,384 | 458.71 ms | 249.16 ms | 45.7% |

Each value is median process CPU time to analyze **eight seconds of stereo audio** through Analysis, including the meters and spectra. The comparison excludes the GUI, plugin host, I/O, link and queue. It does not measure FL Studio's overall CPU load or frame rate. The shared Linux x86-64 runner showed substantial run-to-run variation. See the [raw times and running checksums](testing/dsp-benchmark-0.5.0.txt).

For each version, build the same driver from the 0.5.0 source tree using GCC 14.2 and run the binaries in old, new, new, old order.

```sh
g++ -std=c++20 -O3 -DNDEBUG -Isrc tests/Benchmark.cpp src/core/Analysis.cpp src/core/Meters.cpp -o benchmark
./benchmark
```

Each invocation repeats one second of seeded stereo noise at 48 kHz eight times per trial. One warm-up precedes five timed trials per transform size. The table uses ten timed observations per version and size. The new code obtains stereo power from mirrored bins of one complex FFT, including the low-frequency transform. The packed FFT test compares power with independent left and right transforms.

## Drawing

An isolated JUCE software paint benchmark used a 350 × 235 pixel RGB surface and a deterministic frame with unequal stereo traces. The driver in `tests/PaintBenchmark.cpp` links against the native instrument and JUCE GUI build. For each instrument the first group of 120 paints warmed the caches. The figures are the median of three subsequent groups, in milliseconds per paint.

| Instrument | 0.4.1 | 0.5.0 |
| --- | ---: | ---: |
| Oscilloscope | 4.445 | 4.756 |
| Stereo field | 3.650 | 3.578 |
| Spectrum | 2.558 | 2.650 |
| Spectrogram | 0.508 | 0.471 |

The software scope cost rose about 7% with the new defaults. Automatic gain changes the trace size, so the same input produces different geometry. These small differences should be retested on the target machine. The test excludes window compositing and uses no GPU.

The OpenGL bloom shader now requests 19 texture samples per full-quality pixel and 10 at reduced quality, down from 51 and 26. Those are source-level counts. The renderer retains numerical spectrogram history when hidden and defers painting that history. No physical GPU or sustained 60 fps measurement was available. On slow displays, try **Settings → Performance → Adaptive effect quality** and a 30 fps limit. These settings do not change metering cadence.
