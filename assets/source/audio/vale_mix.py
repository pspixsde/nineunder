"""Synthesizes the sound of Sun-Glint Vale, for the two cutscenes at Arena I's gate. No samples.

    python vale_mix.py <output-dir> [preview.png]      (needs numpy, ffmpeg)

amb/loop_vale.ogg   a mild wind in long grass, a few small birds far off, and under it a warm chord nobody could
                    point at. 24 s, closes on itself.
amb/vale_fade.ogg   the vale going: the chord sinks and sours, the wind is drawn away, what stands behind it comes up
                    from below; it lands 6.4 s in, and rings out. 12 s, the last of it silence.
"""
import subprocess
import sys

import numpy as np

SR = 44100
rng = np.random.default_rng(23)


def noise(n, shape):
    """Periodic noise with spectrum shape(f), RMS 1."""
    f = np.maximum(np.fft.rfftfreq(n, 1 / SR), 1e-3)
    x = np.fft.irfft(shape(f) * np.exp(2j * np.pi * rng.random(f.size)), n)
    return x / x.std()


def band(lo, hi, slope=2):
    return lambda f: 1 / np.sqrt((1 + (lo / f) ** (2 * slope)) * (1 + (f / hi) ** (2 * slope)))


def slow(n, hi):
    return noise(n, lambda f: (f < hi) * (f > .04) * 1.0)


def room(n, seconds, dark):
    """A long, dark tail, different left and right."""
    m = int(seconds * SR)
    t = np.arange(m) / SR
    out = []
    for _ in range(2):
        x = np.zeros(n)
        x[:m] = noise(m, band(200, dark, 1)) * np.exp(-t * 6.9 / seconds) * np.minimum(t / .02, 1)
        out.append(x / np.sqrt((x ** 2).sum()))
    return np.array(out)


def convolve(x, h):  # circular: a loop's tail runs into its own start
    n = h.shape[1]
    return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, axis=1), n)


def bird(f0, sweep, wobble, rate, length):
    k = np.arange(int(length * SR)) / SR
    p = k / length
    f = f0 * (1 + sweep * np.sin(np.pi * p) + wobble * np.sin(2 * np.pi * rate * k))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.sin(np.pi * p) ** 1.5


def save(name, mix, level):
    mix = mix * 10 ** (level / 20) / np.sqrt((mix ** 2).mean())
    mix = np.tanh(mix * 1.1) / 1.1
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "f32le", "-ar", str(SR), "-ac", "2", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "5", f"{sys.argv[1]}/{name}.ogg"], input=mix.T.astype(np.float32).tobytes(), check=True)
    print(f"{name}: peak {20 * np.log10(np.abs(mix).max()):.1f} dB, seam step {np.abs(mix[:, 0] - mix[:, -1]).max():.4f}, "
          f"typical step {np.abs(np.diff(mix)).mean():.4f}")
    return mix


