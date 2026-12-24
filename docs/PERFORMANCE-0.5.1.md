# SPECTRA 0.5.1 drawing performance

The trace update removes the per-frame excitation raster, software blur, custom halo shader and off-axis mesh strands. JUCE still composites the current vector paths through OpenGL when enabled. The display changes leave the audio worker and its DSP code unchanged.

| Instrument | 0.5.0 | 0.5.1 | Reduction |
| --- | ---: | ---: | ---: |
| Oscilloscope | 4.5115 ms | 2.4880 ms | 44.9% |
| Stereo field | 3.4880 ms | 1.7700 ms | 49.3% |

These are process CPU times per software paint on a shared x86-64 Linux runner. The test used the same fixture driver as 0.5.0, compiled with GCC 14.2 at -O2 against each version's release libraries. See `tests/PaintBenchmark.cpp` in the source. Each invocation draws into a 350 × 235 RGB image. The driver draws 120 warm-up frames followed by three groups of 120 frames per instrument. The order of invocations was 0.5.0, 0.5.1, 0.5.1, 0.5.0. Each reported value is the median of six group averages.

[Recorded observations](testing/paint-comparison-0.5.1.txt) use module numbers 1 for scope, 2 for stereo field, 0 for spectrum and 4 for spectrogram. The default field window in 0.5.1 shows half the earlier time span. All other default visual changes are included. The fixture uses deterministic unequal sine traces. Real audio, resolution, windowing, host overhead and hardware acceleration can change the results. These numbers do not establish a DAW CPU load or GPU frame rate.

[Previous performance report including worker benchmarks](PERFORMANCE-0.5.0.md)
