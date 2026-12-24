# SPECTRA 0.6.0 software rendering

These measurements use the native Release WAV renderer on a shared x86-64 Linux host. Each run analyzed the included two-second Quiet-Stereo WAV, generated 120 frames at the requested 60 fps timeline and wrote the BGR pixels to the null device. The times include startup, DSP, drawing and output. They exclude video compression, other instruments, window presentation and GPU rendering.

| Output size | Median wall time per frame, 3 runs |
| --- | ---: |
| 240 × 170 | 2.11 ms |
| 540 × 960 | 13.80 ms |
| 1280 × 720 | 19.97 ms |

The 720p software result exceeded a 16.67 ms frame budget. The live app can reduce its raster and spark count when the UI falls behind. Keep OpenGL enabled for the live stage where available. Software performance can improve by reducing the window size or selecting a lower frame limit. An offline export always generates every frame.

[Individual runs](testing/orbit-software-0.6.0.txt) · [Previous oscilloscope and vectorscope measurements](PERFORMANCE-0.5.1.md)
