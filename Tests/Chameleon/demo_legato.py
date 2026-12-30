#!/usr/bin/env python3
"""La misma frase con un instrumento de la biblioteca: suelta, en Mono, ligada (Legato) y ligada con Glide. Mide el hueco de cada unión y lo deja todo en un WAV de 24 bits.

    python Tests/Chameleon/demo_legato.py "<Valley S>" <carpeta> <archivo.sfz>      # por ejemplo, ViolinEnsSusVib.sfz de VSCO 2 CE, con sus muestras al lado
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Origin"))
from medir import SR, db, lufs, Probe
from demo_origin2 import save

BEAT = 60 / 76
TUNE = [(62, 1), (65, 1), (69, 2), (67, 1), (65, 1), (64, 2), (65, .5), (67, .5), (69, 1), (74, 2), (72, 1), (69, 1), (70, 1), (67, 1), (69, 3)]
WAYS = [("Suelta (Poly)", -0.03, {}), ("Mono", 0.08, dict(chMode=1)), ("Legato", 0.08, dict(chMode=2, chLegTime=90)), ("Legato con Glide", 0.08, dict(chMode=2, chLegTime=110, chGlide=90))]


def midi(over):
    t, events = 0.05, []
    for i, (n, d) in enumerate(TUNE):
        events += [[t, 0x90, n, 92], [t + d * BEAT + (over if i < len(TUNE) - 1 else 0), 0x80, n, 0]]
        t += d * BEAT
    return sorted(events, key=lambda e: (e[0], e[1] == 0x90)), t


if __name__ == "__main__":
    if len(sys.argv) < 4: sys.exit(__doc__)
    p = Probe(sys.argv[1], os.path.join(sys.argv[2], "_"))
    jobs = []
    for i, (_, over, how) in enumerate(WAYS):
        events, end = midi(over)
        jobs.append(dict(name=f"l{i}", type="valleyChameleon", seconds=end + 1.2, file=os.path.abspath(sys.argv[3]), set=how, midi=events))
    _, wav = p.run("legato", jobs)
    joints = 0.05 + np.cumsum([d * BEAT for _, d in TUNE])[:-1]
    pieces, at = [], 0.0
    for i, (name, *_) in enumerate(WAYS):
        x = wav(f"l{i}")
        level = np.array([db(np.sqrt((x[k:k + 960] ** 2).mean()) + 1e-9) for k in range(0, len(x) - 960, 480)])
        gaps = [level[int(t * 100) - 2:int(t * 100) + 25].min() - min(np.median(level[int(t * 100) - 20:int(t * 100) - 3]), np.median(level[int(t * 100) + 25:int(t * 100) + 45])) for t in joints]
        print(f"  {int(at // 60)}:{int(at % 60):02d}  {name:18s} en cada unión baja {-np.median(gaps):.1f} dB de mediana y {-min(gaps):.1f} la que más")
        x = x * 10 ** ((-18 - lufs(x, SR)) / 20)
        x[-SR // 2:] *= np.linspace(1, 0, SR // 2)[:, None]
        pieces.append(x); at += len(x) / SR
    y = np.concatenate(pieces)
    save(os.path.join(sys.argv[2], "Chameleon - legato.wav"), y * min(1, 0.89 / np.abs(y).max()))
