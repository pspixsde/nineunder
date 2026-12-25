"""Builds the sounds of the Wardens' chain snare, audio/sfx/snare_{draw,whirl,catch,strain,break,fall} (.ogg), from
recordings already in the repo: no new ones, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/snare_mix.py assets/source/audio/kenney assets/audio/sfx

  A chain is many small knocks of iron, pitched and timed at random; what tells the sounds apart is how they crowd.
  snare_draw    it runs off his hip through the fist: knocks that come faster and faster, then one tug; 0.55 s, -17 dB
  snare_whirl   one turn over his head: a gust that swells and is gone, the links singing in it; 0.42 s, -17 dB
  snare_catch   it takes Scoriath: a punch, three balls landing one after another, the links slapping round; 0.8 s, -11 dB
  snare_strain  he throws himself against it: iron groaning (slow, detuned plates) and one hard tick; 0.5 s, -16 dB
  snare_break   it goes to pieces: a crack over a sub drop, then links flying and landing for a second; 1.3 s, -11 dB
  snare_fall    it misses, or its thrower drops it: a heap of chain on stone; 0.9 s, -15 dB

Sources: Kenney Impact Sounds (CC0); the gust and the sub drops are synthesised here.
"""
import subprocess
import sys

import numpy as np

SR = 44100
impact, out = f"{sys.argv[1]}/impact-sounds/Audio", sys.argv[2]
rng = np.random.default_rng(31)


def ffmpeg(args, data=None):
    return subprocess.run(["ffmpeg", "-nostdin", "-y", "-loglevel", "error", *args] if data is None else ["ffmpeg", "-y", "-loglevel", "error", *args], input=data, capture_output=True, check=True).stdout


def load(name):
    x = np.frombuffer(ffmpeg(["-i", f"{impact}/{name}.ogg", "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"]), np.float32).copy()
    x = x[np.nonzero(np.abs(x) > 1e-3)[0][0]:]
    return x / np.abs(x).max()


def pitched(x, rate):
    return np.interp(np.arange(0, len(x) - 1, rate), np.arange(len(x)), x)


def filt(x, af):
    raw = ["-f", "f32le", "-ar", str(SR), "-ac", "1"]
    return np.frombuffer(ffmpeg([*raw, "-i", "-", "-af", af, *raw, "-"], x.astype(np.float32).tobytes()), np.float32).copy()[:len(x)]


def layer(length, *parts):
    mix = np.zeros(int(length * SR))
    for x, start, gain in parts:
        a = int(start * SR)
        x = x[:max(0, len(mix) - a)]
        mix[a:a + len(x)] += x * gain
    return mix


def finish(mix, loud_db, name):
    mix = np.tanh(mix / np.abs(mix).max() * 1.25)
    fade = int(min(.12, len(mix) / SR * .3) * SR)
    mix[-fade:] *= np.linspace(1, 0, fade)
    w = int(.05 * SR)
    loud = max(np.sqrt((mix[i:i + w] ** 2).mean()) for i in range(0, len(mix) - w, w // 2))
    mix = mix * 10 ** (loud_db / 20) / loud
    mix *= min(1, 10 ** (-1 / 20) / np.abs(mix).max())
    ffmpeg(["-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-", "-c:a", "libvorbis", "-q:a", "6", f"{out}/{name}.ogg"], mix.astype(np.float32).tobytes())
    print(f"{name}: {len(mix) / SR:.2f} s, loudest 50 ms {loud_db} dB, peak {20 * np.log10(np.abs(mix).max()):.1f} dB")


LINKS = [load(f"impactMetal_light_{i:03d}") for i in range(5)] + [load(f"impactPlate_light_{i:03d}") for i in range(5)]
HEAVY = [load(f"impactMetal_heavy_{i:03d}") for i in range(5)]
PLATES = [load(f"impactPlate_heavy_{i:03d}") for i in range(5)]
PUNCH = load("impactPunch_heavy_002")


def link(low=.85, high=1.5, short=.09):
    x = pitched(LINKS[rng.integers(len(LINKS))], rng.uniform(low, high))
    return x * np.exp(-np.arange(len(x)) / SR / short)


def chain(times, loud, **k):
    """A knock at each of `times`, as loud as loud(t) says, give or take."""
    return [(link(**k), t, loud(t) * rng.uniform(.45, 1)) for t in times]


def drop(length, start, end, decay):
    t = np.arange(int(length * SR)) / SR
    return np.sin(2 * np.pi * np.cumsum(end + (start - end) * np.exp(-t * 9)) / SR) * np.exp(-t * decay)


def gust(length, peak, low, high):
    t = np.arange(int(length * SR)) / SR
    air = np.exp(-((t - peak) / (length * .19)) ** 2)
    x = rng.standard_normal(len(t))
    a, b = filt(x, f"bandpass=f={low}:t=h:w={low}"), filt(x, f"bandpass=f={high}:t=h:w={high}")
    return (a / np.abs(a).max() + .5 * b / np.abs(b).max() * air) * air


u = np.sort(rng.random(26)) ** .55 * .43
finish(layer(.55, *chain(u, lambda t: .25 + 1.2 * t), (pitched(HEAVY[1], 1.25), .44, .9)), -17, "snare_draw")

finish(layer(.42, (gust(.42, .20, 260, 900), 0, 1.0), *chain(np.linspace(.08, .32, 11) + rng.uniform(-.008, .008, 11), lambda t: .22 * np.exp(-((t - .2) / .08) ** 2), low=1.2, high=1.9, short=.05)), -17, "snare_whirl")

round_him = np.sort(rng.random(30)) * .36 + .02
finish(layer(.8, (pitched(PUNCH, .8), 0, 1.0), (drop(.4, 110, 45, 8), 0, .7), (pitched(HEAVY[0], .8), .0, .8), (pitched(HEAVY[2], .72), .085, .75), (pitched(HEAVY[3], .66), .17, .85),
             (pitched(PLATES[1], .7), .172, .4), *chain(round_him, lambda t: .55 * np.exp(-t * 2.2))), -11, "snare_catch")

groan = layer(.5, *[(pitched(PLATES[i], r) * np.minimum(1, np.arange(len(pitched(PLATES[i], r))) / SR / .05), t, .6) for i, r, t in ((0, .42, 0), (3, .47, .03), (2, .39, .08))])
finish(layer(.5, (groan, 0, 1.0), (pitched(HEAVY[4], .95), .07, .55), *chain(rng.uniform(.02, .3, 9), lambda t: .4)), -16, "snare_strain")

flying = np.sort(rng.random(20) ** 1.8) * .3
landing = .34 + np.sort(rng.random(46) ** 1.3) * .85
finish(layer(1.3, (pitched(HEAVY[2], .62), 0, 1.0), (pitched(HEAVY[0], .95), .012, .8), (pitched(PLATES[4], .55), 0, .7), (drop(.55, 120, 36, 6), 0, .95), (pitched(PUNCH, .65), 0, .7),
             *chain(flying, lambda t: .6 * np.exp(-t * 3)), *chain(landing, lambda t: .36 * np.exp(-(t - .34) * 2.0), low=1.0, high=1.9, short=.07)), -11, "snare_break")

heap = np.sort(rng.random(40) ** 1.5) * .62 + .01
finish(layer(.9, (pitched(HEAVY[3], .7), 0, .8), (pitched(HEAVY[1], .62), .06, .7), (pitched(PUNCH, .9), 0, .35), *chain(heap, lambda t: .6 * np.exp(-t * 3.4))), -15, "snare_fall")
