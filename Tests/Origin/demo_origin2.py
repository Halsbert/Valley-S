#!/usr/bin/env python3
"""Audio para escuchar ORIGIN 2, con el MIDI de cada frase, y una comparación con el ORIGIN de siempre al mismo volumen.

    python Tests/Origin/demo_origin2.py "<Valley S>" <carpeta> [fase]      # sin fase, todo; 1: las tablas, el filtro y la comparación; 2: las fuentes nuevas; 3: los dos filtros y la saturación; 4: los efectos y el secuenciador; 5: el banco de escucha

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
def ramp(number, points, step=0.25):
    """Un control MIDI que va en rectas de un punto (pulso, valor) al siguiente."""
    at, to = zip(*points)
    return [(float(b), number, int(round(np.interp(b, at, to)))) for b in np.arange(at[0], at[-1] + step / 2, step)]


# preset, pulsos por minuto, pulsos, notas (pulso, duración, nota, fuerza), controles (pulso, número, valor) y, si los hay, mandos que se mueven (pulso, mando, valor)
FIRST = [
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
SECOND = [
    ("Split Jaw", 142, 16, [(0, 1.4, 41, 112), (1.5, 0.4, 41, 90), (2, 0.9, 44, 104), (3, 0.9, 41, 98), (4, 1.9, 39, 112), (6, 0.9, 51, 96), (7, 0.9, 48, 96), (8, 1.4, 41, 112), (9.5, 0.4, 53, 90), (10, 0.9, 41, 100), (11, 0.9, 46, 98), (12, 3.7, 36, 114)], ramp(1, [(8, 0), (15.5, 110)])),
    ("Buckle", 130, 16, line([41, None, None, 41, None, 41, 44, None, 41, None, 53, None, 39, None, 36, 39] * 4, 0.25, 0.85, vel=112), []),
    ("Iron Stab", 140, 16, [(b + o, 0.3, n, v) for o in (0, 8) for b, n, v in ((0, 53, 112), (0.75, 53, 84), (1.5, 53, 100), (2.75, 56, 96), (3.5, 53, 88), (4, 51, 112), (4.75, 51, 84), (5.5, 51, 100), (6.75, 48, 96), (7.5, 46, 104))], []),
    ("Seven Lanes", 138, 16, [(0, 1.45, 65, 108), (1.5, 0.45, 68, 96), (2, 1.45, 72, 108), (3.5, 0.45, 70, 96), (4, 2.9, 68, 108), (7, 0.9, 67, 96), (8, 1.45, 65, 108), (9.5, 0.45, 68, 96), (10, 1.45, 75, 110), (11.5, 0.45, 73, 96), (12, 3.6, 72, 112)], ramp(1, [(8, 0), (15, 127)])),
    ("Torn Sync", 132, 16, [(0, 1.55, 53, 108), (1.5, 0.55, 56, 96), (2, 1.05, 60, 108), (3, 0.95, 58, 98), (4, 1.55, 56, 108), (5.5, 0.55, 55, 96), (6, 1.9, 53, 104), (8, 1.05, 65, 112), (9, 1.05, 63, 100), (10, 1.05, 60, 104), (11, 0.95, 58, 100), (12, 3.6, 53, 112)], ramp(1, [(12, 0), (14, 80), (15.5, 0)])),
    ("Reed Fold", 92, 16, [(0, 1.55, 60, 96), (1.5, 0.55, 63, 90), (2, 1.9, 65, 104), (4, 1.05, 67, 96), (5, 1.05, 65, 92), (6, 1.9, 63, 96), (8, 1.55, 72, 108), (9.5, 0.55, 70, 92), (10, 1.05, 68, 98), (11, 0.95, 67, 92), (12, 3.6, 65, 104)], ramp(1, [(2, 0), (3.5, 60), (4, 0)]) + ramp(1, [(8, 0), (9, 90), (11.5, 10), (12, 10), (14, 110), (15.5, 0)])),
    ("Tine Box", 84, 16, [(b + 0.012 * i, d, n, v + 3 * i) for b, d, ns, v in ((0, 1.9, [41, 56, 60, 63], 58), (2, 1.9, [56, 60, 63, 67], 78), (4, 1.9, [37, 56, 60, 65], 70), (6, 1.9, [56, 60, 63, 68], 96), (8, 1.9, [44, 55, 60, 63], 66), (10, 1.9, [55, 60, 63, 70], 90), (12, 3.8, [39, 55, 58, 62, 65], 108)) for i, n in enumerate(ns)], []),
    ("Bent Bars", 104, 16, line([65, None, 72, 77, None, 75, 72, None, 68, None, 75, 80, None, 79, 75, None] * 2, 0.5, 0.95, vel=100), [], [(b, "macro1", 40 + 60 * max(0, (b - 8) / 8)) for b in np.arange(0, 16, 0.25)]),
    ("Frozen Choir", 72, 16, [(b, 3.95, n, 84) for b, ns in CHORDS for n in ns], [], [(b, "macro1", 25 + 60 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Passing Light", 76, 16, [(b, 3.95, n, 88) for b, ns in CHORDS for n in ns[:4]], [], [(b, "macro1", 20 + 70 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Rain Room", 60, 12, [(0, 11.5, 48, 90), (4, 7.5, 55, 80)], []),
    ("Loose Wire", 124, 16, [(0, 3.9, 41, 108), (4, 3.9, 44, 104), (8, 3.9, 39, 108), (12, 3.9, 36, 112)], []),
]
THIRD = [
    ("Low Current", 134, 16, [(b, d, n, v) for o, k in ((0, 0), (8, 1)) for b, d, n, v in ((o, 1.4, 41, 45 + 75 * k), (o + 1.5, 0.45, 41, 40 + 70 * k), (o + 2, 0.9, 44, 48 + 72 * k), (o + 3, 0.9, 41, 42 + 70 * k), (o + 4, 1.4, 39, 45 + 75 * k), (o + 5.5, 0.45, 51, 40 + 70 * k), (o + 6, 1.9, 36, 50 + 75 * k))], []),
    ("Two Mouths", 146, 16, [(0, 1.9, 41, 110), (2, 0.9, 41, 96), (3, 0.9, 46, 98), (4, 1.4, 44, 110), (5.5, 0.4, 44, 92), (6, 1.9, 39, 104), (8, 1.9, 41, 112), (10, 0.9, 53, 98), (11, 0.9, 48, 96), (12, 3.7, 36, 114)], [], [(b, "macro1", 30 + 60 * max(0, (b - 8) / 8)) for b in np.arange(0, 16, 0.25)]),
    ("Wire Pluck", 112, 16, line([53, 60, 65, 68, 72, 68, 65, 60, 49, 56, 60, 65, 68, 65, 60, 56] * 2, 0.5, 0.98, vel=104), [], [(b, "macro1", 20 + 70 * max(0, (b - 8) / 8)) for b in np.arange(0, 16, 0.25)]),
    ("Hollow Pipe", 84, 16, [(0, 1.55, 65, 98), (1.5, 0.55, 68, 90), (2, 1.9, 72, 104), (4, 1.05, 70, 96), (5, 1.05, 68, 92), (6, 1.9, 65, 98), (8, 1.55, 77, 108), (9.5, 0.55, 75, 94), (10, 1.05, 72, 98), (11, 0.95, 68, 92), (12, 3.6, 65, 104)], ramp(1, [(0, 0), (8, 0), (9, 100), (11, 0), (13, 110), (15.5, 0)])),
    ("Tide Line", 72, 16, [(b, 3.95, n, 88) for b, ns in CHORDS for n in ns[:4]], [], [(b, "macro1", 70 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Paper Choir", 70, 16, [(b, 3.95, n, 88) for b, ns in CHORDS for n in ns[1:]], [], [(b, "macro1", 100 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Rust Gate", 134, 16, [(b, 3.95, n, 92) for b, ns in CHORDS for n in ns[1:]], [], [(b, "macro1", 15 + 75 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Valve Bars", 104, 16, line([65, 68, 72, 75, 72, 68, 65, 63], 0.5, 0.95, vel=90) + [(b + 4, d, n, 96) for b, d, ns in ((0, 1.9, [53, 60, 65, 68]), (2, 1.9, [51, 58, 63, 67]), (4, 1.9, [49, 56, 61, 65]), (6, 0.9, [51, 58, 63, 67]), (7, 4.4, [53, 60, 65, 68, 72])) for n in ns], ramp(1, [(4, 0), (11, 0), (15, 110)])),
]

FOURTH = [
    ("Rail Yard", 146, 16, [(0, 1.45, 41, 112), (1.5, 0.45, 41, 92), (2, 1.9, 44, 104), (4, 1.45, 39, 110), (5.5, 0.45, 51, 94), (6, 1.9, 36, 108), (8, 1.45, 41, 112), (9.5, 0.45, 53, 94), (10, 1.9, 46, 104), (12, 3.6, 36, 114)], ramp(1, [(0, 0), (7, 0), (8, 90), (15, 127)]), [(b, "macro2", 20 + 70 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Step Ritual", 142, 16, [(0, 7.9, 41, 110), (8, 3.9, 44, 108), (12, 3.6, 39, 112)], [], [(b, "macro2", 10 + 80 * max(0, (b - 6) / 10)) for b in np.arange(0, 16, 0.25)]),
    ("Loose Change", 124, 16, [(0, 3.9, 65, 100), (4, 3.9, 61, 98), (8, 3.9, 68, 102), (12, 3.6, 63, 98)], []),
    ("Nightbus Keys", 86, 16, [(b + 0.012 * i, d, n, v) for b, d, ns, v in ((0, 1.8, [41, 60, 63, 68], 82), (2.5, 0.8, [72], 90), (4, 1.8, [37, 60, 63, 65], 80), (6.5, 0.8, [75], 92), (8, 1.8, [44, 60, 63, 67], 84), (10.5, 0.8, [79], 98), (12, 3.0, [39, 58, 62, 65], 80)) for i, n in enumerate(ns)], []),
    ("Drowned Chapel", 70, 16, [(b, 3.6, n, 88) for b, ns in CHORDS for n in ns[1:]], [], [(b, "macro2", 20 + 60 * b / 16) for b in np.arange(0, 16, 0.25)]),
    ("Comet Tail", 134, 16, [(0, 1.45, 65, 108), (1.5, 0.45, 68, 96), (2, 1.45, 72, 108), (3.5, 0.45, 70, 96), (4, 2.0, 68, 108), (8, 1.45, 65, 108), (9.5, 0.45, 68, 96), (10, 1.45, 75, 110), (11.5, 0.45, 73, 96), (12, 2.0, 72, 110)], ramp(1, [(4.5, 0), (5.5, 110), (6, 0), (12.5, 0), (13.5, 120)])),
    ("Under the Floor", 140, 16, [(b + o, 0.3, n, v) for o in (0, 8) for b, ns, v in ((0, (53, 60, 65, 68), 112), (1.5, (53, 60, 65, 68), 92), (3.5, (51, 58, 63, 67), 100), (4.75, (51, 58, 63, 67), 88), (6.5, (49, 56, 61, 65), 106)) for n in ns], [], [(b, "macro1", 20 + 70 * b / 16) for b in np.arange(0, 16, 0.25)]),
]

# Los seis del encargo. Slow Fault y Glass Insects llevan las grabaciones de VCSL (CC0)
PRESSURE = [(0, 1.9, 41, 110), (2, 0.9, 41, 96), (3, 0.9, 44, 100), (4, 2.9, 39, 110), (7, 0.9, 36, 104), (8, 1.9, 41, 112), (10, 1.9, 46, 100), (12, 3.6, 36, 114)]
BANK = [
    ("Basalt Motion", 140, 24, [(0, 7.6, 36, 110)] + [(8 + b, d, n, v) for o in (0, 8) for b, d, n, v in ((o, 0.7, 41, 112), (o + 0.75, 0.4, 41, 92), (o + 1.5, 0.9, 44, 104), (o + 2.75, 0.2, 53, 88), (o + 3, 0.9, 41, 104), (o + 4.5, 0.4, 39, 100), (o + 5, 0.7, 39, 110), (o + 6.25, 0.2, 51, 90), (o + 6.5, 1.3, 36, 112))], [],
     [(b, "macro1", 10 + 80 * b / 8 if b < 8 else 35) for b in np.arange(0, 9, 0.125)] + [(b, "macro2", 25 + 60 * max(0, np.sin((b - 16) / 8 * np.pi))) for b in np.arange(16, 24, 0.125)]),
    ("Low Pressure Clean", 140, 16, PRESSURE, []), ("Low Pressure", 140, 16, PRESSURE, []), ("Low Pressure Extreme", 140, 16, PRESSURE, []),
    ("Split Current", 174, 32, [(0, 3.1, 41, 110), (3, 1.1, 44, 100), (4, 3.9, 39, 110), (8, 0.3, 41, 112), (8.75, 0.3, 41, 96), (9.5, 0.3, 53, 104), (10.5, 0.3, 41, 100), (11.25, 0.3, 44, 96), (12, 1.6, 39, 110), (14, 1.6, 51, 104),
                                (16, 0.9, 36, 112), (17, 0.9, 48, 100), (18, 0.9, 36, 108), (19, 0.9, 48, 100), (20, 3.9, 41, 110), (24, 7.4, 36, 112)], [], [(b, "macro1", 100 * max(0, (b - 20) / 11)) for b in np.arange(0, 32, 0.25)]),
    ("Glass Insects", 128, 24, [(0, 7.9, 60, 100), (8, 1.4, 60, 104), (10, 0.4, 65, 96), (11, 0.9, 60, 100), (12, 3.9, 56, 100), (16, 7.6, 63, 104)], [], [(b, "macro2", 100 * ((int(b * 4) * 7) % 11) / 10 if b >= 16 else 30) for b in np.arange(12, 24, 0.25)]),
    ("Slow Fault", 60, 40, [(0, 30, 36, 115)], []),
    ("Warm Circuit", 84, 32, [(b + o + 0.01 * i, 3.6, n, v) for o, v in ((0, 52), (16, 112)) for b, ns in CHORDS for i, n in enumerate(ns)], [], [(b, "macro1", 0 if b < 16 else 45) for b in np.arange(0, 32, 1.0)]),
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


def play(p, out, phrases, group, title, first):
    """Una frase por preset, cada una en su archivo con su MIDI, y todas seguidas."""
    jobs = []
    for name, bpm, beats, notes, controls, *moves in phrases:
        beat = 60 / bpm
        midi = [[b * beat, 0x90, n, v] for b, _, n, v in notes] + [[(b + d) * beat, 0x80, n, 0] for b, d, n, _ in notes] + [[b * beat, 0xB0, c, v] for b, c, v in controls]
        jobs.append(dict(name=name, type="valleyOrigin2", preset=PRESETS.index(name) + 1, bpm=bpm, playing=True, seconds=beats * beat + 2.5, midi=midi, **(dict(moves=[[float(b * beat), what, float(v)] for b, what, v in moves[0]]) if moves else {})))
    _, wav = p.run(group, jobs)
    pieces, at = [], 0.0
    for i, (name, bpm, beats, notes, controls, *moves) in enumerate(phrases, first):
        x = wav(name)
        fade = np.ones(len(x)); fade[-SR // 2:] = np.linspace(1, 0, SR // 2)
        x = x * fade[:, None]
        save(os.path.join(out, f"{i:02d} {name}.wav"), x)
        save_midi(os.path.join(out, f"{i:02d} {name}.mid"), bpm, notes, controls)
        print(f"  {int(at // 60)}:{int(at % 60):02d}  {name:13s} {lufs(x[:-2 * SR], SR):6.1f} LUFS, pico {db(np.abs(x).max()):.1f} dBFS" + (f" ({moves[0][0][1]} se mueve)" if moves else ""))
        pieces.append(x); at += len(x) / SR
    save(os.path.join(out, title), np.concatenate(pieces))


def main(exe, out, phase=0):
    os.makedirs(out, exist_ok=True)
    p = Probe(exe, os.path.join(out, "_"))
    if phase in (0, 1): play(p, out, FIRST, "frases", "ORIGIN 2 - tablas y filtro.wav", 1); compare(p, out)
    if phase in (0, 2): play(p, out, SECOND, "frases2", "ORIGIN 2 - fuentes nuevas.wav", len(FIRST) + 1)
    if phase in (0, 3): play(p, out, THIRD, "frases3", "ORIGIN 2 - filtros y saturacion.wav", len(FIRST) + len(SECOND) + 1); curves(p, out)

    if phase in (0, 4): play(p, out, FOURTH, "frases4", "ORIGIN 2 - efectos y secuenciador.wav", len(FIRST) + len(SECOND) + len(THIRD) + 1); effects(p, out)
    if phase in (0, 5): play(p, out, BANK, "banco", "ORIGIN 2 - banco de escucha.wav", len(FIRST) + len(SECOND) + len(THIRD) + len(FOURTH) + 1); states(p, out)


def states(p, out):
    """La misma frase en parejas, al mismo volumen: Low Pressure con sus tres saturaciones, y Warm Circuit estable y orgánico."""
    beat = 60 / 140
    bass = [e for b, d, n, v in PRESSURE[:5] for e in ([b * beat + 0.05, 0x90, n, v], [(b + d) * beat + 0.05, 0x80, n, 0])]
    chords = [e for b, ns in CHORDS[:2] for n in ns for e in ([b * 0.6 + 0.05, 0x90, n, 92], [b * 0.6 + 2.2, 0x80, n, 0])]
    still = dict(drift=0, variance=0, macro1=0)
    jobs = [("Low Pressure, limpio", "Low Pressure Clean", bass, {}), ("Low Pressure, cálido", "Low Pressure", bass, {}), ("Low Pressure, extremo", "Low Pressure Extreme", bass, {}), ("Warm Circuit, estable", "Warm Circuit", chords, still), ("Warm Circuit, orgánico", "Warm Circuit", chords, dict(drift=60, variance=60))]
    _, wav = p.run("estados", [dict(name=f"e{i}", type="valleyOrigin2", preset=PRESETS.index(n) + 1, bpm=140, seconds=5.2, midi=m, set=x) for i, (_, n, m, x) in enumerate(jobs)])
    pieces, at = [], 0.0
    for i, (title, *_) in enumerate(jobs):
        x = wav(f"e{i}")
        x = x * np.minimum(1, np.linspace(12, 0, len(x)))[:, None] * 10 ** ((-18 - lufs(x, SR)) / 20)
        print(f"  {int(at // 60)}:{int(at % 60):02d}  {title}")
        pieces += [x, np.zeros((SR // 4, 2))]; at += len(x) / SR + 0.25
    y = np.concatenate(pieces)
    save(os.path.join(out, "Banco de escucha - A y B al mismo volumen.wav"), y * min(1, 0.89 / np.abs(y).max()))


def effects(p, out):
    """La misma frase, seca y con cada efecto, al mismo volumen."""
    notes = [e for b, d, ns in ((0, 0.4, (48, 60, 63, 67)), (0.75, 0.25, (48, 60, 63, 67)), (1.5, 0.9, (44, 60, 63, 68))) for n in ns for e in ([b + 0.05, 0x90, n, 100], [b + d + 0.05, 0x80, n, 0])]
    base = dict(BARE, oscAUnison=3, oscADetune=9, oscAWidth=50, oscALevel=-6, filterOn=1, filterCutoff=92, filterRes=12, env1Decay=300, env1Sustain=70, env1Release=90)
    how = {"seco": {}, "Drive": dict(fxDriveAmount=20), "EQ": dict(fxEqLowGain=5, fxEqMid1Gain=-7, fxEqHighGain=6), "Multiband": dict(fxMultiDown=80, fxMultiUp=60), "Chorus": dict(fxChorusMix=60, fxChorusDepth=55), "Phaser": dict(fxPhaserMix=60, fxPhaserRate=0.6),
           "Delay": dict(fxDelayMode=1, fxDelayMix=35, fxDelaySync=0, fxDelayTime=280), "Reverb": dict(fxReverbMix=35)}
    jobs = [dict(name=k, type="valleyOrigin2", seconds=4.6, midi=notes, set=dict(base, **({f"fx{dict(EQ='Eq', Multiband='Multi').get(k, k)}On": 1} if x else {}), **x)) for k, x in how.items()]
    _, wav = p.run("efectos", jobs)
    pieces, at = [], 0.0
    for k in how:
        x = wav(k)
        x = x * np.minimum(1, np.linspace(9, 0, len(x)))[:, None]
        trim = -18 - lufs(x[:3 * SR], SR)
        x = x * 10 ** (trim / 20)
        print(f"  {int(at // 60)}:{int(at % 60):02d}  {k} (ajuste {trim:+.1f} dB)")
        pieces.append(x); at += len(x) / SR
    y = np.concatenate(pieces)
    save(os.path.join(out, "Los siete efectos, uno a uno.wav"), y * min(1, 0.89 / np.abs(y).max()))


def curves(p, out):
    """La misma línea de bajo y el mismo acorde, limpios y con cada curva, todos al mismo volumen. La última satura todas las frecuencias, para comparar con los graves protegidos."""
    bass, chord = [e for b, d, n, v in ((0, 0.85, 41, 110), (0.9, 0.25, 41, 90), (1.2, 0.55, 44, 100), (1.8, 0.55, 39, 100), (2.4, 1.0, 36, 112)) for e in ([b + 0.05, 0x90, n, v], [b + d + 0.05, 0x80, n, 0])], [e for k in (53, 60, 63, 68) for e in ([0.05, 0x90, k, 96], [2.6, 0x80, k, 0])]
    sources = {"bajo": (bass, dict(BARE, oscBOn=1, oscBPos=50, oscBFine=9, oscBLevel=-4, voiceMode=2, filterOn=1, filterCutoff=80, filterRes=18, velocity=60)), "acorde": (chord, dict(BARE, filterOn=1, filterCutoff=96, volume=-12))}
    how = {"sin saturar": {}, "Warm": dict(satType=0), "Soft Clip": dict(satType=1), "Fold": dict(satType=2), "Warm, sin proteger nada": dict(satType=0, satProtect=24, satTone=135)}
    jobs = [dict(name=f"{s}{i}", type="valleyOrigin2", seconds=3.6, midi=m, set=dict(base, **(dict(satOn=1, satDrive=24, **x) if x else {}))) for s, (m, base) in sources.items() for i, x in enumerate(how.values())]
    _, wav = p.run("curvas", jobs)
    pieces, at = [], 0.0
    for s in sources:
        for i, name in enumerate(how):
            x = wav(f"{s}{i}")
            trim = -18 - lufs(x, SR)
            x = x * 10 ** (trim / 20)
            print(f"  {int(at // 60)}:{int(at % 60):02d}  {s}, {name} (ajuste {trim:+.1f} dB)")
            pieces += [x, np.zeros((SR // 4, 2))]; at += len(x) / SR + 0.25
    y = np.concatenate(pieces)
    save(os.path.join(out, "Saturacion - las tres curvas.wav"), y * min(1, 0.89 / np.abs(y).max()))


def compare(p, out):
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
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 0)
