# SPECTRA 0.7 verification

The new [Studio](images/Studio-0.7.0.png) and [Strip](images/Strip-0.7.0.png) captures show the running Linux application reading the bundled Afterlight WAV under X11 with Mesa software OpenGL. The images were captured with adaptive reduction off. Earlier screenshots are labelled by version.

## Platform checks

The [native Windows 0.7.0 build](https://github.com/thembstr/SPECTRA/actions/runs/51571220842) passed all 20 checks on Windows Server 2022, including the VST3 editor and passthrough host. Its two ZIPs passed archive inspection and all 12 binary hashes matched. The 0.7.1 patch changes Windows runtime linkage, retains Unix line endings in offline source packages, and schedules Linux desktop animation alongside keyboard input. See the [current Windows workflow](https://github.com/thembstr/SPECTRA/actions/workflows/windows.yml) for each build's result.

On a heavily loaded X11 virtual desktop, the original scheduler sometimes delayed keyboard input. With the one-shot timer integrated into Linux event polling, the same scripted run at the maximum setting switched to vectorscope and back, expanded Orbit, held two identical frames and restored the 1588 × 191 strip. Portrait occupied 549 × 976 and returned to the exact strip bounds after two Esc presses. Host-specific input latency is still unmeasured.

## Reproducible checks for 0.7.0

| Area | Result |
| --- | --- |
| Native Linux | [20 CTest checks passed](testing/ctest-0.7.0.txt) including FFmpeg reference comparison, DSP, rendering, workspace persistence, export, two-process measurements and a closed-editor VST3 link. |
| VST3 | [pluginval strictness 10](testing/pluginval-0.7.0.txt) passed. The [host test](testing/live-0.7.0.txt) verified 192 processing calls at four rates and six block sizes, mono and stereo, float and double, separate and in-place buffers, zero reported latency. |
| Live sync | [Tests](testing/live-0.7.0.txt) compared the faster path to baseline full frames, preserved chronological history, exercised a delayed message loop and checked the 240 Hz ceiling. See [timing and limits](PERFORMANCE.md). |
| Graphics | Rendered signal and silent frames, checked curve spread, channel count and trace width, held-frame equality, palette switching, 720 radial scans, gain sensitivity, a measured spectrum crest and portrait restoration. |
| Portable core | [12 tests passed](testing/sanitizers-0.7.0.txt) with AddressSanitizer and UndefinedBehaviorSanitizer. Leak detection was disabled on this runner. |
| Windows x64 | [Cross-build inspection](testing/windows-static-0.7.0.txt) checked x86-64 PE binaries, DLL imports and VST3 exports. [Windows CI](https://github.com/thembstr/SPECTRA/actions/workflows/windows.yml) performs a separate native Visual Studio build and runs the test host and editor before packaging. |
| Apple Silicon | [macOS CI](https://github.com/thembstr/SPECTRA/actions/workflows/mac.yml) builds arm64 app and plugin bundles, runs CTest and checks ad-hoc signatures. See the run for the relevant commit for its result. |

## Limits and open checks

- No FL Studio scan, physical WASAPI or ScreenCaptureKit capture, ASIO rig, click-through, mixed-DPI or hardware GPU benchmark has been verified for this version. The desktop file reader analyzes silently. Use plugin Link for exclusive DAW outputs.
- The release is a preview. Windows executables are unsigned. Mac builds have ad-hoc signatures only. A physical display may present fewer frames than the UI dispatches. Multiple editor windows each have a cap.
- True peak is a 4× estimate with reduced accuracy near Nyquist. Loudness has no formal certification. The bass estimate can identify a harmonic or deliberately remain blank. Transients and sustained energy describe the full mix. Orbit maps signals artistically. Use **V** for phase and 1× spread for unscaled angles.
- The loopback link is best effort. Use one sender per slot. Snapshots can be skipped when overloaded. Heavy GPU load or software rendering can delay input handling or trigger reduced effects.

## Repeat locally

Run `Check-SPECTRA.cmd` from a Windows package. Run `checks\spectra_loopback_probe.exe 1000` while playing a quiet 1 kHz test signal through a shared output to check that device. For a device-free test, launch `"SPECTRA Desktop.exe" --fresh --studio --file "Samples\Afterlight.wav" --loop --fps 120`. Press **O** for Orbit, **Space** to hold, **Esc** to return. The [README](../README.md) includes source builds and plugin installation.

[Previous release checks](VERIFICATION-0.6.0.md)
