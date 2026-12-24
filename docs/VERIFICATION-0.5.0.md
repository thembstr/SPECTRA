# SPECTRA 0.5.0 verification

The Windows x64 release was cross-compiled with LLVM-MinGW and exercised under Wine 10 in an isolated x86-64 Linux guest. The native Linux builds used GCC. Platform limits are listed below.

## Results

| Check | Observed result |
| --- | --- |
| Native integration | [All 16 CTest cases passed](testing/ctest-0.5.0.txt). These include a comparison against FFmpeg, VST3 sample comparisons, separate processes, visual tests and workspace persistence. [Linux pluginval passed at strictness 10](testing/pluginval-0.5.0.txt) with GUI checks. |
| Runtime analysis | [All 10 core tests passed](testing/sanitizers-0.5.0.txt) with AddressSanitizer and UndefinedBehaviorSanitizer. Leak detection was disabled. |
| Analysis coverage | The numerical suite covers packed FFT power versus independent transforms, silence, nonfinite input, mono and stereo loudness calibration, gates, intersample overs, polarity, noise, 60 Hz bass, onsets and irregular input blocks. Sensitive detected the four quiet test strikes. Classic detected zero on the same fixture. |
| Windows VST3 | The [Windows run record](testing/windows-0.5.0.txt) includes release binary hashes. Across four sample rates and six block lengths the host verified 192 bit-identical processing calls in mono and stereo, float and double, in-place and separate. Reported latency was zero. A Win32 editor host attached, dispatched messages and detached. Windows pluginval passed at strictness 5. |
| Audio routing | A separate receiver measured 60.0433 Hz, −15.2732 dBFS RMS and correlation −1 from the Windows VST3 with its editor closed. The Windows WASAPI probe saw a 1 kHz tone played by a separate process through a 48 kHz virtual render endpoint. The strongest logarithmic band was centred at 1,018.93 Hz. |
| Display controls | [Windows Desktop](images/Windows-0.5.0.png) analyzed Phase-Study.wav using software rendering. An initial rapid key check was inconclusive. In a dedicated focused run, Hold and Space each gave identical settled framebuffers during a pause and different pixels after resuming. Linux shortcuts, module inspection, reference handling, layout restore and the gain controls also have native coverage. |
| Export | The Linux Desktop menu and save dialog exported 554 measurement rows from Phase-Study.wav. All 13 fields per row were finite. Sample positions increased monotonically, times matched sample position divided by 48,000 to the written precision, and correlation stayed within ±1. A separate rendering test checks missing rows. |
| Display sensitivity | Compare [0.4.1](images/Quiet-legacy.png) and [0.5.0](images/Quiet-stereo.png) with the same −24 dBFS quadrature tone. The new live readouts are approximately 13.6× on the scope and 20× on the field. Scrolling over the scope selected a fixed gain and G restored Auto. |
| Performance | See [the measured CPU times and test conditions](PERFORMANCE-0.5.0.md). The analysis became faster. Some software paint operations took longer. |

The [Studio image](images/Studio.png) is a running native Linux desktop window with Mesa software OpenGL, a 24 fps limit, six seconds of spectrogram history and adaptive quality off. It analyzes the included stereo PCM fixture. The [portrait view](images/Phone-view.png), [strip](images/Strip.png), [stereo field](images/Field.png) and [loudness history](images/Loudness.png) are also application captures. A separate seven-second silent capture records the portrait window at 24 fps. Recording cadence alone cannot establish the application frame rate.

## Reproduce

1. Extract the Windows archive and run `Check-SPECTRA.cmd` from the extracted directory. To test an endpoint independently, play a low-level 1 kHz tone into the default shared Windows output, then run `checks\spectra_loopback_probe.exe 1000`.
2. For the desktop test, use `"SPECTRA Desktop.exe" --fresh --studio --file "%CD%\Samples\Phase-Study.wav" --loop`. Add `--software` for the Windows guest renderer. Try Space, double-click a plot, use the arrow keys, then press Esc.
3. For the source build and CTest commands see the [README](../README.md). Python and FFmpeg enable the independent reference check. Use the [architecture notes](ARCHITECTURE.md) to interpret the results.

## Known limits and remaining checks

- The Windows package is unsigned. Native Windows 11, FL Studio scanning and session recall, physical WASAPI and ASIO drivers, mixed-DPI monitors, the global click-through hotkey, sustained 60 fps on hardware and overnight operation remain unverified. Apple Silicon build scripts and source are included. No Mac build was run here.
- Under heavy software rendering, rapid scripted input lagged on the headless Linux display. A lower frame limit and spaced input worked for the interactive checks. Frame timing and visual quality depend on the display and driver.
- Auto range changes the scale over time. Set fixed gain to compare absolute sizes. Custom gains from earlier workspaces stay fixed. Use G for automatic range on both instruments. A saved spectrum is local to the editor session.
- System capture follows the default shared playback endpoint and analyzes its first pair. For an exclusive DAW route, use the plugin link. Use one sender per slot and matching versions on both ends. Slow receivers can miss frames. CSV omits missing observations. Initial unavailable loudness reads as the −120 floor.
- A sub-bass peak may be a harmonic or an overlapping note. The fast and sustained envelopes characterize a mixture. Separate instruments require separate mixer inserts. True peak is a 4× estimate and accuracy decreases near Nyquist. Loudness tests cover mono and stereo. This release has no formal compliance certification.

[Previous releases](VERIFICATION-HISTORY.md)
