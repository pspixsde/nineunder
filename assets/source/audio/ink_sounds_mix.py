"""Synthesizes the ink's own sounds and his landing (no samples): audio/sfx/ink_quench_01..03 (molten rock going out
in ink), ink_pull_01..04 (a leg dragged out of it) and land_heavy_01..03 (he comes down off a ledge).

    python ink_sounds_mix.py <output-dir>      (needs numpy, ffmpeg)

Ink is heavier than water: everything sits low, bubbles are slow and fat, and nothing sparkles.
"""
import subprocess
import sys

import numpy as np

SR = 44100
rng = np.random.default_rng(31)


def band(n, lo, hi, slope=2):
    """Noise between lo and hi Hz, RMS 1."""
    f = np.maximum(np.fft.rfftfreq(n, 1 / SR), 1e-3)
    shape = 1 / np.sqrt((1 + (lo / f) ** (2 * slope)) * (1 + (f / hi) ** (2 * slope)))
    x = np.fft.irfft(shape * np.exp(2j * np.pi * rng.random(f.size)), n)
    return x / x.std()


def time(n):
    return np.arange(n) / SR


def tone(n, start, end, bend=1.0):
    """A sine gliding from start to end Hz."""
    k = (np.arange(n) / n) ** bend
    return np.sin(2 * np.pi * np.cumsum(start + (end - start) * k) / SR)


def bubble(mix, at, low, size):
    """A blister swelling and bursting: a short rising tone."""
    n = int(SR * rng.uniform(.05, .11))
    k = np.arange(n) / n
    i = int(at * SR)
    b = tone(n, low, low * rng.uniform(1.7, 2.4), 2) * np.sin(np.pi * k) ** 1.5 * size
    mix[i:i + n] += b[:max(0, len(mix) - i)]


def write(name, mix, loud):
    n = int(.012 * SR)
    mix[-n:] *= np.linspace(1, 0, n)
    window = int(.05 * SR)
    rms = np.sqrt(np.convolve(mix ** 2, np.ones(window) / window, "valid").max())
    mix = np.tanh(mix * 10 ** (loud / 20) / rms * 1.05) / 1.05
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "5", f"{sys.argv[1]}/{name}.ogg"], input=mix.astype(np.float32).tobytes(), check=True)
    print(f"{name}: {len(mix) / SR:.2f} s, peak {20 * np.log10(np.abs(mix).max()):.1f} dB")


for v in range(3):  # the plunge, the hiss choked off as the ink closes over it, then it boils
    n = int(SR * rng.uniform(1.45, 1.65))
    t = time(n)
    gulp = tone(n, 150 - 12 * v, 42, .35) * np.exp(-t / .13) * (1 - np.exp(-t / .006)) * 1.5
    slap = band(n, 180, 900) * np.exp(-t / .045) * .45
    lid = np.exp(-t / .30)  # the hiss loses its top as it goes under
    hiss = (band(n, 2300, 7000) * lid ** 2 * .34 + band(n, 700, 2300) * lid * .30) * (1 - np.exp(-t / .02))
    hiss *= 1 + .5 * np.interp(t, np.linspace(0, t[-1], 60), rng.standard_normal(60))
    mix = gulp + slap + hiss
    for _ in range(15):
        bubble(mix, rng.uniform(.22, 1.3), rng.uniform(85, 210), rng.uniform(.10, .34))
    write(f"ink_quench_0{v + 1}", mix, -13)

for v in range(4):  # suction, then it lets go
    n = int(SR * rng.uniform(.42, .55))
    t = time(n)
    free = rng.uniform(.20, .27)
    drag = band(n, 90, 420) * np.clip(t / free, 0, 1) ** 2 * np.exp(-np.clip(t - free, 0, None) / .03) * .5
    drag *= 1 + .6 * np.sin(2 * np.pi * np.cumsum(18 + 30 * t) / SR)
    pop = np.where(t > free, 1, 0) * np.exp(-np.clip(t - free, 0, None) / .055)
    mix = drag + tone(n, 95, 250 + 25 * v, 1.3) * pop * .9 + band(n, 300, 1300) * pop * .22
    for _ in range(4):
        bubble(mix, rng.uniform(free, t[-1] - .13), rng.uniform(110, 230), rng.uniform(.08, .2))
    write(f"ink_pull_0{v + 1}", mix, -17)

for v in range(3):  # two stone feet and all his weight, a breath apart
    n = int(SR * .75)
    t = time(n)
    mix = np.zeros(n)
    for at, size in ((0.0, 1.0), (rng.uniform(.035, .06), .7)):
        s = np.clip(t - at, 0, None)
        on = t >= at
        mix += on * size * (tone(n, 98 - 6 * v, 38, .4) * np.exp(-s / .11) * 1.3 + band(n, 120, 700) * np.exp(-s / .035) * .6
                            + band(n, 1200, 4200) * np.exp(-s / .018) * .16)
    grit = band(n, 1500, 5200) * np.exp(-t / .20) * .06 * (rng.random(n) < .02).astype(float)
    mix += np.convolve(grit, np.exp(-np.arange(300) / 60), "same") * 5
    write(f"land_heavy_0{v + 1}", mix, -13)
