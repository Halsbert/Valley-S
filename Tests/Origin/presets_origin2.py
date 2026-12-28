#!/usr/bin/env python3
"""Los presets de fábrica de ORIGIN 2, escritos con unidades de verdad. Los deja en Resources/Origin/Origin2Presets.json.

    python Tests/Origin/presets_origin2.py <Origin_motor_test> <carpeta>

Cada uno se toca con el motor suelto y se le pone el volumen para que todos suenen igual de fuertes (−16 LUFS en su frase; los graves, −17).
"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from medir import SR, db, lufs, off, on
from medir_motor import Motor, toDest

TABLES = "basic pwm sync fold bend vowels throat reese neuro fmbell fmgrowl peak organ digital glass metal breath comb tilt".split()
SOURCES = ["Off"] + [f"LFO {i}" for i in range(1, 9)] + [f"ENV {i}" for i in range(1, 5)] + [f"Macro {i}" for i in range(1, 9)] + ["Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random"]
BEATS = ["8 Bars", "4 Bars", "2 Bars", "1 Bar", "1 Bar D", "1/2 D", "1/2", "1/1 T", "1/4 D", "1/4", "1/2 T", "1/8 D", "1/8", "1/4 T", "1/16 D", "1/16", "1/8 T", "1/32", "1/16 T", "1/64"]
SHAPES = ["Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random"]
MODELS = ["Ladder LP24", "Ladder LP12", "Ladder BP12", "Ladder HP24", "SVF LP12", "SVF LP24", "SVF BP12", "SVF HP12", "SVF HP24", "SVF Notch"]


def hz(f): return round(69 + 12 * float(np.log2(f / 440)), 3)
def synced(n, rate, shape="Sine", **k): return {f"lfo{n}Beats": BEATS.index(rate), f"lfo{n}Shape": SHAPES.index(shape), **{f"lfo{n}{a}": v for a, v in k.items()}}
def running(n, rate, shape="Sine", **k): return {f"lfo{n}Sync": 0, f"lfo{n}Hz": rate, f"lfo{n}Shape": SHAPES.index(shape), **{f"lfo{n}{a}": v for a, v in k.items()}}
def env(n, a, d, s, r): return {f"env{n}Attack": a, f"env{n}Decay": d, f"env{n}Sustain": s, f"env{n}Release": r}
def ladder(name, cut, res=0, drive=0, **k): return dict(filterModel=MODELS.index(name), filterCutoff=hz(cut), filterRes=res, filterDrive=drive, **k)


LINE = [on(0.05, 36, 110), off(0.45, 36), on(0.5, 36, 90), off(0.7, 36), on(0.75, 48, 100), off(0.95, 48), on(1.0, 39, 110), off(1.9, 39)]
CHORD = [on(0.05, 48, 90), on(0.06, 55, 90), on(0.07, 60, 90), on(0.08, 63, 90), off(2.6, 48), off(2.6, 55), off(2.6, 60), off(2.6, 63)]
MELODY = [on(0.05, 60, 100), off(0.45, 60), on(0.5, 63, 90), off(0.95, 63), on(1.0, 67, 110), off(1.9, 67)]

# nombre, categoría, qué es, tablas (A, B, C), macros, rutas (origen, destino, cantidad), mandos, frase
PRESETS = [
    ("Init", "", "One saw, filter open", ("basic",), {}, [], {}, MELODY),

    ("Basalt Reese", "Bass", "Detuned saws that breathe over a steady sub", ("reese", "basic"), {"Movement": 40, "Grit": 30},
     [("LFO 1", "A Position", 34), ("Macro 1", "LFO 1 Rate", 30), ("Macro 2", "Drive", 55), ("LFO 2", "B Fine", 6), ("Mod Wheel", "Cutoff", 30)],
     dict(oscAPos=35, oscALevel=-3, oscBOn=1, oscBLevel=-8, oscBFine=11, oscBPan=0, subOn=1, subLevel=-7, voiceMode=2, glide=70, polyphony=4, **ladder("Ladder LP24", 520, 12, 8),
          filterKey=30, **env(1, 4, 300, 100, 120), **running(1, 0.35), **running(2, 0.17, "Triangle", Trigger=1)), LINE),
    ("Acid Thread", "Bass", "One oscillator, a lot of resonance and a fast filter envelope", ("basic",), {"Squelch": 0, "Decay": 0},
     [("Macro 1", "Resonance", 24), ("Macro 2", "ENV 2 Decay", 40), ("Velocity", "Filter Env", 12)],
     dict(voiceMode=2, glide=55, **ladder("Ladder LP24", 240, 74, 14), filterEnv=34, filterKey=35, **env(2, 0, 210, 0, 120), env2CurveD=70, **env(1, 1, 900, 70, 30)), LINE),
    ("Neuro Talk", "Bass", "A folded sine that speaks in triplets. Hold a note", ("neuro", "throat"), {"Talk": 55, "Bite": 35},
     [("LFO 1", "A Position", 30), ("LFO 1", "B Position", 42), ("LFO 1", "Cutoff", 14), ("Macro 1", "Resonance", 45), ("Macro 2", "Drive", 60)],
     dict(oscAPos=30, oscBOn=1, oscBPos=35, oscBLevel=-4, subOn=1, subLevel=-8, voiceMode=1, **ladder("SVF BP12", 760, 18, 4), filterMix=82, **env(1, 2, 300, 100, 60), **synced(1, "1/8 T", "Triangle")), LINE),
    ("Round Sub", "Bass", "A clean sine with a little knock on top", ("fold",), {"Knock": 35, "Warmth": 15},
     [("ENV 3", "Pitch", 12), ("Macro 1", "A Position", 40), ("Macro 2", "Drive", 60)],
     dict(oscAPos=6, voiceMode=1, **ladder("Ladder LP12", 900, 0, 2), **env(1, 1, 500, 88, 70), **env(3, 0, 38, 0, 40), env3CurveD=80), LINE),

    ("Glass Lead", "Lead", "Bright and slightly unstable. The wheel adds vibrato", ("glass", "basic"), {"Shine": 40, "Bloom": 0},
     [("Mod Wheel", "Pitch", 0.0), ("Macro 1", "A Position", 50), ("LFO 1", "A Position", 10), ("LFO 2", "A Fine", 3), ("LFO 2", "B Fine", -3), ("Macro 2", "ENV 1 Attack", 45)],
     dict(oscAPos=20, oscALevel=-2, oscBOn=1, oscBLevel=-9, oscBFine=6, voiceMode=2, glide=45, **ladder("SVF LP12", 5200, 10, 3), filterEnv=10, **env(2, 0, 500, 20, 300), **env(1, 6, 400, 85, 220), **running(1, 0.6), **running(2, 5.2)), MELODY),
    ("Hollow Square", "Lead", "Pulse width moved by a slow LFO", ("pwm", "pwm"), {"Width": 50}, [("LFO 1", "A Position", 22), ("LFO 1", "B Position", -22), ("Macro 1", "Cutoff", 20)],
     dict(oscAPos=30, oscALevel=-4, oscBOn=1, oscBPos=36, oscBSemi=12, oscBLevel=-12, **ladder("Ladder LP24", 2600, 22, 6), filterKey=50, **env(1, 3, 300, 80, 160), **running(1, 0.8, "Triangle")), MELODY),

    ("Soft Bells", "Keys", "Struck harder, it gets brighter", ("fmbell", "metal"), {"Metal": 30}, [("ENV 3", "A Position", 26), ("Velocity", "A Position", 16), ("Macro 1", "B Level", 45)],
     dict(oscAPos=4, oscBOn=1, oscBPos=20, oscBSemi=12, oscBLevel=-28, **ladder("SVF LP12", 7000, 0, 0), velocity=80, **env(1, 1, 2600, 0, 900), **env(3, 0, 700, 0, 500)), MELODY),
    ("Drawbar Room", "Keys", "Nine bars from dark to full", ("organ", "organ"), {"Bars": 45, "Spin": 40}, [("Macro 1", "A Position", 50), ("LFO 1", "A Pan", 30), ("LFO 1", "B Pan", -30), ("LFO 1", "A Fine", 3), ("Macro 2", "LFO 1 Rate", 30)],
     dict(oscAPos=10, oscALevel=-3, oscBOn=1, oscBPos=30, oscBLevel=-9, oscBFine=4, **ladder("Ladder LP12", 4200, 0, 6), velocity=20, **env(1, 2, 200, 100, 70), **running(1, 1.2, Trigger=1)), CHORD),

    ("Slow Vowels", "Pad", "A choir that never settles on a vowel", ("vowels", "vowels"), {"Mouth": 0, "Air": 35},
     [("LFO 1", "A Position", 40), ("LFO 2", "B Position", 45), ("Macro 1", "A Position", 40), ("Macro 2", "C Level", 60), ("LFO 1", "A Pan", 35), ("LFO 1", "B Pan", -35)],
     dict(oscAPos=40, oscALevel=-5, oscAFine=-6, oscARand=100, oscBOn=1, oscBPos=55, oscBLevel=-5, oscBFine=7, oscBRand=100, oscCOn=1, oscCPos=55, oscCLevel=-34, oscCRand=100,
          **ladder("SVF LP12", 3600, 6, 0), **env(1, 900, 800, 90, 1800), **running(1, 0.11, Trigger=1), **running(2, 0.07, "Triangle", Trigger=1)), CHORD),
    ("Breath Field", "Pad", "Wind and strings", ("breath", "comb"), {"Wind": 50, "Open": 30}, [("Macro 1", "A Level", 25), ("Macro 2", "Cutoff", 30), ("LFO 1", "A Position", 25), ("LFO 2", "B Position", 50)],
     dict(oscAPos=35, oscALevel=-14, oscARand=100, oscBOn=1, oscBPos=20, oscBLevel=-3, oscBRand=100, **ladder("Ladder LP24", 1500, 10, 4), **env(1, 1200, 900, 85, 2400), **running(1, 0.13, "Random", Trigger=1), **running(2, 0.05, "Triangle", Trigger=1)), CHORD),

    ("Tight Pluck", "Pluck", "Short, bright and dry", ("tilt", "basic"), {"Length": 25, "Snap": 50}, [("Macro 1", "ENV 1 Decay", 40), ("Macro 1", "ENV 2 Decay", 40), ("Macro 2", "Filter Env", 25)],
     dict(oscAPos=72, oscBOn=1, oscBPos=75, oscBSemi=-12, oscBLevel=-10, **ladder("Ladder LP24", 420, 20, 6), filterEnv=40, filterKey=60, **env(1, 0, 340, 0, 220), **env(2, 0, 170, 0, 160), env2CurveD=65), MELODY),
    ("Gate Chords", "Rhythm", "Chops a held chord in sixteenths, in time with the song", ("sync", "basic"), {"Tone": 45}, [("LFO 1", "Volume", -75), ("LFO 2", "Cutoff", 18), ("Macro 1", "Cutoff", 25)],
     dict(oscAPos=30, oscALevel=-5, oscBOn=1, oscBFine=9, oscBLevel=-6, **ladder("SVF LP24", 1100, 16, 5), **env(1, 2, 300, 100, 90), **synced(1, "1/8", "Square", Trigger=1, Polarity=1, Phase=180), **synced(2, "1 Bar", "Triangle", Trigger=1)), CHORD),
]


def build(p):
    name, category, about, tables, macros, routes, values, _ = p
    values = {k: v for k, v in values.items()}
    for i, (label, amount) in enumerate(macros.items(), 1):
        if amount: values[f"macro{i}"] = amount
    slot = 0
    for source, dest, amount in routes:
        if not amount: continue
        slot += 1
        values.update({f"mod{slot}Source": SOURCES.index(source), f"mod{slot}Dest": toDest(dest), f"mod{slot}Amount": amount})
    return dict(format="valley.origin2", version=1, name=name, category=category, about=about, tables=[*tables, *["basic"] * (3 - len(tables))],
                **({"macros": [*macros, *[""] * (8 - len(macros))]} if macros else {}), params=values)


if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    motor, patches = Motor(sys.argv[1], sys.argv[2]), [build(p) for p in PRESETS]
    for turn in range(3):
        jobs = [dict(name=f"p{i}", seconds=5, bpm=128, playing=1, set={**{f"table{'ABC'[k]}": TABLES.index(t) for k, t in enumerate(x["tables"])}, **x["params"]}, midi=PRESETS[i][7]) for i, x in enumerate(patches)]
        _, wav = motor.run("presets", jobs)
        for i, x in enumerate(patches):
            y = wav(f"p{i}")
            loud, peak = lufs(y[int(0.05 * SR):int(2.6 * SR)], SR), float(db(np.abs(y).max()))
            if turn == 2: print(f"  {x['name']:14s} {loud:6.1f} LUFS · pico {peak:6.1f} dBFS · volumen {x['params'].get('volume', -6):+.1f} dB")
            elif x["name"] != "Init":
                goal = {"Bass": -17, "Pluck": -20}.get(x["category"], -16)       # un pluck suena más seguido que en esta frase
                x["params"]["volume"] = round(float(np.clip(x["params"].get("volume", -6) + min(goal - loud, -1.5 - peak), -40, 6)), 1)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Resources", "Origin", "Origin2Presets.json")
    with open(out, "w", encoding="utf8", newline="\n") as f:
        f.write("[\n" + ",\n".join("  " + json.dumps(x, ensure_ascii=False) for x in patches) + "\n]\n")
    print(f"{len(patches)} presets en {os.path.normpath(out)}")
