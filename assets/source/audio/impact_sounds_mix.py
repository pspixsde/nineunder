"""Builds the world-impact sounds audio/sfx/impact_{stone,wood,iron,bone,clay}_01..03,
ink_splat_01..03 and the props going to pieces, break_{clay,stone,iron,bone}_01..03 (.ogg), from the CC0 Kenney Impact Sounds pack, so a fireball or Imp spit that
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
  impact_clay_0N   impactPlate_heavy_00{0,1,2} x0.85 + impactPunch_medium_00{0,1,2} x0.8,
                   lowpassed, loudest 50 ms at -17 dB
  break_*_0N       a crack, then pieces landing over about a second (`clatter`), at -15 dB:
                   clay  impactPlate_heavy / impactPlate_medium, _light
                   stone impactMining + impactPunch_heavy / impactMining
                   iron  impactMetal_heavy + impactTin_medium / impactMetal_medium, _light
                   bone  impactWood_medium + impactPlank_medium / impactWood_light, impactPlate_light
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

    plate = load(f"{impact}/impactPlate_heavy_00{n}.ogg", 0.85, "lowpass=f=5500")
    knock = load(f"{impact}/impactPunch_medium_00{n}.ogg", 0.8, "lowpass=f=1500")
    finish(layer((plate, 0, 1.0), (knock, 0, 0.6)), -17, 0.4, f"impact_clay_{n + 1:02d}")


def clatter(seed, names, count, span, rates, lowpass):
    """Pieces landing: many small hits, thinning out and getting quieter."""
    r = np.random.default_rng(seed)
    parts = []
    for k in range(count):
        t = span * (k / count) ** 1.5 + r.uniform(0, 0.04)
        hit = load(f"{impact}/{names[k % len(names)]}_00{r.integers(5)}.ogg", r.uniform(*rates), f"lowpass=f={lowpass}")
        parts.append((hit, int((0.03 + t) * SR), 0.62 * (1 - 0.75 * k / count) * r.uniform(0.6, 1.0)))
    return parts


for n in range(3):
    crack = load(f"{impact}/impactPlate_heavy_00{n + 1}.ogg", 0.72, "lowpass=f=6000")
    thump = load(f"{impact}/impactPunch_heavy_00{n}.ogg", 0.8, "lowpass=f=900")
    finish(layer((crack, 0, 1.0), (thump, 0, 0.7), *clatter(10 + n, ["impactPlate_medium", "impactPlate_light"], 11, 0.75, (0.7, 1.1), 6500)),
           -15, 1.3, f"break_clay_{n + 1:02d}")

    crack = load(f"{impact}/impactMining_00{n + 1}.ogg", 0.62, "lowpass=f=4500")
    thump = load(f"{impact}/impactPunch_heavy_00{n}.ogg", 0.55, "lowpass=f=700")
    finish(layer((crack, 0, 1.0), (thump, 0, 1.0), *clatter(20 + n, ["impactMining", "footstep_concrete"], 9, 0.8, (0.6, 0.85), 4000)),
           -15, 1.4, f"break_stone_{n + 1:02d}")

    crash = load(f"{impact}/impactMetal_heavy_00{n}.ogg", 0.62, "lowpass=f=5500")
    tin = load(f"{impact}/impactTin_medium_00{n}.ogg", 0.7, "lowpass=f=4000")
    finish(layer((crash, 0, 1.0), (tin, int(0.02 * SR), 0.6), *clatter(30 + n, ["impactMetal_medium", "impactMetal_light"], 12, 1.0, (0.6, 0.95), 5500)),
           -15, 1.8, f"break_iron_{n + 1:02d}")

    snap = load(f"{impact}/impactWood_medium_00{n}.ogg", 1.25)
    plank = load(f"{impact}/impactPlank_medium_00{n}.ogg", 1.2)
    finish(layer((snap, 0, 1.0), (plank, 0, 0.6), *clatter(40 + n, ["impactWood_light", "impactPlate_light"], 10, 0.7, (1.1, 1.5), 7000)),
           -16, 1.1, f"break_bone_{n + 1:02d}")
