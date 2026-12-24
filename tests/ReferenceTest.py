"""Cross-check an independent loudness/true-peak implementation on the same PCM."""
import math
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile


def reference_pcm(rate):
    """Six seconds of non-musical stereo test data at stepped noise levels."""
    rng = random.Random(219)
    pcm = bytearray()
    for level in (0, 5200, 160, 9700, 3100, 0):
        for _ in range(rate):
            pcm.extend(struct.pack("<hh", rng.randint(-level, level), rng.randint(-level, level)))
    # Two adjacent equal values in a silent region create an intersample peak.
    struct.pack_into("<hhhh", pcm, 4 * (rate // 2), 24000, 0, 24000, 0)
    return pcm


with tempfile.TemporaryDirectory() as folder:
    rate = 48000
    raw = pathlib.Path(folder) / "reference.pcm"
    raw.write_bytes(reference_pcm(rate))
    out = subprocess.run([sys.argv[1], str(raw), str(rate)], text=True, capture_output=True, check=True)
    measured_i, measured_tp, speed = map(float, out.stdout.split())
    ff = subprocess.run([sys.argv[2], "-hide_banner", "-nostats", "-f", "s16le",
                         "-ar", str(rate), "-ac", "2", "-i", str(raw), "-af",
                         "ebur128=peak=true", "-f", "null", "-"], text=True, capture_output=True, check=True)
    summary = ff.stderr.split("Summary:")[-1]
    reference_i = float(re.search(r"I:\s*([-\d.]+)\s*LUFS", summary)[1])
    reference_tp = float(re.search(r"Peak:\s*([-\d.]+)\s*dBFS", summary)[1])
    print(f"SPECTRA I {measured_i:.3f} LUFS / max TP {measured_tp:.3f} dBTP")
    print(f"FFmpeg I {reference_i:.1f} LUFS / max TP {reference_tp:.1f} dBTP")
    print(f"Analysis throughput {speed:.1f} x real time")
    if (not all(map(math.isfinite, (measured_i, measured_tp, reference_i, reference_tp)))
            or abs(measured_i - reference_i) > 0.15 or abs(measured_tp - reference_tp) > 0.50):
        sys.exit("Reference mismatch")

