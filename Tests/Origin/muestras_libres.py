#!/usr/bin/env python3
"""Las dos grabaciones que lleva ORIGIN 2 dentro, hechas con VCSL (Versilian Studios, CC0 1.0: https://github.com/sgossner/VCSL).

    python Tests/Origin/muestras_libres.py <carpeta de VCSL>

glasses.flac  Glass Insects: veinticuatro golpes cortos de cristal y metal pequeño, uno cada cuarto de segundo. Position elige cuál.
piano.flac    Slow Fault: un Do grave del Steinway B, tocado fuerte, con sus diez primeros segundos.
Necesita numpy, scipy y soundfile.
"""
import glob, os, sys
import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

SR, OUT = 44100, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Resources", "Origin", "Samples")

def read(path):
    x, r = sf.read(path, always_2d=True)
    if r != SR: x = resample_poly(x, SR, r)
    return np.repeat(x, 2, 1) if x.shape[1] == 1 else x[:, :2]

def hit(path, seconds, turn=1.0):
    """Desde el golpe, con las puntas suavizadas. turn: cuántas veces más rápido."""
    x = read(path)
    if turn != 1: x = np.stack([np.interp(np.arange(0, len(x) - 1, turn), np.arange(len(x)), c) for c in x.T], 1)
    level = np.abs(x).max(1)
    at = max(0, int(np.argmax(level > 0.2 * level.max())) - 40)
    x = x[at:at + int(seconds * SR)]
    if len(x) < int(seconds * SR): x = np.pad(x, ((0, int(seconds * SR) - len(x)), (0, 0)))
    x = x / np.abs(x).max()
    x[:32] *= np.linspace(0, 1, 32)[:, None]
    fade = int(0.05 * SR)
    x[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
    return x

root = sys.argv[1]
find = lambda pattern: sorted(glob.glob(os.path.join(glob.escape(root), "Idiophones", pattern), recursive=True))
glass = find("Friction Idiophones/Wine Glasses/Releases/Fast/*.wav")
taps = find("Struck Idiophones/Triangles/Legacy/1/*muted*.wav") + find("Struck Idiophones/Triangles/Legacy/2/*hit_p*.wav")
bells = find("Struck Idiophones/Bell Tree/Individual/*.wav") + find("Struck Idiophones/Hand Bells, Nepalese/*.wav") + find("Struck Idiophones/Finger Cymbals/*.wav")
bars = find("Struck Idiophones/Glockenspiel/*.wav") + find("Plucked Idiophones/Kalimba, Kenya/*vl3*.wav")
rng = np.random.default_rng(404)
kinds, events = [taps, bells, bars, glass], []
for i in range(24):
    kind = kinds[[0, 1, 2, 0, 1, 3, 2, 1][i % 8]]
    events.append(0.8 * hit(kind[int(rng.integers(len(kind)))], 0.25, float(rng.choice([1, 1, 1.335, 1.5, 0.75]))) * (1 if i % 4 == 0 else 0.7))
y = np.concatenate(events)

def write(name, x):
    os.makedirs(OUT, exist_ok=True)
    sf.write(os.path.join(OUT, name), x, SR, subtype="PCM_16", format="FLAC", compression_level=1.0)
    print(name, round(len(x) / SR, 2), "s,", os.path.getsize(os.path.join(OUT, name)) // 1024, "KB")

write("glasses.flac", y)
piano = hit(os.path.join(root, "Chordophones", "Zithers", "Grand Piano, Steinway B", "Sus", "JHPiano_Sus_Close_C1_vl4_rr1.wav"), 10.0) * 0.9
piano[-int(1.5 * SR):] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, int(1.5 * SR))))[:, None]
write("piano.flac", piano)
