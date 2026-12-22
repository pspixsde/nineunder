"""Scoriath recharge. Run with Python, numpy and ffmpeg from any directory.
Separate cues keep the impact on the recoil key for normal and ultimate reloads.
"""
from pathlib import Path
import subprocess

import numpy as np

HERE = Path(__file__).resolve().parent
SFX = HERE.parents[1] / "audio/sfx"
SR = 44100
rng = np.random.default_rng(140)


def unit(x):
    return x / max(1e-8, np.abs(x).max())


def noise(t, low, high):
    bins = np.fft.rfftfreq(len(t), 1 / SR)
    spectrum = np.fft.rfft(rng.normal(size=len(t)))
    band = np.exp(-(bins / high)**4) * (1 - np.exp(-(bins / low)**4))
    return unit(np.fft.irfft(spectrum * band, n=len(t)))


def save(name, mix):
    mix[-800:] *= np.linspace(1, 0, 800)
    data = (unit(np.tanh(mix)) * .82).astype("<f4")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR),
                    "-ac", "1", "-i", "-", "-c:a", "libvorbis", "-q:a", "6",
                    str(SFX / (name + ".ogg"))], input=data.tobytes(), check=True)


# Rising breath with a low, resonant core.
for name, duration in (("reload", .76), ("reload_fast", .33)):
    t = np.arange(int(duration * SR)) / SR
    env = np.sin(np.pi * t / duration)**1.4
    save(name, env * (noise(t, 55, 240) + .55 * noise(t, 350, 1700)
                      + .16 * np.sin(2 * np.pi * (55 * t + 49 * t**2))))

# Pitch the stone down and layer a falling bass transient, fire and cooling spatters.
t = np.arange(int(.63 * SR)) / SR
source = HERE / "kenney/impact-sounds/Audio/impactMining_002.ogg"
raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", str(source), "-af",
                      "asetrate=22050,aresample=44100,lowpass=f=1800", "-ac", "1",
                      "-f", "f32le", "-"], capture_output=True, check=True).stdout
stone = np.frombuffer(raw, dtype="<f4")
spit = noise(t, 1400, 6000) * (rng.random(len(t)) < .012)
thud = np.sin(2 * np.pi * (52 * t + 2.8 * (1 - np.exp(-28 * t)))) * np.exp(-14 * t)
save("reload_impact", .74 * np.pad(unit(stone), (0, len(t)))[:len(t)] + .8 * thud
     + (1.3 * noise(t, 80, 980) + .8 * spit) * np.exp(-5 * t))

# On the run his fists break on each other: the same stone, higher and closer, a hard crack and flying sparks.
t = np.arange(int(.55 * SR)) / SR
hit = np.interp(np.arange(len(t)) * 1.55, np.arange(len(stone)), unit(stone), right=0)
late = np.roll(hit, int(.021 * SR)) * (t > .021)
sparks = noise(t, 2600, 9000) * (rng.random(len(t)) < .02)
save("reload_clash", .8 * hit + .45 * late + .55 * np.sin(2 * np.pi * (78 * t + 2 * (1 - np.exp(-30 * t)))) * np.exp(-17 * t)
     + 1.1 * noise(t, 300, 2600) * np.exp(-26 * t) + (.45 * noise(t, 200, 1500) + 1.0 * sparks) * np.exp(-6.5 * t))

t = np.arange(int(.28 * SR)) / SR
save("reload_done", np.sin(np.pi * t / .28)**.5 * np.exp(-7 * t)
     * (noise(t, 110, 510) + .45 * noise(t, 700, 3300)))
