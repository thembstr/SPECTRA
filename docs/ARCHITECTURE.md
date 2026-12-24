# SPECTRA architecture

## Audio path

```mermaid
flowchart TD
  Host["DAW mixer"] --> Tap["Read-only VST3 tap"]
  Host --> Through["Host audio output"]
  Capture["WASAPI, ScreenCaptureKit or audio input"] --> Q["Bounded sample queue"]
  File["Paced audio-file reader"] --> Q
  Tap --> Q
  Q --> Analysis["Analysis worker"]
  Analysis --> Store["Frame and history store"]
  Store --> UI["Local instrument panel"]
  Store --> Send["Optional loopback sender"]
  Send --> Remote["Desktop receiver and panel"]
```

The C++20 core has no JUCE dependency. JUCE supplies the plugin wrapper, application lifecycle, input-device abstraction, file decoding, OpenGL component context, native windows and settings UI. The WASAPI adapter lives behind a Windows-only compilation boundary. On other platforms the desktop can use an input device, audio file or plugin link.

| Area | Source |
| --- | --- |
| FFT, low-frequency and time-domain analysis | `src/core/Analysis.*`, `FFT.h` |
| Loudness, peak, RMS, correlation and VU ballistics | `src/core/Meters.*` |
| Audio-thread queue, worker and frame history | `src/core/Engine.*` |
| Local measurement transport | `src/runtime/Link.*` |
| Workspace persistence, controls and instrument rendering | `src/ui/` |
| Windows capture, file and audio inputs, docking and recovery shortcut | `src/app/` |
| VST3 buses, passthrough, transport and project state | `src/plugin/Processor.cpp` |
| Numerical fixtures, reference comparison, host and integration tests | `tests/` |

## Thread ownership and continuity

The audio producer owns a preallocated single-producer/single-consumer ring with 512 packet slots. Each packet holds at most 256 stereo frames. The producer copies samples, host tempo and position metadata, publishes with a release store and returns. The producer reserves up to the space available at callback entry and publishes the whole batch with one release store. Excess samples increment a drop counter and advance the producer timeline, so the next accepted buffer starts a new measurement segment. The worker estimates the next callback from the previous block size. During active delivery, predictive sleeps are bounded to 0.3–2.5 ms and back off to 4.5 ms if input stops. No locks, allocation, file I/O, drawing, network operation or worker wake-up call occurs in the SPECTRA audio callback.

The analysis worker consumes with acquire semantics. A sample-rate change, source change, explicit reset or gap in sample positions starts a fresh measurement segment. The footer reports dropped input samples. Mono is counted once for loudness and mirrored for paired displays. Stereo spectra combine channel powers, preserving antiphase signals. Double-precision DAW audio stays double throughout passthrough. The measurement copy uses float. Nonfinite data is sanitized only in the analysis copy.

Analysis publishes approximately 60 complete frames per second of audio. A short mutex protects snapshots between the worker and consumers. The audio callback never uses this mutex. The frame store retains recent audio-time-stamped spectral and envelope history. The UI reads all available new rows, even at a lower display frame limit. Missing transport rows appear as gaps. A stopped source clears instantaneous readouts once the freshness timer expires. Integrated results and latched peaks survive an idle source.

### Fast measurements and presentation

Each full hop spans `round(sampleRate / 60)` samples. For higher display rates, the worker divides that interval into two, three or four parts, placing the boundaries at integer sample offsets. Intermediate observations read the current trace buffers, VU, peaks, correlation, onset and bass envelopes. The FFT bins remain at the most recent complete hop. Intermediate reads leave DSP state unchanged and occupy one replaceable slot. If a later observation is already available in the same host buffer, only the newest intermediate snapshot is prepared. All full hops are preserved. An exact-zero FFT window skips the transform and still advances smoothing and holds. The true-peak FIR stops only after its 32-sample tail clears. History, the waterfall, loudness gating, CSV and the offline renderer follow the original sample clock. An input gap starts a new epoch.

`DisplayClock` sleeps against a monotonic deadline and can post at most one pending message. A fresh interval starts at dispatch, so a late UI cannot build a catch-up burst. Windows workers use private high-resolution waitable timers with a standard sleep fallback. No timer-period change affects the rest of the system. The UI clamps animation requests to 15–240 Hz, throttles inactive windows and selectively repaints Scope, Field, Loudness and VU on intermediate observations. Linux Desktop uses a one-shot monotonic timer descriptor in the same event poll as keyboard and window input. If that API is unavailable, the standard sleeping worker takes over. Plugin editors keep the host event integration. Input events, window exposure and host repaints are independent. The footer counts accepted updates. It cannot measure how often the monitor scans out completed frames.

