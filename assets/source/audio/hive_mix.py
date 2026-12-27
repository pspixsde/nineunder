"""Builds the swarmer and nest sounds audio/sfx/{swarmer_*,nest_*,loop_swarm}.ogg, all of it synthesised here:
no recordings, no paid generation.

Usage (repo root; needs numpy, scipy and ffmpeg on PATH):
  python assets/source/audio/hive_mix.py assets/audio/sfx

Three things make them all: wings (a buzz with the harmonics of a beating plate), shell (clicks: short noise rung
through a few high modes) and slime (blips whose pitch rises as a bubble closes, over smacking low noise).
"""
import subprocess, sys
import numpy as np
from scipy.signal import butter, sosfilt

SR = 44100
out = sys.argv[1]
rng = np.random.default_rng(41)


def secs(s): return int(s * SR)
def band(x, lo, hi, order=2): return sosfilt(butter(order, [lo, hi], "band", fs=SR, output="sos"), x)
def low(x, f, order=2): return sosfilt(butter(order, f, "low", fs=SR, output="sos"), x)
def noise(n): return rng.standard_normal(n)
def norm(x): return x / (np.abs(x).max() + 1e-9)


def put(mix, x, at, gain=1.0):
    i = secs(at)
    x = x[:max(0, len(mix) - i)]
    mix[i:i + len(x)] += x * gain


def finish(mix, loud_db, name):
    mix = np.tanh(1.2 * norm(mix))
    fade = min(secs(0.06), len(mix) // 3)
    mix[-fade:] *= np.linspace(1, 0, fade) ** 2
    mix[:32] *= np.linspace(0, 1, 32)
    w = secs(0.05)
    loud = max(np.sqrt((mix[i:i + w] ** 2).mean()) for i in range(0, max(1, len(mix) - w), w // 2))
    write(mix * (10 ** (loud_db / 20) / loud), name)


def write(mix, name):
    peak = np.abs(mix).max()
    mix = mix * min(1.0, 10 ** (-1 / 20) / peak)
    print(f"{name}: {len(mix) / SR:.2f}s peak {20 * np.log10(np.abs(mix).max()):.1f} dB")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "5", f"{out}/{name}.ogg"], input=mix.astype(np.float32).tobytes(), check=True)


def wings(pitch, rough=0.25):
    """A buzz at `pitch` (Hz per sample): every other beat a little weaker, air rushing with each."""
    phase = np.cumsum(pitch) / SR
    x = sum(np.sin(2 * np.pi * (k * phase + 0.13 * k * k)) * a for k, a in
            ((0.5, .22), (1, 1.0), (2, .85), (3, .62), (4, .42), (5, .34), (6, .2), (7, .16), (9, .1), (11, .06)))
    beat = 0.5 + 0.5 * np.sin(2 * np.pi * phase)
    return x + rough * 6 * band(noise(len(x)), 900, 5200) * beat ** 3


def click(size=1.0, ring=0.006):
    n = secs(0.05)
    t = np.arange(n) / SR
    x = band(noise(n), 1500, 9000) * np.exp(-t / 0.0012) * 2
    for f in (1900, 3100, 4700, 6900):
        x += np.sin(2 * np.pi * f / size * rng.uniform(.94, 1.06) * t + rng.uniform(0, 6)) * np.exp(-t / (ring * rng.uniform(.6, 1.3))) * .5
    return x


def blip(f, length=0.05, rise=1.8):
    """One bubble."""
    n = secs(length)
    t = np.arange(n) / n
    return np.sin(2 * np.pi * np.cumsum(f * (1 + (rise - 1) * t ** 2)) / SR) * np.sin(np.pi * t ** 0.5) ** 2


def slime(length, count, lo, hi, smack=0.8):
    n = secs(length)
    t = np.arange(n) / SR
    x = np.zeros(n)
    for _ in range(count):
        put(x, blip(np.exp(rng.uniform(np.log(lo), np.log(hi))), rng.uniform(.015, .06), rng.uniform(1.3, 2.6)),
            rng.beta(1.2, 2.5) * length * .9, rng.uniform(.2, 1))
    wet = band(noise(n), 250, 2600) * np.clip(low(noise(n), 40) * 14, 0, 1) * np.exp(-t / (length * .45))
    return norm(x) + smack * norm(wet)


def thud(f0, f1, length, tail):
    n = secs(length)
    t = np.arange(n) / SR
    return np.sin(2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-t / .03)) / SR) * np.exp(-t / tail)


