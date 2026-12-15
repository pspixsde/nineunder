"""Builds Scoriath's heavy footsteps audio/sfx/step_heavy_01..06.ogg (PLAYTEST #10, v0.13) from
sounds already in the game plus a little synthesis: no new recordings, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/footstep_heavy_mix.py assets/audio/sfx assets/audio/sfx

  argv: <game sfx folder (inputs)> <output folder>

  step_heavy_NN  a 2.3 m body of rock landing on ash: the ash step (step_ash, one of ten) at
                 0.8x for the crunch, a stone impact (impact_stone, one of three) at 0.6x,
                 lowpassed, for the weight, and a short sub thump (a 48-58 Hz sine dropping in
                 pitch, 90 ms decay) you feel more than hear; 0.45 s, peak at -1 dB like step_ash

Sources: step_ash_01..10, impact_stone_01..03 (already in the game).
"""
import subprocess, sys, numpy as np
SR = 44100
sfx = sys.argv[1]; out = sys.argv[2]
rng = np.random.default_rng(10)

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

def thump(freq, length, decay):
    t = np.arange(int(length * SR)) / SR
    f = freq * (1.0 + 0.6 * np.exp(-t / 0.02))  # starts higher, drops: an impact, not a tone
    phase = 2 * np.pi * np.cumsum(f) / SR
    attack = np.minimum(1, t / 0.002)
    return (np.sin(phase) * attack * np.exp(-t / decay)).astype(np.float32)

def finish(mix, length, name):
    mix = mix[:int(length * SR)].copy()
    if len(mix) < int(length * SR):
        mix = np.pad(mix, (0, int(length * SR) - len(mix)))
    fade = int(0.08 * SR)
    mix[-fade:] *= np.linspace(1, 0, fade)
    mix *= 10 ** (-1 / 20) / (np.abs(mix).max() + 1e-9)  # peak -1 dB, as loud as step_ash
    print(f"{name}: {len(mix)/SR:.2f}s peak {db(np.abs(mix).max()):.1f} dB")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "6", f"{out}/{name}.ogg"], input=mix.astype(np.float32).tobytes(),
                   check=True)

def layer(*parts):
    L = max(len(p) + off for p, off, _ in parts)
    mix = np.zeros(L, np.float32)
    for p, off, gain in parts:
        mix[off:off + len(p)] += norm(p) * gain
    return np.tanh(mix * 1.2)

ash = [f"{sfx}/step_ash_{k:02d}.ogg" for k in rng.permutation(np.arange(1, 11))[:6]]
for i, ash_path in enumerate(ash):
    stone = load(f"{sfx}/impact_stone_{i % 3 + 1:02d}.ogg", 0.6, "lowpass=f=900")
    crunch = load(ash_path, 0.8)
    sub = thump(rng.uniform(48.0, 58.0), 0.3, 0.09)
    finish(layer((sub, 0, 0.9), (stone, int(0.004 * SR), 0.55), (crunch, 0, 0.6)), 0.45, f"step_heavy_{i + 1:02d}")
