# SPECTRA 0.5.1 verification

The Windows x64 release was cross-compiled with LLVM-MinGW and exercised under Wine 10 in an isolated x86-64 Linux guest. The native Linux builds used GCC. Platform limits are listed below.

## Results

| Check | Observed result |
| --- | --- |
| Linux integration | [All 16 tests passed](testing/ctest-0.5.1.txt). The suite includes an FFmpeg reference comparison, numerical DSP checks, local transport, workspace persistence, rendering and VST3 passthrough. [Linux pluginval passed at strictness 10](testing/pluginval-0.5.1.txt) with GUI coverage. |
| Windows release | [Windows run record and hashes](testing/windows-0.5.1.txt). Passed 192 bit-identical mono/stereo, float/double processing calls across four sample rates and six block sizes. The module reported zero latency. Editor attachment, dispatch, detachment, workspace tests and Windows pluginval at strictness 5 passed. |
| Windows input | The closed-editor VST3 link reported 60.0433 Hz and correlation −1 for an antiphase tone. The WASAPI probe detected the 1 kHz test playback at the nearest 1,018.93 Hz display band on a virtual 48 kHz device. Both the Hold button and Space froze the desktop framebuffer, then resumed it. |
| Trace geometry | [Rendering tests](testing/paint-0.5.1.txt) cover all four smoothing levels and all three durations. The field path has one start, exclusively cubic segments, matching tangents and second derivatives, and bounded control points. At fixed gain 2× spread doubled width at unchanged height. Mono remained vertical and antiphase horizontal. |
| Scope | Checked all 384 plotted sample positions and control-point bounds between consecutive levels. Verified channel count and line thickness in five modes, identical mono coverage, mid cancellation and reproducible held frames. After a signal change both plots matched fresh renders at the same fixed gain, pixel for pixel. |
| Presets | The workspace test covers new controls, legacy split mode, ignored trail settings and out-of-range settings. The supplied two-module layout was loaded for a native desktop capture. |
| Performance | [Software rendering comparison](PERFORMANCE.md) includes raw observations and limitations. |

[Two-module view](images/Traces-0.5.1.png) uses the native Linux software renderer with the included Phase-Study.wav. The silent six-second video uses the same 1440 × 542 window sampled at 30 fps. There were 158 changed frames across 180 captured frames. [Studio](images/Studio-0.5.1.png), [Phone view](images/Phone-0.5.1.png), [enlarged field](images/Field-0.5.1.png), [quiet input](images/Quiet-0.5.1.png) and [strip](images/Strip-0.5.1.png) were captured with OpenGL enabled under Mesa software rendering. [Windows Desktop](images/Windows-0.5.1.png) used the software path under Wine.

## Reproduce

1. Extract the Windows archive and run `Check-SPECTRA.cmd` from the extracted directory. To test an endpoint independently, play a low-level 1 kHz tone into the default shared Windows output, then run `checks\spectra_loopback_probe.exe 1000`.
2. For the desktop test, use `"SPECTRA Desktop.exe" --fresh --studio --file "%CD%\Samples\Phase-Study.wav" --loop`. Add `--software` for the Windows guest renderer. Try Space, double-click a plot, use the arrow keys, then press Esc.
3. For the source build and CTest commands see the [README](../README.md). Python and FFmpeg enable the independent reference check. Use the [architecture notes](ARCHITECTURE.md) to interpret the results.

## Known limits and remaining checks

- The Windows package is unsigned. Native Windows 11, FL Studio scanning and session recall, physical WASAPI and ASIO drivers, mixed-DPI monitors, the global click-through hotkey, sustained 60 fps on hardware and overnight operation remain unverified. Apple Silicon build scripts and source are included. No Mac build was run here.
- The stereo field deliberately expands the horizontal axis by default. Select 1× spread to judge physical angles. Smoothing rounds rapid excursions and a short window can omit earlier transients. The numerical meters remain independent of these controls.
- Auto range changes the scale over time. Set fixed gain to compare absolute sizes. Custom gains from earlier workspaces stay fixed. Use G for automatic range on both instruments. A saved spectrum is local to the editor session.
- System capture follows the default shared playback endpoint and analyzes its first pair. For an exclusive DAW route, use the plugin link. Use one sender per slot and matching versions on both ends. Slow receivers can miss frames. CSV omits missing observations. Initial unavailable loudness reads as the −120 floor.
- A sub-bass peak may be a harmonic or an overlapping note. The fast and sustained envelopes characterize a mixture. Separate instruments require separate mixer inserts. True peak is a 4× estimate and accuracy decreases near Nyquist. Loudness tests cover mono and stereo. This release has no formal compliance certification.

[0.5.0 verification](VERIFICATION-0.5.0.md) · [Earlier results](VERIFICATION-HISTORY.md)
