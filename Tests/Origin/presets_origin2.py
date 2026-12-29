#!/usr/bin/env python3
"""Los presets de fábrica de ORIGIN, escritos con unidades de verdad. Los deja en Resources/Origin/Origin2Presets.json.

    python Tests/Origin/presets_origin2.py <Origin_motor_test> <carpeta>

Cada uno se toca con el motor suelto y se le pone el volumen para que todos suenen igual de fuertes (−16 LUFS en su frase; los graves, −17), sin que ningún pico pase de −3,5 dBFS.
Los que ya estaban y no han cambiado conservan su volumen: un preset publicado no se mueve porque cambie la medida.
"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from medir import SR, db, lufs, off, on
from medir_motor import Motor, toDest

TABLES = "basic pwm sync fold bend vowels throat reese neuro fmbell fmgrowl peak organ digital glass metal breath comb tilt".split()
SOURCES = ["Off"] + [f"LFO {i}" for i in range(1, 9)] + [f"ENV {i}" for i in range(1, 5)] + [f"Macro {i}" for i in range(1, 9)] + ["Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random", "Sequencer", "Follower"]
BEATS = ["8 Bars", "4 Bars", "2 Bars", "1 Bar", "1 Bar D", "1/2 D", "1/2", "1/1 T", "1/4 D", "1/4", "1/2 T", "1/8 D", "1/8", "1/4 T", "1/16 D", "1/16", "1/8 T", "1/32", "1/16 T", "1/64"]
SHAPES = ["Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random", "Drawn"]
FX = ["Drive", "Eq", "Multi", "Chorus", "Phaser", "Delay", "Reverb"]
TUBE, SOFTFX, HARD, FOLDFX = range(4)               # Tipo del Drive de los efectos
TEXTURES = ["choir", "strings", "glass", "breath", "metal", "felt", "circuit", "rain", "glasses", "piano"]
OFF, PM, FM, AM, RING, SYNC = range(6)              # Mod Type
A, B, C, SUB = range(4)                             # Mod Source
BEND, ASYM, FORMANT = 1, 2, 3                       # Warp
GRAINS, HARMONIC = 1, 2                             # Engine
MODELS = ["Ladder LP24", "Ladder LP12", "Ladder BP12", "Ladder HP24", "SVF LP12", "SVF LP24", "SVF BP12", "SVF HP12", "SVF HP24", "SVF Notch", "SVF Morph 12", "Formant", "Comb +", "Comb -",
          "Ladder Lowpass 6", "Ladder Lowpass 18", "Ladder Bandpass 24", "Ladder Highpass 12", "Ladder Notch", "Ladder Dirty", "Diode Lowpass 24", "Acid Lowpass 18", "OTA Lowpass 12",
          "OTA Lowpass 24", "OTA Bandpass 12", "OTA Highpass 24", "OTA SVF Morph", "OTA SVF Bandpass", "Sallen-Key Lowpass", "Sallen-Key Highpass", "CMOS Morph", "Scream Lowpass", "Scream Bandpass",
          "SVF Lowpass 6", "SVF Lowpass 18", "SVF Lowpass 36", "SVF Lowpass 48", "SVF Highpass 6", "SVF Highpass 18", "SVF Highpass 36", "SVF Highpass 48", "SVF Bandpass 24", "SVF Peak 12",
          "SVF Peak 24", "SVF Notch 24", "Band Reject", "SVF Morph 24", "Morph LP-Peak-HP", "Morph LP-Notch-HP", "Morph BP-Peak-Notch", "DJ Filter", "Dual LP + HP", "Dual LP + BP", "Dual LP + Peak",
          "Dual LP + Notch", "Dual HP + BP", "Dual HP + Peak", "Dual HP + Notch", "Dual BP + Peak", "Dual BP + Notch", "Dual Peak + Peak", "Dual Peak + Notch", "Dual Notch + Notch", "Dual LP + LP",
          "Dual HP + HP", "Dual BP + BP", "Low Shelf 6", "Low Shelf 12", "Bell", "High Shelf 6", "High Shelf 12", "Tilt", "Low Boost", "Formant Female", "Formant Child", "Formant Talk", "Comb HP +",
          "Comb HP -", "Comb BP +", "Comb BP -", "Twin Comb +", "Twin Comb -", "Dirty Comb LP +", "Dirty Comb LP -", "Dirty Comb BP +", "Dirty Comb BP -", "Flanger LP +", "Flanger LP -",
          "Flanger HP +", "Flanger HP -", "Flanger BP +", "Flanger BP -", "Phaser LP +", "Phaser LP -", "Phaser HP +", "Phaser HP -", "Phaser BP +", "Phaser BP -", "Phaser Stages", "Diffusor",
          "Combs", "Allpasses", "Reverb", "Chord", "Modal", "Ring Mod", "Ring Mod Wide", "Frequency Shifter", "Barber Pole", "Sample & Hold", "Sample & Hold -", "Low Pass Gate", "Drawn"]                # los que llegaron después, con su nombre entero
ONE, DIRECT, TWO, BOTH = range(4)                   # Route
PARALLEL = 1                                        # Filter Routing
WARM, SOFT, FOLD = range(3)                         # Saturation Type


def hz(f): return round(69 + 12 * float(np.log2(f / 440)), 3)
def synced(n, rate, shape="Sine", **k): return {f"lfo{n}Beats": BEATS.index(rate), f"lfo{n}Shape": SHAPES.index(shape), **{f"lfo{n}{a}": v for a, v in k.items()}}
def running(n, rate, shape="Sine", **k): return {f"lfo{n}Sync": 0, f"lfo{n}Hz": rate, f"lfo{n}Shape": SHAPES.index(shape), **{f"lfo{n}{a}": v for a, v in k.items()}}
def env(n, a, d, s, r): return {f"env{n}Attack": a, f"env{n}Decay": d, f"env{n}Sustain": s, f"env{n}Release": r}
def ladder(name, cut, res=0, drive=0, **k): return dict(filterModel=MODELS.index(name), filterCutoff=hz(cut), filterRes=res, filterDrive=drive, **k)
def second(name, cut, res=0, drive=0, **k): return dict(filter2On=1, filter2Model=MODELS.index(name), filter2Cutoff=hz(cut), filter2Res=res, filter2Drive=drive, **k)
def warm(drive, kind=WARM, tone=2500, protect=100, dynamics=50, mix=100, **k): return dict(satOn=1, satType=kind, satDrive=drive, satTone=hz(tone), satProtect=hz(protect), satDyn=dynamics, satMix=mix, **k)


LINE = [on(0.05, 36, 110), off(0.45, 36), on(0.5, 36, 90), off(0.7, 36), on(0.75, 48, 100), off(0.95, 48), on(1.0, 39, 110), off(1.9, 39)]
CHORD = [on(0.05, 48, 90), on(0.06, 55, 90), on(0.07, 60, 90), on(0.08, 63, 90), off(2.6, 48), off(2.6, 55), off(2.6, 60), off(2.6, 63)]
MELODY = [on(0.05, 60, 100), off(0.45, 60), on(0.5, 63, 90), off(0.95, 63), on(1.0, 67, 110), off(1.9, 67)]

def steps(rate, values, **k): return {"seqBeats": BEATS.index(rate), "seqLength": len(values), **{f"seqStep{i}": v for i, v in enumerate(values, 1)}, **{"seq" + a: v for a, v in k.items()}}
def fx(name, **k): return {f"fx{name}On": 1, **{f"fx{name}{a}": hz(v) if a in ("Low", "Tone", "Cut", "LowHz", "HighHz", "Mid1Hz", "Mid2Hz", "Center", "High", "Damp") else v for a, v in k.items()}}
def echo(rate, **k): return fx("Delay", Beats=BEATS.index(rate), **k)
def chain(*names, b=(), level=0): return {**{f"fxSlot{i}": FX.index(n) for i, n in enumerate([*names, *[n for n in FX if n not in names]], 1)}, **{f"fxLane{FX.index(n) + 1}": 1 for n in b}, "fxParallel": level}
def stairs(*steps):
    """Un LFO dibujado a escalones: (dónde empieza, de 0 a 1, y su altura, de −1 a 1). Así caben pasos de distinto largo."""
    points = []
    for i, (x, y) in enumerate(steps):
        end = steps[i + 1][0] if i + 1 < len(steps) else 1
        points += [(x, y), (end, y)]
    return "# -1 " + " ".join(f"{round(x * 96000)} {round(y * 1000)} 0" for x, y in points)
def semis(*notes): return [n / 24 * 100 for n in notes]         # pasos en semitonos, con la ruta a Pitch de 24


# Lo que mueve Morph en cada modelo, con sus unidades
def octaves(n): return round((n + 4) / 0.08, 3)
def comb(n): return round((n + 6) / 0.06, 3)
def interval(n): return round((n + 24) / 0.48, 3)
def bits(n): return round((16 - n) / 0.145, 3)
CHORDS = ["Octaves", "Fifths", "Sus 4", "Minor", "Minor 7", "Minor 9", "Major 9", "Major 7", "Major"]
BODIES = ["String", "Tube", "Bar", "Bell", "Drum", "Plate"]
def stop(names, name): return round(100 * names.index(name) / (len(names) - 1), 3)
BELL, LOW, HIGH = 1, 2, 3
def drawing(*nodes):
    """Un filtro dibujado: por cada punto, qué es y dónde está (octavas desde el corte y dB) en A y en B."""
    nodes = [*nodes, *[(0, (0, 0), (0, 0))] * (4 - len(nodes))]
    return " ".join(" ".join(str(round(v)) for v in (kind, 1000 * a[0], 1000 * a[1], 1000 * b[0], 1000 * b[1])) for kind, a, b in nodes)
def pick(o, length=34, table="breath", size=24, **k):
    """Un golpe de aire que pone a sonar una cuerda o un cuerpo: granos muy cortos, con la envolvente 3 en su Level."""
    return {f"osc{o}Engine": GRAINS, f"texture{o}": table, f"osc{o}Pos": 45, f"osc{o}GrainSize": size, f"osc{o}Density": 100, f"osc{o}Spray": 400, f"osc{o}Jitter": 100, f"osc{o}Width": 0, f"osc{o}Level": -60, **env(3, 0, length, 0, 20), "env3CurveD": 40, **k}


# nombre, categoría, qué es, tablas (A, B, C), macros, rutas (origen, destino, cantidad y, si hacen falta, Curve y Via), mandos, frase
PRESETS = [
    ("Init", "", "One saw, filter open", ("basic",), {}, [], {}, MELODY),

    ("Basalt Reese", "Bass", "Detuned saws that breathe over a steady sub", ("reese", "basic"), {"Movement": 40, "Grit": 30},
     [("LFO 1", "A Position", 34), ("Macro 1", "LFO 1 Rate", 30), ("Macro 2", "Filter 1 Drive", 55), ("LFO 2", "B Fine", 6), ("Mod Wheel", "Filter 1 Cutoff", 30)],
     dict(oscAPos=35, oscALevel=-3, oscBOn=1, oscBLevel=-8, oscBFine=11, oscBPan=0, subOn=1, subLevel=-7, voiceMode=2, glide=70, polyphony=4, **ladder("Ladder LP24", 520, 12, 8),
          filterKey=30, **env(1, 4, 300, 100, 120), **running(1, 0.35), **running(2, 0.17, "Triangle", Trigger=1)), LINE),
    ("Acid Thread", "Bass", "One oscillator, a lot of resonance and a fast filter envelope", ("basic",), {"Squelch": 0, "Decay": 0},
     [("Macro 1", "Filter 1 Resonance", 24), ("Macro 2", "ENV 2 Decay", 40), ("Velocity", "Filter 1 Env", 12)],
     dict(voiceMode=2, glide=55, **ladder("Ladder LP24", 240, 74, 14), filterEnv=34, filterKey=35, **env(2, 0, 210, 0, 120), env2CurveD=70, **env(1, 1, 900, 70, 30)), LINE),
    ("Neuro Talk", "Bass", "A folded sine that speaks in triplets. Hold a note", ("neuro", "throat"), {"Talk": 55, "Bite": 35},
     [("LFO 1", "A Position", 30), ("LFO 1", "B Position", 42), ("LFO 1", "Filter 1 Cutoff", 14), ("Macro 1", "Filter 1 Resonance", 45), ("Macro 2", "Filter 1 Drive", 60)],
     dict(oscAPos=30, oscBOn=1, oscBPos=35, oscBLevel=-4, subOn=1, subLevel=-8, voiceMode=1, **ladder("SVF BP12", 760, 18, 4), filterMix=82, **env(1, 2, 300, 100, 60), **synced(1, "1/8 T", "Triangle")), LINE),
    ("Round Sub", "Bass", "A clean sine with a little knock on top", ("fold",), {"Knock": 35, "Warmth": 15},
     [("ENV 3", "Pitch", 12), ("Macro 1", "A Position", 40), ("Macro 2", "Filter 1 Drive", 60)],
     dict(oscAPos=6, voiceMode=1, **ladder("Ladder LP12", 900, 0, 2), **env(1, 1, 500, 88, 70), **env(3, 0, 38, 0, 40), env3CurveD=80), LINE),

    ("Glass Lead", "Lead", "Bright and slightly unstable. The wheel adds vibrato", ("glass", "basic"), {"Shine": 40, "Bloom": 0},
     [("Mod Wheel", "Pitch", 0.0), ("Macro 1", "A Position", 50), ("LFO 1", "A Position", 10), ("LFO 2", "A Fine", 3), ("LFO 2", "B Fine", -3), ("Macro 2", "ENV 1 Attack", 45)],
     dict(oscAPos=20, oscALevel=-2, oscBOn=1, oscBLevel=-9, oscBFine=6, voiceMode=2, glide=45, **ladder("SVF LP12", 5200, 10, 3), filterEnv=10, **env(2, 0, 500, 20, 300), **env(1, 6, 400, 85, 220), **running(1, 0.6), **running(2, 5.2)), MELODY),
    ("Hollow Square", "Lead", "Pulse width moved by a slow LFO", ("pwm", "pwm"), {"Width": 50}, [("LFO 1", "A Position", 22), ("LFO 1", "B Position", -22), ("Macro 1", "Filter 1 Cutoff", 20)],
     dict(oscAPos=30, oscALevel=-4, oscBOn=1, oscBPos=36, oscBSemi=12, oscBLevel=-12, **ladder("Ladder LP24", 2600, 22, 6), filterKey=50, **env(1, 3, 300, 80, 160), **running(1, 0.8, "Triangle")), MELODY),

    ("Soft Bells", "Keys", "Struck harder, it gets brighter", ("fmbell", "metal"), {"Metal": 30}, [("ENV 3", "A Position", 26), ("Velocity", "A Position", 16), ("Macro 1", "B Level", 45)],
     dict(oscAPos=4, oscBOn=1, oscBPos=20, oscBSemi=12, oscBLevel=-28, **ladder("SVF LP12", 7000, 0, 0), velocity=80, **env(1, 1, 2600, 0, 900), **env(3, 0, 700, 0, 500)), MELODY),
    ("Drawbar Room", "Keys", "Nine bars from dark to full", ("organ", "organ"), {"Bars": 45, "Spin": 40}, [("Macro 1", "A Position", 50), ("LFO 1", "A Pan", 30), ("LFO 1", "B Pan", -30), ("LFO 1", "A Fine", 3), ("Macro 2", "LFO 1 Rate", 30)],
     dict(oscAPos=10, oscALevel=-3, oscBOn=1, oscBPos=30, oscBLevel=-9, oscBFine=4, **ladder("Ladder LP12", 4200, 0, 6), velocity=20, **env(1, 2, 200, 100, 70), **running(1, 1.2, Trigger=1)), CHORD),

    ("Slow Vowels", "Pad", "A choir that never settles on a vowel", ("vowels", "vowels"), {"Mouth": 0, "Air": 35},
     [("LFO 1", "A Position", 40), ("LFO 2", "B Position", 45), ("Macro 1", "A Position", 40), ("Macro 2", "C Level", 60), ("LFO 1", "A Pan", 35), ("LFO 1", "B Pan", -35)],
     dict(oscAPos=40, oscALevel=-5, oscAFine=-6, oscARand=100, oscBOn=1, oscBPos=55, oscBLevel=-5, oscBFine=7, oscBRand=100, oscCOn=1, oscCPos=55, oscCLevel=-34, oscCRand=100,
          **ladder("SVF LP12", 3600, 6, 0), **env(1, 900, 800, 90, 1800), **running(1, 0.11, Trigger=1), **running(2, 0.07, "Triangle", Trigger=1)), CHORD),
    ("Breath Field", "Pad", "Wind and strings", ("breath", "comb"), {"Wind": 50, "Open": 30}, [("Macro 1", "A Level", 25), ("Macro 2", "Filter 1 Cutoff", 30), ("LFO 1", "A Position", 25), ("LFO 2", "B Position", 50)],
     dict(oscAPos=35, oscALevel=-14, oscARand=100, oscBOn=1, oscBPos=20, oscBLevel=-3, oscBRand=100, **ladder("Ladder LP24", 1500, 10, 4), **env(1, 1200, 900, 85, 2400), **running(1, 0.13, "Random", Trigger=1), **running(2, 0.05, "Triangle", Trigger=1)), CHORD),

    ("Tight Pluck", "Pluck", "Short, bright and dry", ("tilt", "basic"), {"Length": 25, "Snap": 50}, [("Macro 1", "ENV 1 Decay", 40), ("Macro 1", "ENV 2 Decay", 40), ("Macro 2", "Filter 1 Env", 25)],
     dict(oscAPos=72, oscBOn=1, oscBPos=75, oscBSemi=-12, oscBLevel=-10, **ladder("Ladder LP24", 420, 20, 6), filterEnv=40, filterKey=60, **env(1, 0, 340, 0, 220), **env(2, 0, 170, 0, 160), env2CurveD=65), MELODY),
    ("Gate Chords", "Rhythm", "Chops a held chord in sixteenths, in time with the song", ("sync", "basic"), {"Tone": 45}, [("LFO 1", "Volume", -75), ("LFO 2", "Filter 1 Cutoff", 18), ("Macro 1", "Filter 1 Cutoff", 25)],
     dict(oscAPos=30, oscALevel=-5, oscBOn=1, oscBFine=9, oscBLevel=-6, **ladder("SVF LP24", 1100, 16, 5), **env(1, 2, 300, 100, 90), **synced(1, "1/8", "Square", Trigger=1, Polarity=1, Phase=180), **synced(2, "1 Bar", "Triangle", Trigger=1)), CHORD),

    # ── Fase 2: granos, armónico, unison, PM, FM, AM, Ring, Sync, Warp y Fold ──
    ("Split Jaw", "Bass", "One table bends the other and a formant opens on top. The sub stays still", ("neuro", "throat"), {"Jaw": 30, "Bite": 35},
     [("LFO 1", "A Warp", 24), ("LFO 1", "A Position", 16), ("Macro 1", "A Warp", 28), ("Macro 2", "A Mod Amount", 45), ("LFO 1", "Filter 1 Cutoff", 10), ("Mod Wheel", "Filter 1 Cutoff", 20)],
     dict(oscAPos=26, oscAModType=PM, oscAModFrom=B, oscAModAmt=8, oscAWarp=FORMANT, oscAWarpAmt=30, oscAFold=12, oscBOn=1, oscBPos=20, oscBLevel=-60, subOn=1, subLevel=-7,
          voiceMode=2, glide=45, **ladder("SVF LP24", 2900, 20, 10), filterKey=20, **env(1, 1, 300, 100, 70), **synced(1, "1/8 D", "Triangle")), LINE),
    ("Buckle", "Bass", "A sine that folds in on itself when struck and settles into sub", ("basic",), {"Punch": 40, "Crease": 35},
     [("ENV 3", "A Mod Amount", 60), ("ENV 3", "Pitch", 5), ("Macro 1", "ENV 3 Decay", 30), ("Macro 2", "A Fold", 60), ("Velocity", "A Mod Amount", 10)],
     dict(oscAPos=0, oscAModType=PM, oscAModFrom=A, oscAModAmt=16, voiceMode=1, **ladder("Ladder LP12", 3800, 0, 4), **env(1, 1, 700, 82, 80), **env(3, 0, 95, 0, 60), env3CurveD=70), LINE),
    ("Iron Stab", "Rhythm", "A minor chord on one key, with a metal edge. Short notes", ("basic", "basic", "basic"), {"Edge": 30, "Open": 35},
     [("Macro 1", "B Mod Amount", 80), ("Macro 2", "Filter 1 Cutoff", 30), ("Velocity", "Filter 1 Env", 8)],
     dict(oscAUnison=5, oscADetune=17, oscAWidth=80, oscALevel=-1, oscARand=60, oscBOn=1, oscBSemi=3, oscBPos=75, oscBLevel=-5, oscBModType=RING, oscBModFrom=A, oscBModAmt=10, oscBUnison=3, oscBDetune=12,
          oscCOn=1, oscCSemi=7, oscCUnison=5, oscCDetune=17, oscCWidth=80, oscCLevel=-3, oscCRand=60, **ladder("Ladder LP24", 520, 26, 12), filterEnv=38, filterKey=40, **env(1, 1, 420, 0, 160), **env(2, 0, 240, 0, 160), env2CurveD=60), MELODY),

    ("Seven Lanes", "Lead", "Fourteen saws, wide. Macro 1 spreads them, Macro 2 pulls them out of tune", ("basic", "basic"), {"Lanes": 70, "Drift Apart": 25},
     [("Macro 1", "A Width", 55), ("Macro 1", "B Width", 55), ("Macro 2", "A Detune", 40), ("Macro 2", "B Detune", 40), ("Mod Wheel", "Filter 1 Cutoff", 20)],
     dict(oscAUnison=7, oscADetune=15, oscAWidth=50, oscARand=100, oscALevel=-3, oscBOn=1, oscBSemi=12, oscBUnison=7, oscBDetune=12, oscBWidth=50, oscBRand=100, oscBLevel=-11, drift=20,
          **ladder("SVF LP12", 6800, 6, 3), filterKey=40, **env(1, 4, 400, 90, 240)), MELODY),
    ("Torn Sync", "Lead", "Hard sync that tears open on every note. The wheel pulls it further", ("basic",), {"Tear": 25, "Crease": 15},
     [("ENV 3", "A Mod Amount", 58), ("Macro 1", "A Mod Amount", 45), ("Macro 2", "A Fold", 60), ("Mod Wheel", "A Mod Amount", 40), ("LFO 1", "Pitch", 0.15)],
     dict(oscAModType=SYNC, oscAModFrom=A, oscAModAmt=3.4, oscAUnison=2, oscADetune=9, oscAWidth=45, voiceMode=2, glide=60, **ladder("Ladder LP24", 7200, 10, 6), filterKey=50, **env(1, 2, 400, 90, 150), **env(3, 0, 560, 0, 200), env3CurveD=35, **running(1, 5.4)), MELODY),
    ("Reed Fold", "Lead", "A sine leaning over and folding, like a blown reed. Pressure and the wheel push it", ("basic",), {"Lean": 45, "Breath": 20},
     [("Macro 1", "A Warp", 35), ("Mod Wheel", "A Fold", 40), ("Pressure", "A Fold", 40), ("LFO 1", "A Fold", 6), ("LFO 1", "Pitch", 0.2), ("Macro 2", "B Level", 50)],
     dict(oscAPos=4, oscAWarp=ASYM, oscAWarpAmt=10, oscAFold=34, oscBOn=1, oscBEngine=GRAINS, textureB="breath", oscBGrainSize=90, oscBDensity=40, oscBSpray=300, oscBPos=40, oscBLevel=-36, oscBWidth=40,
          voiceMode=2, glide=35, variance=15, **ladder("Ladder LP12", 6000, 8, 2), filterKey=60, **env(1, 28, 300, 88, 130), env1CurveA=-30, **running(1, 4.8)), MELODY),

    ("Tine Box", "Keys", "Two sines and a tine. Strike harder and it barks", ("basic", "basic", "basic"), {"Bark": 25, "Tine": 45},
     [("Velocity", "A Mod Amount", 26), ("ENV 3", "A Mod Amount", 12), ("Macro 1", "A Mod Amount", 30), ("Macro 2", "C Level", 30), ("ENV 4", "C Level", 34), ("LFO 1", "A Pan", 16)],
     dict(oscAPos=0, oscAModType=PM, oscAModFrom=B, oscAModAmt=6, oscBOn=1, oscBPos=0, oscBLevel=-60, oscCOn=1, oscCPos=0, oscCSemi=43, oscCFine=20, oscCLevel=-54, oscCRand=100, drift=8, variance=14, velocity=75, less=4,      # en acordes fuertes suma mucho pico
          **ladder("Ladder LP12", 7500, 0, 3), **env(1, 1, 2400, 0, 320), **env(3, 0, 900, 0, 300), **env(4, 0, 110, 0, 120), **running(1, 4.2, Trigger=1)), CHORD),
    ("Bent Bars", "Keys", "Struck metal. Macro 1 pulls its partials out of tune", ("basic", "basic"), {"Metal": 40, "Strike": 35},
     [("Macro 1", "A Stretch", 42), ("Macro 2", "A Tilt", 26), ("ENV 3", "A Tilt", 24), ("Velocity", "A Tilt", 10)],
     dict(oscAEngine=HARMONIC, oscAPartials=22, oscATilt=-19, oscAOddEven=20, oscAFocus=0, oscAStretch=6, oscAWidth=55, oscBOn=1, oscBPos=0, oscBLevel=-10, velocity=80, variance=20,
          filterOn=0, **env(1, 0, 2300, 0, 1400), **env(3, 0, 520, 0, 500)), MELODY),

    ("Frozen Choir", "Pad", "A choir held still, grain by grain. Macro 1 walks through it", ("basic", "basic"), {"Walk": 25, "Blur": 30},
     [("Macro 1", "A Position", 60), ("Macro 2", "A Spray", 45), ("LFO 1", "A Position", 7), ("Macro 2", "A Grain Size", 18), ("LFO 1", "B Position", 25)],
     dict(oscAEngine=GRAINS, textureA="choir", oscAPos=22, oscAGrainSize=260, oscADensity=22, oscAJitter=70, oscASpray=60, oscAGrainPitch=0.07, oscAWidth=80, oscALevel=-3,
          oscBOn=1, oscBEngine=HARMONIC, oscBPartials=14, oscBTilt=-11, oscBPos=20, oscBFocus=45, oscBUnison=3, oscBDetune=8, oscBWidth=70, oscBLevel=-13, oscBRand=100, drift=25,
          **ladder("SVF LP12", 5200, 0, 0), **env(1, 700, 900, 92, 2200), **running(1, 0.06, "Triangle", Trigger=1)), CHORD),
    ("Passing Light", "Pad", "Ninety-six partials and a light that moves over them", ("basic", "basic"), {"Light": 20, "Edge": 35},
     [("LFO 1", "A Position", 30), ("Macro 1", "A Position", 45), ("Macro 2", "A Focus", 60), ("LFO 2", "A Tilt", 8), ("LFO 2", "A Pan", 20)],
     dict(oscAEngine=HARMONIC, oscAPos=38, oscAPartials=96, oscATilt=-8, oscAOddEven=-15, oscAFocus=42, oscAUnison=3, oscADetune=9, oscAWidth=85, oscARand=100, oscALevel=-3,
          oscBOn=1, oscBEngine=HARMONIC, oscBSemi=-12, oscBPartials=6, oscBTilt=-12, oscBFocus=0, oscBLevel=-9, drift=30, **ladder("SVF LP12", 9000, 0, 0), **env(1, 1100, 900, 90, 2400),
          **running(1, 0.09, "Triangle", Trigger=1), **running(2, 0.05, Trigger=1)), CHORD),

    ("Rain Room", "Texture", "Drops, breath and one bowed glass. Hold a single note", ("basic", "basic", "basic"), {"Weather": 55, "Glass": 45},
     [("Macro 1", "A Density", 25), ("Macro 1", "B Level", 20), ("Macro 2", "C Level", 40), ("LFO 1", "C Position", 25), ("LFO 2", "B Position", 40)],
     dict(oscAEngine=GRAINS, textureA="rain", oscAPos=45, oscAGrainSize=95, oscADensity=16, oscAJitter=100, oscASpray=1500, oscAGrainPitch=5, oscAWidth=100, oscALevel=-6, oscAFreeze=0,
          oscBOn=1, oscBEngine=GRAINS, textureB="breath", oscBPos=40, oscBGrainSize=420, oscBDensity=9, oscBSpray=700, oscBJitter=80, oscBWidth=90, oscBLevel=-22, oscBSeed=5,
          oscCOn=1, oscCEngine=GRAINS, textureC="glass", oscCPos=35, oscCGrainSize=520, oscCDensity=8, oscCSpray=220, oscCGrainPitch=0.05, oscCJitter=60, oscCWidth=70, oscCLevel=-22, oscCSeed=9,
          **ladder("SVF LP12", 8500, 0, 0), **env(1, 900, 900, 95, 2600), **running(1, 0.08, "Random", Trigger=1), **running(2, 0.05, "Triangle", Trigger=1)), CHORD[:1] + CHORD[4:5]),
    ("Loose Wire", "Texture", "A circuit that skips in time with the song, always the same way", ("digital", "basic"), {"Faults": 50, "Crush": 20},
     [("LFO 1", "A Position", 45), ("LFO 2", "A Density", 26), ("LFO 1", "B Tune", 14), ("Macro 1", "A Mod Amount", 60), ("Macro 2", "A Fold", 60)],
     dict(oscAEngine=GRAINS, textureA="circuit", oscAPos=50, oscAGrainSize=70, oscADensity=36, oscAJitter=0, oscASpray=0, oscAWidth=60, oscALevel=6, oscAModType=RING, oscAModFrom=B, oscAModAmt=15,
          oscBOn=1, oscBPos=0, oscBSemi=19, oscBLevel=-60, **ladder("SVF BP12", 2200, 14, 6), filterMix=65, **env(1, 1, 300, 100, 90), **synced(1, "1/16", "S&H", Trigger=1), **synced(2, "1/8 D", "Square", Trigger=1)), LINE),

    # ── Fase 3: dos filtros, por dónde va cada fuente, vocales, comb y saturación ──
    ("Low Current", "Bass", "A saw warmed on its way out. Play softer and it cleans up", ("basic", "basic"), {"Heat": 35, "Open": 20},
     [("Macro 1", "Sat Drive", 60), ("Macro 2", "Filter 1 Cutoff", 35), ("Velocity", "Filter 1 Env", 10), ("Mod Wheel", "Filter 1 Cutoff", 25)],
     dict(oscBOn=1, oscBFine=7, oscBLevel=-6, subOn=1, subLevel=-9, voiceMode=2, glide=40, velocity=70, **ladder("Ladder LP24", 300, 16, 5), filterEnv=22, filterKey=40,
          **warm(9, tone=2200, protect=85, dynamics=100), **env(1, 1, 400, 85, 80), **env(2, 0, 280, 10, 120), env2CurveD=55), LINE),
    ("Two Mouths", "Bass", "One oscillator says a vowel, the other answers through its own filter. In time with the song", ("neuro", "throat"), {"Vowel": 30, "Bite": 30},
     [("LFO 1", "Filter 1 Morph", 38), ("LFO 1", "Filter 2 Cutoff", -16), ("Macro 1", "Filter 1 Morph", 50), ("Macro 2", "Sat Drive", 50), ("LFO 1", "A Position", 14), ("Mod Wheel", "Filter 1 Cutoff", 12)],
     dict(oscAPos=42, oscBOn=1, oscBPos=48, oscBLevel=-6, oscBRoute=TWO, subOn=1, subLevel=-8, voiceMode=1, filterLink=PARALLEL, **ladder("Formant", 820, 58, 3), **second("SVF BP12", 1900, 30),
          **warm(12, kind=SOFT, tone=4200, protect=130), **env(1, 1, 300, 100, 60), **synced(1, "1/8 T", "Triangle")), LINE),
    ("Tide Line", "Pad", "Saws that turn from dark to thin and back. The octave below goes its own way and stays warm", ("basic", "basic"), {"Tide": 0, "Glow": 30},
     [("LFO 1", "Filter 1 Morph", 45), ("Macro 1", "Filter 1 Morph", 45), ("LFO 2", "Filter 1 Cutoff", 14), ("Macro 2", "Sat Drive", 45), ("LFO 2", "A Pan", 25)],
     dict(oscAUnison=6, oscADetune=13, oscAWidth=85, oscARand=100, oscALevel=-4, oscBOn=1, oscBSemi=-12, oscBUnison=2, oscBDetune=6, oscBWidth=30, oscBRand=100, oscBLevel=-9, oscBRoute=TWO, drift=20, less=2.5,
          filterLink=PARALLEL, **ladder("SVF Morph 12", 1400, 34, 2), filterMorph=45, **second("Ladder LP12", 620, 4), **warm(6, tone=1800, protect=160, mix=70),
          **env(1, 1000, 900, 90, 2200), **running(1, 0.08, "Triangle", Trigger=1), **running(2, 0.05, Trigger=1)), CHORD),
    ("Paper Choir", "Pad", "Bowed strings with a mouth. Macro 1 says the vowel", ("basic", "basic"), {"Vowel": 20, "Air": 30},
     [("Macro 1", "Filter 1 Morph", 80), ("LFO 1", "Filter 1 Morph", 12), ("LFO 1", "A Position", 15), ("Macro 2", "B Level", 40), ("LFO 2", "Filter 1 Cutoff", 3)],
     dict(oscAEngine=GRAINS, textureA="strings", oscAPos=35, oscAGrainSize=240, oscADensity=20, oscAJitter=60, oscASpray=90, oscAGrainPitch=0.08, oscAWidth=85, oscALevel=0,
          oscBOn=1, oscBEngine=GRAINS, textureB="breath", oscBPos=45, oscBGrainSize=180, oscBDensity=24, oscBSpray=500, oscBWidth=90, oscBLevel=-34, drift=15,
          **ladder("Formant", 1000, 46), filterMix=85, **env(1, 600, 900, 92, 1900), **running(1, 0.07, "Triangle", Trigger=1), **running(2, 0.19, "Random", Trigger=1)), CHORD),
    ("Wire Pluck", "Pluck", "A breath of noise that sets a string ringing. Macro 1 mutes it with the palm", ("basic",), {"Mute": 20, "Pick": 30},
     [("ENV 3", "A Level", 100), ("ENV 3", "B Level", 56), ("Note", "ENV 3 Decay", -24), ("Note", "Filter 1 Morph", -22), ("Macro 1", "Filter 1 Morph", 60), ("Macro 2", "ENV 3 Decay", 40), ("Velocity", "Filter 2 Cutoff", 14), ("Random", "A Position", 40)],
     dict(oscAEngine=GRAINS, textureA="breath", oscAPos=45, oscAGrainSize=24, oscADensity=100, oscASpray=400, oscAJitter=100, oscAWidth=0, oscALevel=-60, oscBOn=1, oscBPos=62, oscBLevel=-60, velocity=60, less=4,       # las cuerdas se quedan sonando y se suman
          **ladder("Comb +", 261.626, 95), filterKey=100, filterMorph=14, **second("SVF LP12", 5200, 6), **warm(9, tone=3000, protect=120, satOut=17), **env(1, 0, 2600, 0, 420), **env(3, 0, 34, 0, 20), env3CurveD=40), MELODY),
    ("Hollow Pipe", "Lead", "Breath blown through a tube. The wheel overblows it", ("basic", "basic"), {"Breath": 40, "Tube": 45},
     [("Macro 1", "A Level", 25), ("Macro 2", "Filter 1 Resonance", 30), ("Mod Wheel", "Filter 1 Drive", 45), ("LFO 1", "Pitch", 0.18), ("ENV 3", "A Level", 14)],
     dict(oscAEngine=GRAINS, textureA="breath", oscAPos=50, oscAGrainSize=60, oscADensity=70, oscASpray=500, oscAJitter=100, oscAWidth=0, oscALevel=-6, oscBOn=1, oscBPos=12, oscBLevel=-5,
          voiceMode=2, glide=45, variance=10, less=1.5, **ladder("Comb -", 261.626, 70, 4), filterKey=100, filterMorph=24, **second("SVF LP12", 6500, 4), **warm(6, tone=3500, protect=180, mix=80, satOut=5), **env(1, 35, 300, 90, 130), **env(3, 4, 90, 0, 60), **running(1, 4.9)), MELODY),
    ("Rust Gate", "Rhythm", "A chord that folds and thins out in sixteenths", ("basic", "sync"), {"Rust": 35, "Thin": 20},
     [("LFO 1", "Sat Drive", 34), ("Macro 1", "Sat Drive", 40), ("Macro 2", "Filter 2 Cutoff", 40), ("LFO 2", "Volume", -70), ("LFO 1", "Filter 1 Cutoff", 12), ("LFO 3", "Sat Bias", 45)],
     dict(oscAUnison=3, oscADetune=10, oscAWidth=70, oscALevel=-4, oscBOn=1, oscBPos=35, oscBLevel=-9, oscBFine=6, **ladder("Ladder LP24", 1900, 22, 6), **second("SVF HP12", 90, 8),
          **warm(12, kind=FOLD, tone=3600, protect=140, mix=65), **env(1, 1, 300, 100, 80), **synced(1, "1/8 D", "Saw Down", Trigger=1), **synced(2, "1/8", "Square", Trigger=1, Polarity=1, Phase=180), **synced(3, "2 Bars", "Triangle", Trigger=1)), CHORD),
    ("Valve Bars", "Keys", "An organ pushed into its amplifier. Chords growl, single notes stay round", ("organ", "organ"), {"Drive": 40, "Spin": 30},
     [("Macro 1", "Sat Drive", 55), ("LFO 1", "A Pan", 28), ("LFO 1", "B Pan", -28), ("LFO 1", "A Fine", 3), ("LFO 1", "B Fine", -3), ("Macro 2", "LFO 1 Rate", 40), ("Mod Wheel", "A Position", 40)],
     dict(oscAPos=28, oscALevel=-3, oscBOn=1, oscBPos=55, oscBSemi=12, oscBLevel=-14, velocity=15, **ladder("Ladder LP12", 5200, 0, 2), **second("SVF HP12", 60, 0), **warm(10, tone=3200, protect=150, dynamics=80),
          **env(1, 2, 200, 100, 60), **running(1, 1.0, Trigger=1)), CHORD),

    # ── Fase 4: efectos, secuenciador, Follower, LFO dibujados, Curve y Via ──
    ("Rail Yard", "Bass", "A reese squeezed in three bands. The sub stays dry and centered", ("reese", "basic"), {"Movement": 35, "Squeeze": 45},
     [("LFO 1", "A Position", 30), ("Macro 1", "LFO 1 Rate", 35), ("Macro 2", "Multiband Mix", 55), ("Macro 2", "FX Drive Amount", 25), ("LFO 2", "Filter 1 Cutoff", 14, 0, "Mod Wheel")],
     dict(oscAPos=40, oscAUnison=3, oscADetune=12, oscAWidth=35, oscALevel=-4, oscBOn=1, oscBPos=75, oscBFine=9, oscBLevel=-10, subOn=1, subLevel=-8, voiceMode=2, glide=60, **ladder("Ladder LP24", 2600, 16, 8), filterKey=30,
          **env(1, 2, 300, 100, 110), **running(1, 0.32), **synced(2, "1/8 T", "Triangle"), **fx("Drive", Type=TUBE, Amount=12, Low=140, Tone=5200, Mix=80), **fx("Multi", Down=70, Up=35, LowHz=130, HighHz=2200, HighGain=4, Mix=45), **chain("Drive", "Multi")), LINE),
    ("Step Ritual", "Rhythm", "One held note, sixteen steps. Macro 2 opens the echoes", ("basic", "neuro"), {"Teeth": 40, "Echoes": 35},
     [("Sequencer", "Filter 1 Cutoff", 34), ("Sequencer", "A Fold", 22), ("Macro 1", "FX Drive Amount", 40), ("Macro 2", "Delay Mix", 45), ("LFO 1", "Filter 1 Resonance", 16), ("Follower", "Delay Mix", -18)],
     dict(oscAPos=52, oscAFold=8, oscBOn=1, oscBPos=30, oscBLevel=-10, subOn=1, subLevel=-9, voiceMode=1, **ladder("Ladder LP24", 420, 46, 14), filterKey=30, **env(1, 1, 300, 100, 60),
          **steps("1/16", [100, -60, 10, -80, 60, -90, 80, -40, 100, -70, -20, 45, -85, 70, -50, 20], Glide=6, Swing=12, Trigger=1), **synced(1, "2 Bars", "Triangle", Trigger=1),
          **fx("Drive", Type=HARD, Amount=10, Low=120, Tone=4200), **echo("1/8 D", Mode=1, Feedback=42, Mix=12, Low=320, High=4800), **chain("Drive", "Delay")), LINE),
    ("Loose Change", "Pluck", "The sequencer plays a minor figure over each key", ("glass", "basic"), {"Ring": 30, "Space": 35},
     [("Sequencer", "Pitch", 25), ("Macro 1", "ENV 2 Decay", 35), ("Macro 2", "Reverb Mix", 40), ("Macro 2", "Delay Mix", 25), ("Random", "A Position", 8), ("LFO 1", "Volume", -90, 40)],
     dict(oscAPos=25, oscBOn=1, oscBPos=0, oscBSemi=12, oscBLevel=-14, **ladder("SVF LP12", 2600, 12, 2), filterEnv=14, filterKey=50, **env(1, 1, 500, 100, 260), **env(2, 0, 160, 0, 200),
          **steps("1/16", semis(0, 7, 12, 3, 15, 7, 12, 10, 0, 7, 15, 12, 19, 10, 7, 3), Trigger=0), **synced(1, "1/16", "Drawn", Polarity=1), draw={1: [-1] * 4 + [round(-1 + 2 * (k / 27) ** 0.8, 3) for k in range(28)]},
          **echo("1/8 D", Feedback=46, Mix=20, Low=400, High=5200), **fx("Reverb", Size=40, Decay=1800, Mix=16, Damp=5200)), MELODY),
    ("Nightbus Keys", "Keys", "A soft tine through a slow phaser. The echoes step back while you play", ("basic", "basic"), {"Bell": 35, "Distance": 30},
     [("Velocity", "A Mod Amount", 20), ("ENV 3", "A Mod Amount", 16), ("Macro 1", "A Mod Amount", 22), ("Macro 2", "Delay Mix", 35), ("Follower", "Delay Mix", -22, 30), ("Macro 2", "Reverb Mix", 25)],
     dict(oscAPos=0, oscAModType=PM, oscAModFrom=B, oscAModAmt=5, oscBPos=0, oscBOn=1, oscBSemi=24, oscBLevel=-60, velocity=60, **ladder("Ladder LP12", 5200, 0, 2), **env(1, 1, 2400, 0, 500), **env(3, 0, 420, 0, 300),
          **fx("Phaser", Stages=0, Rate=0.22, Depth=45, Center=1100, Feedback=25, Mix=45, Width=60), **echo("1/4", Mode=1, Feedback=38, Mix=26, Low=300, High=3600), **fx("Reverb", Size=45, Decay=2000, Mix=16), followGain=6, followRelease=420, less=3), MELODY),
    ("Drowned Chapel", "Pad", "Voices under a vault that keeps ringing after you let go", ("vowels", "breath"), {"Depth": 40, "Tide": 30},
     [("Macro 1", "Reverb Mix", 40), ("Macro 1", "Reverb Decay", 25), ("Macro 2", "Chorus Depth", 40), ("LFO 1", "A Position", 32), ("LFO 1", "Filter 1 Cutoff", 10), ("LFO 2", "B Level", 18)],
     dict(oscAPos=40, oscAUnison=4, oscADetune=9, oscAWidth=35, oscARand=100, oscALevel=-4, oscBOn=1, oscBPos=45, oscBLevel=-20, oscBRand=100, **ladder("SVF LP12", 2600, 5, 0), **env(1, 700, 900, 85, 1200),
          **running(1, 0.09, Trigger=1), **running(2, 0.13, "Random", Trigger=1), **fx("Chorus", Rate=0.28, Depth=35, Delay=11, Width=60, Mix=35), **fx("Reverb", Size=78, Decay=6500, Pre=35, Low=220, Damp=4200, Width=75, Mix=38), **chain("Chorus", "Reverb")), CHORD),
    ("Comet Tail", "Lead", "A wide saw with a tail that opens when you stop. The wheel adds vibrato", ("basic", "sync"), {"Tail": 40, "Edge": 25},
     [("LFO 1", "Pitch", 0.5, 0, "Mod Wheel"), ("Macro 1", "Delay Mix", 35), ("Follower", "Delay Mix", -25), ("Follower", "Reverb Mix", -20), ("Macro 2", "B Level", 45), ("Macro 2", "EQ Mid 2 Gain", 30)],
     dict(oscAPos=52, oscAUnison=7, oscADetune=13, oscAWidth=75, oscARand=100, oscALevel=-3, oscBOn=1, oscBPos=40, oscBLevel=-24, voiceMode=2, glide=50, **ladder("Ladder LP24", 6200, 8, 4), filterKey=50, **env(1, 4, 400, 90, 200),
          **running(1, 5.4), followGain=4, followRelease=600, **fx("Eq", Cut=140, Mid2Hz=2800, Mid2Gain=2, Mid2Q=0.8), **echo("1/8 D", Mode=1, Feedback=48, Mix=34, Low=350, High=5200), **fx("Reverb", Size=55, Decay=2600, Mix=24), **chain("Eq", "Delay", "Reverb")), MELODY),
    ("Under the Floor", "Rhythm", "A dry stab in front, and behind it a driven room that never touches the hit", ("basic", "basic"), {"Room": 45, "Bite": 30},
     [("Macro 1", "FX Lane B Level", 45), ("Macro 2", "Filter 1 Env", 25), ("Follower", "FX Lane B Level", -22), ("Velocity", "Filter 1 Env", 8)],
     dict(oscAUnison=3, oscADetune=10, oscAWidth=50, oscALevel=-3, oscBOn=1, oscBSemi=7, oscBPos=75, oscBLevel=-7, **ladder("Ladder LP24", 760, 18, 10), filterEnv=32, filterKey=40, **env(1, 1, 420, 32, 160), **env(2, 0, 260, 12, 160), env2CurveD=55,
          followGain=6, followRelease=220, **fx("Reverb", Size=30, Decay=1100, Pre=0, Low=60, Damp=2600, Mix=100), **fx("Drive", Type=TUBE, Amount=20, Low=30, Tone=1800), **fx("Eq", Cut=45, HighHz=1800, HighGain=-9),
          **chain("Reverb", "Drive", "Eq", b=("Reverb", "Drive", "Eq"), level=-6), less=3), CHORD),
    # ── El banco de escucha del encargo (fase 5)
    ("Basalt Motion", "Bass", "Two tables, one bending the other, and a sub that stays put. Macro 1 opens the filter, Macro 2 moves the vowel", ("neuro", "fmgrowl"), {"Open": 30, "Vowel": 25},
     [("Macro 1", "Filter 1 Cutoff", 38), ("Macro 2", "Filter 2 Morph", 85), ("LFO 1", "A Position", 26), ("LFO 1", "Filter 2 Morph", 12), ("ENV 2", "A Mod Amount", 14), ("Mod Wheel", "Filter 1 Cutoff", 25)],
     dict(oscAPos=38, oscALevel=-3, oscAModType=PM, oscAModFrom=B, oscAModAmt=22, oscBOn=1, oscBPos=45, oscBLevel=-14, oscBRoute=TWO, subOn=1, subLevel=-9, voiceMode=2, glide=45, polyphony=4,
          **ladder("Ladder LP24", 1350, 16, 10), filterEnv=14, **second("Formant", 1050, 45, 0, filter2Mix=55, filter2Morph=10), filterLink=0, **warm(9, protect=120, dynamics=30),
          **env(1, 3, 420, 100, 110), **env(2, 0, 380, 25, 120), **synced(1, "1/4", "Triangle"), **fx("Multi", Down=45, Up=20, Mix=45)), LINE),
    ("Low Pressure", "Bass", "A round low note with body. Low Pressure Clean and Low Pressure Extreme are the same bass with another saturation", ("fold", "basic"), {"Wobble": 45, "Size": 40},
     [("Macro 1", "LFO 2 Rate", 25), ("LFO 2", "Filter 1 Cutoff", 26), ("Macro 2", "B Level", 25), ("Mod Wheel", "Filter 1 Cutoff", 30)],
     dict(oscAPos=42, oscALevel=-1, oscBOn=1, oscBPos=50, oscBLevel=-8, subOn=1, subLevel=-11, voiceMode=2, glide=60, polyphony=4, **ladder("Ladder LP24", 640, 24, 5), **env(1, 3, 500, 100, 140), **synced(2, "1/4", "Sine", Polarity=1),
          **warm(14, protect=90, dynamics=40)), LINE),
    ("Low Pressure Clean", "Bass", "Low Pressure without its saturation", ("fold", "basic"), {"Wobble": 45, "Size": 40},
     [("Macro 1", "LFO 2 Rate", 25), ("LFO 2", "Filter 1 Cutoff", 26), ("Macro 2", "B Level", 25), ("Mod Wheel", "Filter 1 Cutoff", 30)],
     dict(oscAPos=42, oscALevel=-1, oscBOn=1, oscBPos=50, oscBLevel=-8, subOn=1, subLevel=-11, voiceMode=2, glide=60, polyphony=4, **ladder("Ladder LP24", 640, 24, 5), **env(1, 3, 500, 100, 140), **synced(2, "1/4", "Sine", Polarity=1)), LINE),
    ("Low Pressure Extreme", "Bass", "Low Pressure folded over itself", ("fold", "basic"), {"Wobble": 45, "Size": 40},
     [("Macro 1", "LFO 2 Rate", 25), ("LFO 2", "Filter 1 Cutoff", 26), ("Macro 2", "B Level", 25), ("Mod Wheel", "Filter 1 Cutoff", 30)],
     dict(oscAPos=42, oscALevel=-1, oscBOn=1, oscBPos=50, oscBLevel=-8, subOn=1, subLevel=-11, voiceMode=2, glide=60, polyphony=4, **ladder("Ladder LP24", 640, 24, 5), **env(1, 3, 500, 100, 140), **synced(2, "1/4", "Sine", Polarity=1),
          **warm(27, kind=FOLD, tone=3200, protect=90, dynamics=20)), LINE),
    ("Split Current", "Bass", "A wide reese over a sub in the centre. Every note starts the same. Macro 1 is the width", ("reese", "basic"), {"Width": 60, "Edge": 30},
     [("Macro 1", "A Width", 60), ("Macro 1", "B Width", 60), ("LFO 1", "A Position", 16), ("LFO 2", "Filter 1 Cutoff", 8), ("Macro 2", "Filter 1 Cutoff", 26), ("Macro 2", "Sat Drive", 30)],
     dict(oscAPos=45, oscAUnison=5, oscADetune=22, oscAWidth=25, oscARand=0, oscALevel=-3, oscBOn=1, oscBPos=50, oscBUnison=2, oscBDetune=11, oscBWidth=25, oscBLevel=-7, subOn=1, subLevel=-9, voiceMode=2, glide=35, polyphony=4,
          **ladder("Ladder LP24", 1900, 8, 8), **warm(8, protect=130), **env(1, 1, 300, 100, 45), **running(1, 0.31), **running(2, 0.13, "Triangle"), fxMono=hz(130), **fx("Multi", Down=40, Up=20, Mix=40)), LINE),
    ("Glass Insects", "Rhythm", "Taps on glass and small metal, picked by steps of uneven length. Same seed, same pattern. Hold a note", ("basic", "basic"), {"Crawl": 40, "Swarm": 30, "Space": 25},
     [("LFO 1", "A Position", 96), ("LFO 2", "A Density", 42), ("Macro 1", "A Grain Size", 35), ("Macro 2", "A Spray", 35), ("Macro 2", "B Level", 40), ("LFO 1", "B Position", 60), ("LFO 2", "A Pan", 45), ("Macro 3", "Delay Mix", 45), ("Macro 3", "Reverb Mix", 35), ("LFO 3", "A Level", 60)],
     dict(oscAEngine=GRAINS, textureA="glasses", oscAPos=50, oscAGrainSize=46, oscADensity=16, oscAJitter=0, oscASpray=0, oscAGrainShape=35, oscAWidth=35, oscASeed=404, oscALevel=-10,
          oscBOn=1, oscBEngine=GRAINS, textureB="glasses", oscBPos=40, oscBGrainSize=20, oscBDensity=38, oscBJitter=100, oscBSpray=700, oscBGrainPitch=12, oscBSemi=12, oscBWidth=100, oscBSeed=77, oscBLevel=-34, filterOn=1, **{k: v for k, v in ladder("SVF HP12", 260, 0, 0).items()},
          **synced(1, "1/2", "Drawn"), **synced(2, "1/2", "Drawn"), **synced(3, "1/2", "Drawn"),
          draw={1: stairs((0, -0.83), (0.125, 0.29), (0.1875, -0.42), (0.3125, 0.71), (0.34375, 0.54), (0.375, -0.96), (0.5, 0.04), (0.6875, 0.87), (0.71875, -0.21), (0.75, 0.46), (0.875, -0.62)),
                2: stairs((0, -0.6), (0.125, 0.5), (0.1875, -0.9), (0.3125, 1), (0.375, -0.2), (0.6875, 0.8), (0.75, -0.7), (0.875, 0.3)),
                3: stairs((0, 0.2), (0.25, -1), (0.3125, 0.2), (0.5625, -1), (0.6875, 0.2), (0.9375, -1))},
          **env(1, 1, 200, 100, 60), **echo("1/16 D", Mode=1, Feedback=35, Mix=8, Low=600, High=7000), **fx("Reverb", Size=30, Decay=900, Mix=8, Damp=6000), less=3), CHORD),
    ("Slow Fault", "Texture", "One hit on a low piano string that turns into a mass and takes thirty seconds to say it. Hold a low note", ("basic", "basic", "basic"), {"Strike": 60, "Mass": 50, "Fault": 25},
     [("ENV 3", "C Level", 88), ("Macro 1", "C Level", 10), ("ENV 2", "A Level", 70), ("ENV 2", "B Level", 62), ("ENV 4", "A Position", 40), ("Macro 2", "A Level", 12), ("Macro 3", "B Stretch", 40), ("LFO 1", "A Position", 8), ("LFO 2", "Filter 2 Mix", 18), ("ENV 4", "Filter 1 Cutoff", 14)],
     dict(oscAEngine=GRAINS, textureA="piano", oscAPos=9, oscAGrainSize=480, oscADensity=18, oscAJitter=80, oscASpray=180, oscAGrainPitch=0.06, oscAWidth=90, oscASeed=11, oscALevel=-42,
          oscBOn=1, oscBEngine=HARMONIC, oscBPartials=40, oscBTilt=-10, oscBPos=22, oscBFocus=35, oscBStretch=5, oscBUnison=3, oscBDetune=7, oscBWidth=80, oscBRand=100, oscBLevel=-50,
          oscCOn=1, oscCEngine=GRAINS, textureC="piano", oscCPos=0, oscCGrainSize=1000, oscCDensity=2.2, oscCJitter=0, oscCSpray=0, oscCGrainShape=0, oscCWidth=30, oscCFreeze=0, oscCLevel=-60,
          drift=20, **ladder("SVF LP12", 2400, 0, 0), **second("Comb +", 130, 74, 0, filter2Key=100, filter2Mix=26, filter2Morph=55), filterLink=PARALLEL, filterKey=30,
          **env(1, 0, 400, 100, 9000), **env(2, 3200, 4000, 85, 9000), **env(3, 0, 5200, 0, 2500), **env(4, 16000, 9000, 70, 9000), env1CurveR=35,
          **running(1, 0.05, "Triangle", Trigger=1), **running(2, 0.08, Trigger=1), **fx("Reverb", Size=85, Decay=9000, Pre=20, Low=120, Damp=3800, Width=80, Mix=32), **fx("Eq", Cut=28), polyphony=6, less=1),
     [on(0.05, 36, 115), off(4.8, 36)]),
    ("Warm Circuit", "Keys", "Chords through an old ladder. Macro 1 goes from steady to alive, and playing harder opens it", ("basic", "pwm"), {"Life": 45, "Heat": 35},
     [("Macro 1", "Drift", 60), ("Velocity", "Filter 1 Cutoff", 26), ("Macro 2", "Sat Drive", 30), ("LFO 1", "B Position", 14)],
     dict(oscAPos=50, oscALevel=-5, oscARand=100, oscBOn=1, oscBPos=35, oscBFine=6, oscBLevel=-8, oscBRand=100, velocity=55, variance=25, **ladder("Ladder LP24", 900, 14, 6), filterEnv=22, filterKey=45, **warm(7, protect=70, dynamics=70),
          **env(1, 6, 1400, 62, 380), **env(2, 4, 700, 30, 400), **running(1, 0.4), **fx("Chorus", Rate=0.35, Depth=22, Width=55, Mix=22), polyphony=12), CHORD),
    # ── Los modelos de filtro nuevos ──
    ("Copper Acid", "Bass", "The other acid: a diode ladder that gets thinner as it screams. Macro 2 gives the lows back", ("basic",), {"Squelch": 30, "Lows": 35},
     [("Macro 1", "Filter 1 Resonance", 30), ("Macro 1", "ENV 2 Decay", 14), ("Macro 2", "Filter 1 Morph", 70), ("Macro 2", "Sub Level", 70), ("Velocity", "Filter 1 Env", 14), ("Mod Wheel", "Filter 1 Cutoff", 30)],
     dict(oscAPos=50, subOn=1, subLevel=-40, voiceMode=2, glide=60, **ladder("Acid Lowpass 18", 330, 60, 8), filterEnv=38, filterKey=30, **env(2, 0, 230, 0, 120), env2CurveD=70, **env(1, 1, 900, 75, 30),
          **warm(8, kind=SOFT, tone=3400, protect=90)), LINE),
    ("Rubber Pulse", "Bass", "A narrow pulse through a filter with no corner. It bounces more the harder you play", ("pwm",), {"Bounce": 35, "Width": 30},
     [("Macro 1", "ENV 2 Decay", 40), ("Macro 2", "A Position", 40), ("LFO 1", "A Position", 8), ("Velocity", "Filter 1 Env", 16), ("Mod Wheel", "Filter 1 Cutoff", 25)],
     dict(oscAPos=38, subOn=1, subLevel=-9, voiceMode=1, **ladder("Diode Lowpass 24", 420, 46, 8), filterMorph=45, filterEnv=30, filterKey=40, **env(1, 1, 500, 70, 60), **env(2, 0, 170, 0, 120), env2CurveD=60, **running(1, 0.3)), LINE),
    ("Torn Ladder", "Bass", "The filter shakes itself with its own output. Macro 1 goes from warm to torn", ("reese", "basic"), {"Grit": 45, "Open": 25},
     [("Macro 1", "Filter 1 Morph", 70), ("Macro 2", "Filter 1 Cutoff", 32), ("LFO 1", "Filter 1 Cutoff", 12), ("LFO 2", "A Position", 24), ("Mod Wheel", "Filter 1 Resonance", 30)],
     dict(oscAPos=40, oscALevel=-3, oscBOn=1, oscBFine=8, oscBLevel=-9, subOn=1, subLevel=-9, voiceMode=2, glide=50, **ladder("Ladder Dirty", 560, 36, 12), filterMorph=18, filterKey=25, **env(1, 1, 400, 100, 90),
          **synced(1, "1/8 T", "Triangle"), **running(2, 0.27)), LINE),
    ("Cracked Key", "Bass", "A filter that breaks on every crest of the note. Lower is rougher", ("fold", "basic"), {"Bite": 35, "Peak": 40},
     [("Macro 1", "Filter 1 Morph", 60), ("Macro 1", "Filter 1 Drive", 45), ("Macro 2", "Filter 1 Resonance", 36), ("LFO 1", "Filter 1 Cutoff", 14), ("ENV 2", "A Position", 14), ("Mod Wheel", "Filter 1 Cutoff", 25)],
     dict(oscAPos=30, oscBOn=1, oscBPos=75, oscBSemi=-12, oscBLevel=-8, voiceMode=2, glide=40, **ladder("Sallen-Key Lowpass", 820, 60, 7), filterMorph=15, filterEnv=16, filterKey=30, **env(1, 1, 500, 85, 80), **env(2, 0, 300, 10, 120), **synced(1, "1/4", "Sine")), LINE),

    ("Loud Kettle", "Lead", "A howl that turns into a scream. The wheel opens it", ("basic", "basic"), {"Heat": 40, "Steam": 30},
     [("Macro 1", "Filter 1 Resonance", 28), ("Mod Wheel", "Filter 1 Morph", 50), ("LFO 1", "Filter 1 Morph", 10), ("LFO 2", "Pitch", 0.2), ("ENV 2", "Filter 1 Morph", 22), ("Macro 2", "Delay Mix", 40)],
     dict(oscAPos=50, oscALevel=-6, oscBOn=1, oscBPos=75, oscBFine=7, oscBLevel=-10, voiceMode=2, glide=55, **ladder("Scream Lowpass", 1150, 46, 0), filterMorph=30, filterKey=75, **env(1, 3, 400, 90, 140), **env(2, 0, 420, 20, 160),
          **running(1, 0.7), **running(2, 5.3), **echo("1/8 D", Feedback=35, Mix=10, Low=400, High=4200)), MELODY),
    ("Rubber Mouth", "Lead", "It talks while you hold it. Pressure and the wheel move the mouth too", ("basic", "pwm"), {"Mouth": 10, "Speed": 40},
     [("LFO 1", "Filter 1 Morph", 70), ("Macro 1", "Filter 1 Morph", 60), ("Mod Wheel", "Filter 1 Morph", 60), ("Pressure", "Filter 1 Morph", 40), ("Macro 2", "LFO 1 Rate", 30), ("LFO 2", "Pitch", 0.15)],
     dict(oscAPos=50, oscBOn=1, oscBPos=30, oscBLevel=-7, oscBFine=5, voiceMode=2, glide=70, **ladder("Formant Talk", 1000, 62, 4), filterMorph=6, **running(1, 1.6, "Triangle", Polarity=1), **running(2, 5.0),
          **env(1, 8, 300, 92, 140), **warm(8, tone=4200, protect=200)), MELODY),
    ("Reed Machine", "Lead", "A filter with a pipe inside: it plays the odd harmonics by itself", ("basic",), {"Air": 45, "Edge": 35},
     [("Macro 1", "B Level", 66), ("Macro 2", "Filter 1 Drive", 40), ("LFO 1", "Filter 1 Resonance", 5), ("LFO 1", "Pitch", 0.15), ("Mod Wheel", "Filter 1 Resonance", 18), ("ENV 3", "A Level", 12)],
     dict(oscAPos=62, oscALevel=-12, oscBOn=1, oscBEngine=GRAINS, textureB="breath", oscBPos=45, oscBGrainSize=70, oscBDensity=60, oscBSpray=500, oscBJitter=100, oscBWidth=0, oscBLevel=-60,
          voiceMode=2, glide=35, **ladder("Dirty Comb LP -", 1046.5, 60, 2), filterMorph=comb(-2), filterKey=100, **env(1, 22, 300, 90, 110), **env(3, 0, 120, 0, 60), **running(1, 5.1),
          **second("SVF Highpass 6", 180, 0), **fx("Reverb", Size=35, Decay=1300, Mix=14)), MELODY),

    ("Moving Window", "Pad", "A window that slides over wide saws. Macro 1 narrows it", ("basic", "basic"), {"Narrow": 30, "Drift": 35},
     [("Macro 1", "Filter 1 Morph", 24), ("LFO 1", "Filter 1 Cutoff", 13), ("LFO 2", "Filter 1 Morph", 7), ("Macro 2", "LFO 1 Rate", 25), ("LFO 2", "A Pan", 20)],
     dict(oscAUnison=7, oscADetune=14, oscAWidth=85, oscARand=100, oscALevel=-3, oscBOn=1, oscBSemi=12, oscBUnison=3, oscBDetune=9, oscBWidth=70, oscBRand=100, oscBLevel=-12, drift=20,
          **ladder("Dual LP + HP", 2000, 30, 2), filterMorph=octaves(-3), **env(1, 700, 900, 92, 2000), **running(1, 0.09, "Triangle", Trigger=1), **running(2, 0.06, Trigger=1)), CHORD),
    ("Two Lanterns", "Pad", "Two lights in the dark that drift apart and cross", ("comb", "vowels"), {"Apart": 40, "Glow": 45},
     [("LFO 1", "Filter 1 Morph", 26), ("Macro 1", "Filter 1 Morph", 30), ("LFO 2", "Filter 1 Cutoff", 12), ("Macro 2", "Filter 1 Resonance", 35), ("LFO 2", "B Position", 30)],
     dict(less=3, oscAPos=40, oscAUnison=3, oscADetune=9, oscAWidth=75, oscARand=100, oscALevel=-3, oscBOn=1, oscBPos=35, oscBSemi=-12, oscBRand=100, oscBLevel=-6, drift=20, **ladder("Dual BP + BP", 620, 38, 0), filterMorph=octaves(0.6), filterMix=88,
          **env(1, 1100, 900, 90, 2400), **running(1, 0.08, "Triangle", Trigger=1), **running(2, 0.05, Trigger=1), **fx("Reverb", Size=55, Decay=3200, Mix=22)), CHORD),
    ("Endless Stair", "Pad", "It is always climbing and it never gets there. Macro 1 sets the pace", ("basic", "basic"), {"Pace": 25, "Depth": 45},
     [("Macro 1", "Filter 1 Cutoff", 36), ("Macro 2", "Filter 1 Resonance", 40), ("LFO 1", "Filter 2 Cutoff", 8)],
     dict(oscAUnison=5, oscADetune=12, oscAWidth=80, oscARand=100, oscALevel=-3, oscBOn=1, oscBPos=75, oscBSemi=-12, oscBRand=100, oscBLevel=-9, **ladder("Barber Pole", 90, 24, 0), filterMorph=100,
          **second("SVF LP12", 4200, 4), **env(1, 700, 900, 92, 1900), **running(1, 0.07, "Triangle", Trigger=1)), CHORD),
    ("A Room Each", "Pad", "Every note brings its own small room, and takes it away when it goes", ("vowels", "basic"), {"Room": 45, "Dark": 30},
     [("Macro 1", "Filter 2 Resonance", 40), ("Macro 2", "Filter 2 Morph", 55), ("LFO 1", "A Position", 30), ("Macro 2", "Filter 1 Cutoff", -20)],
     dict(oscAPos=30, oscARand=100, oscARoute=BOTH, oscALevel=-3, oscBOn=1, oscBPos=20, oscBSemi=12, oscBRand=100, oscBLevel=-10, oscBRoute=BOTH, filterLink=PARALLEL, **ladder("SVF LP12", 2600, 6, 0), **second("Reverb", 48, 52, 0, filter2Morph=25),
          **env(1, 420, 900, 88, 2600), **running(1, 0.1, Trigger=1)), CHORD),
    ("Drawn Breath", "Pad", "Two filters drawn by hand and a slow breath between them", ("tilt", "basic"), {"Breath": 45, "Open": 25},
     [("LFO 1", "Filter 1 Morph", 90), ("Macro 1", "LFO 1 Rate", 25), ("Macro 2", "Filter 1 Cutoff", 22), ("LFO 2", "A Pan", 22)],
     dict(oscAPos=70, oscAUnison=4, oscADetune=11, oscAWidth=80, oscARand=100, oscALevel=-3, oscBOn=1, oscBPos=50, oscBSemi=-12, oscBRand=100, oscBLevel=-8, drift=20, **ladder("Drawn", 900, 10, 0),
          filters=[drawing((LOW, (1.2, 3), (3.4, 0)), (BELL, (-1.4, 11), (1.2, 16)), (BELL, (0.5, 14), (-1.8, 8)), (BELL, (-0.4, -20), (0.2, -26)))],
          **env(1, 900, 900, 92, 2200), **running(1, 0.11, "Sine", Trigger=1, Polarity=1), **running(2, 0.07, "Triangle", Trigger=1)), CHORD),

    ("Fifth String", "Pluck", "One finger, two strings. Macro 1 tunes the second from a fifth to an octave", ("basic",), {"Second": 0, "Pick": 50},
     [("ENV 3", "A Level", 100), ("ENV 3", "B Level", 80), ("Note", "ENV 3 Decay", -24), ("Macro 1", "Filter 1 Morph", 10.417), ("Macro 2", "ENV 3 Decay", 14), ("Velocity", "Filter 2 Cutoff", 16), ("Random", "A Position", 40)],
     dict(**pick("A"), oscBOn=1, oscBPos=62, oscBLevel=-60, velocity=60, less=3, **ladder("Twin Comb +", 261.626, 94), filterKey=100, filterMorph=interval(7), **second("SVF LP12", 4600, 6), **warm(9, tone=3000, protect=120, satOut=22), **env(1, 0, 2600, 0, 420)), MELODY),
    ("Strum Box", "Pluck", "A chord on every key, on four strings. Macro 1 picks which", ("basic",), {"Chord": 50, "Hand": 25},
     [("Macro 1", "Filter 1 Morph", 100), ("ENV 3", "A Level", 100), ("ENV 3", "B Level", 100), ("Macro 2", "Filter 2 Cutoff", -30), ("Velocity", "Filter 2 Cutoff", 16), ("Random", "A Position", 40)],
     dict(**pick("A", 60), oscBOn=1, oscBPos=62, oscBLevel=-60, velocity=60, polyphony=8, less=0, **ladder("Chord", 261.626, 95), filterKey=100, filterMorph=0, **second("SVF LP12", 6200, 4), **warm(8, tone=3200, protect=120, satOut=24), **env(1, 0, 3200, 0, 600), **fx("Reverb", Size=35, Decay=1400, Mix=14)), MELODY),
    ("Wooden Gate", "Pluck", "Struck wood through a gate that closes slower than it opens", ("basic", "basic"), {"Wood": 40, "Length": 30},
     [("Macro 1", "A Mod Amount", 40), ("Macro 2", "ENV 2 Decay", 32), ("Velocity", "Filter 1 Env", 20), ("ENV 3", "Pitch", 3), ("Random", "A Mod Amount", 6)],
     dict(oscAPos=0, oscALevel=4, oscAModType=PM, oscAModFrom=B, oscAModAmt=12, oscBOn=1, oscBPos=0, oscBSemi=17, oscBFine=-14, oscBLevel=-60, velocity=40, **ladder("Low Pass Gate", 40, 22, 0), filterMorph=50, filterEnv=72, filterKey=20,
          **env(1, 0, 900, 100, 400), **env(2, 0, 90, 0, 90), env2CurveD=55, **env(3, 0, 24, 0, 20), **echo("1/8 D", Mode=1, Feedback=30, Mix=12, Low=300, High=4200)), MELODY),

    ("Bronze Bowl", "Keys", "A tap on something metal. Macro 1 changes what it is made of, Macro 2 how long it rings", ("basic", "basic"), {"Body": 60, "Ring": 45},
     [("Macro 1", "Filter 1 Morph", 100), ("Macro 2", "Filter 1 Resonance", 40), ("ENV 3", "A Level", 100), ("ENV 3", "B Level", 88), ("Velocity", "ENV 3 Decay", 14)],
     dict(**pick("A", 14, size=12), oscBOn=1, oscBPos=0, oscBLevel=-60, velocity=70, less=0, **ladder("Modal", 261.626, 62), filterKey=100, filterMorph=0, **second("SVF LP12", 9000, 0), **env(1, 0, 4200, 0, 1600), **warm(6, tone=4000, protect=150, satOut=20), **fx("Reverb", Size=45, Decay=2200, Mix=16)), MELODY),
    ("Small Print", "Keys", "Bells from a machine with very little memory. Macro 1 takes more of it away", ("fmbell", "basic"), {"Memory": 35, "Rate": 45},
     [("Macro 1", "Filter 1 Morph", 45), ("Macro 2", "Filter 1 Cutoff", -26), ("ENV 3", "A Position", 26), ("Velocity", "A Position", 14)],
     dict(oscAPos=6, oscBOn=1, oscBPos=0, oscBSemi=-12, oscBLevel=-12, velocity=65, **ladder("Sample & Hold", 5200, 0, 0), filterKey=100, filterMorph=bits(9), **second("SVF LP12", 7000, 4, filter2Key=40), **env(1, 1, 1900, 0, 600), **env(3, 0, 600, 0, 400),
          **echo("1/8", Mode=1, Feedback=30, Mix=14, Low=300, High=4000)), MELODY),

    ("Tin Insect", "Rhythm", "The filter changes shape in sixteenths: low, hollow, high", ("sync", "basic"), {"Legs": 45, "Wings": 30},
     [("LFO 1", "Filter 1 Morph", 100), ("LFO 2", "Filter 1 Cutoff", 26), ("Macro 1", "Filter 1 Resonance", 30), ("Macro 2", "Filter 1 Cutoff", 26), ("LFO 3", "Volume", -80), ("LFO 1", "A Pan", 40)],
     dict(oscAPos=34, oscALevel=-4, oscBOn=1, oscBPos=75, oscBFine=8, oscBLevel=-7, **ladder("CMOS Morph", 900, 30, 6), filterMorph=50, filterKey=30, **warm(9, kind=SOFT, tone=4200, protect=130, mix=80), **env(1, 1, 300, 100, 60), **synced(1, "1/16", "S&H", Trigger=1), **synced(2, "1/4 D", "Triangle", Trigger=1),
          **synced(3, "1/8", "Square", Trigger=1, Polarity=1, Phase=180)), CHORD),
    ("Night Lanes", "Rhythm", "A held chord under a jet that takes four bars to land", ("basic", "basic"), {"Jet": 45, "Chop": 60},
     [("LFO 1", "Filter 1 Cutoff", 34), ("Macro 1", "Filter 1 Resonance", 40), ("LFO 2", "Volume", -55, 0, "Macro 2"), ("LFO 1", "Filter 2 Cutoff", 14)],
     dict(oscAUnison=5, oscADetune=13, oscAWidth=75, oscARand=100, oscALevel=-3, oscBOn=1, oscBPos=75, oscBSemi=-12, oscBLevel=-9, **ladder("Flanger BP -", 420, 44, 0), filterMorph=45, filterMix=78, **second("Ladder LP24", 3200, 10, 6), **env(1, 2, 300, 100, 120),
          **synced(1, "4 Bars", "Triangle", Trigger=1), **synced(2, "1/8", "Square", Trigger=1, Polarity=1, Phase=180)), CHORD),

    ("Wrong Station", "Texture", "A choir heard through a radio nobody can tune. Hold a chord", ("basic", "basic"), {"Tuning": 35, "Static": 30},
     [("LFO 1", "Filter 1 Cutoff", 22), ("Macro 1", "Filter 1 Cutoff", 30), ("Macro 2", "B Level", 45), ("LFO 2", "Filter 1 Morph", 100), ("LFO 1", "A Position", 20)],
     dict(oscAEngine=GRAINS, textureA="choir", oscAPos=30, oscAGrainSize=220, oscADensity=24, oscAJitter=70, oscASpray=120, oscAWidth=80, oscALevel=-1, oscBOn=1, oscBEngine=GRAINS, textureB="rain", oscBPos=50, oscBGrainSize=60, oscBDensity=30, oscBSpray=900, oscBWidth=100, oscBLevel=-30,
          **ladder("Frequency Shifter", 46, 40, 0), filterMorph=50, filterMix=72, **second("Dual LP + HP", 3400, 18, 0, filter2Morph=octaves(-3.2)), **env(1, 700, 900, 92, 2200), **running(1, 0.13, "Random", Trigger=1), **running(2, 0.05, "Triangle", Trigger=1),
          **fx("Reverb", Size=60, Decay=3600, Mix=26)), CHORD),
]


def build(p):
    name, category, about, tables, macros, routes, values, _ = p
    drawn = values.get("draw", {})
    values = {k: v for k, v in values.items() if not k.startswith("texture") and k not in ("less", "draw", "filters")}
    textures = [p[6].get("texture" + o, TEXTURES[0]) for o in "ABC"]
    for i, (label, amount) in enumerate(macros.items(), 1):
        if amount: values[f"macro{i}"] = amount
    slot = 0
    for source, dest, amount, *more in routes:
        if not amount: continue
        if slot == 16: raise ValueError(f"{name}: no caben más rutas")
        slot += 1
        values.update({f"mod{slot}Source": SOURCES.index(source), f"mod{slot}Dest": toDest(dest), f"mod{slot}Amount": amount})
        if more and more[0]: values[f"mod{slot}Curve"] = more[0]
        if len(more) > 1: values[f"mod{slot}Via"] = SOURCES.index(more[1])
    return dict(format="valley.origin2", version=1, name=name, category=category, about=about, tables=[*tables, *["basic"] * (3 - len(tables))],
                **({"textures": textures} if any(t != TEXTURES[0] for t in textures) else {}),
                **({"macros": [*macros, *[""] * (8 - len(macros))]} if macros else {}), **({"shapes": [(drawn[l] if isinstance(drawn[l], str) else " ".join(str(round(v * 1000)) for v in drawn[l])) if l in drawn else "" for l in range(1, 9)]} if drawn else {}), **({"filters": p[6]["filters"]} if "filters" in p[6] else {}), params=values)


def colour(y):
    """Cuánto hay en cada zona (dB respecto al total), lo ancho que es y lo que pierde en mono."""
    y = y[int(0.05 * SR):int(2.6 * SR)]
    power = np.abs(np.fft.rfft(y * np.hanning(len(y))[:, None], axis=0)) ** 2
    f, total = np.fft.rfftfreq(len(y), 1 / SR), power.sum() + 1e-30
    zones = [10 * np.log10(power[(f >= a) & (f < b)].sum() / total + 1e-12) for a, b in ((20, 100), (100, 350), (350, 3000), (3000, 8000), (8000, 20000))]
    mid, side = y.sum(1) / 2, (y[:, 0] - y[:, 1]) / 2
    low = [np.convolve(x, np.ones(240) / 240, "same") for x in (mid, side)]             # por debajo de unos 100 Hz
    return "zonas " + " ".join(f"{z:4.0f}" for z in zones) + f" · lados {10 * np.log10((side ** 2).sum() / ((mid ** 2).sum() + 1e-30) + 1e-9):4.0f} dB (graves {10 * np.log10((low[1] ** 2).sum() / ((low[0] ** 2).sum() + 1e-30) + 1e-9):4.0f}) · mono {lufs(np.stack([mid, mid], 1), SR) - lufs(y, SR):+.1f} dB"


if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    motor, patches = Motor(sys.argv[1], sys.argv[2]), [build(p) for p in PRESETS]
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Resources", "Origin", "Origin2Presets.json")
    without = lambda x: {**x, "params": {k: v for k, v in x["params"].items() if k != "volume"}}
    old, kept = {x["name"]: x for x in json.load(open(out, encoding="utf8"))} if os.path.exists(out) else {}, {"Init"}
    for x in patches:
        if x["name"] in old and without(old[x["name"]]) == without(x) and "volume" in old[x["name"]]["params"]: x["params"]["volume"] = old[x["name"]]["params"]["volume"]; kept.add(x["name"])
    for turn in range(3):
        jobs = [dict(name=f"p{i}", seconds=5, bpm=128, playing=1, set={**{f"table{'ABC'[k]}": TABLES.index(t) for k, t in enumerate(x["tables"])}, **{f"texture{'ABC'[k]}": TEXTURES.index(t) for k, t in enumerate(x.get("textures", []))}, **x["params"]}, midi=PRESETS[i][7]) for i, x in enumerate(patches)]
        for j, x in zip(jobs, patches): j["draw"] = {str(l): text if text.startswith("#") else [int(v) / 1000 for v in text.split()] for l, text in enumerate(x.get("shapes", []), 1) if text}
        for j, x in zip(jobs, patches): j["filters"] = x.get("filters", [])
        _, wav = motor.run("presets", jobs)
        for i, x in enumerate(patches):
            y = wav(f"p{i}")
            loud, peak = lufs(y[int(0.05 * SR):int(2.6 * SR)], SR), float(db(np.abs(y).max()))
            if turn == 2: print(f"  {x['name']:14s} {loud:6.1f} LUFS · pico {peak:6.1f} dBFS · volumen {x['params'].get('volume', -6):+.1f} dB · {colour(y)}")
            elif x["name"] not in kept:
                goal = {"Bass": -17, "Pluck": -20, "Texture": -18}.get(x["category"], -16)       # un pluck suena más seguido que en esta frase
                x["params"]["volume"] = round(float(np.clip(x["params"].get("volume", -6) + min(goal - loud, -3.5 - peak) - (PRESETS[i][6].get("less", 0) if turn == 1 else 0), -40, 6)), 1)
    with open(out, "w", encoding="utf8", newline="\n") as f:
        f.write("[\n" + ",\n".join("  " + json.dumps(x, ensure_ascii=False) for x in patches) + "\n]\n")
    print(f"{len(patches)} presets en {os.path.normpath(out)}")
