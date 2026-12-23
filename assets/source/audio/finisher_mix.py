"""Builds the finisher sounds audio/sfx/finisher_{grab,blow,slam,heal} (.ogg)
from sounds already in the repo: no new recordings, no paid generation.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/finisher_mix.py assets/source/audio/kenney assets/audio/sfx assets/audio/sfx

  argv: <kenney root> <game sfx folder (inputs)> <output folder>

  finisher_grab  his hand closes: impactPunch_heavy_000 x0.8 + impactMining_002 x0.8 (rock
                 knuckles), then the Imp choking: imp_windup x1.25, narrowed to a throat and
                 cut off by a tremble; 0.55 s, loudest 50 ms at -15 dB
  finisher_blow  the claw goes through: impactPunch_heavy_002 x0.6 over a sub drop (95 -> 38 Hz),
                 bone (impactWood_heavy_001 x0.75, impactWood_light_002 x1.3), a wet burst
                 (falling noise) and lava spitting out of the wound; 0.75 s, at -11 dB
  finisher_slam  the body hits stone: impactSoft_heavy_001 x0.55 + impactMining_000 x0.55 +
                 impactPlate_heavy_002 x0.45 over a sub drop (70 -> 30 Hz), then grit settling;
                 0.85 s, at -12 dB
  finisher_heal  its fire runs into him: a breath of flame swelling for 0.5 s and closing, over
                 a warm low fifth (98 + 147 Hz) that rises a little; 1.1 s, at -18 dB

Sources: Kenney Impact Sounds (CC0); imp_windup (Zapsplat, already in the game); the rest is
synthesised here.
"""
import subprocess, sys, numpy as np
SR = 44100
kenney = sys.argv[1]; sfx = sys.argv[2]; out = sys.argv[3]
rng = np.random.default_rng(23)

def load(path, rate=1.0, extra=None):
    af = [f"asetrate={int(SR*rate)},aresample={SR}"] if rate != 1.0 else []
    if extra:
        af.append(extra)
    raw = subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-i", path, "-af", ",".join(af) or "anull",
                          "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, dtype=np.float32).copy()
    nz = np.nonzero(np.abs(x) > 1e-3)[0]
    return x[nz[0]:] if len(nz) else x  # trim leading silence

def norm(x): return x / (np.abs(x).max() + 1e-9)
def db(x): return 20 * np.log10(x + 1e-9)
def rms(x): return float(np.sqrt((x ** 2).mean()))
def at(seconds): return int(seconds * SR)
def times(length): return np.arange(int(length * SR)) / SR

def filt(x, af):
    """Runs a raw signal through an ffmpeg filter chain."""
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                          "-af", af, "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"],
                         input=x.astype(np.float32).tobytes(), capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).copy()[:len(x)]

def layer(*parts):
    mix = np.zeros(max(len(p) + off for p, off, _ in parts), np.float32)
    for p, off, gain in parts:
        mix[off:off + len(p)] += norm(p) * gain
    return np.tanh(mix * 1.1)

def finish(mix, loud_db, length, name):
    mix = np.pad(mix, (0, max(0, at(length) - len(mix))))[:at(length)].copy()
    fade = at(min(0.12, length * 0.4))
    mix[-fade:] *= np.linspace(1, 0, fade)
    w = at(0.05)
    loud = max(rms(mix[i:i + w]) for i in range(0, max(1, len(mix) - w), w // 2))
    mix = mix * (10 ** (loud_db / 20) / loud)
    if np.abs(mix).max() > 10 ** (-1 / 20):
        mix *= 10 ** (-1 / 20) / np.abs(mix).max()
    print(f"{name}: {len(mix)/SR:.2f}s loudest50 {loud_db} dB peak {db(np.abs(mix).max()):.1f} dB")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "6", f"{out}/{name}.ogg"], input=mix.astype(np.float32).tobytes(),
                   check=True)

