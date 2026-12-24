# SPECTRA

**An open-source audio visualizer hobby project created by [@thembstr](https://github.com/thembstr).**

I wanted to see a kick push through a mix, watch the stereo field move and check loudness without losing my place in the DAW. SPECTRA puts those views in a strip below the mixer. Press **O** and the same audio drives a full-window plasma ring.

C++20 · JUCE · OpenGL · Desktop + VST3 · GPL-3.0 · v0.7.1

[Downloads](https://github.com/thembstr/SPECTRA/releases) · [Windows setup](#install-and-listen-on-windows) · [Apple Silicon](#build-on-apple-silicon) · [Build from source](#build-on-windows) · [Test results](docs/VERIFICATION.md) · [Contribute](CONTRIBUTING.md)

A stereo analysis instrument for Windows 11 x64 and Apple Silicon Macs (macOS 13 or later build target). The Desktop app starts as a bottom-edge strip. Windows captures the default playback device through WASAPI. On Mac, System output uses ScreenCaptureKit when permitted. The VST3 analyzes whichever FL Studio mixer channel hosts it. Both use the same eight instruments and display engine.

![SPECTRA 0.7.0 analyzing Afterlight in Studio](docs/images/Studio-0.7.0.png)

[Desktop strip](#desktop-strip) · [Lagoon in portrait](docs/images/Phone-Lagoon.png) · [Solar with vectorscope](docs/images/Strip-Solar.png) · [Release checks](docs/VERIFICATION.md)

## Live response

- **Settings → Performance → Frame limit** sets the display ceiling. A new workspace starts at **120 fps**. Use 60 for a busy mix, 144 or 165 for a high-refresh monitor, or 240 for the fastest updates. Existing presets keep their saved limit.
- **Settings → Appearance → Orbit palette** applies Ion, Lagoon, Solar, Silver or Acid across the Orbit and Reactive themes. Select **Sky and glass → Off** for a flat instrument surface.
- **Hz live** counts fresh measurements accepted by the UI. The adjacent **fps max** sets the ceiling for scheduled animation. The display, audio block size, DAW and graphics hardware can all reduce the rate. Adaptive quality and frame pacing trim visual work under load, then backs off the display request rate if dispatch remains slow. It recovers toward your selected ceiling when stable. Hold and silence reduce wakeups automatically.
- For a fast VST3 link, set the desired limit in **both** the plugin and Desktop. A 128-sample block at 48 kHz spans 2.67 ms. A 512-sample block spans 10.67 ms, so a fast display will receive measurements in batches. Use the smallest audio buffer your session can sustain without dropouts.
- Orbit, the scope, stereo field, peak bars and VU can use intermediate readings up to 240 times per second of audio. FFT and history still run at roughly 60 Hz. [How the clocks work](docs/PERFORMANCE.md)

![Lagoon palette on the live Orbit stage](docs/images/Orbit-Lagoon.png)

## Open Orbit

On Windows, extract the ZIP and double-click **Open-Orbit.cmd**. Play music through the selected source. Right-click the ring to select another input. For a quick test without a live device, choose **Audio source → Open audio file** and select `Samples/Afterlight.wav`. File analysis in Desktop is silent. The video exporter includes the audio.

| Action | How |
| --- | --- |
| Fill the window with Orbit | Press **O** or double-click the Orbit tile. Desktop temporarily expands into a landscape window. The VST3 uses the current editor size. |
| Return to the meters | Press **Esc**, **O** or double-click the expanded ring. |
| Switch to the phase plot | Press **V** or right-click the tile and select **Switch to vectorscope**. Press **V** again to return. |
| Record vertically | In Desktop press **P** then **O**. **Esc** once restores the portrait meters. Press it again for desktop view. |
| Tune the movement | Scroll over the ring in desktop view for 3 dB steps. Right-click the expanded ring for wobble depth, bass pulse, treble ripples, colour, ribbon texture, sparks, background and centre mark. **Space** freezes the display. |

Orbit gives bass and transients room to push the ring outward. Mid and high frequencies shape smaller folds. Stereo balance and side energy change its shape. The result is artistic. Read the correlation meter below it, or switch to the vectorscope to check phase. All Orbit controls affect only the display.

Use **Settings → Workspace presets → Load workspace** for the included looks. `Samples/Orbit-Clean.spectra` gives you a thin blue-green ring on black with an open centre for compositing. `Samples/Orbit-Solar.spectra` uses warmer highlights and stronger motion. The default Ion palette runs from cyan through violet to pink. You can also choose Silver or Acid. Use **Save workspace** to reuse changes in the exporter.

[Portrait capture](docs/images/Orbit-Phone-0.6.0.png) · [Clean](docs/images/Orbit-Clean.png) · [Solar](docs/images/Orbit-Solar.png) · [Another frame from Afterlight](docs/images/Orbit-Detail-0.6.0.png)

## Export a music video

On Windows, drag a WAV onto **Render-Orbit.cmd**. It writes a 1280 × 720, 60 fps MP4 beside the WAV. The script requires an FFmpeg build with libx264 and AAC available on PATH. FFmpeg is separate and optional for the live app. For portrait output and a saved workspace, open Command Prompt in the extracted directory and run

```bat
Render-Orbit.cmd "Samples\Afterlight.wav" portrait "Samples\Orbit-Clean.spectra"
```

The command-line renderer takes a mono or stereo WAV, width, height, integer fps from 1 to 60 and an optional workspace. It emits packed BGR24 on stdout. In the locally built macOS package or a Linux build, run the following from a directory containing the executable and WAV. Change both pairs of dimensions together for portrait video. On Linux, JUCE needs a display even for export.

```sh
./spectra_orbit_render song.wav 1280 720 60 | ffmpeg -n -f rawvideo -pixel_format bgr24 -video_size 1280x720 -framerate 60 -i pipe:0 -i song.wav -map 0:v -map 1:a -c:v libx264 -crf 15 -pix_fmt yuv420p -c:a aac -b:a 256k -shortest -movflags +faststart song-Orbit.mp4
```

Use an ordinary PCM WAV between 8 and 384 kHz. Do not redirect video over an existing recording. In Windows PowerShell use the packaged script for the binary pipe. The offline renderer follows the WAV sample clock. It can take longer than the music to export.

## Studio

Choose **Strip → Studio grid** to see all eight modules. Double-click a plot to focus it. Press **Esc** to return.

### Inspect amplitude and phase

Open **Settings → Workspace presets → Load workspace** and choose `Samples/Scope-and-Field.spectra` for the two-instrument layout. Open `Samples/Phase-Study.wav` from the source selector, or play music through the selected input.

![Oscilloscope and Stereo Field in 0.5.1](docs/images/Traces-0.5.1.png)

- Right-click the **Oscilloscope** and open **Channels**. Overlay draws cyan for left and violet for right, combining identical channels into one trace. Split separates the two vertically. Left only, Right only and Mid only each draw one waveform. Mid is the average of both channels, so opposite signals cancel.
- Right-click **Stereo Field** to set **Horizontal spread**, **Curve smoothing** or **Trace duration**. Defaults are 2×, Smooth and 12 ms. Use 1× to read angles with equal axis scaling. Use Minimal and 24 ms for the most temporal detail. A 6 ms window reduces overlap for busy material. The display settings do not alter the signal, correlation or M/S meters.
- These controls also appear under **Settings → Analysis**. In Phone view, press **P** or **Esc** to access the regular workspace, adjust the plot and press **P** again.

Double-click **Spectrum**, press **R** on a passage you like, then move over the graph during the next passage. Amber is the saved curve. The cursor shows the measured band, its nearest note name and the current difference from the reference. **Space** freezes the view for close inspection. **Esc** returns to the workspace.

[Release validation and known limitations](docs/VERIFICATION.md) · [Technical architecture](docs/ARCHITECTURE.md) · [Benchmarks](docs/PERFORMANCE.md)

## Install and listen on Windows

The [GitHub Releases page](https://github.com/thembstr/SPECTRA/releases) hosts unsigned preview builds. Choose the ZIP ending in **Windows-x64.zip** for the application or the versioned **Source.zip** for the full offline source including JUCE. GitHub's automatic source archives fetch JUCE during configuration.

1. Extract the Windows ZIP. Run **SPECTRA Desktop.exe** and play audio through your default Windows output. Choose **Strip → Studio grid** for the full instrument.
2. To install the plugin, copy the **entire SPECTRA.vst3 folder** to `C:\Program Files\Common Files\VST3\`. In FL Studio, open **Options → File settings → Manage plugins**, enable **Verify plugins**, then run **Find installed plugins**.
3. Open the Mixer, choose the Master insert, and load **SPECTRA** in an effect slot after the processing you want to measure. To inspect an individual kick or bass instead, use a slot on that insert.
4. For an overlay fed directly by FL Studio, open the plugin’s **Mixer input → Send to desktop / A**. In Desktop, open the source button and choose **Plugin measurements → Link A**. This routing also works when the DAW uses an exclusive ASIO output. Run one sender per slot.
5. To check the instrument without an audio device, select **Open audio file** from the source button. WAV and AIFF analysis runs at playback speed with no output monitoring.

The package includes an original 15-second electronic study, `Samples/Afterlight.wav`, and a 10-second stereo test recording, `Samples/Phase-Study.wav`. Open it with **Open audio file** to see all eight instruments before choosing a mixer insert. Run `Check-SPECTRA.cmd` from a terminal in the extracted folder to repeat the signal, workspace, link and VST3 checks.

The plugin declares zero latency. Its processing callback reads the input buffers and leaves the host’s samples intact. The desktop input capture opens no playback stream.

## Capture setup and startup recovery

Press **C** in Desktop, Phone View or Orbit to check the signal, switch inputs and choose a portrait size. **P** opens the canvas. Use **Audio source → Input device** to remember an exact input, or **Turn input off** to stop capture. Run `--check-desktop` for a silent launch and window test. See the [candidate checklist](docs/PLATFORM-CHECKLIST.md) for settings recovery, limitations and package checks.

## Mac setup and recording

Build the native arm64 package with the instructions below. This release includes macOS source only. Open **SPECTRA Desktop.app**. If you want system or DAW audio, click the source button and choose **System output (screen/audio permission)**. macOS may ask to allow SPECTRA under **System Settings → Privacy & Security → Screen & System Audio Recording**; reopen the app if prompted. SPECTRA analyzes the system audio but does not save recordings or process display images. You can select **Open audio file** instead without system capture permission, or feed measurements from a SPECTRA VST3 insert through Link A.

For the VST3, copy the entire **SPECTRA.vst3** bundle to `~/Library/Audio/Plug-Ins/VST3/` (create the folder if needed), then rescan plug-ins in your DAW. An ad-hoc-signed local build is not a notarized distribution. This release does not require Rosetta in its arm64 build.

1. Play audio and set gain, theme, timebase, and bloom in the usual workspace. The Phone view uses those settings.
2. Choose **Settings → Phone view (9:16)** or press **P** with SPECTRA focused. The borderless portrait window hides its controls and puts the oscilloscope, spectrum, stereo field, loudness and spectrogram in a recording layout. You can drag the top area to reposition it. **Esc** or **P** restores your previous layout and window placement.
3. Press **Shift–Command–5** and choose **Record Selected Portion**, then align the selection to the portrait window. On macOS Tahoe 26 or later you can also choose **Record Selected Window**. The captured resolution depends on your display. To record clean DAW audio, use [OBS’s macOS Audio Capture source](https://obsproject.com/kb/macos-desktop-audio-capture-guide) alongside the SPECTRA window, or lay your exported track under the screen recording afterward. For a 1080 × 1920 output in OBS, set both the base and output canvas sizes to 1080 × 1920 and fit the portrait window to the canvas.

[Apple’s screen recording guide](https://support.apple.com/en-au/102618)

## Build on Apple Silicon

Use a Git checkout or the 0.7.1 or newer offline source ZIP on macOS. The 0.7.0 Windows-packaged source ZIP has Windows line endings in the shell script. To repair that copy run `perl -pi -e 's/\r$//' packaging/Build-Mac.command` from the project directory.

Run the following in the unpacked source on an Apple Silicon Mac with a current Xcode or Command Line Tools installation and CMake 3.22 or newer:

```sh
bash packaging/Build-Mac.command
```

The script builds arm64 Desktop and VST3, runs the native test suite, checks the binary architecture and bundles both products in `dist/SPECTRA-0.7.1-macOS-arm64.zip`. It does not install developer tools, add a plug-in to your DAW, or change macOS privacy permissions.

## Operate the workspace

All display controls are shared by the desktop and VST3 editor. Hosts can reserve shortcuts. Click the panel first or use its menus.

| Action | Control |
| --- | --- |
| Switch Desktop to a recording canvas | **Settings → Phone view (9:16)** or **P**. Press **Esc** to restore the regular workspace. |
| Freeze or resume the display | **Hold** or **Space** with the panel focused. Measurement continues during a hold. |
| Move or resize a module | Drag its heading onto another module. Drag its right divider to share space with its neighbor. In Column mode, use the bottom divider. |
| Show or hide individual modules | **Settings → Modules**. At least one instrument stays visible. |
| Change the horizontal, vertical or two-row layout | Click the current layout in the header. The desktop window redocks to fit the new layout. |
| Move the desktop strip | Drag the empty header area. **Settings → Desktop window → Dock on monitor** selects a specific display. |
| Get a smaller strip | **Desktop window → Compact bottom strip**. The window can also be resized from its outside edge. |
| Pin, frame or make the background translucent | **Desktop window**. Transparency selects software compositing so the instrument traces can stay opaque. |
| Click through the overlay on Windows | **Desktop window → Click-through**. **Ctrl+Alt+F10** restores interaction from another application. Click-through starts off each launch. |
| Inspect one module | Right-click and select **Enlarge**. Double-clicking Orbit opens the uncluttered ring view. Left and right arrows cycle the visible instruments in workspace order. Choose **Back**, **Esc** or double-click again to restore the layout. |
| Compare spectra | **Capture ref** or **R** captures the displayed spectrum. Repeat to clear. A sample rate or FFT size change clears the reference. It lasts for the editor session. |
| Read a frequency | Point at Spectrum for Hz, note and level. On Spectrogram the cursor reads age, Hz and dB from retained raw band data. |
| Tune analysis | **Settings → Analysis**. FFT, trigger and onset detection for a plugin link follow the sending insert. |
| Control transient sensitivity | Choose **Analysis → Onset detection**. Try Sensitive for soft percussion, Balanced for mixes, Classic for the previous 0.55 threshold or Strong attacks only for dense material. |
| Set a loudness reference | **Analysis → Loudness target** offers −9, −12, −14, −16, −18 and −23 LUFS. Enlarge Loudness to see 24 seconds of momentary and short-term readings and the integrated offset. |
| Export measurements | **Settings → Export recent measurements to CSV** snapshots up to the latest 24 seconds when you select the command. Hold the desired passage first to export from a paused display. |
| Adjust the oscilloscope or stereo field | The mouse wheel sets a fixed gain for that plot from 0.25× to 32×. Press **G** to restore automatic range for both. Each instrument also has an **Auto range** switch and **Fixed display gain** menu in Analysis. |
| Save a named workspace | **Settings → Workspace presets → Save workspace**. The same `.spectra` file can be opened in either application. |
| Keep a DAW project’s settings | Save the FL Studio project. Each plugin instance serializes its own workspace and send slot. |
| Restore the desktop | Normal exit saves settings. **Desktop window → Restore position and source at startup** controls position and audio-source recall. |
| Reset LUFS, clip count and holds | **Settings → Reset measurements** on the source instance. |

Older workspaces with custom fixed gains keep them. The old 2× scope and 4× field defaults switch to automatic range. New presets save the two switches independently. Use fixed gain when comparing absolute waveform size across passages.

[Quiet stereo tone](docs/images/Quiet-0.5.1.png) · [Stereo field](docs/images/Field-0.5.1.png) · [Phone view](docs/images/Phone-0.6.0.png) · [Previous 0.5.1 desktop under Wine](docs/images/Windows-0.5.1.png)

## Read the instruments

| Instrument | Measurements and controls |
| --- | --- |
| Spectrum | Log-frequency amplitude from 20 Hz to the lower of Nyquist and 20 kHz. Select 1,024–16,384 FFT samples, octave smoothing, attack, release, peak holds and labels. |
| Oscilloscope | Channel selection, gain, timebase and rising-zero trigger. Each displayed channel uses a shape-preserving curve through the measured points. A DAW that supplies tempo and PPQ can lock a 1/32-note view to its transport. |
| Orbit / Stereo field | Orbit is the default visual mode. **V** switches to the phase view. Rotated Lissajous plot with one continuous cubic curve and graduated rings. Vertical is mid, horizontal is side. The optional outer ring shows relative energy by direction. A negative correlation below −0.25 at an audible measurement level lights the mono-risk indicator. Larger panels also show M/S levels. |
| Loudness | Momentary, short-term and integrated LUFS, per-channel peak bars, peak holds, true peak, and, with enough height, RMS and crest. The amber **TP OVER** and **CLIP** flags latch until reset. |
| Spectrogram | A scrolling log-frequency map with 3–24 s history, selectable row count and floor. Earlier time is on the left. |
| Analog VU | A damped, full-wave-rectified needle referenced to RMS sine level. Calibration, scale range and the digital sample-peak overlay are adjustable. |
| Sub-bass | Energy distribution from 20–200 Hz, an estimated dominant frequency with nearest note and cents when stable, LF correlation and the LF share of broadband energy. The pale fast-envelope and violet sustained-envelope traces appear with sufficient panel height. They help inspect overlapping kick and bass energy in the mix. |
| Transients | In Ion, pink and violet show onset strength. Cyan shows the slower amplitude envelope. Density uses the preceding three seconds. The bottom-right figure gives time since the most recent accepted onset. |

**Orbit**, **Laboratory**, **Analog**, **Void** and **Reactive** set the palette and effect defaults. Each glow, trace highlight, onset pulse, bass illumination, high-frequency detail and stereo-width response has an independent off setting. Performance controls select the frame limit, OpenGL and adaptive rendering.

## Build on Windows

Install Visual Studio 2022 with **Desktop development with C++**, a Windows 10/11 SDK and CMake 3.22 or newer. From the unpacked source directory run the following in a Developer PowerShell.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-release
ctest --preset windows-release
```

The Desktop executable is in `build/windows/SpectraDesktop_artefacts/Release/`. The complete VST3 bundle is in `build/windows/SpectraPlugin_artefacts/Release/VST3/`. A Git checkout fetches JUCE 7.0.12 with the VST3 headers on first configure. The offline source ZIP includes the archive. CMake checks its SHA-256 before extraction. Windows builds apply a display-driver fallback to a private copy of JUCE. A local JUCE checkout can be supplied with `-DSPECTRA_JUCE_DIR=...`.

After building the Release targets, `python packaging/MakeRelease.py build/windows SPECTRA-Windows-x64.zip` packages the app, plugin, renderer, diagnostics and bundled WAV files.

The portable DSP requires only a C++20 compiler and CMake.

```sh
cmake -S . -B build/core -DSPECTRA_CORE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

On Debian, a full desktop build uses a C++ compiler, CMake, make or Ninja, pkg-config, and development headers for ALSA, FreeType, OpenGL, X11, Xext, Xrandr, Xcursor, Xrender, Xinerama and Xcomposite. For a Linux GUI or host test, run with an X display. Python and FFmpeg enable the optional reference-meter comparison. See [architecture](docs/ARCHITECTURE.md) and [verification](docs/VERIFICATION.md) for algorithms, test coverage, and platform limits.

## Aurora spectrum

**Settings → Analysis → Spectrum → Visual style** switches between **Aurora** and the simpler **Precision** display. Aurora adds a luminous edge and frequency-colored curtains below the spectrum. A marker and readout show the strongest plotted band in larger layouts. The edge still follows the measured dBFS curve, and the frequency axis, smoothing, meters and audio signal are untouched. Shine follows the audio clock and freezes with **Hold**.

## Trace and surface controls

Under **Settings → Appearance**, **Trace highlights** adjusts the colour along each line. **Trace bloom** adjusts a narrow edge on the same path and also affects the spectrum. **Sky and glass** controls background depth and reflections. Earlier presets keep their finish and channel layout. The renderer ignores their old trail setting and maps filament intensity to highlights.

## Desktop strip

![All eight instruments in the desktop strip](docs/images/Strip-0.7.0.png)

## Reproduce a signal

```sh
python tests/make_fixture.py Bench-Loop.wav
```

Open the file from the source menu. Desktop also accepts `--file "path/to/file.wav"`, `--loop`, `--link 1` through `--link 4`, `--studio`, `--strip`, `--column`, `--theme Analog`, `--fps 144`, `--orbit`, `--phone`, and `--software`. Use `--fresh` for a session with factory settings and no preference writeback. Window geometry uses JUCE logical pixels.

### References

- [Image-Line’s plugin installation guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm)
- [Microsoft’s WASAPI loopback documentation](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording)
- [ITU-R BS.1770-5](https://www.itu.int/rec/R-REC-BS.1770/en)
- [MiniMeters](https://minimeters.app/) provided a functional reference for the desktop-strip workflow. SPECTRA uses original application code and interface artwork. The HUD uses the open-source Chakra Petch font, bundled under SIL OFL 1.1.

SPECTRA is distributed under GPL-3.0. Dependency notices are in `third_party/`.

