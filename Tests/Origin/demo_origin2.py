#!/usr/bin/env python3
"""Audio para escuchar ORIGIN 2, con el MIDI de cada frase, y una comparación con el ORIGIN de siempre al mismo volumen.

    python Tests/Origin/demo_origin2.py "<Valley S>" <carpeta>

Toca el instrumento de verdad dentro de Valley (--origin-probe). WAV de 24 bits a 48 kHz. Necesita numpy y scipy.
"""
import json, os, struct, sys
import numpy as np
from scipy.io import wavfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from medir import CLEAN, Probe, SR, db, lufs, own_table
from medir_motor import BARE

HERE = os.path.dirname(os.path.abspath(__file__))
PRESETS = [p["name"] for p in json.load(open(os.path.join(HERE, "..", "..", "Resources", "Origin", "Origin2Presets.json"), encoding="utf8"))]


def line(notes, step, length=0.9, start=0.0, vel=100):
    """Una nota por paso; None es silencio, y una tupla (nota, pasos, ligada) dura más."""
    out, t = [], start
    for i, n in enumerate(notes):
        n, k, tied = n if isinstance(n, tuple) else (n, 1, False)
        if n is not None: out.append((t, step * k + 0.06 if tied else step * k * length, n, vel - (0 if i % 4 == 0 else 14)))
        t += step * k
    return out


ACID = [41, 41, 53, (41, 1, True), 44, 41, 53, (51, 1, True), 41, 41, 48, 41, (56, 1, True), 53, 51, 48]
CHORDS = [(0, [41, 56, 60, 63, 67]), (4, [37, 56, 60, 63, 65]), (8, [44, 55, 60, 63, 67]), (12, [39, 55, 58, 62, 65])]
# preset, pulsos por minuto, pulsos, notas (pulso, duración, nota, fuerza), controles (pulso, número, valor)
PHRASES = [
    ("Basalt Reese", 140, 16, [(0, 3.4, 41, 110), (3.5, 0.6, 44, 95), (4, 2.6, 41, 105), (6.5, 0.45, 53, 90), (7, 1.05, 39, 100), (8, 3.4, 41, 110), (11.5, 0.6, 46, 95), (12, 2.1, 44, 105), (14, 2.0, 36, 110)], [(b, 1, int(127 * max(0, (b - 8) / 8))) for b in np.arange(0, 16, 0.25)]),
    ("Acid Thread", 136, 16, line(ACID * 4, 0.25), []),
    ("Neuro Talk", 150, 16, [(0, 1.9, 41, 110), (2, 0.9, 41, 95), (3, 0.9, 44, 95), (4, 2.9, 39, 110), (7, 0.9, 51, 100), (8, 1.9, 41, 110), (10, 0.9, 53, 95), (11, 0.9, 41, 95), (12, 3.8, 36, 115)], []),
    ("Round Sub", 124, 16, line([41, None, None, 41, None, 44, None, 41, 39, None, None, 39, None, 36, 39, None] * 2, 0.5, 0.8), []),
    ("Glass Lead", 100, 16, [(0, 1.05, 72, 100), (1, 1.05, 75, 95), (2, 2.05, 79, 105), (4, 1.05, 77, 95), (5, 1.05, 75, 95), (6, 1.9, 72, 100), (8, 1.05, 70, 95), (9, 1.05, 72, 95), (10, 2.05, 75, 105), (12, 3.6, 67, 100)], []),
    ("Tight Pluck", 128, 16, line([65, 72, 68, 75, 72, 80, 75, 72, 61, 68, 65, 72, 68, 77, 72, 68] * 2, 0.5, 0.6), []),
    ("Soft Bells", 90, 16, line([77, None, 72, 80, None, 75, None, 84, 73, None, 68, 77, None, 72, None, 80] * 2, 0.5, 0.95, vel=90), []),
    ("Slow Vowels", 80, 16, [(b, 3.9, n, 84) for b, ns in CHORDS for n in ns], []),
    ("Gate Chords", 128, 16, [(b, 3.95, n, 92) for b, ns in CHORDS for n in ns[1:]], []),
]


def save(path, x):
    y = np.clip(np.round(x * 8388607), -8388608, 8388607).astype(np.int32)
    raw = (y.reshape(-1).astype("<i4").view(np.uint8).reshape(-1, 4)[:, :3]).tobytes()
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(raw)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, SR, SR * 6, 6, 24) + b"data" + struct.pack("<I", len(raw)) + raw)


