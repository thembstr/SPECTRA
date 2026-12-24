# Contributing to SPECTRA

I welcome small fixes, DSP tests, performance measurements and visual ideas. For a bug, include your operating system, DAW or capture source, sample rate, buffer size, display scale and graphics backend. Use a short test signal you can share publicly.

Run the [core checks](README.md#build-on-windows) for a portable change. For a UI or VST3 change, run the full build with CTest and report what you actually tried. If you change rendering, include before and after screenshots from the same audio and describe how you measured performance.

Keep allocation, locks, file access and drawing off the audio callback. Preserve sample-for-sample passthrough. Label artistic mappings and estimates so users can distinguish them from measurements.

Submit a focused pull request against main. Keep credentials, local preferences, build folders and private music out of commits. The project uses the [GNU GPL v3](LICENSE). Third-party notices are in [third_party](third_party/NOTICES.md).

## Packaging

Run `python packaging/MakeSource.py dist/SPECTRA-Source.zip` in a Git checkout to archive the committed tree with the pinned JUCE dependency. The script ignores worktree changes and verifies the dependency hash. Windows and Apple Silicon workflows build and test on their respective platforms.

For maintainers, a push to the original repository's main branch with the exact first line `Release SPECTRA vX.Y.Z` publishes a GitHub prerelease of the Windows ZIP, matching offline source and checksums after the Windows checks succeed. Use the version from CMake. Ordinary pushes and pull requests only build test artifacts. Tags already published are left intact.
