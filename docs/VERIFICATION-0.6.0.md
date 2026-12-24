# SPECTRA 0.6.0 verification

The screenshots in this release were captured from the running Linux Desktop application, using its file input and a virtual X11 display with Mesa software OpenGL. The video was rendered offline with the same analyzer and Orbit software renderer using the included original 48 kHz stereo WAV, Afterlight.

## Checked in this release

| Check | Outcome |
| --- | --- |
| Windows x64 | Cross-compiled the Release desktop EXE, VST3 bundle, WAV renderer and diagnostics with LLVM-MinGW Clang 21.1.0-rc2. Inspected the x86-64 format, DLL imports and VST3 factory, initialization and exit exports. [Static inspection](testing/windows-static-0.6.0.txt) |
| Linux x86-64 | Built the desktop app, VST3 and renderer with GCC 14.2 and bundled JUCE 7.0.12. [All 18 CTest checks passed](testing/ctest-0.6.0.txt), including the FFmpeg reference, local measurement link and UI tests. |
| Linux VST3 | [pluginval at strictness 10](testing/pluginval-0.6.0.txt) passed. The [in-process test host](testing/host-0.6.0.txt) verified 192 processing calls, mono and stereo, float and double, four sample rates, six block sizes and zero reported latency. |
| Portable DSP | [11 checks passed with AddressSanitizer and UndefinedBehaviorSanitizer](testing/sanitizers-0.6.0.txt). LeakSanitizer could not initialize on this runner. Leak checks were disabled for the rerun. |
| Motion | Measured 62 Hz and 9.3 kHz tones at 44.1, 48 and 96 kHz with mono and opposite-phase inputs. Tested attack, release, sensitivity, silence, stream reset, the wrap seam, bounded radii and frozen frames. |
| Graphics | Checked 720 radial scans for gaps, the open centre, palette changes and repeated pixels on a frozen software frame. Captured the GLSL ring and checked the two full-window Hold captures for exact pixel agreement. Verified [window sizes](testing/geometry-0.6.0.txt) for Strip → Orbit → Strip and Phone → Orbit → Phone → Strip. |
| Export | Decoded the 15-second H.264/AAC preview end to end. Both tracks are 15 s and video has 900 frames at 1280 × 720. Verified identical raw output on repeat, two presets, portrait dimensions, odd row widths, mono input ending between frames and error handling. |

## Known limits

- The unsigned Windows binaries and command files were built or packaged on Linux. No native Windows run, FL Studio scan, physical loopback, ASIO, mixed-DPI or click-through test was performed for this release. The Mac build requires local compilation and has not been run here. The previous release’s Wine results apply only to 0.5.1.
- Real GPU frame pacing and long sessions remain unmeasured. Software rendering at large sizes and a busy virtual display can delay key handling. In a plugin host that captures shortcuts, use the tile menu or double-click. **Esc** exits one layer at a time.
- Orbit replaces the initial field display in older workspaces without a mode setting. Press **V** for calibrated phase inspection and select **1×** horizontal spread to read angles. Ring geometry and spark locations are artistic mappings. They do not represent measured directions, tempo or identified musical instruments.
- File input analyzes silently in Desktop. For a live mix, select a shared output or use the VST3 link with one sender per slot. The exporter accepts mono or stereo WAV. It uses software rendering, caps its ring raster at 1200 pixels, and requires an external encoder to make an MP4. For long exports, check free space before starting.
- True peak uses a 4× estimate and loses accuracy near Nyquist. Loudness has no formal certification. The sub-bass fundamental can be a harmonic. Transient and sustained envelopes describe the mixture. The local link can drop observations under high load.

## Reproduce

See the [build and operation guide](../README.md). On Windows, run `Check-SPECTRA.cmd` in the extracted package. For a device check, play a quiet 1 kHz tone through the selected shared output and run `checks\spectra_loopback_probe.exe 1000`. The file-input check below works without live capture.

```bat
"SPECTRA Desktop.exe" --fresh --orbit --file "Samples\Afterlight.wav" --loop
```

Use **Space** to freeze, then resume. Use **Esc** to return and **V** to switch views. On Linux, run CTest under an active X display. Python 3 enables the export test. The independent reference also requires FFmpeg.

[0.5.1 validation](VERIFICATION-0.5.1.md) · [0.5.0 validation](VERIFICATION-0.5.0.md) · [Earlier results](VERIFICATION-HISTORY.md)
