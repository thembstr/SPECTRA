# SPECTRA verification history through 0.4.1

For 0.4.x checks, see [Aurora 0.4.1](testing/aurora-0.4.1.txt) and [Phone view 0.4.0](testing/portrait-0.4.0.txt).

For earlier results see [0.3.1 release checks](testing/sensitivity-0.3.1.txt). The remainder of this document records the historical 0.3.0 release.

The release contains a Windows x64 Desktop executable and VST3 effect. The Windows binaries were cross-compiled with LLVM-MinGW, then exercised in Wine 10 in an isolated x86-64 guest. The Linux binaries were built separately with GCC. FL Studio, native Windows 11, physical audio hardware and macOS were unavailable for this run.

## Results

| Check | Input and observed result |
| --- | --- |
| VST3 audio path | The host loaded the exported plugin factory and negotiated mono and stereo buses, 32-bit and 64-bit samples, and 44.1, 48, 96 and 192 kHz. Six block lengths from 1 to 2,048 samples ran with separate and in-place buffers. All 192 processing calls produced bit-identical output and the plugin reported zero latency. The Windows and Linux modules passed. |
| Windows playback capture | A separate process played a 1,000 Hz sine into a 48 kHz virtual stereo endpoint. The Windows capture probe opened its default render endpoint via WASAPI and found the tone in four successive observations. The strongest logarithmic display band was centered at 1,018.93 Hz. |
| Real desktop display | The Windows executable analyzed the bundled ten-second stereo WAV at playback speed. Windows software-mode and Linux OpenGL captures show the eight live instruments. Two window captures taken one second apart during Hold were byte-identical. Resuming the display changed the captured pixels. The WAV contains synthesized percussion, bass and a stereo harmonic signal. |
| Absolute levels | Stereo 1 kHz sine at −20 dBFS peak measured within 0.08 LU of −20 LUFS for momentary, short-term and integrated loudness at 44.1, 48 and 96 kHz. The channel RMS target was −23.0103 dBFS. The true mono loudness target was −23.01 LUFS. |
| Loudness and estimated true peak | For the same six-second PCM fixture, SPECTRA measured **−10.209 LUFS integrated** and **+0.850 dBTP**. FFmpeg's EBU R128 filter reported **−10.2 LUFS** and **+0.9 dBTP**. Absolute and relative gate cases and a dedicated intersample-over signal also passed. |
| Spectrum and stereo | A narrow tone survived polarity inversion at all five FFT sizes. The tests covered identical channels, opposite polarity, mid/side cancellation and independent seeded noise. A 60 Hz tone was identified within 1 Hz. Broadband noise suppressed the bass pitch readout. |
| Time-domain behavior | Six generated percussion hits produced six accepted onsets and a displayed density of 2 per second. A 120 BPM transport produced a 62.5 ms scope window at the 1/32-note setting. Silence, nonfinite input and sample clip latching passed. |
| Queue and local transport | Irregular-sized double-precision input survived the tap and sample-rate changes reset the measurement history. Independent sender and receiver processes exchanged a known test frame through a local IPv4 socket on both platforms. The receiver verified a loudness value and a stereo trace sample. |
| Plugin link with the editor closed | A host recalled the plugin’s send slot, fed 60 Hz stereo with inverted right-channel polarity, and an independent process using the desktop receiver checked the measured frequency, RMS and phase. Both platforms passed. On Linux the receiver reported 60.04 Hz and correlation −1.00. |
| Workspace state | Saved layouts and appearance settings round-tripped, invalid ranges and malformed order were repaired, and unsupported state formats were rejected. Windows and Linux tests passed. |
| Windows plugin hosting | An independent Win32 host created and connected the VST3 controller, opened its editor as a child window, dispatched window messages and detached the editor successfully. Windows pluginval passed at strictness 5 with GUI checks enabled. |
| Linux integration | All **15 CTest cases passed**. Tracktion pluginval passed at **strictness 10** with GUI tests enabled, including opening the editor during processing. The unchanged portable core previously passed its nine sanitizer cases in 0.1.0. |

