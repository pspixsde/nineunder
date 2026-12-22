"""Builds the lava wave (Q) sound audio/sfx/ability_lava_wave_01..03 (.ogg) (PLAYTEST #16a)
from sounds already in the repo: no new recordings, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/lava_wave_mix.py assets/source/audio/kenney assets/audio/sfx assets/audio/sfx

  argv: <kenney root> <game sfx folder (inputs)> <output folder>

  ability_lava_wave_0N  the ground cracking open: impactPlate_heavy_00N x0.55 + impactMining_00N
                        x0.5 (lowpassed, stone), then the surge: ult_start x0.8 (lowpassed) +
                        a synthesised rolling rumble (brown noise, 40-160 Hz, swelling over
                        0.4 s) + a lava crackle (sparse noise clicks, bandpassed), over a
                        falling sub drop (74 -> 31 Hz) and a second, deeper crack as the wave
                        breaks out; 2.0 s, loudest 50 ms at -11 dB

Sources: Kenney Impact Sounds (CC0); ult_start (already in the game).
"""
import subprocess, sys, numpy as np
SR = 44100
kenney = sys.argv[1]; sfx = sys.argv[2]; out = sys.argv[3]
rng = np.random.default_rng(11)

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

def finish(mix, loud_db, length, name):
    mix = mix[:int(length * SR)].copy()
    fade = int(min(0.08, length * 0.4) * SR)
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

def filt(x, af):
    """Runs a raw signal through an ffmpeg filter chain."""
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                          "-af", af, "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"],
                         input=x.astype(np.float32).tobytes(), capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).copy()


def rumble(length, attack, release):
    """Brown noise lowpassed into a low roll, swelling in and tailing off."""
    n = int(length * SR)
    t = np.arange(n) / SR
    brown = np.cumsum(rng.standard_normal(n)).astype(np.float32)
    brown -= np.convolve(brown, np.ones(2048) / 2048, mode="same")  # keep it centred
    roll = filt(brown, "highpass=f=40,lowpass=f=160")[:n]
    env = np.minimum(1, t / attack) * np.clip((length - t) / release, 0, 1)
    return (roll * env).astype(np.float32)

def crackle(length, density):
    """Sparse clicks through a band: molten rock spitting."""
    n = int(length * SR)
    clicks = np.zeros(n, np.float32)
    for at in rng.integers(0, n - 200, int(density * length)):
        clicks[at:at + 60] += rng.standard_normal(60).astype(np.float32) * rng.uniform(0.3, 1.0)
    env = np.clip(1 - np.arange(n) / n, 0, 1) ** 0.5
    return filt(clicks * env, "bandpass=f=2600:w=2200")[:n]

def drop(length, high, low):
    """A falling sub: the ground giving way."""
    t = np.arange(int(length * SR)) / SR
    f = low + (high - low) * np.exp(-t * 6)
    return (np.sin(2 * np.pi * np.cumsum(f) / SR) * np.minimum(1, t / .006) * np.exp(-t * 2.6)).astype(np.float32)

impact = f"{kenney}/impact-sounds/Audio"

for n in range(3):
    crack = load(f"{impact}/impactPlate_heavy_00{n}.ogg", 0.55 + 0.04 * n, "lowpass=f=2500")
    stone = load(f"{impact}/impactMining_00{n}.ogg", 0.5 + 0.03 * n, "lowpass=f=1800")
    surge = load(f"{sfx}/ult_start.ogg", 0.8 - 0.03 * n, "lowpass=f=3000")[:int(1.3 * SR)]
    roll = rumble(2.0, 0.22 + 0.04 * n, 1.2)
    spit = crackle(1.8, 80 + 15 * n)
    deep = load(f"{impact}/impactMining_00{(n + 1) % 3}.ogg", 0.32 + 0.02 * n, "lowpass=f=900")
    finish(layer((crack, 0, 1.0), (stone, int(0.03 * SR), 0.7), (surge, int(0.06 * SR), 0.6),
                 (roll, 0, 1.0), (spit, int(0.12 * SR), 0.35), (drop(1.5, 74 - 3 * n, 31), 0, 1.1),
                 (deep, int(0.07 * SR), 0.8)), -11, 2.0, f"ability_lava_wave_{n + 1:02d}")
