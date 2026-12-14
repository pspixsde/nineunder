"""Builds the world-impact sounds audio/sfx/impact_{stone,wood,iron,bone}_01..03 and
ink_splat_01..03 (.ogg) from the CC0 Kenney Impact Sounds pack, so a fireball or Imp spit that
hits a column, a wall, a cage or the ground is heard by what it hit (PLAYTEST #5a).

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/impact_sounds_mix.py assets/source/audio/kenney assets/audio/sfx

  impact_stone_0N  impactMining_00{0,2,4} x0.8 + impactPunch_heavy_00{0,1,2} x0.7 (low thump),
                   loudest 50 ms at -16 dB
  impact_wood_0N   impactWood_heavy_00{0,1,2} + impactPlank_medium_00{0,1,2} x0.9,
                   loudest 50 ms at -16 dB
  impact_iron_0N   impactMetal_heavy_00{0,1,2} x0.85 + impactMetal_medium_00{0,1,2},
                   lowpassed, loudest 50 ms at -17 dB
  impact_bone_0N   impactWood_light_00{0,1,2} x1.4 + impactPlate_light_00{0,1,2} x1.2,
                   loudest 50 ms at -18 dB
  ink_splat_0N     impactSoft_heavy_00{0,1,2} x0.7 + impactSoft_medium_00{0,1,2} x0.85,
                   lowpassed, loudest 50 ms at -17 dB
"""
import subprocess, sys, numpy as np
SR = 44100
kenney = sys.argv[1]; out = sys.argv[2]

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

impact = f"{kenney}/impact-sounds/Audio"

for n in range(3):
    chip = load(f"{impact}/impactMining_00{2 * n}.ogg", 0.8, "lowpass=f=4500")
    thump = load(f"{impact}/impactPunch_heavy_00{n}.ogg", 0.7, "lowpass=f=1000")
    finish(layer((chip, 0, 1.0), (thump, 0, 0.8)), -16, 0.45, f"impact_stone_{n + 1:02d}")

    heavy = load(f"{impact}/impactWood_heavy_00{n}.ogg")
    plank = load(f"{impact}/impactPlank_medium_00{n}.ogg", 0.9)
    finish(layer((heavy, 0, 1.0), (plank, int(0.01 * SR), 0.6)), -16, 0.5, f"impact_wood_{n + 1:02d}")

    clang = load(f"{impact}/impactMetal_heavy_00{n}.ogg", 0.85, "lowpass=f=6000")
    ring = load(f"{impact}/impactMetal_medium_00{n}.ogg", 1.0, "lowpass=f=6000")
    finish(layer((clang, 0, 1.0), (ring, 0, 0.5)), -17, 0.7, f"impact_iron_{n + 1:02d}")

    knock = load(f"{impact}/impactWood_light_00{n}.ogg", 1.4)
    rattle = load(f"{impact}/impactPlate_light_00{n}.ogg", 1.2, "highpass=f=800")
    finish(layer((knock, 0, 1.0), (rattle, int(0.015 * SR), 0.55)), -18, 0.4, f"impact_bone_{n + 1:02d}")

    splat = load(f"{impact}/impactSoft_heavy_00{n}.ogg", 0.7, "lowpass=f=2500")
    slap = load(f"{impact}/impactSoft_medium_00{n}.ogg", 0.85, "lowpass=f=3500")
    finish(layer((splat, 0, 1.0), (slap, int(0.02 * SR), 0.6)), -17, 0.45, f"ink_splat_{n + 1:02d}")
