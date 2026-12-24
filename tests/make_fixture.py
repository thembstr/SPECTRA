"""Create a deterministic stereo audio fixture for listening and visual regression tests."""
import argparse
import array
import math
import random
import sys
import wave


def write_loop(path, rate=48000, seconds=12):
    rng = random.Random(219)
    pi = math.pi
    pcm = array.array("h")
    chords = ((220, 261.63, 329.63, 392), (174.61, 220, 261.63, 329.63),
              (196, 246.94, 293.66, 369.99), (164.81, 196, 246.94, 293.66))
    prev_noise = 0.0
    for i in range(round(seconds * rate)):
        t = i / rate
        beat = t / 0.5
        phase = t % 0.5
        sub = (55, 43.65, 49, 41.20)[int(beat / 4) % 4]
        chord = chords[int(beat / 4) % 4]
        kick_phase = 2 * pi * (49 * phase + 66 * .045 * (1 - math.exp(-phase / .045)))
        kick = .54 * math.exp(-phase / .09) * math.sin(kick_phase)
        bass = .30 * (1 - math.exp(-phase / .045)) * math.sin(2 * pi * sub * t)
        snare_phase = (t + .5) % 1
        noise = rng.uniform(-1, 1)
        hat = (noise - prev_noise) * math.exp(-(t % .125) / .024) * .11
        snare = .34 * math.exp(-snare_phase / .083) * noise
        prev_noise = noise
        for c in range(2):
            detune = 1 + .0015 * c
            pad = sum(.08 * math.sin(2 * pi * h * detune * t + c * k * .62)
                      + .014 * math.sin(2 * pi * h * 3 * detune * t)
                      for k, h in enumerate(chord))
            synth = .045 * math.sin(2 * pi * chord[int(beat * 4 + c) % 4] * 4 * t)
            envelope = .68 + .32 * math.cos(2 * pi * phase)
            sample = kick + bass + snare + hat * (1 - .22 * c) + pad * envelope + synth
            pcm.append(round(32767 * math.tanh(sample * 1.45) * .93))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(path, "wb") as out:
        out.setparams((2, 2, rate, len(pcm) // 2, "NONE", "PCM"))
        out.writeframes(pcm.tobytes())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("path")
    parser.add_argument("--seconds", type=float, default=12)
    args = parser.parse_args()
    write_loop(args.path, seconds=args.seconds)