def groan(length, f0, f1, rough):
    """Something large tightens: a low saw through a throat that is no throat."""
    n = secs(length)
    t = np.arange(n) / n
    pitch = f0 + (f1 - f0) * t + 3 * low(noise(n), 6) * 30
    phase = np.cumsum(pitch) / SR
    saw = 2 * (phase % 1) - 1 + rough * low(noise(n), 900)
    x = band(saw, 90, 260) + .7 * band(saw, 420, 700) + .35 * band(saw, 1100, 1500)
    return norm(x) * np.sin(np.pi * t ** .6) ** .8


for v in range(3):
    name = f"_{v + 1:02d}"

    # The warning: its jaws click faster and faster while the wings strain.
    x = np.zeros(secs(.46))
    t = np.arange(len(x)) / SR
    put(x, norm(wings(128 + 9 * v + 95 * (t / .46) ** 1.6)) * np.clip(t / .3, .12, 1) * (t < .43), 0, .42)
    at, gap = .02, .085
    while at < .40:
        put(x, norm(click(1.15 - .06 * v)), at, .55 + at)
        at += gap
        gap *= .80
    finish(x, -17, "swarmer_rear" + name)

    # It throws itself forward and past.
    x = np.zeros(secs(.42))
    t = np.arange(len(x)) / SR
    env = np.clip(t / .07, 0, 1) * np.exp(-np.clip(t - .1, 0, None) / .11)
    x += norm(wings(205 + 14 * v - 95 * np.clip(t / .3, 0, 1) ** 1.3, .5)) * env
    x += .55 * norm(band(noise(len(x)), 500, 2400)) * env ** 1.5
    finish(x, -19, "swarmer_dart" + name)

    # Two jaws meet in him.
    x = np.zeros(secs(.28))
    put(x, norm(click(1.5, .009)), 0, 1.0)
    put(x, norm(click(1.3, .007)), .011 + .002 * v, .8)
    put(x, thud(210, 95, .12, .03), .002, .7)
    put(x, slime(.22, 7, 500, 1900), .015, .5)
    finish(x, -15, "swarmer_bite" + name)

    # Shell cracks, the wings sputter out.
    x = np.zeros(secs(.72))
    for k in range(6):
        put(x, norm(click(1.6 - .1 * k, .010)), .004 + .013 * k * rng.uniform(.6, 1.4), 1.0 - .12 * k)
    n = secs(.6)
    t = np.arange(n) / n
    stutter = np.clip(np.sin(2 * np.pi * (9 * t + 13 * t ** 2)) * 3 + 1.2 - 1.6 * t, 0, 1)
    put(x, norm(wings(170 - 112 * t ** .7 + 6 * v, .45)) * low(stutter, 120) * (1 - t) ** 1.2, .03, .7)
    put(x, slime(.35, 9, 350, 1500), .02, .55)
    finish(x, -15, "swarmer_death" + name)

    # It hits the ground and its legs rattle.
    x = np.zeros(secs(.5))
    put(x, thud(150, 62, .25, .045), 0, 1.0)
    put(x, norm(low(noise(secs(.12)), 1600) * np.exp(-np.arange(secs(.12)) / SR / .018)), 0, .7)
    for k in range(5):
        put(x, norm(click(1.4, .005)), .05 + .055 * k * rng.uniform(.8, 1.2), .30 * .8 ** k)
    finish(x, -18, "swarmer_land" + name)

    # A hole lets go of one: a suck, a pop, and its wings start.
    x = np.zeros(secs(.62))
    n = secs(.3)
    t = np.arange(n) / n
    put(x, norm(band(noise(n), 300, 1500) * np.clip(low(noise(n), 55) * 16, 0, 1)) * t ** 1.5, 0, .6)
    put(x, slime(.32, 12, 260, 1300, .5), .04, .6)
    put(x, blip(170 + 25 * v, .075, 2.8), .285, 1.0)
    put(x, norm(click(1.9, .004)), .33, .3)
    n = secs(.3)
    t = np.arange(n) / n
    put(x, norm(wings(70 + 85 * t ** .6)) * t ** .6 * (1 - t) ** .5, .32, .45)
    finish(x, -18, "swarmer_emerge" + name)