def save_midi(path, bpm, notes, controls):
    events = [(b, 0x90, n, v) for b, _, n, v in notes] + [(b + d, 0x80, n, 0) for b, d, n, _ in notes] + [(b, 0xB0, c, v) for b, c, v in controls]
    events.sort(key=lambda e: (e[0], e[1] == 0x90))
    def var(n):
        out = [n & 127]
        while n > 127: n >>= 7; out.insert(0, 128 | (n & 127))
        return bytes(out)
    body, last = b"\x00\xff\x51\x03" + struct.pack(">I", int(60e6 / bpm))[1:], 0
    for b, *m in events:
        t = int(round(b * 480)); body += var(t - last) + bytes(int(v) for v in m); last = t
    body += b"\x00\xff\x2f\x00"
    with open(path, "wb") as f: f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(body)) + body)


def main(exe, out):
    os.makedirs(out, exist_ok=True)
    p = Probe(exe, os.path.join(out, "_"))
    jobs = []
    for name, bpm, beats, notes, controls in PHRASES:
        beat = 60 / bpm
        midi = [[b * beat, 0x90, n, v] for b, _, n, v in notes] + [[(b + d) * beat, 0x80, n, 0] for b, d, n, _ in notes] + [[b * beat, 0xB0, c, v] for b, c, v in controls]
        jobs.append(dict(name=name, type="valleyOrigin2", preset=PRESETS.index(name) + 1, bpm=bpm, playing=True, seconds=beats * beat + 2.5, midi=midi))
    _, wav = p.run("frases", jobs)
    pieces, at = [], 0.0
    for i, (name, bpm, beats, notes, controls) in enumerate(PHRASES, 1):
        x = wav(name)
        fade = np.ones(len(x)); fade[-SR // 2:] = np.linspace(1, 0, SR // 2)
        x = x * fade[:, None]
        save(os.path.join(out, f"{i} {name}.wav"), x)
        save_midi(os.path.join(out, f"{i} {name}.mid"), bpm, notes, controls)
        print(f"  {int(at // 60)}:{int(at % 60):02d}  {name:13s} {lufs(x[:-2 * SR], SR):6.1f} LUFS, pico {db(np.abs(x).max()):.1f} dBFS")
        pieces.append(x); at += len(x) / SR
    save(os.path.join(out, "ORIGIN 2 - todos.wav"), np.concatenate(pieces))

    # Lo mismo en los dos: una sierra que sube, el filtro abriéndose y un acorde de senos. Cada pareja, al mismo volumen
    up = [n for i, k in enumerate((60, 67, 72, 79, 84, 91, 96, 103)) for n in ([i * 0.45 + 0.05, 0x90, k, 100], [i * 0.45 + 0.47, 0x80, k, 0])]
    hold, chord = [[0.05, 0x90, 45, 100], [4.0, 0x80, 45, 0]], [e for k in (57, 61, 64) for e in ([0.05, 0x90, k, 100], [3.0, 0x80, k, 0])]
    sweep = [(t, 100 * (160 ** (t / 3.6))) for t in np.arange(0, 3.7, 0.02)]
    old = dict(CLEAN, attack=2, release=60)
    pairs = [
        ("sierra que sube, con el filtro abierto", 3.9, up, dict(set=dict(old, oscAmode=6, oscAlevel=60), file=own_table(p)), dict(set=dict(BARE))),
        ("filtro ladder abriéndose de 100 Hz a 16 kHz, con resonancia", 4.2, hold, dict(set=dict(old, oscAmode=0, oscAshape=100, oscAlevel=60, filterModel=1, res=70, cut=100), moves=[[float(t), "cut", float(f)] for t, f in sweep]),
         dict(set=dict(BARE, filterOn=1, filterRes=55, filterCutoff=43.3), moves=[[float(t), "filterCutoff", float(69 + 12 * np.log2(f / 440))] for t, f in sweep])),
        ("acorde de tres senos, con algo de Drive", 3.3, chord, dict(set=dict(old, oscAmode=1, oscAlevel=90, drive=20)), dict(set=dict(BARE, oscAPos=0, filterOn=1, filterDrive=3))),
    ]
    jobs = [dict(name=f"{side}{i}", type=kind, seconds=s, midi=m, **job) for i, (_, s, m, a, b) in enumerate(pairs) for side, kind, job in (("antes", "valleyOrigin", a), ("ahora", "valleyOrigin2", b))]
    _, wav = p.run("comparacion", jobs)
    pieces, at = [], 0.0
    for i, (what, *_ ) in enumerate(pairs):
        for side in ("antes", "ahora"):
            x = wav(f"{side}{i}")
            x = x * 10 ** ((-18 - lufs(x, SR)) / 20)
            x = x * min(1, 0.89 / np.abs(x).max())
            print(f"  {int(at // 60)}:{int(at % 60):02d}  {'ORIGIN  ' if side == 'antes' else 'ORIGIN 2'}  {what}")
            pieces += [x, np.zeros((SR // 2, 2))]; at += len(x) / SR + 0.5
    save(os.path.join(out, "ORIGIN y ORIGIN 2.wav"), np.concatenate(pieces))


if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