def loop():
    n = SR * 24
    t = np.arange(n) / SR
    gust = .75 + .25 * slow(n, .22)
    wind = np.array([noise(n, band(140, 520, 1)) * gust * .55 + noise(n, band(2200, 6500, 1.5)) * np.clip(gust + .15 * slow(n, .6), .1, None) ** 2 * .07
                     for _ in range(2)])
    chord = np.zeros((2, n))
    for f, a in ((146.83, 1.0), (220.0, .8), (293.66, .6), (369.99, .42), (440.0, .30), (659.26, .12)):  # D, open and high
        for ch in range(2):
            for cents in (-4, 3):
                w = round(f * 2 ** (cents * (1 + ch * .6) / 1200) * 24) / 24  # whole periods in the loop
                chord[ch] += a * np.sin(2 * np.pi * w * t + rng.uniform(0, 6.3)) * (1 + .35 * np.sin(2 * np.pi * rng.integers(1, 5) / 24 * t + rng.uniform(0, 6.3)))
    chord /= chord.std()
    birds = np.zeros((2, n))
    for at, pan, kind in ((1.6, .25, 0), (2.5, .25, 0), (6.2, .8, 1), (9.8, .35, 2), (13.1, .7, 0), (14.0, .7, 0), (17.7, .2, 1), (20.6, .6, 2)):
        s = int(at * SR)
        notes = {0: [(0, bird(3100, .22, .02, 28, .16)), (.21, bird(3500, -.16, .02, 28, .13)), (.38, bird(3900, .10, .03, 30, .20))],
                 1: [(i * .115, bird(4300 - 90 * i, -.12, .0, 1, .075)) for i in range(7)],
                 2: [(0, bird(2500, .10, .01, 16, .34)), (.42, bird(2900, -.20, .02, 18, .42))]}[kind]
        for off, x in notes:
            i = (s + int(off * SR) + np.arange(x.size)) % n
            birds[0, i] += x * np.cos(pan * np.pi / 2)
            birds[1, i] += x * np.sin(pan * np.pi / 2)
    wet = convolve(birds.mean(0), room(n, 2.2, 5000))
    birds = .35 * birds + .9 * wet / wet.std() * birds.std()
    return wind * .34 + chord * .15 + birds * 1.5


def fade():
    n, land = SR * 12, 6.4
    t = np.arange(n) / SR
    p = np.clip(t / land, 0, 1)
    after = np.where(t > land, np.exp(-(t - land) / .9), 0.0)
    chord = np.zeros((2, n))
    for i, (f, a) in enumerate(((146.83, 1.0), (220.0, .8), (293.66, .6), (369.99, .5), (440.0, .35))):
        for ch in range(2):
            bend = 2 ** (-(p ** 2.2) * (5 + 2.3 * i + ch * .4) / 12)  # each its own way down: it sours as it sinks
            x = np.sin(2 * np.pi * np.cumsum(f * bend) / SR + rng.uniform(0, 6.3))
            chord[ch] += a * x * (1 + .25 * np.sin(2 * np.pi * (3 + 5 * p) * t + i))
    chord *= np.minimum(t / 1.2, 1) * (1 - p) ** .6
    lift = p ** 2.4 * (t <= land) + after * .8
    air = np.array([noise(n, band(900, 5200, 1)) * (.10 + .9 * p ** 3) * (t <= land) * np.minimum((land - np.minimum(t, land)) / .10, 1) for _ in range(2)])
    low = np.array([noise(n, band(34, 95)) for _ in range(2)]) * lift
    sub = np.sin(2 * np.pi * np.cumsum(33 + 26 * np.exp(-np.clip(t - land, 0, None) / .10)) / SR) * np.where(t > land, np.exp(-(t - land) / .75), 0)
    sub *= np.clip((t - land) / .006, 0, 1)
    dry = chord * .16 + air * .17 + low * .55 + sub * 1.5
    h = room(n * 2, 3.2, 1600)
    wet = np.fft.irfft(np.fft.rfft(dry.mean(0), n * 2) * np.fft.rfft(h, axis=1), n * 2)[:, :n]
    out = dry + .55 * wet * dry.std() / wet.std()
    return out * np.minimum(t / .05, 1) * np.clip((11.2 - t) / 1.6, 0, 1)


a = save("loop_vale", loop(), -28)
b = save("vale_fade", fade(), -19)
if len(sys.argv) > 2:  # what it looks like: level and spectrum over time
    from PIL import Image
    rows = []
    for x in (a.mean(0), b.mean(0)):
        w = np.lib.stride_tricks.sliding_window_view(x, 4096)[::len(x) // 1000][:980] * np.hanning(4096)
        s = 20 * np.log10(np.abs(np.fft.rfft(w, axis=1)) + 1e-6)
        y = np.geomspace(2, 1800, 260).astype(int)
        rows.append(np.clip((s[:, y].T[::-1] + 50) * 2.6, 0, 255).astype("u1"))
    Image.fromarray(np.vstack(rows)).save(sys.argv[2])
