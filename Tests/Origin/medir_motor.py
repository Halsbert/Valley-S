#!/usr/bin/env python3
"""Mide el motor de ORIGIN 2 y lo compara con los límites de docs/ORIGIN_2.md, §7. Acaba en `== MOTOR DE ORIGIN 2 BIEN ==` o sale con 1.

    python Tests/Origin/medir_motor.py <Origin_motor_test o Valley S> <carpeta> [grupo ...]

Con el motor suelto tarda segundos. Con el programa mide el instrumento entero, tal como suena en Valley (mismos trabajos).
Necesita numpy y scipy. Los límites no se aflojan para que pase: si algo no llega, se arregla el motor o se dice.
"""
import json, os, subprocess, sys, time
import numpy as np
from scipy import signal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from medir import Probe, SR, aliasing, burst, db, fundamental, hz, lufs, off, on, spectrum

problems = []


def check(ok, text):
    if not ok: problems.append(text)
    return "" if ok else "   ← NO LLEGA"


class Motor(Probe):
    """El motor suelto, o Valley con el instrumento nuevo."""
    def run(self, group, jobs, **extra):
        for j in jobs: j.setdefault("type", "valleyOrigin2")
        if "ORIGIN" in os.path.basename(self.exe).upper().replace("VALLEY", ""):
            out = os.path.join(self.folder, group)
            os.makedirs(out, exist_ok=True)
            for j in jobs: j["midi"] = sorted(j.get("midi", []), key=lambda e: e[0])
            with open(os.path.join(out, "trabajos.json"), "w", encoding="utf8") as f: json.dump(dict(jobs=jobs), f)
            t = time.time()
            r = subprocess.run([self.exe, os.path.join(out, "trabajos.json"), out], capture_output=True, text=True)
            if "Sanitizer" in r.stderr or "runtime error" in r.stderr: check(False, f"{group}: avisos del sanitizador\n{r.stderr[:3000]}")
            if "ORIGIN_PROBE" not in r.stdout or r.returncode: sys.exit(f"El motor ha fallado ({r.returncode}):\n{r.stdout[-2000:]}\n{r.stderr[-3000:]}")
            for line in r.stdout.splitlines():
                if "no existe" in line: check(False, line.strip())
            print(f"[{group}] {len(jobs)} trabajos, {time.time() - t:.1f} s", flush=True)
            with open(os.path.join(out, "resultado.jsonl"), encoding="utf8") as f: rows = {r["name"]: r for r in map(json.loads, f)}
            return rows, lambda name: np.fromfile(os.path.join(out, name + ".f32"), dtype=np.float32).reshape(-1, 2).astype(np.float64)
        return super().run(group, jobs, **extra)


TABLES, TEXTURES = 19, 8
# Un oscilador solo, sin filtro ni nada que lo mueva
BARE = dict(filterOn=0, velocity=0, volume=0, env1Attack=1, env1Release=60)


def pitch(p):
    """Afinación: menos de 0,1 cents."""
    jobs = [dict(name=f"n{n}_{sr}", rate=sr, seconds=2.6, set=BARE, midi=[on(0.05, n)]) for sr in (44100, 48000, 96000) for n in range(24, 109, 12)]
    _, wav = p.run("afinacion", jobs)
    worst = 0
    for j in jobs:
        sr, n = j["rate"], j["midi"][0][2]
        c = 1200 * np.log2(fundamental(wav(j["name"])[int(0.5 * sr):int(2.5 * sr), 0], sr, hz(n)) / hz(n))
        worst = max(worst, abs(c))
    print(f"  peor error {worst:.4f} cents" + check(worst < 0.1, f"afinación: {worst:.3f} cents"))


def alias(p):
    """Aliasing de todas las tablas (menos de −70 dB) y del filtro empujado a fondo."""
    jobs = []
    notes = (36, 60, 72, 84, 96, 103)
    for sr in (44100, 48000):
        for t in range(TABLES):
            for n in notes:
                for pos in (0, 50, 100):
                    jobs.append(dict(name=f"t{t}_{pos}_{n}_{sr}", rate=sr, seconds=1.9, set=dict(BARE, tableA=t, oscAPos=pos), midi=[on(0.02, n)]))
    for model in (0, 1, 2, 3, 4, 5):
        for drive in (0, 12, 36):
            for n in notes:
                # Paso bajo abierto del todo (el peor caso); el paso banda, dos octavas por encima de la nota; el paso alto, por debajo
                cut = 135.076 if model not in (2, 3) else (n + 24 if model == 2 else n - 12)
                jobs.append(dict(name=f"f{model}_{drive}_{n}", rate=SR, seconds=1.9, set=dict(BARE, filterOn=1, filterModel=model, filterDrive=drive, filterCutoff=cut, oscAPos=50, volume=-12), midi=[on(0.02, n)]))
    _, wav = p.run("aliasing", jobs)
    out = {}
    for j in jobs:
        n, sr = j["midi"][0][2], j["rate"]
        x = wav(j["name"])[int(0.4 * sr):int(0.4 * sr) + 65536, 0]
        out[j["name"]] = aliasing(x, sr, fundamental(x, sr, hz(n)))[0]
    worst = max((v, k) for k, v in out.items() if k.startswith("t"))
    print(f"  tablas: la peor {worst[0]:.1f} dB ({worst[1]})" + check(worst[0] < -70, f"aliasing de las tablas: {worst[0]:.1f} dB en {worst[1]}"))
    for n in notes:
        print(f"    nota {n}: la peor {max(v for k, v in out.items() if k.startswith('t') and f'_{n}_' in k):6.1f} dB")
    for model in (0, 1, 2, 3, 4, 5):
        print(f"  filtro {model}: " + " · ".join(f"Drive {d}: " + " ".join(f"{out[f'f{model}_{d}_{n}']:.0f}" for n in notes) for d in (0, 12, 36)) + " dB")
    return out