## Measurement methods

| Measurement | Method and interpretation |
| --- | --- |
| Spectrum | Periodic Hann window and coherent-gain compensation on each channel. The radix-2 FFT caches bit permutations, twiddles and the window. Each display column covers a logarithmic frequency interval. With smoothing off, covered-bin peaks preserve narrow tones. With smoothing on, bands average power. Below bin resolution the display interpolates. |
| Dynamics | Exponentially weighted mean squares and cross-products have a 300 ms time constant. Peak meters have immediate attack and 200 ms exponential release. Holds remain for 1.5 s before decaying. Sample clips count frames in which either channel reaches full scale. |
| Loudness | Sample-rate-adjusted K weighting uses a high shelf and RLB high-pass. Stereo sums channel powers. The loudness offset is −0.691. Momentary and short-term windows span 400 ms and 3 s respectively. A 400 ms block is evaluated every 100 ms. Absolute gating at −70 LUFS precedes the relative gate 10 LU below the absolutely gated mean. Integrated loudness uses the stored qualifying block powers, updating at one-second boundaries after startup. |
| True peak | Sample peaks and three fractional phases reconstruct a 4× grid using 32-tap, DC-normalized Blackman-windowed sinc filters. The interpolation delay exists solely in measurement. A latched maximum records reconstructed overs. The estimate has finite passband accuracy near Nyquist. |
| Stereo field | The horizontal coordinate is proportional to (L−R)/2 and vertical to (L+R)/2. Correlation divides the smoothed cross-product by the geometric mean of channel powers. A low-energy guard avoids undefined ratios. |
| Sub-bass | Matched second-order high-pass and low-pass sections isolate roughly 20–200 Hz. The band energy share compares both filtered channels against broadband power. The pitch estimator adds anti-alias filtering and downsamples to roughly 1.6 kHz. A 512-sample Hann FFT plus three-bin log-parabolic interpolation returns a dominant component only for sufficiently concentrated energy. Harmonics and overlapping pitched sounds can make the estimate ambiguous. |
| Onsets | Peak rectification feeds a 1.5 ms attack / 15 ms release envelope and a 90 ms envelope. Positive normalized excess above 1.45 times the slow envelope yields onset strength. A high/low threshold pair and 55 ms refractory period suppress repeat detections. This describes envelope change in a mixed signal. Independent kick and bass measurements require separate mixer inserts. |
| VU | A sine-calibrated full-wave rectifier drives a damped second-order needle. The display projects the measured linear amplitude onto an analog amplitude scale with dB markings. Calibration is in RMS dBFS, with a factory reference of −18. |

The loudness implementation follows the relevant mono/stereo BS.1770 principles. The tests include reference comparisons. Broadcast conformance certification would require a separate conformance program.

### Spectral calculations and detector sensitivity

The window and bit reversal are cached. For stereo, the worker packs left and right as the real and imaginary parts of one complex FFT. For an interior bin k, the channel-averaged power before window normalization is `(|Z[k]|² + |Z[N-k]|²)/4`. The two cross terms cancel. The single-sided DC and Nyquist terms have separate scaling. The same method handles the low-rate 512-point transform. Mono uses one real input for the main transform. Independent real/imaginary arrays and stage-ordered sine and cosine tables make the butterfly loop contiguous. Filter and envelope tails below 1e−25 are cleared at the frame boundary.

The onset detector compares normalized excess to 0.18, 0.38, 0.55 or 0.72, with re-arming at 40% of the selected value. The plotted strength is continuous. The count and time since onset include only accepted crossings. A bright crest may fall below threshold or within the refractory period.

## Rendering and workspace state

A single JUCE OpenGL context composites the native panel and its modules. The software backend shares the paint routines. The waterfall writes new spectral columns into a circular image and paints the chronological range in at most two image draws. Adaptive quality first reduces rendering detail, then lowers the per-view display request budget only after persistent slow UI dispatch. The budget probes upward after stable intervals and never changes the analysis sample clock or exceeds the selected frame limit. A missing graphics context triggers software rendering after a short startup grace period. The private Windows copy of JUCE also checks DXGI factory and output enumeration and dispatches paints when the display supplies no vertical-blank source. If WGL fails to create a context, the viewport update exits before touching its native handle. Sampling, true peak and integrated loudness continue at their original rate. User actions operate on the message thread. The desktop writes workspace XML through a temporary file and an atomic replacement. Plugin state is serialized through the host. Loaders validate IDs, ranges, FFT powers, order and the last visible module.

