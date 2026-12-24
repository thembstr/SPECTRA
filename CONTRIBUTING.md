# Contributing to SPECTRA

I welcome small fixes, DSP tests, performance measurements and visual ideas. For a bug, include your operating system, DAW or capture source, sample rate, buffer size, display scale and graphics backend. Use a short test signal you can share publicly.

Run the [core checks](README.md#build-on-windows) for a portable change. For a UI or VST3 change, run the full build with CTest and report what you actually tried. If you change rendering, include before and after screenshots from the same audio and describe how you measured performance.

Keep allocation, locks, file access and drawing off the audio callback. Preserve sample-for-sample passthrough. Label artistic mappings and estimates so users can distinguish them from measurements.

Submit a focused pull request against main. Keep credentials, local preferences, build folders and private music out of commits. The project uses the [GNU GPL v3](LICENSE). Third-party notices are in [third_party](third_party/NOTICES.md).