FILTERS = ["Ladder LP24", "Ladder LP12", "Ladder BP12", "Ladder HP24", "SVF LP12", "SVF LP24", "SVF BP12", "SVF HP12", "SVF HP24", "SVF Notch"]


def ideal(model, ratio):
    """Lo que tiene que dar cada filtro sin resonancia, en dB, de su fórmula analógica (ratio: frecuencia entre corte)."""
    s = 1j * np.asarray(ratio, dtype=float)
    pole, two = 1 / (1 + s), lambda k: 1 / (s * s + k * s + 1)
    h = [pole ** 4, pole ** 2, 2 * (pole - pole ** 2), (s * pole) ** 4, two(2 ** 0.5), two(1.84776) * two(0.76537), s * two(2 ** 0.5) * 2 ** 0.5,
         s * s * two(2 ** 0.5), s ** 4 * two(1.84776) * two(0.76537), (s * s + 1) * two(2 ** 0.5)][model]
    return 20 * np.log10(np.abs(h) + 1e-9)


def filters(p):
    """Corte real frente al que dice el mando: menos del 3 % hasta 16 kHz, a tres frecuencias de muestreo y con los diez filtros.
    En los paso bajo y paso alto, donde la curva cruza los dB que tocan en el corte (−3, −6 o −12); en los paso banda, su máximo; en el notch, su mínimo."""
    note, f0 = 24, hz(24)                           # armónicos cada 32,7 Hz
    cuts = (100, 250, 1000, 4000, 8000, 12000, 16000)
    base = dict(BARE, oscAPos=50, filterOn=1, volume=-6, oscALevel=-24)       # flojo: que no sature
    jobs = []
    for sr in (44100, 48000, 96000):
        jobs.append(dict(name=f"ref_{sr}", rate=sr, seconds=3, set=dict(base, filterOn=0), midi=[on(0, note)]))
        for c in cuts:
            for m in range(10):
                jobs.append(dict(name=f"m{m}_{c}_{sr}", rate=sr, seconds=3, set=dict(base, filterModel=m, filterCutoff=69 + 12 * np.log2(c / 440)), midi=[on(0, note)]))
            # La nota se apaga enseguida y se queda sonando el filtro solo
            jobs.append(dict(name=f"res{c}_{sr}", rate=sr, seconds=3, set=dict(base, oscALevel=0, filterModel=0, filterRes=100, filterCutoff=69 + 12 * np.log2(c / 440)), midi=[on(0, note)], moves=[[0.3, "oscALevel", -60]]))
    _, wav = p.run("filtros", jobs)
    for sr in (44100, 48000, 96000):
        n = 2 * sr
        lines = np.arange(1, int(min(20000, 0.45 * sr) / f0)) * f0

        def level(name):
            m = spectrum(wav(name)[sr // 2:sr // 2 + n, 0])
            return np.array([m[max(0, int((x - 6) * n / sr)):int((x + 6) * n / sr) + 1].max() for x in lines])
        ref = level(f"ref_{sr}")
        for m in range(10):
            errors, shape = [], []
            for c in cuts:
                got, x = db(level(f"m{m}_{c}_{sr}") / ref), np.log(lines / c)
                fine = np.linspace(-0.5, min(0.5, x[-1]), 2001)
                curve = np.interp(fine, x, got) if c > 1000 else np.interp(fine, x, got - ideal(m, np.exp(x))) + ideal(m, np.exp(fine))     # abajo hay pocos armónicos: se interpola la diferencia
                if m in (2, 6, 9):
                    near = np.abs(fine) < 0.35
                    top = np.polyfit(fine[near], curve[near] - (0 if m != 9 else 0), 2) if m != 9 else None
                    at = -top[1] / (2 * top[0]) if m != 9 else fine[np.argmin(curve)]
                else:
                    want, sign = float(ideal(m, 1.0)), 1 if m in (3, 7, 8) else -1
                    k = np.nonzero(sign * (curve - want) >= 0)[0] if sign > 0 else np.nonzero(curve <= want)[0]
                    at = fine[k[0]] if len(k) else 9
                errors.append(100 * (np.exp(at) - 1))
                close = (np.abs(x) < np.log(2)) & (ideal(m, np.exp(x)) > -30)
                shape.append(np.max(np.abs(got[close] - ideal(m, np.exp(x[close])))) if close.any() else 0)
            worst = max(errors, key=abs)
            if sr == 48000 or abs(worst) > 3:
                print(f"  {FILTERS[m]:12s} {sr}: error del corte (%) " + " ".join(f"{c}:{e:+.1f}" for c, e in zip(cuts, errors)) + f" · forma a una octava: {max(shape[:4]):.1f} dB hasta 4k, {max(shape):.1f} dB arriba"
                      + check(abs(worst) < 3, f"corte de {FILTERS[m]} a {sr}: {worst:+.1f} %"))
        tones = [100 * (fundamental(wav(f"res{c}_{sr}")[sr:, 0], sr, c) / c - 1) for c in cuts]
        print(f"  autooscilación {sr}: " + " ".join(f"{c}:{e:+.2f}" for c, e in zip(cuts, tones)) + " %" + check(max(map(abs, tones)) < 3, f"la autooscilación a {sr} se desafina {max(tones, key=abs):+.1f} %"))


def clicks(p):
    """Un clic es una ráfaga de agudos que no estaba: menos de −80 dBFS por encima de 9 kHz, con un seno grave de fondo."""
    sine = dict(BARE, oscAPos=0, env1Attack=5, env1Release=300, volume=-4.7)      # pico de −13,7 dBFS, como la prueba del motor clásico
    dark = dict(sine, filterOn=1, filterCutoff=69 + 12 * np.log2(900 / 440))
    saw = dict(dark, oscAPos=50, filterCutoff=69 + 12 * np.log2(300 / 440))
    chord = [on(0.02 + 0.03 * i, 40 + i) for i in range(16)]
    a, mono, leg = [on(0.02, 45)], dict(voiceMode=1), dict(voiceMode=2)
    lfo = dict(lfo1Shape=4, lfo1Sync=0, lfo1Hz=1.0, mod1Source=1, mod1Dest=toDest("Cutoff"), mod1Amount=20)
    table = {
        "calma": (sine, a, []),
        "soltar": (dict(sine, env1Release=10), a + [off(1.0, 45)], []),
        "roba_voz": (dict(sine, oscALevel=-12), chord + [on(1.0, 60)], []),
        "roba_cuatro": (dict(sine, oscALevel=-12, polyphony=4), chord[:4] + [on(1.0, 60)], []),
        "mono_solapada": (dict(sine, **mono), a + [on(1.0, 52)], []),
        "mono_vuelve": (dict(sine, **mono), a + [on(0.5, 52), off(1.0, 52)], []),
        "mono_glide": (dict(sine, **mono, glide=60), a + [on(1.0, 57)], []),
        "legato_solapada": (dict(sine, **leg), a + [on(1.0, 52)], []),
        "legato_glide": (dict(sine, **leg, glide=60), a + [on(1.0, 57)], []),
        "poly_repetida": (sine, a + [off(0.95, 45), on(1.0, 45)], []),
        "todo_fuera": (sine, a + [[1.0, 0xb0, 120, 0]], []),
        "todo_fuera_y_nota": (dict(sine, oscALevel=-12), chord + [[0.9995, 0xb0, 120, 0], on(1.0, 60)], []),       # las 16 apagándose y llega otra
        "cambia_tabla": (sine, a, [[1.0, "tableA", 5]]),
        "enciende_B": (dict(sine, oscBPos=0), a, [[1.0, "oscBOn", 1]]),
        "apaga_A": (sine, a, [[1.0, "oscAOn", 0]]),
        "enciende_sub": (sine, a, [[1.0, "subOn", 1]]),
        "enciende_filtro": (dict(dark, filterOn=0), a, [[1.0, "filterOn", 1]]),
        "cambia_modelo": (dark, a, [[1.0, "filterModel", 5]]),
        "cambia_a_bp": (dark, a, [[1.0, "filterModel", 2]]),
        "sube_drive": (dark, a, [[1.0, "filterDrive", 30]]),
        "mueve_corte": (saw, a, [[1.0, "filterCutoff", 69 + 12 * np.log2(120 / 440)]]),
        "mueve_pos": (sine, a, [[1.0, "oscAPos", 30]]),
        "mueve_nivel": (sine, a, [[1.0, "oscALevel", -30]]),
        "mueve_volumen": (sine, a, [[1.0, "volume", -40]]),
        "mueve_pan": (sine, a, [[1.0, "oscAPan", -100]]),
        "mueve_afinacion": (sine, a, [[1.0, "oscASemi", 12]]),
        "ataque_en_marcha": (sine, a, [[1.0, "env1Attack", 3000]]),
        "sustain": (sine, a, [[1.0, "env1Sustain", 20]]),
        "quita_ruta": (dict(dark, **dict(lfo, lfo1Hz=0.01, macro1=50, mod1Source=13)), a, [[1.0, "mod1On", 0]]),
        "pone_ruta": (dict(dark, **dict(lfo, lfo1Hz=0.01, macro1=50, mod1Source=13, mod1On=0)), a, [[1.0, "mod1On", 1]]),
        "rueda": (sine, a + [[1.0, 0xe0, 127, 127]], []),
        "pedal": (sine, a + [[0.5, 0xb0, 64, 127], off(0.6, 45), [1.0, 0xb0, 64, 0]], []),
        "sync_encendido": (dict(dark, **dict(lfo, lfo1Shape=0)), a, [[1.0, "lfo1Sync", 1]]),
    }
    jobs = [dict(name=k, seconds=1.6, set=s, midi=m, moves=v) for k, (s, m, v) in table.items()]
    _, wav = p.run("clics", jobs)
    worst = -200
    for j in jobs:
        x = wav(j["name"])
        peak, calm = max(burst(x[:, 0], SR, 1.0), burst(x[:, 1], SR, 1.0))
        if j["name"] == "cambia_tabla":
            # La tabla nueva trae sus propios agudos: el cambio no puede sonar más que ella cuando ya está puesta
            after = max(burst(x[:, c], SR, 1.3)[0] for c in (0, 1))
            print(f"  {j['name']:18s} {peak:7.1f} dBFS (la tabla nueva, ya puesta {after:.1f})" + check(peak < after + 3, f"clic al cambiar de tabla: {peak - after:.1f} dB por encima"))
            continue
        worst = max(worst, peak)
        print(f"  {j['name']:18s} {peak:7.1f} dBFS (antes {calm:7.1f})" + check(peak < -80, f"clic en {j['name']}: {peak:.1f} dBFS"))
    print(f"  el peor {worst:.1f} dBFS")


def toDest(name):
    o = ["Position", "Tune", "Fine", "Level", "Pan"]
    names = ["Off", "Pitch"] + [f"{c} {w}" for w in o for c in "ABC"] + ["Sub Level", "Cutoff", "Resonance", "Drive", "Filter Env", "Filter Mix"]
    names += [f"ENV {e} {w}" for e in range(1, 5) for w in ("Attack", "Decay", "Sustain", "Release")] + [f"LFO {l} Rate" for l in range(1, 9)] + ["Volume"]
    names += [f"{c} {w}" for w in LATER for c in "ABC"] + ["Drift"]
    return names.index(name)


LATER = ("Mod Amount", "Warp", "Fold", "Detune", "Width", "Grain Size", "Density", "Spray", "Grain Pitch", "Tilt", "Odd/Even", "Focus", "Stretch")


def level(p):
    """Nivel de serie, continua, simetría y repetibilidad con cualquier tamaño de bloque."""
    notes = [on(0.05, 36, 100), off(0.8, 36), on(0.9, 48, 100), on(0.95, 55, 80), on(1.0, 60, 60), off(1.8, 48), off(1.8, 55), off(1.9, 60)]
    busy = dict(oscAPos=40, oscBOn=1, oscBSemi=7, oscBPos=60, oscBPan=-50, subOn=1, filterCutoff=70, filterRes=60, filterDrive=12, filterEnv=30, env2Decay=400,
                lfo1Sync=0, lfo1Hz=3, mod1Source=1, mod1Dest=toDest("A Position"), mod1Amount=30, lfo2Shape=6, lfo2Trigger=1, mod2Source=2, mod2Dest=toDest("Cutoff"), mod2Amount=15,
                mod3Source=27, mod3Dest=toDest("A Pan"), mod3Amount=60, glide=40,
                lfo3Trigger=1, lfo3Sync=0, lfo3Hz=5, mod4Source=3, mod4Dest=toDest("B Position"), mod4Amount=25, macro1=50, mod5Source=13, mod5Dest=toDest("LFO 3 Rate"), mod5Amount=40,
                mod6Source=21, mod6Dest=toDest("LFO 3 Rate"), mod6Amount=-20)
    jobs = [dict(name=f"b{b}", seconds=2.5, block=b, set=busy, midi=notes, playing=1) for b in (128, 1, 7, 64, 441, 512, 2048)]
    jobs.append(dict(name="otra", seconds=2.5, block=128, set=busy, midi=notes, playing=1))
    jobs.append(dict(name="init", seconds=2.2, set=dict(oscAPos=50), midi=[on(0.05, 48, 100)]))
    jobs.append(dict(name="hq", seconds=2.2, over=4, set=dict(oscAPos=50), midi=[on(0.05, 48, 100)]))
    jobs.append(dict(name="init16", seconds=2.2, set=dict(oscAPos=50), midi=[on(0.05, 40 + 3 * i, 127) for i in range(16)]))
    for t in range(TABLES): jobs.append(dict(name=f"dc{t}", seconds=2.5, set=dict(BARE, tableA=t, oscAPos=60, filterOn=1, filterDrive=24, volume=-12), midi=[on(0.0, 36)]))
    _, wav = p.run("nivel", jobs)
    ref = wav("b128")
    for name in ("otra", "b1", "b7", "b64", "b441", "b512", "b2048"):
        d = float(db(np.abs(wav(name) - ref).max()))
        print(f"  {name}: diferencia con bloque 128 {d:.1f} dBFS" + check(d < -120, f"el sonido depende del bloque: {name}, {d:.1f} dBFS"))
    for name in ("init", "hq", "init16"):
        x = wav(name)
        print(f"  {name}: {lufs(x[SR // 5:int(2.1 * SR)], SR):.1f} LUFS, pico {db(np.abs(x).max()):.1f} dBFS")
    # Demasiado alto: el techo baja el volumen, no deforma la onda. Cuatro notas en seno a +12 dB, y lo que no es de las notas
    jobs = [dict(name=f"techo{n}", seconds=1.6, set=dict(BARE, tableA=0, oscAPos=0, volume=12), midi=[on(0.05, n + i) for i in range(0, 48, 12)]) for n in (28, 40, 52)]
    _, hot = p.run("techo", jobs)
    for n in (28, 40, 52):
        x = hot(f"techo{n}")[int(0.5 * SR):int(0.5 * SR) + 32768, 0]
        m, at = spectrum(x) ** 2, np.arange(16385) * SR / 32768
        own = np.zeros(len(m), dtype=bool)
        for i in range(0, 48, 12): own |= np.abs(at - hz(n + i)) < 12
        dirt = float(db(np.sqrt(m[~own & (at > 20)].sum() / m[own].sum())))
        top = np.abs(hot(f"techo{n}")).max()
        print(f"  techo, desde la nota {n}: pico {db(top):.1f} dBFS, distorsión {dirt:.0f} dB" + check(top <= 1.0 and dirt < -40, f"el techo deforma la onda: {dirt:.0f} dB desde la nota {n}"))
    # Las tablas dibujadas y las hechas por armónicos coinciden donde son la misma onda: la cuadrada
    jobs = [dict(name="pwm", seconds=1, set=dict(BARE, tableA=1, oscAPos=0), midi=[on(0, 48)]), dict(name="basic", seconds=1, set=dict(BARE, tableA=0, oscAPos=75), midi=[on(0, 48)])]
    _, square = p.run("formas", jobs)
    for name in ("pwm", "basic"):
        m = spectrum(square(name)[SR // 5:SR // 5 + 32768, 0])
        lines = np.array([np.sqrt(np.sum(m[int(h * hz(48) * 32768 / SR) - 9:int(h * hz(48) * 32768 / SR) + 11] ** 2)) for h in range(1, 60)])
        error = max(abs(float(db(lines[h - 1] / lines[0] * h))) for h in range(3, 60, 2))
        print(f"  cuadrada de {name}: armónicos a {error:.2f} dB de los suyos, pares a {db(lines[1::2].max() / lines[0]):.0f} dB" + check(error < 0.1 and db(lines[1::2].max() / lines[0]) < -80, f"la cuadrada de {name} no es una cuadrada"))
    dc = [float(db(wav(f"dc{t}")[int(1.0 * SR):int(1.0 * SR) + int(round(65 * 1.0) * SR / hz(36)), 0].mean())) for t in range(TABLES)]
    print(f"  continua: la peor {max(dc):.1f} dBFS" + check(max(dc) < -60, f"continua: {max(dc):.1f} dBFS"))


def rested(p):
    """El techo no se acuerda de lo de antes: tras un silencio, una nota floja suena igual que la primera."""
    loud, soft = [on(0.05 + 0.001 * i, 36 + 3 * i) for i in range(16)] + [off(0.6, 36 + 3 * i) for i in range(16)], [on(1.0, 60, 40)]
    s = dict(BARE, velocity=100, oscAPos=0, volume=12, env1Release=1)
    _, wav = p.run("descanso", [dict(name="solo", seconds=1.5, set=s, midi=soft), dict(name="tras", seconds=1.5, set=s, midi=loud + soft)])
    a, b = (np.abs(wav(n)[int(1.0 * SR):int(1.05 * SR)]).max() for n in ("solo", "tras"))
    print(f"  tras un silencio, la nota suena a {db(b / a):+.2f} dB de como suena sola" + check(abs(db(b / a)) < 0.05, f"el techo se acuerda de lo de antes: {db(b / a):+.2f} dB"))


def everything(p):
    """Nada de adorno: cada mando, cada origen y cada destino de la matriz cambian el sonido."""
    notes = [on(0.05, 48, 100), [0.1, 0xb0, 1, 90], [0.1, 0xb0, 74, 70], [0.1, 0xd0, 80, 0], on(0.3, 55, 60), [0.4, 0xe0, 0, 90], off(0.6, 48), off(0.8, 55), on(0.85, 60, 100), off(1.1, 60)]
    base = dict(velocity=50, glide=0, oscAPos=30, oscBOn=1, oscCOn=1, oscBPos=60, oscCPos=45, tableB=3, tableC=8, oscBSemi=7, oscCSemi=12, oscBPan=-40, oscCPan=40, oscARoute=0, subOn=1, subRoute=0,
                filterModel=0, filterCutoff=78, filterRes=30, filterDrive=8, filterKey=30, filterEnv=24, filterMix=90, volume=-12)
    for e in range(1, 5): base.update({f"env{e}Attack": 30, f"env{e}Decay": 150, f"env{e}Sustain": 50, f"env{e}Release": 120, f"env{e}CurveA": 20, f"env{e}CurveD": 30, f"env{e}CurveR": 30})
    for l in range(1, 9): base.update({f"lfo{l}Shape": l % 5, f"lfo{l}Sync": 1, f"lfo{l}Beats": 12, f"lfo{l}Hz": 3})
    links = [("LFO %d" % l, d) for l, d in zip(range(1, 9), ("A Position", "Cutoff", "B Position", "C Position", "A Pan", "B Pan", "C Pan", "Drive"))] + [("ENV 3", "B Level"), ("ENV 4", "C Level")]
    source = lambda name: (["Off"] + [f"LFO {i}" for i in range(1, 9)] + [f"ENV {i}" for i in range(1, 5)] + [f"Macro {i}" for i in range(1, 9)] + ["Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random"]).index(name)
    for i, (s, d) in enumerate(links, 1): base.update({f"mod{i}Source": source(s), f"mod{i}Dest": toDest(d), f"mod{i}Amount": 25})
    plain = {k: v for k, v in base.items() if not k.startswith("mod")}

    jobs, pairs = [], []
    def compare(name, one, other, midi=notes):
        for tag, s in (("a", one), ("b", other)): jobs.append(dict(name=f"{len(pairs)}{tag}", seconds=1.3, set=s, midi=midi))
        pairs.append(name)
    for ident, lo, hi, choices in parameters():
        if ident.startswith(("mod", "macro")): continue
        s = dict(base)
        if ident.endswith("Hz"): s[ident[:4] + "Sync"] = 0
        if ident == "glide": s.update(voiceMode=2)
        now = s.get(ident, dict(oscAOn=1, filterOn=1, polyphony=16, subOctave=1, filterMix=100).get(ident, 0))
        new = (0 if now else 1) if choices and hi == 1 else ((now + 1) % (hi + 1) if choices else (lo + 0.25 * (hi - lo) if now > (lo + hi) / 2 else hi - 0.3 * (hi - lo)))
        if ident == "polyphony": new = 1
        if ident.startswith("table"): new = 14
        compare(ident, s, {**s, ident: new})
    for d in range(1, toDest("Volume") + 1):
        for free in ((0, 1) if toDest("LFO 1 Rate") <= d <= toDest("LFO 8 Rate") else (0,)):
            s = dict(base, mod16Source=source("Macro 1"), mod16Dest=d, macro1=100)
            if toDest("LFO 1 Rate") <= d <= toDest("LFO 8 Rate"): s.update({f"lfo{d - toDest('LFO 1 Rate') + 1}Sync": 0, f"lfo{d - toDest('LFO 1 Rate') + 1}Trigger": free})
            compare(f"destino {d}{' con el LFO libre' if free else ''}", s, dict(s, mod16Amount=20 if d != toDest("Pitch") else 5))
    for i in range(1, 28):
        s = dict(plain, mod1Source=i, mod1Dest=toDest("Cutoff"), **{f"macro{m}": 60 for m in range(1, 9)})
        compare(f"origen {i}", s, dict(s, mod1Amount=30))
    for r in range(1, 17):
        s = {**plain, f"mod{r}Source": source("LFO 1"), f"mod{r}Dest": toDest("Cutoff"), f"mod{r}Amount": 40}
        compare(f"ruta {r}, su interruptor", s, {**s, f"mod{r}On": 0})
    _, wav = p.run("mandos", jobs)
    dead, least = [], (0, "")
    for i, name in enumerate(pairs):
        a, b = wav(f"{i}a"), wav(f"{i}b")
        change = float(db(np.sqrt(np.mean((a - b) ** 2)) / np.sqrt(np.mean(a ** 2))))
        if change < -60: dead.append(f"{name} ({change:.0f} dB)")
        else: least = min(least, (change, name))
    print(f"  {len(pairs)} cosas que se mueven, {len(dead)} no cambian nada; la que menos cambia, {least[1]} ({least[0]:.0f} dB)" + check(not dead, "no cambian el sonido: " + ", ".join(dead)))


def fuzz(p, cases=400):
    """Todo al azar: sin NaN, sin notas mudas y sin pasar de 0 dBFS."""
    rng = np.random.default_rng(20261229)
    specs = parameters()
    jobs = []
    for i in range(cases):
        s = {}
        for ident, lo, hi, choices in specs:
            if rng.random() < 0.4: continue
            s[ident] = int(rng.integers(0, hi + 1)) if choices else float(lo + (hi - lo) * (rng.random() if rng.random() < 0.8 else rng.integers(0, 2)))
        s.update(oscAOn=1, oscALevel=0, volume=0, env1Attack=5, env1Sustain=80, velocity=30, filterMix=80, filterOn=int(rng.integers(0, 2)))
        wild = i % 4 == 3               # uno de cada cuatro, también con la afinación al azar: puede acabar por encima de lo que se oye
        if not wild:
            s.update(transpose=float(rng.integers(-12, 13)), oscASemi=float(rng.integers(-12, 13)), bendRange=2)
            for r in range(1, 17):
                if s.get(f"mod{r}Dest", 0) in (toDest("Pitch"), toDest("A Tune")): s[f"mod{r}Amount"] = float(rng.uniform(-10, 10))
        for r in range(1, 17):          # nada que apague la nota a propósito
            if s.get(f"mod{r}Dest", 0) in (toDest("A Level"), toDest("Volume"), toDest("ENV 1 Sustain"), toDest("ENV 1 Attack"), toDest("Filter Mix")): s[f"mod{r}On"] = 0
        a, b = 36 + i % 48, 40 + i % 40
        moves = [[float(rng.random() * 0.9), specs[k][0], float(specs[k][1] + (specs[k][2] - specs[k][1]) * rng.random()) if not specs[k][3] else int(rng.integers(0, specs[k][2] + 1))]
                 for k in rng.integers(0, len(specs), 12) if not specs[k][0].startswith(("oscA", "env1", "volume", "filterMix", "filterOn", "mod", "transpose", "bendRange"))]
        jobs.append(dict(name=f"azar{i:03d}", rate=[44100, 48000, 96000][i % 3], over=[2, 2, 2, 4][i % 4], block=[128, 33, 512][i % 3], seconds=1.4, set=s, moves=sorted(moves), playing=i % 2,
                         midi=[on(0.02, a), [0.2, 0xe0, int(rng.integers(0, 128)), int(rng.integers(0, 128))], [0.25, 0xb0, 1, int(rng.integers(0, 128))], [0.25, 0xd0, int(rng.integers(0, 128)), 0], on(0.3, b), off(1.0, a), off(1.0, b)]))
    _, wav = p.run("azar", jobs)
    bad, mute, peaks = [], [], []
    for j in jobs:
        x, sr = wav(j["name"]), j["rate"]
        peaks.append(float(np.abs(x).max()))
        if not np.isfinite(x).all(): bad.append(j["name"])
        elif int(j["name"][4:]) % 4 != 3 and np.abs(x[int(0.5 * sr):int(0.95 * sr)]).max() < 1e-5: mute.append(j["name"])
    print(f"  {cases} casos: {len(bad)} con NaN, {len(mute)} mudos {mute[:6]}, pico máximo {max(peaks):.3f}" + check(not bad and max(peaks) <= 1.0 and not mute, f"al azar: {bad[:5]} NaN, {mute[:5]} mudos, pico {max(peaks):.3f}"))


def parameters():
    """De Source/Engine/Origin2/OriginParams.cpp no se puede leer sin compilar: los ids se arman igual aquí y el motor avisa si alguno no existe."""
    out = [("volume", -60, 12, 0), ("velocity", 0, 100, 0), ("voiceMode", 0, 2, 1), ("polyphony", 1, 16, 0), ("glide", 0, 5000, 0), ("bendRange", 0, 48, 0), ("transpose", -48, 48, 0), ("masterTune", -100, 100, 0)]
    out += [(f"macro{m}", 0, 100, 0) for m in range(1, 9)]
    for o in "ABC":
        i = "osc" + o
        out += [(i + "On", 0, 1, 1), ("table" + o, 0, TABLES - 1, 1), (i + "Pos", 0, 100, 0), (i + "Semi", -48, 48, 0), (i + "Fine", -100, 100, 0), (i + "Level", -60, 6, 0), (i + "Pan", -100, 100, 0), (i + "Phase", 0, 360, 0), (i + "Rand", 0, 100, 0), (i + "Route", 0, 1, 1)]
        out += [(i + "Engine", 0, 2, 1), (i + "Solo", 0, 1, 1), (i + "Unison", 1, 16, 0), (i + "Detune", 0, 100, 0), (i + "Width", 0, 100, 0), (i + "ModType", 0, 5, 1), (i + "ModFrom", 0, 3, 1), (i + "ModAmt", 0, 100, 0),
                (i + "Warp", 0, 3, 1), (i + "WarpAmt", -100, 100, 0), (i + "Fold", 0, 100, 0),
                ("texture" + o, 0, TEXTURES - 1, 1), (i + "GrainSize", 5, 1000, 0), (i + "Density", 0.5, 200, 0), (i + "Jitter", 0, 100, 0), (i + "Spray", 0, 2000, 0), (i + "GrainPitch", 0, 24, 0), (i + "GrainShape", 0, 100, 0),
                (i + "Freeze", 0, 1, 1), (i + "Seed", 0, 999, 0),
                (i + "Partials", 1, 128, 0), (i + "Tilt", -24, 6, 0), (i + "OddEven", -100, 100, 0), (i + "Focus", 0, 100, 0), (i + "Stretch", -50, 100, 0)]
    out += [("subOn", 0, 1, 1), ("subLevel", -60, 6, 0), ("subOctave", 0, 2, 1), ("subRoute", 0, 1, 1), ("subPhase", 0, 360, 0), ("subSolo", 0, 1, 1), ("drift", 0, 100, 0), ("variance", 0, 100, 0)]
    out += [("filterOn", 0, 1, 1), ("filterModel", 0, 9, 1), ("filterCutoff", 15.48682, 135.076233, 0), ("filterRes", 0, 100, 0), ("filterDrive", 0, 36, 0), ("filterKey", -100, 100, 0), ("filterEnv", -96, 96, 0), ("filterMix", 0, 100, 0)]
    for e in range(1, 5):
        out += [(f"env{e}Attack", 0, 20000, 0), (f"env{e}Decay", 1, 20000, 0), (f"env{e}Sustain", 0, 100, 0), (f"env{e}Release", 1, 20000, 0), (f"env{e}CurveA", -100, 100, 0), (f"env{e}CurveD", -100, 100, 0), (f"env{e}CurveR", -100, 100, 0)]
    for l in range(1, 9):
        out += [(f"lfo{l}Shape", 0, 6, 1), (f"lfo{l}Sync", 0, 1, 1), (f"lfo{l}Hz", 0.01, 40, 0), (f"lfo{l}Beats", 0, 19, 1), (f"lfo{l}Phase", 0, 360, 0), (f"lfo{l}Trigger", 0, 1, 1), (f"lfo{l}Polarity", 0, 1, 1)]
    for r in range(1, 17):
        out += [(f"mod{r}On", 0, 1, 1), (f"mod{r}Source", 0, 27, 1), (f"mod{r}Dest", 0, toDest("Drift"), 1), (f"mod{r}Amount", -100, 100, 0)]
    return out


def cpu(p, passes=3):
    """Coste a 48 kHz y bloques de 128, en porcentaje de un núcleo."""
    three = dict(oscBOn=1, oscCOn=1, oscBPos=40, oscCPos=60, subOn=1)
    jobs = []
    def add(name, voices, **s):
        over = s.pop("over", 2)
        jobs.append(dict(name=name, timing=1, seconds=4, warm=0.8, block=128, over=over, set=dict(oscALevel=-12, oscBLevel=-12, oscCLevel=-12, **s), midi=[on(0.01 + 0.002 * i, 40 + 2 * i) for i in range(voices)]))
    add("reposo", 0)
    for v in (1, 4, 8, 16): add(f"tres_{v}", v, **three)
    add("uno_8", 8)
    add("svf_8", 8, filterModel=5, **three)
    add("matriz_8", 8, **three, **{f"mod{r}Source": 1 + r % 12 for r in range(1, 17)}, **{f"mod{r}Dest": 2 + r for r in range(1, 17)}, **{f"mod{r}Amount": 10 for r in range(1, 17)})
    add("hq_8", 8, over=4, **three)
    runs = [p.run("cpu", jobs)[0] for _ in range(passes)]
    for j in jobs:
        v = {k: min(r[j["name"]][k] for r in runs) / (128 / SR) * 100 for k in ("mean", "median", "p99")}
        print(f"  {j['name']:10s} media {v['mean']:5.2f} % · mediana {v['median']:5.2f} % · p99 {v['p99']:5.2f} %")


GROUPS = dict(afinacion=pitch, nivel=level, descanso=rested, filtros=filters, clics=clicks, mandos=everything, azar=fuzz, aliasing=alias, cpu=cpu)

if __name__ == "__main__":
    args = sys.argv[1:]
    if len(args) < 2 or any(a not in GROUPS for a in args[2:]): sys.exit(__doc__ + "\nGrupos: " + ", ".join(GROUPS))
    motor = Motor(args[0], args[1])
    for g in args[2:] or GROUPS: GROUPS[g](motor)
    for t in problems: print("NO LLEGA:", t)
    print("== MOTOR DE ORIGIN 2 BIEN ==" if not problems else f"== {len(problems)} COSAS POR DEBAJO DE LO PEDIDO ==")
    sys.exit(1 if problems else 0)