HUD typography is shared by Desktop, VST3 and the offline Orbit renderer. The Chakra Petch Regular and SemiBold faces are embedded at build time; numeric telemetry keeps the native monospaced face. Chamfered instrument shells, segmented rails and small edge engravings are cached in the existing Surface material maps. Controls retain the same hit areas, signal analysis, meter ranges and frame budget. The hud_preview test captures actual software-rendered Studio, Strip, Phone and Orbit views with illustrative telemetry and no audio output.

The Windows overlay uses display work areas in logical pixels. The click-through control registers a global recovery hotkey before applying the layered-window style. A shortcut conflict leaves the overlay interactive. App restart also restores normal mouse input. The compact layout uses a 132-logical-pixel outer height.

### Inspection and history

The editor keeps 1,440 history rows in sample order. It inserts empty slots for skipped publications and rebuilds the circular spectrogram on demand. A hidden spectrogram incurs no colour conversion. A visible update writes all new columns under one bitmap acquisition. On live frames, the editor invalidates the module region. The header and status area update for input, clock, format or control changes. The source label is polled at five Hz.

A reference is a copy of the current 240 smoothed spectrum values plus FFT size and sample rate. The probe snaps to the exact logarithmic band centre. The delta is current minus saved level in dB. The nearest-note label uses twelve-tone equal temperament and A4 = 440 Hz. At low frequencies the physical FFT resolution can be coarser than the plotted spacing. The cursor label describes a band, while the sub-bass pitch estimator uses its own confidence test.

CSV uses UTF-8-compatible numeric text, a decimal point, chronological sample positions, seconds from the measurement epoch and six fractional digits. Loudness, true peak and RMS use the meter floor of −120 for unavailable or inaudible values. Correlation is dimensionless. Onset is normalized to 0–1. Sustain, low_fast and low_slow are rectified envelope amplitudes. Missing publications leave timestamp gaps. Select Export to snapshot before the save dialog opens. The file contains measurements only.

### Orbit motion and rendering

Orbit is a presentation mode of the Field tile. The eight-module layout, plugin identity, audio callback, metering, history and measured correlation retain their existing behavior. Version 1 workspace XML carries the view selection and the ring controls. Older files that omit the mode open in Orbit. The supplied Scope-and-Field preset explicitly selects the vectorscope.

The presentation code reads a published analysis frame. `OrbitMotion.h` groups the 240 log spectrum levels into 32 peak bands, tracks their attacks and positive changes and samples the resulting smooth envelopes periodically around the ring. The 24 ms L/R trace provides local level, channel balance and relative side energy. The bass envelope, onset strength, high-frequency share and display sensitivity control the pulse and shape. These are mappings for the illustration. Angle does not encode calibrated phase, pitch or source direction.

Sample position controls the update interval. A repeated frame cannot advance the animation. A new stream, seek, rate change or gap over 450 ms resets the state. Silence releases to a static dim ring and the host clears the display after input loss. Low angular orders create the broad wobble. Higher orders mix with the smooth spectral envelope. Every one of 512 angular samples has a positive, bounded radius, two offsets for folded material and one brightness. Wrapping angular interpolation closes the rim at the seam. Compression near the edge preserves space for the highlights.

`Orbit.cpp` uploads these values and a continuous palette in a 512 × 2 RGBA32F texture. The second texture row carries colour plus a precomputed normal factor. A fragment reads two texels with linear filtering, corrects distance to the rim, shades the folded material and limits bloom. Texture size is checked at allocation. The CPU fallback caches polar coordinates and shares the per-sector normal calculation. It reuses the last projection and shaded ring for identical motion envelopes, settings, glow and resolution. The spark paths retain storage while their geometry resets each frame. The star field is generated once per size and the sparks are batched into paths. The centre mark can be disabled. The small tile retains a live numerical correlation reading. The full-window view hides the instruments without changing the saved layout.

