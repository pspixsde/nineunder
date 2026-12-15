"""Builds the level-up sound audio/sfx/level_up.ogg (PLAYTEST #18) from sounds already in the
game plus a little synthesis: no new recordings, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/level_up_mix.py assets/audio/sfx assets/audio/sfx

  argv: <game sfx folder (inputs)> <output folder>

  level_up  a low swell: ult_start at 0.7x, lowpassed (the fire drawing in), then a struck
            low-metal chord rising in three steps (A2, E3, A3: sine partials with a slightly
            inharmonic overtone, each a bell decay), skill_unlock at 0.85x under the last step,
            and an ember crackle (sparse bandpassed clicks) on top; 1.6 s, loudest 50 ms at -16 dB

Sources: ult_start, skill_unlock (already in the game).
"""
import subprocess, sys, numpy as np
SR = 44100
sfx = sys.argv[1]; out = sys.argv[2]
rng = np.random.default_rng(18)

def load(path, rate=1.0, extra=None):
    af = [f"asetrate={int(SR*rate)},aresample={SR}"] if rate != 1.0 else []
    if extra:
        af.append(extra)
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-af", ",".join(af) or "anull",
                          "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, dtype=np.float32).copy()
    nz = np.nonzero(np.abs(x) > 1e-3)[0]
    return x[nz[0]:] if len(nz) else x  # trim leading silence

def norm(x): return x / (np.abs(x).max() + 1e-9)
def db(x): return 20 * np.log10(x + 1e-9)
def rms(x): return float(np.sqrt((x ** 2).mean()))

def filt(x, af):
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                          "-af", af, "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"],
                         input=x.astype(np.float32).tobytes(), capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).copy()

def finish(mix, loud_db, length, name):
    mix = mix[:int(length * SR)].copy()
    if len(mix) < int(length * SR):
        mix = np.pad(mix, (0, int(length * SR) - len(mix)))
    fade = int(0.25 * SR)
    mix[-fade:] *= np.linspace(1, 0, fade)
    w = int(0.05 * SR)
    loud = max(rms(mix[i:i + w]) for i in range(0, max(1, len(mix) - w), w // 2))
    mix = mix * (10 ** (loud_db / 20) / loud)
    if np.abs(mix).max() > 10 ** (-1 / 20):
        mix *= 10 ** (-1 / 20) / np.abs(mix).max()
    print(f"{name}: {len(mix)/SR:.2f}s loudest50 {loud_db} dB peak {db(np.abs(mix).max()):.1f} dB")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "6", f"{out}/{name}.ogg"], input=mix.astype(np.float32).tobytes(),
                   check=True)

def layer(*parts):
    L = max(len(p) + off for p, off, _ in parts)
    mix = np.zeros(L, np.float32)
    for p, off, gain in parts:
        mix[off:off + len(p)] += norm(p) * gain
    return np.tanh(mix * 1.1)

def bell(freq, length, decay):
    """A struck low-metal tone: fundamental, octave, and a slightly sharp 2.76x partial."""
    t = np.arange(int(length * SR)) / SR
    tone = (np.sin(2 * np.pi * freq * t) + 0.45 * np.sin(2 * np.pi * 2.0 * freq * t)
            + 0.25 * np.sin(2 * np.pi * 2.76 * freq * t) * np.exp(-t / (decay * 0.3)))
    attack = np.minimum(1, t / 0.004)
    return (tone * attack * np.exp(-t / decay)).astype(np.float32)

def crackle(length, density):
    n = int(length * SR)
    clicks = np.zeros(n, np.float32)
    for at in rng.integers(0, n - 200, int(density * length)):
        clicks[at:at + 60] += rng.standard_normal(60).astype(np.float32) * rng.uniform(0.3, 1.0)
    env = np.clip(np.arange(n) / (0.3 * SR), 0, 1) * np.clip(1 - np.arange(n) / n, 0, 1)
    return filt(clicks * env, "bandpass=f=2800:w=2400")[:n]

swell = load(f"{sfx}/ult_start.ogg", 0.7, "lowpass=f=1400")[:int(1.2 * SR)]
swell *= np.minimum(1, np.arange(len(swell)) / (0.25 * SR))
chime = load(f"{sfx}/skill_unlock.ogg", 0.85)
notes = [(110.0, 0.0), (164.8, 0.13), (220.0, 0.26)]
parts = [(swell, 0, 0.55), (chime, int(0.26 * SR), 0.45), (crackle(1.5, 90), int(0.05 * SR), 0.22)]
for freq, at in notes:
    parts.append((bell(freq, 1.4, 0.55), int(at * SR), 0.5))
finish(layer(*parts), -16, 1.6, "level_up")
