"""Builds the menu sounds audio/sfx/ui_hover_01..03, ui_confirm, ui_back (.ogg) from CC0 Kenney
packs plus the game's own ember sizzle, so they sound like stone, iron and embers rather than a
plain click (PLAYTEST #4).

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/ui_sounds_mix.py assets/source/audio/kenney \
      assets/source/audio/elevenlabs/fireball_hit_sizzle.ogg assets/audio/sfx

  ui_hover_0N  Impact Sounds impactMining_00{0,1,2} x0.72, 160 ms, loudest 50 ms at -27 dB
  ui_confirm   RPG Audio metalLatch x0.8 + Impact impactPunch_heavy_001 x0.6 (low thump)
               + sizzle tail (lowpassed), loudest 50 ms at -15 dB
  ui_back      RPG Audio metalClick x0.62 + Impact impactSoft_medium_002 x0.7, lowpassed,
               loudest 50 ms at -20 dB
"""
import subprocess, sys, numpy as np
SR = 44100
kenney = sys.argv[1]; sizzle_path = sys.argv[2]; out = sys.argv[3]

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
    mix = mix[:int(length * SR)]
    fade = int(min(0.06, length * 0.4) * SR)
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

impact = f"{kenney}/impact-sounds/Audio"
rpg = f"{kenney}/rpg-audio/Audio"

for n, src in enumerate(["impactMining_000", "impactMining_001", "impactMining_002"], 1):
    chip = load(f"{impact}/{src}.ogg", 0.72, "lowpass=f=5000")
    finish(layer((chip, 0, 1.0)), -27, 0.16, f"ui_hover_{n:02d}")

latch = load(f"{rpg}/metalLatch.ogg", 0.8)
thump = load(f"{impact}/impactPunch_heavy_001.ogg", 0.6, "lowpass=f=900")
hiss = load(sizzle_path, 1.0, "highpass=f=1500,lowpass=f=7000")
finish(layer((latch, 0, 1.0), (thump, 0, 0.7), (hiss, int(0.03 * SR), 0.22)), -15, 0.45, "ui_confirm")

click = load(f"{rpg}/metalClick.ogg", 0.62, "lowpass=f=2500")
soft = load(f"{impact}/impactSoft_medium_002.ogg", 0.7, "lowpass=f=1200")
finish(layer((click, 0, 1.0), (soft, 0, 0.6)), -20, 0.3, "ui_back")