`spectra_orbit_render` uses the same C++ analyzer, motion model and CPU rasterizer. It processes each complete analysis hop regardless of output frame rate, pads the final partial hop with zeros, and writes video only. The encoder muxes the source recording separately. Export is synchronous and has no frame skipping. A live viewer can skip publications under load, so the two renderings may differ slightly. The black option produces opaque RGB for additive or screen compositing.

### Oscilloscope and stereo field

Both plots draw the current frame only. Each uses a JUCE vector path with a luminance gradient and a narrow, optional edge on the same geometry. Both the OpenGL compositor and software renderer use these paths. Adaptive rendering skips the outer edge and lowers stroke tessellation accuracy. No offset strands, history textures or blur kernels remain in the two plots.

**Scope.** The worker supplies 384 display samples per channel. The renderer uses monotone cubic Hermite segments through their coordinates. A change in slope sign sets the tangent to zero. Otherwise the slope is the harmonic mean of adjacent slopes. The curve passes through every display sample without new overshoots. Overlay elides a duplicate path when the two arrays are identical. Left, right and mid modes use only the selected waveform for auto range. Split and overlay share one gain.

**Stereo field.** The worker supplies 384 pairs spanning approximately 24 ms. The renderer selects the newest 96, 192 or 384 pairs. Horizontal position is the spread factor times (L−R)/2 and vertical position is (L+R)/2. Factor 1 gives an equal-scale plot. The default factor 2 makes low-level side energy easier to see. The diagonal guides and the left/right labels follow this projection. The display scales both coordinates together when clipping to the disc.

The four smoothing choices use zero prefiltering or four symmetric moving-average passes of length 3, 5 or 9, with reflected ends. Both axes use identical coefficients. A uniform cubic B-spline with repeated endpoint controls is converted to connected cubic Bézier spans. Their first and second derivatives agree at interior joins. The curve stays within the convex hull of the projected controls. It can round brief excursions, especially at the stronger smoothing settings. The XY trace is a visual summary. Correlation, M/S levels, the audio callback and exported measurements use the original analysis.

The direction ring uses the selected time window and 72 angular sectors. Horizontal spread affects the angle. The energy contribution uses the squared radius of the original unsmoothed, unscaled mid/side pair. Adjacent sectors contribute a quarter of their energy for smoothing. A guard suppresses near-silent readings.

**Auto range.** The largest displayed absolute sample targets 86% of scope scale. The maximum smoothed mid/side radius after horizontal spread targets 89% of field scale. Each gain is limited to 0.25×–32×. Larger peaks reduce gain immediately. Gain recovers at 1.65 octaves per second after 180 ms. Display peaks below −70 dBFS hold gain. A half-second gap permits immediate reacquisition. A change to the display projection resets auto range even during Hold.

**Backgrounds.** Each module caches its sky, stars and gradient rim at up to 2× display scale. Cloud noise is calculated at quarter resolution. The glass has a stationary reflection under the grid. Geometry or palette changes invalidate the cache. The Orbit theme and Reactive theme use the same four colour stops as the ring. Warning colours stay independent.

## Capture and local link

WASAPI opens the default multimedia **render** endpoint in shared loopback mode, reads the endpoint mix format and handles PCM, IEEE float and silent packets. It reopens after invalidation or a change of default endpoint. On devices with more than two channels it measures the first pair. The source menu also offers capture devices using JUCE. Audio files are read on a paced worker with no audio output.

The optional link uses four IPv4 loopback UDP slots on ports 39451–39454. Format version, payload length, sender identity and sequence precede the fixed-size measurement snapshot. Receiver and sender must use compatible builds. The receiver checks numeric fields and discards stale or malformed packets. The sender waits on the store and snapshots the newest full hop and preview together, then transmits them in order outside the lock. The sender transmits spectra, decimated display traces and measurement values. Version 1 packets carry complete hops. Version 2 carries optional intermediate snapshots, which older receivers ignore. Rendering remains local. The receiving desktop follows the insert’s FFT, trigger and reset state.

The newest 36,000 qualifying block powers (at least an hour) are retained exactly. Older blocks contribute actual power sums and counts to 12,001 bins at 0.01 LU spacing from −70 to +50 LUFS. The relative threshold uses all qualifying powers. Older blocks in a bin that straddles that threshold are accepted or excluded together using their mean, so very long sessions can differ from a full per-block scan. This bounds gate storage to about 480 kB and updates to one scan per second after startup.