def drop(length, start, end, decay):
    """A falling sine: the weight under a hit."""
    t = times(length)
    freq = end + (start - end) * np.exp(-t * 9)
    return (np.sin(2 * np.pi * np.cumsum(freq) / SR) * np.exp(-t * decay)).astype(np.float32)

def spatter(length, count, af):
    """Sparse clicks that thin out: lava spitting, or grit settling."""
    x = np.zeros(at(length), np.float32)
    for where in (rng.random(count) ** 2 * (length - 0.03) * SR).astype(int):
        n = int(rng.uniform(0.002, 0.012) * SR)
        x[where:where + n] += rng.standard_normal(n) * np.exp(-np.arange(n) / (n * 0.3)) * rng.uniform(0.3, 1.0)
    return filt(x, af)

impact = f"{kenney}/impact-sounds/Audio"

# --- grab
choke = load(f"{sfx}/imp_windup.wav", 1.25, "bandpass=f=900:t=h:w=900")[:at(0.42)]
t = np.arange(len(choke)) / SR
choke = choke * (0.55 + 0.45 * np.sin(2 * np.pi * 21 * t)) * np.exp(-t * 3.0)
finish(layer((load(f"{impact}/impactPunch_heavy_000.ogg", 0.8), 0, 1.0),
             (load(f"{impact}/impactMining_002.ogg", 0.8, "highpass=f=250"), at(0.01), 0.45),
             (choke, at(0.07), 0.55)), -15, 0.55, "finisher_grab")

# --- blow
t = times(0.4)
wet = filt(rng.standard_normal(len(t)), "lowpass=f=1500,highpass=f=180") * np.exp(-t * 11) \
    * (0.6 + 0.4 * np.sin(2 * np.pi * (38 - 40 * t) * t))
finish(layer((load(f"{impact}/impactPunch_heavy_002.ogg", 0.6), 0, 1.0), (drop(0.5, 95, 38, 7), 0, 0.8),
             (load(f"{impact}/impactWood_heavy_001.ogg", 0.75), at(0.012), 0.5),
             (load(f"{impact}/impactWood_light_002.ogg", 1.3, "highpass=f=900"), at(0.03), 0.35),
             (wet, at(0.02), 0.6), (spatter(0.65, 60, "bandpass=f=3200:t=h:w=3000"), at(0.05), 0.28)),
       -11, 0.75, "finisher_blow")

# --- slam
finish(layer((load(f"{impact}/impactSoft_heavy_001.ogg", 0.55), 0, 1.0), (drop(0.6, 70, 30, 6), 0, 0.9),
             (load(f"{impact}/impactMining_000.ogg", 0.55), at(0.006), 0.55),
             (load(f"{impact}/impactPlate_heavy_002.ogg", 0.45, "lowpass=f=1600"), at(0.004), 0.4),
             (spatter(0.7, 45, "bandpass=f=2100:t=h:w=2200"), at(0.09), 0.2)), -12, 0.85, "finisher_slam")

# --- heal
t = times(1.1)
swell = np.minimum(1, t / 0.5) ** 1.6 * np.clip((1.1 - t) / 0.55, 0, 1) ** 1.3
flame = filt(rng.standard_normal(len(t)), "bandpass=f=520:t=h:w=620") * (0.75 + 0.25 * np.sin(2 * np.pi * 11 * t + 2 * np.sin(5 * t)))
rise = 1 + 0.06 * np.minimum(1, t / 0.6)
hum = sum(g * np.sin(2 * np.pi * np.cumsum(f * rise) / SR) for f, g in ((98, 1.0), (147, 0.6), (196, 0.3), (294, 0.12)))
finish(layer((flame * swell, 0, 0.7), (hum * swell, 0, 0.6), (spatter(0.9, 30, "bandpass=f=2600:t=h:w=2400"), at(0.1), 0.12)),
       -18, 1.1, "finisher_heal")
