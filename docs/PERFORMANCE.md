# SPECTRA 0.7 timing

## Live mode

New workspaces request up to 120 display updates per second. The hard upper bound is 240, which gives at least 4.166667 ms between scheduled updates. The limit applies per open view. It does not reserve a percentage of GPU time. A large window, several plugin editors or expensive effects can still load the GPU. Switch to 60 fps or use a smaller strip if a session is struggling.

With adaptive quality and frame pacing enabled, the display first reduces effect detail under sustained slow dispatch. If dispatch stays slow, the scheduler lowers its per-view request rate, never above the selected ceiling or below the smaller of 30 Hz and that ceiling. It probes upward after 2.5 seconds of stable intervals and restores effects when back at the ceiling. Inactive, held or hidden views reset their pressure history; measurements and audio passthrough remain unchanged. The footer reports the adaptive cap when effects are reduced. This is a dispatch-pressure heuristic, not a GPU utilization or physical display-FPS measurement. Disable adaptive mode to keep the selected active-view request rate.

These are separate measurements on a shared Linux x86-64 test host.

| Stage | Observed result |
| --- | --- |
| Measurement worker | At 48 kHz and a 240 limit the worker offered a fresh snapshot every 200 samples. The 60 complete hops matched the baseline meter, trace and spectrum results. |
| JUCE dispatch | 211.5 callbacks/s over 120 intervals, including an intentional 38 ms stall. Minimum interval 4.242 ms. This isolated test draws no graphics. |
| Desktop | In a full eight-module 1588 × 191 strip with CPU rendering and adaptive effects, one one-second footer reading reached 92 Hz at the 240 limit. The 1440 × 542 Studio screenshot shows 22 Hz using software OpenGL and full effects. These are samples of UI consumption on a virtual X11 display. Neither measures physical display presentation. |

[Live checks](testing/live-0.7.0.txt) · [Strip](images/Strip-0.7.0.png) · [Studio](images/Studio-0.7.0.png)

Run `spectra_live_test` and `spectra_clock_test` for the first two checks. For the strip use `"SPECTRA Desktop.exe" --fresh --file "Samples/Afterlight.wav" --loop --strip --software --fps 240`. Omit `--software` for OpenGL. Compare with the same audio, effect settings, window size and hardware. The screen refresh rate, compositor, host block size and source delivery cadence all matter.

## How block size affects delivery

Build the optional benchmark with `cmake --build build/core --config Release --target spectra_live_benchmark`. Run the executable on an otherwise idle machine. It delivers stereo tones, noise and impulses as five seconds of real-time 48 kHz blocks for each configuration. A polling consumer reads the newest snapshot and drains history. Elapsed times begin just before the producer submits the block containing the observation and end when the consumer reads the result. They exclude buffering before submission, UI dispatch, drawing and screen presentation.

| Limit | Block size | Fresh snapshots per second | Median delay | 95th percentile |
| ---: | ---: | ---: | ---: | ---: |
| 60 | 128 | 60.0 | 1.273 ms | 2.407 ms |
| 240 | 128 | 231.4 | 0.630 ms | 1.712 ms |
| 240 | 512 | 124.8 | 0.626 ms | 1.334 ms |

Every run preserved all 300 history rows and dropped zero input samples. Multiple intermediate measurements can arrive during one host block. The newest replaces earlier observations before the reader wakes. A larger buffer can therefore reduce the number of distinct observations visible to the consumer. These are [single-run Linux measurements](testing/analysis-delivery-0.7.txt) on the 0.7 engine. Scheduling and polling accuracy vary by system.

## Offline renderer

The Release WAV exporter analyzed the two-second Quiet-Stereo WAV, rendered all 120 scheduled frames and wrote BGR pixels to the null device. Median wall time of three runs including startup on the same shared machine was 2.38 ms per frame at 240 × 170, 17.03 ms at 540 × 960 and 20.20 ms at 1280 × 720. The 720p software exporter ran slower than real time. These timings exclude encoding and do not establish a CPU speedup.

[Individual runs](testing/orbit-software-0.7.0.txt) · [Previous results](PERFORMANCE-0.6.0.md)
