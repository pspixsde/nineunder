"""Builds audio/sfx/fireball_hit_01..03.ogg: Kenney punch + flesh splat + the ElevenLabs sizzle.

Usage (repo root; needs numpy and ffmpeg on PATH):
  python assets/source/audio/fireball_hit_mix.py assets/source/audio/kenney/impact-sounds/Audio \
      assets/source/audio/elevenlabs/fireball_hit_sizzle.ogg assets/audio/sfx
Levels: loudest 50 ms window at -10 dB (other one-shots sit at -11 to -15), peak <= -1 dB.
"""
import subprocess, sys, numpy as np
SR = 44100
root = sys.argv[1]; el = sys.argv[2]; out = sys.argv[3]
def load(path, rate=1.0):
    af = f"asetrate={int(SR*rate)},aresample={SR}" if rate != 1.0 else "anull"
    raw = subprocess.run(["ffmpeg","-loglevel","error","-i",path,"-af",af,"-f","f32le","-ac","1","-ar",str(SR),"-"],capture_output=True,check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).copy()
def db(x): return 20*np.log10(x+1e-9)
def rms(x): return float(np.sqrt((x**2).mean()))
sizzle = load(el)
# compress the EL clip: tame the 50 ms spike, lift the tail
env = np.abs(sizzle)
gain = np.where(env > 0.05, 0.05/np.maximum(env,1e-9), 1.0)
sizzle = sizzle * np.minimum(gain, 1.0)
sizzle *= 0.5 / (np.abs(sizzle).max()+1e-9)
variants = [(0, 0.82, 0), (1, 0.88, 2), (2, 0.78, 4)]
for n, (pi, rate, si) in enumerate(variants, 1):
    punch = load(f"{root}/impactPunch_heavy_00{pi}.ogg", rate)
    soft = load(f"{root}/impactSoft_heavy_00{si}.ogg", 0.9)
    L = max(len(punch), len(soft), len(sizzle))
    mix = np.zeros(L, np.float32)
    mix[:len(punch)] += punch / (np.abs(punch).max()+1e-9) * 1.0
    mix[:len(soft)] += soft / (np.abs(soft).max()+1e-9) * 0.45
    off = int(0.01*SR)
    mix[off:off+len(sizzle)] += sizzle[:L-off] * 0.9
    # soft clip, then normalise peak to -1 dBFS
    mix = np.tanh(mix * 1.2)
    w = int(0.05*SR)
    loud = max(rms(mix[i:i+w]) for i in range(0, len(mix)-w, w//2))
    mix *= 10**(-10/20) / loud
    if np.abs(mix).max() > 10**(-1/20): mix *= 10**(-1/20) / np.abs(mix).max()
    # short fade out
    fade = int(0.08*SR); mix[-fade:] *= np.linspace(1,0,fade)
    head = mix[:int(0.25*SR)]
    loud=max(rms(mix[i:i+int(0.05*SR)]) for i in range(0,len(mix)-int(0.05*SR),int(0.025*SR)))
    print(f"loudest50 {db(loud):.1f} variant {n}: len {L/SR:.2f}s  rms(0-250ms) {db(rms(head)):.1f} dB  rms(all) {db(rms(mix)):.1f} dB  peak {db(np.abs(mix).max()):.1f}")
    p = subprocess.run(["ffmpeg","-y","-loglevel","error","-f","f32le","-ar",str(SR),"-ac","1","-i","-","-c:a","libvorbis","-q:a","6",f"{out}/fireball_hit_{n:02d}.ogg"],input=mix.tobytes(),check=True)
