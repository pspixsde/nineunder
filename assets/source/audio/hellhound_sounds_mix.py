"""Builds the Hellhound sounds audio/sfx/hellhound_{growl,lunge,death}_01..03 (.ogg) (PLAYTEST #7)
from sounds already in the repo: no new recordings, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/hellhound_sounds_mix.py assets/source/audio/kenney assets/audio/sfx assets/audio/sfx

  argv: <kenney root> <game sfx folder (inputs)> <output folder>

  hellhound_growl_0N  synthesised growl (low noise through two throat formants, pulsed at
                      26-31 Hz like vocal fry) + imp_windup x0.5 (lowpassed) for wet texture;
                      0.65 s, swells over the 0.55 s wind-up, loudest 50 ms at -17 dB
  hellhound_lunge_0N  slash_swing x1.2 (a short whoosh) + a jaw snap at 0.16 s:
                      impactPunch_medium_00N x1.3 + impactWood_light_00N x1.7 (teeth);
                      loudest 50 ms at -15 dB
  hellhound_death_0N  imp_death x0.6 + a falling growl (pulse 30 -> 11 Hz) + the body
                      landing: impactSoft_heavy_00N x0.6 at 0.38 s; loudest 50 ms at -16 dB

Sources: Kenney Impact Sounds (CC0); imp_windup / imp_death (Zapsplat, already in the game);
slash_swing (ElevenLabs, already in the game).
"""
import subprocess, sys, numpy as np
SR = 44100
kenney = sys.argv[1]; sfx = sys.argv[2]; out = sys.argv[3]
rng = np.random.default_rng(7)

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

def growl(length, pulse_from, pulse_to, attack, release):
    """Low noise shaped by two throat formants and chopped by a jittered pulse train (vocal fry)."""
    n = int(length * SR)
    t = np.arange(n) / SR
    noise = rng.standard_normal(n).astype(np.float32)
    throat = filt(noise, "bandpass=f=230:w=160,volume=2") + 0.6 * filt(noise, "bandpass=f=640:w=300")
    throat = throat[:n]
    rate = np.linspace(pulse_from, pulse_to, n) * (1 + 0.08 * rng.standard_normal(n).cumsum() / np.sqrt(n))
    phase = 2 * np.pi * np.cumsum(rate) / SR
    pulses = np.clip(np.sin(phase), 0, None) ** 3
    env = np.minimum(1, t / attack) * np.minimum(1, (length - t) / release).clip(0, 1)
    return (throat * (0.25 + pulses) * env).astype(np.float32)

impact = f"{kenney}/impact-sounds/Audio"

for n in range(3):
    fry = growl(0.65, 26 + 2.5 * n, 31 - n, 0.35, 0.12)
    wet = load(f"{sfx}/imp_windup.wav", 0.5 - 0.03 * n, "lowpass=f=1400")
    finish(layer((fry, 0, 1.0), (wet, int(0.05 * SR), 0.45)), -17, 0.65, f"hellhound_growl_{n + 1:02d}")

    whoosh = load(f"{sfx}/slash_swing.ogg", 1.2 + 0.05 * n, "highpass=f=200")[:int(0.3 * SR)]
    punch = load(f"{impact}/impactPunch_medium_00{n}.ogg", 1.3)
    teeth = load(f"{impact}/impactWood_light_00{n}.ogg", 1.7, "highpass=f=1200")
    snap = int(0.16 * SR)
    finish(layer((whoosh, 0, 0.7), (punch, snap, 1.0), (teeth, snap, 0.7)), -15, 0.5, f"hellhound_lunge_{n + 1:02d}")

    yelp = load(f"{sfx}/imp_death.wav", 0.6 + 0.04 * n, "lowpass=f=3000")
    fall = growl(0.8, 30, 11, 0.02, 0.4)
    thud = load(f"{impact}/impactSoft_heavy_00{n}.ogg", 0.6, "lowpass=f=900")
    finish(layer((yelp, 0, 0.9), (fall, int(0.05 * SR), 0.8), (thud, int(0.38 * SR), 0.8)), -16, 1.1,
           f"hellhound_death_{n + 1:02d}")
