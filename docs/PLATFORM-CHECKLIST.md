# Desktop and VST3 candidate checklist

Use a checkout of the candidate SHA. Match the Actions run's head SHA to the checkout before taking either package. Both native jobs must finish before release. A skipped or cancelled job provides no platform verification.

## Desktop workflow

- **C** opens Capture setup from Desktop, Phone View or Orbit. Check for signal, silence, hold or missing data, switch sources and choose Fit or a 360, 540, 720 or 1080 logical pixel width. A smaller display limits the canvas. Use **P**, then **O**, then **Esc** twice to get back. This prepares a window for an external recorder. It does not start recording.
- Use **Audio source → Input device** for a named input. A missing or ambiguous saved name stays inactive. Reconnect it and select **Retry**, or choose the default explicitly. The selector uses device names, so recheck after renaming or replacing hardware. **Turn input off** stops capture. Use **Restart / retry** to reopen a file.
- Disable **Desktop window → Restore position and source at startup** and exit normally to omit the path, device, link slot, loop flag and bounds on save. Unreadable or newer settings stay untouched until **Replace settings on exit** is chosen. Use `--fresh --no-input --software --phone --phone-width 360` for a temporary device-free session.
- Run Desktop with `--check-desktop`. It forces a fresh, silent software window, checks the rendered portrait canvas, exercises Orbit and window restoration, then exits with status zero on success. It needs a graphical session.

## Automated release gates

- On an Apple Silicon Mac use `bash packaging/Build-Mac.command`. Record the SDK and compiler from the log. Check CTest, including the real VST3 host and Desktop. The script re-extracts the archive, checks arm64 slices, load paths, ad-hoc signatures, plists and metadata and runs the extracted app and plug-in. Review the archive SHA-256 and REVISION.txt from CI. Ad-hoc signing does not provide notarization.
- On native Windows x64 follow the README presets and run `python packaging/MakeRelease.py build/windows dist/SPECTRA-Windows-x64.zip`. The script verifies x64 headers, imports, hashes, metadata and four silent previews, extracts the ZIP and runs Check-SPECTRA.cmd. The native build also tests the embedded editor. Packages are unsigned.
- Inspect the matching source ZIP. Its git archive comment should equal the run SHA. Check the vendored JUCE hash against CMakeLists.txt and build offline. Keep main and release tags unchanged during evaluation.
- Run the software paint probe with the `spectra_paint_benchmark` target. Values are CPU milliseconds per 350 × 235 tile with illustrative data, in order of scope, field, spectrum and waterfall. They do not measure GPU presentation.

## Physical validation still required

- On Mac check ScreenCaptureKit permission denial, approval, relaunch, system audio, and microphone changes. On Windows check WASAPI endpoint changes and the click-through recovery shortcut.
- Confirm named input removal and retry, a scaled secondary display, mixed-DPI recording geometry and actual recording software.
- Scan in FL Studio, reopen an existing project, check editor resizing, linked Desktop measurements, reported zero latency and a bitwise null test. The included VST3 test host does not substitute for this step.
