"""Builds the sounds of a wave on its way: audio/sfx/wave_stir_01..03 and husk_hatch_01..03 (.ogg), from the CC0 Kenney
Impact Sounds pack, the project's own imp_windup.wav and numpy.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/hatch_mix.py assets/source/audio/kenney assets/audio/sfx

  wave_stir_0N   2.3 s, over encounter.riseTelegraph: a low groan in the rock (filtered noise, swelling), stone shifting
                 (impactMining x0.4) and dry shells creaking under what turns in them (impactWood_light x0.5-0.8, closer
                 and closer together), loudest 50 ms at -19 dB
  husk_hatch_0N  1.1 s, with break_bone_0N, which the husk itself plays: skin tearing (noise in short bursts) under the
                 Imp's first breath (imp_windup x0.80-0.9), loudest 50 ms at -17 dB
"""
import subprocess, sys, numpy as np
SR = 44100
kenney, out = sys.argv[1], sys.argv[2]
impact = f"{kenney}/impact-sounds/Audio"

def load(path, rate=1.0, extra=None):
    af = [f"asetrate={int(SR*rate)},aresample={SR}"] if rate != 1.0 else []
    if extra:
        af.append(extra)
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-af", ",".join(af) or "anull",
                          "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, dtype=np.float32).copy()
    nz = np.nonzero(np.abs(x) > 1e-3)[0]
    x = x[nz[0]:] if len(nz) else x
    return x / (np.abs(x).max() + 1e-9)

def band(rng, seconds, lo, hi):
    n = int(seconds * SR)
    f = np.fft.rfft(rng.normal(0, 1, n))
    hz = np.fft.rfftfreq(n, 1 / SR)
    f *= (hz / lo) ** 2 / (1 + (hz / lo) ** 2) / (1 + (hz / hi) ** 4)
    x = np.fft.irfft(f, n)
    return x / np.abs(x).max()

def put(mix, x, at, gain):
    a = int(at * SR)
    x = x[:max(0, len(mix) - a)]
    mix[a:a + len(x)] += x * gain

def finish(mix, loud_db, name):
    mix = np.tanh(mix * 1.1)
    fade = int(.15 * SR)
    mix[-fade:] *= np.linspace(1, 0, fade)
    mix[:200] *= np.linspace(0, 1, 200)
    w = int(.05 * SR)
    loud = max(np.sqrt((mix[i:i + w] ** 2).mean()) for i in range(0, len(mix) - w, w // 2))
    mix *= min(10 ** (loud_db / 20) / loud, 10 ** (-1 / 20) / np.abs(mix).max())
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "6", f"{out}/{name}.ogg"], input=mix.astype(np.float32).tobytes(), check=True)
    print(f"{name}: {len(mix)/SR:.2f} s, peak {20*np.log10(np.abs(mix).max()):.1f} dB")

for n in range(3):
    rng = np.random.default_rng(700 + n)
    long = 2.3
    mix = np.zeros(int(long * SR))
    t = np.arange(len(mix)) / SR
    swell = np.sin(np.pi * np.clip(t / long, 0, 1)) ** 1.3
    wobble = 1 + .35 * np.sin(2 * np.pi * (3.1 + n * .4) * t + 2 * np.sin(2 * np.pi * .7 * t))
    mix += band(rng, long, 38, 150)[:len(mix)] * swell * wobble * .8
    for k, at in enumerate((.05, .9)):
        put(mix, load(f"{impact}/impactMining_00{(n + 2 * k) % 5}.ogg", .4, "lowpass=f=900"), at + rng.uniform(0, .15), .5)
    at, gap = .25, .30
    while at < 2.05:
        creak = load(f"{impact}/impactWood_light_00{rng.integers(0, 5)}.ogg", rng.uniform(.5, .8), "lowpass=f=3500")
        put(mix, creak, at, .16 + .16 * at / 2)
        at += gap * rng.uniform(.6, 1.3)
        gap = max(.07, gap * .86)
    finish(mix, -19, f"wave_stir_{n + 1:02d}")

    long = 1.1
    mix = np.zeros(int(long * SR))
    tear = band(rng, long, 900, 4200)
    env = np.zeros(len(tear))
    at = 0.0
    while at < .32:   # skin gives in jerks
        i = int(at * SR)
        d = int(rng.uniform(.012, .035) * SR)
        env[i:i + d] = np.maximum(env[i:i + d], np.linspace(1, .1, d) * rng.uniform(.4, 1) * (1 - at))
        at += rng.uniform(.012, .04)
    mix += tear * env * .55
    put(mix, load(f"{impact}/impactSoft_medium_00{n}.ogg", .7, "lowpass=f=1800"), .02, .5)
    put(mix, load("assets/audio/sfx/imp_windup.wav", .80 + .05 * n), .12, .8)
    finish(mix, -17, f"husk_hatch_{n + 1:02d}")