for v in range(2):
    name = f"_{v + 1:02d}"

    # The nest tightens, holds, and every hole tears open (the clip tears at 0.34 s).
    x = np.zeros(secs(2.0))
    put(x, groan(1.5, 46 + 4 * v, 78, .7), 0, .9)
    put(x, slime(.5, 14, 160, 700, 1.0), .0, .5)
    put(x, thud(120, 44, .5, .14), .33, 1.0)
    for k in range(16):
        put(x, blip(rng.uniform(110, 330), rng.uniform(.05, .09), 2.6), .32 + .24 * rng.beta(1, 2), rng.uniform(.3, .7))
    put(x, slime(1.2, 40, 220, 1500, .9), .34, .75)
    n = secs(1.4)
    t = np.arange(n) / n
    put(x, sum(norm(wings(88 + 9 * k + 55 * t ** .8 + 4 * np.sin(9 * t + k), .3)) for k in range(4)) / 4 * t ** 1.3 * (1 - t) ** .4, .55, .8)
    finish(x, -14, "nest_wake" + name)

    x = np.zeros(secs(.62))
    put(x, thud(135, 52 + 5 * v, .4, .085), 0, 1.0)
    put(x, slime(.42, 16, 200, 1100, 1.3), 0, .85)
    put(x, groan(.5, 74, 52, .6), .05, .35)
    finish(x, -16, "nest_hit" + name)

    # It bursts: a hollow boom, everything in it comes out, and drops for a while.
    x = np.zeros(secs(2.9))
    put(x, thud(110, 34, 1.1, .32), 0, 1.0)
    n = secs(.5)
    t = np.arange(n) / SR
    put(x, norm(low(noise(n), 2600)) * np.exp(-t / .07), 0, .9)
    put(x, norm(band(noise(n), 700, 4200)) * np.exp(-t / .05), .012, .5)
    put(x, slime(1.1, 60, 130, 1200, 1.4), .015, 1.0)
    put(x, groan(1.6, 70, 30, .8), .12, .5)
    for k in range(26):
        put(x, blip(rng.uniform(260, 1400), rng.uniform(.02, .05), 2.0), .7 + 2.0 * rng.beta(1, 1.6), rng.uniform(.06, .22))
    finish(x, -12, "nest_burst" + name)

# The bed under a flying swarm: twelve pairs of wings, some near, some passing. Everything in it repeats exactly.
SECONDS = 7
n = secs(SECONDS)
t = np.arange(n) / n
bed = np.zeros(n)
for k in range(12):
    base = round(rng.uniform(98, 168) * SECONDS / 2) * 2 / SECONDS  # whole double beats in the loop
    wander = sum(rng.uniform(2, 7) * np.sin(2 * np.pi * (h * t + rng.uniform())) for h in (1, 2, 3, 5))
    near = np.clip(sum(rng.uniform(.2, .6) * np.sin(2 * np.pi * (h * t + rng.uniform())) for h in (1, 2, 4, 7)) + .45, .05, None) ** 1.6
    bed += norm(wings(base + wander, .18)) * near
spectrum = np.fft.rfft(bed)
f = np.fft.rfftfreq(n, 1 / SR)
spectrum *= (f / (f + 90)) * 1 / np.sqrt(1 + (f / 3400) ** 4) * (1 + .8 * np.exp(-((f - 620) / 260) ** 2))
bed = np.fft.irfft(spectrum, n)
bed = np.tanh(1.1 * bed / (3 * bed.std()))
write(bed * 10 ** (-20 / 20) / bed.std(), "loop_swarm")
print("seam", abs(bed[0] - bed[-1]).round(3), "typical step", np.abs(np.diff(bed)).mean().round(3))
