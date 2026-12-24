"""Cross-check an independent loudness/true-peak implementation on the same PCM."""
import pathlib
import re
import subprocess
import sys
import tempfile
import wave
from make_fixture import write_loop

with tempfile.TemporaryDirectory() as folder:
    wav = pathlib.Path(folder) / "Bench-Loop.wav"
    raw = wav.with_suffix(".pcm")
    write_loop(str(wav), seconds=6)
    with wave.open(str(wav)) as reader:
        raw.write_bytes(reader.readframes(reader.getnframes()))
    out = subprocess.run([sys.argv[1], str(raw), "48000"], text=True, capture_output=True, check=True)
    measured_i, measured_tp, speed = map(float, out.stdout.split())
    ff = subprocess.run([sys.argv[2], "-hide_banner", "-nostats", "-i", str(wav), "-af",
                         "ebur128=peak=true", "-f", "null", "-"], text=True, capture_output=True, check=True)
    summary = ff.stderr.split("Summary:")[-1]
    reference_i = float(re.search(r"I:\s*([-\d.]+)\s*LUFS", summary)[1])
    reference_tp = float(re.search(r"Peak:\s*([-\d.]+)\s*dBFS", summary)[1])
    print(f"SPECTRA I {measured_i:.3f} LUFS / max TP {measured_tp:.3f} dBTP")
    print(f"FFmpeg I {reference_i:.1f} LUFS / max TP {reference_tp:.1f} dBTP")
    print(f"Analysis throughput {speed:.1f} x real time")
    if abs(measured_i-reference_i) > 0.15 or abs(measured_tp-reference_tp) > 0.50:
        sys.exit("Reference mismatch")

