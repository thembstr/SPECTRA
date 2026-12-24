"""Check the actual WAV-to-video command without an encoder or an audio device."""
from pathlib import Path
import math
import struct
import subprocess
import sys
import tempfile
import wave

program = Path(sys.argv[1]).resolve()
samples = Path(__file__).resolve().parents[1] / "Samples"


def export(*args, succeeds=True):
    result = subprocess.run([str(program), *map(str, args)], capture_output=True, timeout=30)
    if (result.returncode == 0) != succeeds:
        raise RuntimeError(result.stderr.decode(errors="replace"))
    return result.stdout


with tempfile.TemporaryDirectory() as folder:
    source = Path(folder) / "Mono 65 Hz.wav"
    with wave.open(str(source), "wb") as f:
        f.setparams((1, 2, 44100, 0, "NONE", "not compressed"))
        f.writeframes(b"".join(struct.pack("<h", int(12000 * math.sin(2 * math.pi * 65 * i / 44100)))
                               for i in range(16537)))
    frame_bytes = 161 * 90 * 3
    blank = samples / "Orbit-Clean.spectra"
    raw = export(source, 161, 90, 60, blank)
    assert len(raw) == frame_bytes * 23
    assert raw[:3] == bytes(3) and raw[:frame_bytes] != raw[-frame_bytes:]
    assert raw == export(source, 161, 90, 60, blank)
    assert raw != export(source, 161, 90, 60, samples / "Orbit-Solar.spectra")
    silent = Path(folder) / "silent.wav"
    with wave.open(str(silent), "wb") as f:
        f.setparams((2, 2, 48000, 0, "NONE", "PCM"))
        f.writeframes(bytes(2 * 48000 * 4))
    portrait = export(silent, 90, 161, 30)
    assert len(portrait) == frame_bytes * 60
    assert not export(source, 7, 90, 80, succeeds=False)
    assert not export(source, 161, 90, 60, samples / "missing.spectra", succeeds=False)
    assert not export(blank, 161, 90, 60, succeeds=False)
print("PASS mono/stereo, fractional frame, portrait, stride, preset, repeatability and invalid input")
