# Orbit studio

This interface candidate builds on [Telemetry HUD](https://github.com/thembstr/SPECTRA/commit/cbb58aed5e83a6abd23edb1c18bd3bb25803bd50). It keeps the embedded [Chakra Petch fonts and SIL Open Font License](../third_party/Chakra-Petch-OFL.txt).

![Orbit studio with numeric example data](images/interface/01-Studio.png)

## Controls

- **Strip → Orbit studio** brings the ring into the middle of the workstation. Drag side headings to swap instruments. Resize stacked pairs at their bottom edge and the lower pair at their shared vertical edge. The center stays anchored. **Studio grid** restores the two-row layout. Existing workspaces without the new preferences retain that grid and the previous ribbon mapping.
- **Orbit** or **O** opens the stage. Press **Esc** to return. **Settings → Orbit settings → Stereo ribbons** lets channel width open the two folds and stereo balance change their relative reach. This is an artistic representation. Use **V** and the correlation readout for phase inspection.
- **Reduce Orbit motion** fixes the angle, suppresses sparks and the onset pulse, and reduces radial deformation. It still responds to level. **Space** freezes all plots. **Settings → High contrast** brightens labels and traces and strengthens the grid and panel edges.
- The eight-instrument Orbit layout needs at least 940 × 420 panel pixels. Smaller panels or hidden modules fall back to the flexible grid. When even the grid or strip cannot fit, **View** and the arrow keys cycle one instrument at a time. Resizing the window restores the layout without changing the saved order or visibility.
- Desktop starts in Strip. Press **P** for the 9:16 canvas, then **O** for portrait Orbit alone. Press **Esc** to step back through these views. The normal controls stay out of the recording.

## Captures

The comparison uses the existing [numeric fixture](../tests/HudPreview.cpp) and real JUCE Panel software painting. These are silent, illustrative measurements. The final column shows the actual Linux Desktop executable waiting on an idle plugin link. No external recording or playback device was used.

| View | Telemetry | Candidate | Desktop window |
| --- | --- | --- | --- |
| Studio | [Before](images/interface/before/01-Studio.png) | [1440 × 620](images/interface/01-Studio.png) | [1440 × 542](images/interface/desktop/studio.png) |
| Strip | [Before](images/interface/before/02-Desktop-strip.png) | [1588 × 191](images/interface/02-Desktop-strip.png) | [1588 × 191](images/interface/desktop/strip.png) |
| Phone | [Before](images/interface/before/03-Phone.png) | [540 × 960](images/interface/03-Phone.png) | [549 × 976](images/interface/desktop/phone.png) |
| Orbit | [Before](images/interface/before/04-Orbit.png) | [1280 × 720](images/interface/04-Orbit.png) | [1288 × 728](images/interface/desktop/orbit.png) |

[Settings](images/interface/desktop/settings-click.png) · [Smallest Desktop window](images/interface/desktop/resize-245.png) · [Portrait stage](images/interface/desktop/phone-orbit.png)

## Regression checks

Linux x86-64, GCC 14.2, Release, JUCE 7.0.12, Xvfb, software rendering. The [CTest log](testing/interface/ctest.txt) includes the actual VST3 null test, link delivery, Orbit export, persistence and render checks. The host verifies zero reported latency and 192 bit-for-bit processing calls across float and double, mono and stereo, in-place and separate buffers. Pixel tests cover 720 radial scans, held frames, reduced rotation, stereo ribbons, compact navigation and geometry. [Desktop smoke results](testing/interface/desktop.txt) use the standalone executable with an idle link, keyboard input, mouse clicks and real window resizing.

Run the normal full build, then CTest on an X display with a window manager. Run the optional Linux smoke test as described in [DesktopSmoke.py](../tests/DesktopSmoke.py). The [benchmark](../tests/HudBenchmark.cpp) has separate Linux Ninja build instructions. For a comparison, compile the same benchmark against the earlier UI and the same JUCE build.

Only shared UI, tests and documentation change. Integrations should review shared Panel refresh logic, Workspace serialization, Instrument history colour keys, and Orbit renderer changes. There are no edits to the analysis engine, processor, platform files, workflows or packaging. Hardware OpenGL, physical displays, system audio permissions, native macOS interaction and FL Studio were not tested here.

## Software paint cost

Median message-thread CPU milliseconds per full software snapshot, including image allocation, with 12 warmups and 120 changing numeric frames in each view. One sequential run per revision on the same two-vCPU cloud guest, at 1× scale with adaptive effects and OpenGL off. [Baseline](testing/interface/before.txt) and [candidate](testing/interface/after.txt) also report mean, p95 and wall time. These figures measure CPU rendering cost only. They exclude native compositing and audio processing.

| View | Telemetry | Candidate |
| --- | ---: | ---: |
| Studio | 12.728 | 18.110 |
| Strip | 5.336 | 5.140 |
| Phone | 6.256 | 8.249 |
| Orbit | 15.133 | 14.350 |

The larger Studio and Phone rings cost more to rasterize. Studio exceeded a 16.7 ms full-frame budget at the measured size. The original grid remains available for lighter sessions. Neither GPU throughput nor sustained screen frame rate can be inferred from these snapshots.
