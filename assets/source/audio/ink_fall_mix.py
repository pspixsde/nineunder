"""Synthesizes audio/amb/loop_ink_fall.ogg: the ink fall behind Arena I's gate. No samples.

    python ink_fall_mix.py <output-dir>      (needs numpy, ffmpeg)

A deep roar (noise falling off steeply above 90 Hz) that heaves slowly, with thick gulps in it.
No hiss: it should sound heavier than water. Every layer is made with the FFT, so the 14 s loop
closes on itself without a seam.
"""
import subprocess
import sys

import numpy as np

SR = 44100
N = SR * 14
rng = np.random.default_rng(9)
freq = np.fft.rfftfreq(N, 1 / SR)


def noise(shape):
    """Periodic noise with spectrum shape(f), RMS 1."""
    s = shape(np.maximum(freq, 1e-3)) * np.exp(2j * np.pi * rng.random(freq.size))
    x = np.fft.irfft(s, N)
    return x / x.std()


def band(lo, hi, slope=2):
    return lambda f: 1 / np.sqrt((1 + (lo / f) ** (2 * slope)) * (1 + (f / hi) ** (2 * slope)))


def slow(hi):
    return noise(lambda f: (f < hi) * (f > .05) * 1.0)


def side():
    roar = noise(band(32, 90)) * (1 + .22 * slow(.35))
    body = noise(band(120, 420, 1.5)) * (1 + .35 * slow(.8)) * .42
    slap = noise(band(500, 1500, 2)) * np.clip(slow(2.2) - .3, 0, None) * .10
    return roar + body + slap


t = np.arange(N) / SR
gulps = np.zeros(N)
for _ in range(34):  # a mass of it folding under: a falling tone in a short swell
    length = rng.uniform(.18, .5)
    n = int(length * SR)
    k = np.arange(n) / n
    pitch = rng.uniform(70, 150) * (1.35 - .75 * k)
    tone = np.sin(2 * np.pi * np.cumsum(pitch) / SR) * np.sin(np.pi * k) ** 2 * rng.uniform(.25, .9)
    at = (rng.integers(N) + np.arange(n)) % N
    gulps[at] += tone
mix = side() + 1.3 * gulps  # mono: it stands at one place in the world
mix *= 10 ** (-20 / 20) / mix.std()
mix = np.tanh(mix * 1.1) / 1.1
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                "-c:a", "libvorbis", "-q:a", "5", f"{sys.argv[1]}/loop_ink_fall.ogg"], input=mix.astype(np.float32).tobytes(), check=True)
print(f"peak {20 * np.log10(np.abs(mix).max()):.1f} dB, seam step {abs(mix[0] - mix[-1]):.4f}, typical step {np.abs(np.diff(mix)).mean():.4f}")