The Windows guest captured [Studio](images/Windows-Studio.png) and [Strip](images/Windows-Strip.png) while the application analyzed the bundled WAV. The [default-launch window](images/SystemOutput.png) also displayed the 1 kHz signal on the system playback endpoint. The playback-endpoint test and the two file-input window captures completed successfully.

The Linux [CTest output](testing/ctest-linux.txt), [pluginval output](testing/pluginval-linux.txt) and [Windows run record](testing/windows-x64.txt) are included. The 0.3.0 Studio, Strip and comparison images were native Linux captures with Mesa software OpenGL. The same GLSL source is compiled into both Windows applications. The Windows guest exercised the software fallback.

### Plasma and surface checks

The native GL run compiled the Gaussian and striation shader. Driver instrumentation observed indexed draws with the excitation texture active on Mesa llvmpipe (LLVM 19.1.7). The comparison shows the 0.2.0 and 0.3.0 desktop applications analyzing the same repeating stereo PCM file. A five-second native window recording used the bundled stereo music fixture. The [132-pixel compact capture](images/Compact.png) shows all eight instruments.

Two 100 Hz stereo WAV fixtures produced a vertical line at correlation +1.00 for identical channels and a horizontal line at −1.00 for opposite polarity. The latter triggered the mono-risk alert. Both images used the Cybernetic finish and the OpenGL path.

![Stereo field with identical channels on the left and inverted right channel on the right](images/Phase-extremes.png)

The rendering regression checks channel placement, light outside the centreline, audio-time decay, source changes and independent effects controls. Pixel tests check that the strand envelope is bounded, changes with audio position, freezes on a held position and adds no light to silence. Additional assertions check the faceplate cut, shoulder lighting, finish switch and migration of older workspaces. Physical GPU frame-time measurement remains outstanding.

## Reproduce the checks

- From a command prompt in the extracted Windows package, run `Check-SPECTRA.cmd`. This checks the shipped VST3 module as well as DSP, persistence and local measurement transport.
- To check the physical playback route separately, play a sustained 1 kHz tone on the default Windows output at a comfortable level and run `checks\spectra_loopback_probe.exe 1000`. The probe listens for up to 20 seconds and prints the measured frequency-band center and left-channel RMS.
- To reproduce the full automated suite from source, use the CMake instructions in the README. Install Python and FFmpeg for the independent meter comparison. The cross-process IPC test uses Python. The source archive includes the fixture generator.
- To reproduce the screenshot input, run `"SPECTRA Desktop.exe" --fresh --studio --file "%CD%\Samples\Phase-Study.wav" --loop` from the extracted Windows folder. Use `--strip` for the overlay, or add `--software` to match the captured renderer.

## Known limits and outstanding checks

- **Native host and hardware acceptance.** FL Studio scanning, project recall, driver-specific loopback, physical GPU performance at 60 FPS, mixed-DPI monitors, the global click-through recovery shortcut and overnight stability still need testing on a Windows 11 workstation. The shipped files are unsigned. The Visual Studio preset and Windows CI recipe are included. The distributed release was built with LLVM-MinGW.
- **Windows audio routing.** System capture follows the default shared playback endpoint. For FL Studio on a dedicated ASIO route, send a plugin link from the mixer insert. Sources with more than two channels use the first pair. An input device can be selected separately. One active sender per link slot is supported.
- **Bass and transient interpretation.** The sub-bass estimate describes a dominant periodic component. Simultaneous bass notes, harmonics and a swept kick can shift the estimate. The fast and slow traces describe a mixed signal. Independent instrument measurements require separate mixer inserts.
- **Metering limits.** True peak is a 4× finite-filter estimate. Accuracy decreases close to Nyquist. The loudness implementation and reference checks cover mono and stereo. Formal BS.1770 compliance certification and immersive or surround layouts are outside this release.
- **Display and performance.** Compact panels omit secondary readouts at small sizes. When a display or UDP receiver falls behind it can miss frames. A sample-queue overflow starts a new continuous measurement segment and reports the dropped samples in the footer. Numerical work runs separately from the renderer. End-to-end CPU usage and sustained 60 FPS in FL Studio remain unmeasured.
- **Additional platforms.** A native Linux build was exercised for development. The code has a portable input path for macOS. No macOS executable or macOS system-audio adapter is supplied.
