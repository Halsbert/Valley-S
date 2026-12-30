#!/usr/bin/env python3
"""Mide el motor de ORIGIN y lo compara con los límites de docs/ORIGIN_2.md, §7. Acaba en `== MOTOR DE ORIGIN BIEN ==` o sale con 1.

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
        # Cada trabajo es un archivo, y en Windows el motor suelto no los abre con acentos: esos llevan un número
        alias = {j["name"]: j["name"] if j["name"].isascii() else f"trabajo{i}" for i, j in enumerate(jobs)}
        rows, wav = self.play(group, [dict(j, name=alias[j["name"]], type=j.get("type", "valleyOrigin2")) for j in jobs], **extra)
        return {name: rows[other] for name, other in alias.items()}, lambda name: wav(alias[name])

    def play(self, group, jobs, **extra):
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
    """Aliasing de todas las tablas (menos de −70 dB) y de los filtros con el Drive a fondo, hasta C8 (menos de −55)."""
    jobs = []
    notes = (36, 60, 72, 84, 96, 103)
    for sr in (44100, 48000):
        for t in range(TABLES):
            for n in notes:
                for pos in (0, 50, 100):
                    jobs.append(dict(name=f"t{t}_{pos}_{n}_{sr}", rate=sr, seconds=1.9, set=dict(BARE, tableA=t, oscAPos=pos), midi=[on(0.02, n)]))
    top = (*notes, 108)             # hasta C8
    for model in (0, 1, 2, 3, 4, 5, 7):
        for drive in (0, 12, 36):
            for n in top:
                # Paso bajo abierto del todo (el peor caso); el paso banda, dos octavas por encima de la nota; el paso alto, por debajo
                cut = 135.076 if model not in (2, 3, 7) else (n + 24 if model == 2 else n - 12)
                jobs.append(dict(name=f"f{model}_{drive}_{n}", rate=SR, seconds=1.9, set=dict(BARE, filterOn=1, filterModel=model, filterDrive=drive, filterCutoff=cut, oscAPos=50, volume=-12), midi=[on(0.02, n)]))
    # Con resonancia, los dos en serie y con todo lo que satura a fondo a la vez
    cut = lambda f: 69 + 12 * np.log2(f / 440)
    hard = {"ladder a 2 kHz, Res 80": dict(filterOn=1, filterCutoff=cut(2000), filterRes=80), "ladder a 6 kHz, Res 95": dict(filterOn=1, filterCutoff=cut(6000), filterRes=95),
            "dos ladder en serie": dict(filterOn=1, filter2On=1, filter2Model=0), "los dos y la saturación": dict(filterOn=1, filter2On=1, satOn=1, satTone=135.076, satProtect=15.48682)}
    for i, (_, extra) in enumerate(hard.items()):
        for drive in (12, 36):
            for n in top:
                jobs.append(dict(name=f"h{i}_{drive}_{n}", rate=SR, seconds=1.9, set=dict(BARE, oscAPos=50, filterDrive=drive, volume=-12, **extra, **({"filter2Drive": drive} if "filter2On" in extra else {}), **({"satDrive": drive} if "satOn" in extra else {})), midi=[on(0.02, n)]))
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
    for model in (0, 1, 2, 3, 4, 5, 7):
        got = {d: [out[f"f{model}_{d}_{n}"] for n in top] for d in (0, 12, 36)}
        print(f"  {FILTERS[model]:12s} " + " · ".join(f"Drive {d}: " + " ".join(f"{x:.0f}" for x in v) for d, v in got.items()) + " dB" + check(max(max(v) for v in got.values()) < -55, f"aliasing de {FILTERS[model]} con Drive: {max(max(v) for v in got.values()):.0f} dB"))
    for i, k in enumerate(hard):
        got = {d: [out[f"h{i}_{d}_{n}"] for n in top] for d in (12, 36)}
        print(f"  {k}: " + " · ".join(f"Drive {d}: " + " ".join(f"{x:.0f}" for x in v) for d, v in got.items()) + " dB" + check(max(max(v) for v in got.values()) < -55, f"aliasing de {k}: {max(max(v) for v in got.values()):.0f} dB"))
    return out


FILTERS = ["Ladder LP24", "Ladder LP12", "Ladder BP12", "Ladder HP24", "SVF LP12", "SVF LP24", "SVF BP12", "SVF HP12", "SVF HP24", "SVF Notch"]


def transfer(model, ratio):
    """Lo que tiene que dar cada filtro sin resonancia, de su fórmula analógica (ratio: frecuencia entre corte)."""
    s = 1j * np.asarray(ratio, dtype=float)
    pole, two = 1 / (1 + s), lambda k: 1 / (s * s + k * s + 1)
    h = [pole ** 4, pole ** 2, 2 * (pole - pole ** 2), (s * pole) ** 4, two(2 ** 0.5), two(1.84776) * two(0.76537), s * two(2 ** 0.5) * 2 ** 0.5,
         s * s * two(2 ** 0.5), s ** 4 * two(1.84776) * two(0.76537), (s * s + 1) * two(2 ** 0.5)][model]
    return h


def ideal(model, ratio):
    """En dB."""
    return 20 * np.log10(np.abs(transfer(model, ratio)) + 1e-9)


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
    lfo = dict(lfo1Shape=4, lfo1Sync=0, lfo1Hz=1.0, mod1Source=1, mod1Dest=toDest("Filter 1 Cutoff"), mod1Amount=20)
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
    # Lo de la fase 2: cambiar de motor, de modulación, de Warp o de unison con la nota puesta
    two, one = dict(sine, oscBPos=0, oscBLevel=-60, oscBOn=1), dict(sine, oscAEngine=2, oscAPartials=1)
    cloud = dict(sine, oscAEngine=1, filterOn=1, filterCutoff=69 + 12 * np.log2(400 / 440), oscAGrainSize=200)
    change = lambda s, ident, value: (s, a, [[1.0, ident, value]])
    table.update({
        "tabla_a_armonico": change(dict(one, oscAEngine=0), "oscAEngine", 2), "armonico_a_tabla": change(one, "oscAEngine", 0), "tabla_a_granos": change(dict(cloud, oscAEngine=0), "oscAEngine", 1), "granos_a_tabla": change(cloud, "oscAEngine", 0),
        "enciende_PM": change(dict(two, oscAModAmt=20), "oscAModType", 1), "apaga_PM": change(dict(two, oscAModAmt=20, oscAModType=1), "oscAModType", 0), "PM_a_FM": change(dict(two, oscAModAmt=20, oscAModType=1), "oscAModType", 2),
        "mueve_PM": change(dict(two, oscAModAmt=5, oscAModType=1), "oscAModAmt", 30), "mueve_FM": change(dict(two, oscAModAmt=5, oscAModType=2), "oscAModAmt", 30), "enciende_AM": change(dict(two, oscAModAmt=100), "oscAModType", 3),
        "enciende_Ring": change(dict(two, oscAModAmt=100), "oscAModType", 4), "mueve_Ring": change(dict(two, oscAModAmt=0, oscAModType=4), "oscAModAmt", 100), "enciende_Sync": change(dict(two, oscAModFrom=0, oscAModAmt=0), "oscAModType", 5),
        "otro_modulador": change(dict(two, oscAModAmt=20, oscAModType=1), "oscAModFrom", 3), "cierra_el_circulo": change(dict(two, oscAModAmt=20, oscAModType=1, oscBModFrom=0, oscBModAmt=20), "oscBModType", 1),
        "abre_el_circulo": change(dict(two, oscAModAmt=20, oscAModType=1, oscBModFrom=0, oscBModAmt=20, oscBModType=1), "oscBModType", 0), "circulo_con_Fold": change(dict(two, oscAModAmt=15, oscAModType=1, oscBModFrom=0, oscBModAmt=10, oscBFold=12), "oscBModType", 1),
        "circulo_de_Ring": change(dict(two, oscAModAmt=60, oscAModType=4, oscBModFrom=0, oscBModAmt=60), "oscBModType", 4), "circulo_de_tres": change(dict(two, oscCOn=1, oscCPos=0, oscCLevel=-60, oscAModAmt=20, oscAModType=1, oscBModFrom=2, oscBModAmt=20, oscBModType=1, oscCModFrom=0, oscCModAmt=20), "oscCModType", 1),
        "enciende_modulador": change(dict(two, oscBOn=0, oscAModAmt=20, oscAModType=1), "oscBOn", 1), "enciende_Bend": change(dict(sine, oscAWarpAmt=20), "oscAWarp", 1), "mueve_Bend": change(dict(sine, oscAWarp=1, oscAWarpAmt=0), "oscAWarpAmt", 40),
        "mueve_Asym": change(dict(sine, oscAWarp=2, oscAWarpAmt=-20), "oscAWarpAmt", 40), "enciende_Fold": change(dict(sine, oscAFold=0), "oscAFold", 15), "apaga_Fold": change(dict(sine, oscAFold=15), "oscAFold", 0), "Fold_a_fondo": change(dict(sine, oscAFold=0), "oscAFold", 40),
        "unison_1_7": change(dict(sine, oscADetune=10), "oscAUnison", 7), "unison_7_1": change(dict(sine, oscADetune=10, oscAUnison=7), "oscAUnison", 1), "unison_7_16": change(dict(sine, oscADetune=10, oscAUnison=7), "oscAUnison", 16),
        "mueve_Detune": change(dict(sine, oscADetune=0, oscAUnison=7), "oscADetune", 30), "mueve_Width": change(dict(sine, oscADetune=10, oscAUnison=7, oscAWidth=0), "oscAWidth", 100),
        "parciales_1_4": change(one, "oscAPartials", 4), "parciales_8_2": change(dict(one, oscAPartials=8, oscATilt=-24), "oscAPartials", 2), "mueve_Tilt": change(dict(one, oscAPartials=8, oscATilt=-24), "oscATilt", -12),
        "mueve_Stretch": change(dict(one, oscAPartials=4, oscATilt=-12), "oscAStretch", 30), "mueve_Focus": change(dict(one, oscAPartials=8, oscATilt=-24, oscAFocus=0, oscAPos=0), "oscAFocus", 50), "mueve_OddEven": change(dict(one, oscAPartials=8, oscATilt=-24), "oscAOddEven", 100),
        "parciales_en_marcha": (one, a, [[1.0 + i * 128 / SR, "oscAPartials", 1 + 3 * (i + 1) / 11] for i in range(11)]),      # Valley los mueve en 30 ms, a escalones
        "soltar_en_seco": (dict(sine, env1Attack=0, env1Release=10), a + [off(1.0, 45)], []),
        "solo": change(dict(sine, oscBOn=1, oscBPos=0), "oscBSolo", 1), "quita_solo": change(dict(sine, oscBOn=1, oscBPos=0, oscBSolo=1), "oscBSolo", 0), "solo_del_sub": change(dict(sine, subOn=1), "subSolo", 1), "fase_del_sub": change(dict(sine, subOn=1), "subPhase", 180),
        "enciende_Drift": change(sine, "drift", 100), "quita_Drift": change(dict(sine, drift=100), "drift", 0), "Variance": change(sine, "variance", 100),
        "granos": (cloud, a, []), "otra_textura": change(dict(cloud, textureA=1), "textureA", 0), "forma_del_grano": change(cloud, "oscAGrainShape", 0), "mueve_Size": change(cloud, "oscAGrainSize", 50), "mueve_Density": change(cloud, "oscADensity", 150),
        "suelta_Freeze": change(cloud, "oscAFreeze", 0), "granos_mueve_pos": change(cloud, "oscAPos", 90),
        "sin_sitio": (dict(sine, oscAUnison=16, oscALevel=-14, oscADetune=5), [on(0.02 + 0.02 * i, 40 + i) for i in range(16)] + [on(1.0, 60)], []),      # caben menos de 16: roba
        "no_caben": (dict(sine, oscALevel=-18, oscADetune=5), chord, [[1.0, "oscAUnison", 16]]),         # con 16 notas puestas se pide más de lo que cabe
    })
    # Lo de la fase 3: caminos, el segundo filtro, los modelos nuevos y la saturación
    cut = lambda f: 69 + 12 * np.log2(f / 440)
    pair, hot = dict(dark, filter2On=1, filter2Cutoff=cut(200)), dict(sine, satOn=1, satDrive=18)
    ringing = dict(sine, filterOn=1, filterModel=12, filterCutoff=60, filterKey=100, filterRes=60, filterMorph=60)
    table.update({
        "A_directo": change(dark, "oscARoute", 1), "A_al_filtro": change(dict(dark, oscARoute=1), "oscARoute", 0), "A_al_segundo": change(pair, "oscARoute", 2), "A_a_los_dos": change(dict(pair, filterLink=1), "oscARoute", 3),
        "sub_al_filtro": change(dict(dark, subOn=1), "subRoute", 0), "a_paralelo": change(pair, "filterLink", 1), "a_serie": change(dict(pair, filterLink=1), "filterLink", 0),
        "enciende_filtro_2": change(dict(pair, filter2On=0), "filter2On", 1), "apaga_filtro_2": change(pair, "filter2On", 0), "modelo_del_2": change(pair, "filter2Model", 0), "sube_Drive_del_2": change(pair, "filter2Drive", 30),
        "corte_del_2": change(pair, "filter2Cutoff", cut(60)), "mezcla_del_2": change(pair, "filter2Mix", 0), "resonancia_del_2": change(pair, "filter2Res", 80),
        "a_Morph": change(dark, "filterModel", 10), "mueve_Morph": change(dict(dark, filterModel=10), "filterMorph", 100), "a_Formant": change(dark, "filterModel", 11), "mueve_vocal": change(dict(sine, filterOn=1, filterModel=11, filterCutoff=cut(400)), "filterMorph", 100),
        "a_Comb": change(dict(ringing, filterModel=4), "filterModel", 12), "de_Comb": change(ringing, "filterModel", 4), "Comb_mas_a_menos": change(ringing, "filterModel", 13), "resonancia_del_Comb": change(ringing, "filterRes", 95),
        "tono_del_Comb": change(ringing, "filterMorph", 100), "Comb_apagado": change(ringing, "filterOn", 0), "Comb_encendido": change(dict(ringing, filterOn=0), "filterOn", 1),
        "enciende_saturacion": change(dict(hot, satOn=0), "satOn", 1), "apaga_saturacion": change(hot, "satOn", 0), "Warm_a_Soft": change(hot, "satType", 1), "Warm_a_Fold": change(hot, "satType", 2), "Fold_a_Soft": change(dict(hot, satType=2), "satType", 1),
        "sube_satDrive": change(dict(hot, satDrive=0), "satDrive", 36), "mueve_Bias": change(hot, "satBias", 100), "mueve_Tone": change(hot, "satTone", 70), "mueve_Protect": change(hot, "satProtect", 70), "mueve_Dynamics": change(hot, "satDyn", 100),
        "mueve_satMix": change(hot, "satMix", 0), "mueve_Output": change(hot, "satOut", -24), "quita_Auto": change(hot, "satAuto", 0), "Bias_del_todo": change(dict(hot, satDrive=36, satBias=-100), "satBias", 100),
        "saturando_soltar": (dict(hot, satDyn=100, env1Release=10), a + [off(1.0, 45)], []),
    })
    # Lo de la fase 4: encender, apagar, cambiar de sitio y mover cada efecto
    fx = lambda **k: dict(sine, **{"fx" + x: v for x, v in k.items()})
    ready = dict(Drive=fx(DriveAmount=18), Eq=fx(EqLowGain=9, EqMid1Gain=-9), Multi=fx(MultiDown=80), Chorus=fx(ChorusMix=60), Phaser=fx(PhaserMix=60, PhaserCenter=CUT(200)), Delay=fx(DelayMix=50, DelaySync=0, DelayTime=60), Reverb=fx(ReverbMix=50, ReverbDecay=600))
    every = {**sine, **{k: v for s in ready.values() for k, v in s.items()}, **{f"fx{k}On": 1 for k in FX}, "fxDelayMix": 15, "fxReverbMix": 15}
    for k, s in ready.items():
        table[f"enciende_{k}"] = change(s, f"fx{k}On", 1)
        table[f"apaga_{k}"] = change({**s, f"fx{k}On": 1}, f"fx{k}On", 0)
        table[f"{k}_al_camino_B"] = change({**every, "fxParallel": -6}, f"fxLane{FX.index(k) + 1}", 1)
    for ident, a_, b_ in (("DriveAmount", 0, 36), ("DriveType", 0, 3), ("DriveMix", 100, 0), ("DriveLow", CUT(20), CUT(800)), ("DriveOut", 0, -24), ("EqLowGain", -12, 12), ("EqMid1Hz", CUT(100), CUT(3000)), ("EqMid1Q", 1, 10), ("EqCut", CUT(20), CUT(400)), ("MultiMix", 0, 100),
                          ("MultiLowHz", CUT(60), CUT(500)), ("MultiLowGain", 0, -18), ("ChorusDelay", 3, 20), ("ChorusDepth", 0, 100), ("ChorusFeedback", 0, 80), ("PhaserStages", 0, 3), ("PhaserCenter", CUT(150), CUT(2000)), ("PhaserFeedback", 0, 80), ("DelayTime", 60, 200),
                          ("DelayMode", 0, 1), ("DelaySync", 0, 1), ("DelayFeedback", 20, 90), ("DelayMix", 0, 100), ("ReverbSize", 20, 80), ("ReverbDecay", 300, 6000), ("ReverbMix", 0, 100), ("ReverbPre", 0, 100), ("Mono", CUT(20), CUT(300))):
        owner = next((k for k in FX if ident.startswith(k)), "Chorus")
        table[f"mueve_{ident}"] = change({**ready[owner], f"fx{owner}On": 1, "fx" + ident: a_}, "fx" + ident, b_)
    table.update({
        "otro_orden": change(every, "fxSlot1", 6), "mueve_Parallel": change({**every, "fxLane3": 1, "fxParallel": -40}, "fxParallel", 0), "apaga_todo": (every, a, [[1.0, f"fx{k}On", 0] for k in FX]), "enciende_todo": ({**every, **{f"fx{k}On": 0 for k in FX}}, a, [[1.0, f"fx{k}On", 1] for k in FX]),
        "quita_Tails": (ready["Delay"] | {"fxDelayOn": 1}, a, [[0.99, "fxDelayOn", 0], [1.0, "fxTails", 0]]), "soltar_con_cola": ({**every, "env1Release": 10}, a + [off(1.0, 45)], []), "seq_a_corte": change(dict(dark, seqStep1=100, mod1Source=SEQ, mod1Dest=toDest("Filter 1 Cutoff"), mod1Amount=0), "mod1Amount", 20),
        "pasos": (dict(sine, seqBeats=16, **{f"seqStep{i}": (-1) ** i * 100 for i in range(1, 17)}, seqTrigger=0, mod1Source=SEQ, mod1Dest=toDest("A Level"), mod1Amount=10), [on(0.5, 45)], []),
        "Curve": change(dict(dark, macro1=50, mod1Source=13, mod1Dest=toDest("Filter 1 Cutoff"), mod1Amount=20), "mod1Curve", 100), "Via": change(dict(dark, macro1=50, mod1Source=13, mod1Dest=toDest("Filter 1 Cutoff"), mod1Amount=20), "mod1Via", 14),
    })
    # Cada cosa, en cuatro momentos: según por dónde pille a la onda, el mismo salto se nota más o menos
    moments = (0, 0.0017, 0.0039, 0.0061)
    late = lambda events, by: [[t + by if t > 0.9 else t, *rest] for t, *rest in events]
    jobs = [dict(name=f"{k}_{i}", seconds=1.6, set=s, midi=late(m, by), moves=late(v, by)) for k, (s, m, v) in table.items() for i, by in enumerate(moments)]
    _, wav = p.run("clics", jobs)
    worst = -200
    for k in table:
        x = [wav(f"{k}_{i}") for i in range(len(moments))]
        peak, calm = max(burst(y[:, c], SR, 1.0 + by) for y, by in zip(x, moments) for c in (0, 1))
        after = max(burst(y[:, c], SR, 1.3)[0] for y in x for c in (0, 1))
        if after > -83:
            # Lo nuevo trae sus propios agudos: el cambio no puede sonar más que ello cuando ya está puesto
            print(f"  {k:18s} {peak:7.1f} dBFS (lo nuevo, ya puesto, {after:.1f})" + check(peak < after + 3, f"clic en {k}: {peak - after:.1f} dB por encima de lo nuevo"))
            continue
        worst = max(worst, peak)
        print(f"  {k:18s} {peak:7.1f} dBFS (antes {calm:7.1f})" + check(peak < -80, f"clic en {k}: {peak:.1f} dBFS"))
    print(f"  el peor {worst:.1f} dBFS")


def apart(a, b, top=None, sr=SR):
    """Lo que se diferencian dos señales, en dB respecto a la primera. top: solo hasta esa frecuencia."""
    n = min(len(a), len(b))
    if top:
        low = signal.firwin(1001, top, fs=sr)
        a, b = (signal.fftconvolve(x[:n], low[:, None], "valid") for x in (a, b))
        n = len(a)
    return float(db(np.sqrt(np.mean((a[:n] - b[:n]) ** 2)) / (np.sqrt(np.mean(a[:n] ** 2)) + 1e-12)))


CUT = lambda f: 69 + 12 * np.log2(f / 440)


def routing(p):
    """Los dos filtros: en serie se multiplican, en paralelo se suman, cada fuente va por donde dice y nada se mueve de sitio al encender lo demás."""
    note, f0 = 36, hz(36)
    quiet = dict(BARE, oscAPos=50, oscALevel=-24, filterOn=1)                       # flojo: que no sature
    pairs = {"LP24 y HP12": (5, 1500, 7, 300), "LP12 y BP12": (4, 3000, 6, 900), "ladder LP24 y notch": (0, 4000, 9, 1000), "HP24 y ladder LP12": (8, 200, 1, 2500)}
    jobs = [dict(name="nada", seconds=2, set=dict(quiet, filterOn=0), midi=[on(0, note)])]
    for i, (a, fa, b, fb) in enumerate(pairs.values()):
        for link in (0, 1):
            s = dict(quiet, filterModel=a, filterCutoff=CUT(fa), filter2On=1, filter2Model=b, filter2Cutoff=CUT(fb), filterLink=link)
            for route, tag in ((3, "dos"), (0, "uno"), (2, "otro")): jobs.append(dict(name=f"p{i}_{link}_{tag}", seconds=2, set=dict(s, oscARoute=route), midi=[on(0, note)]))
    # Tres fuentes por tres sitios, juntas y cada una por su lado
    split = dict(BARE, volume=-20, filterOn=1, filterModel=5, filterCutoff=CUT(900), filter2On=1, filter2Model=7, filter2Cutoff=CUT(600), filter2Res=40, filterLink=1, oscARoute=0, oscBRoute=2, oscCRoute=1, oscAPos=50, oscBPos=60, oscCPos=0, oscBSemi=7, oscCSemi=12, subRoute=3)
    every = {"A": "oscAOn", "B": "oscBOn", "C": "oscCOn", "sub": "subOn"}
    for link in (0, 1):
        jobs.append(dict(name=f"todas{link}", seconds=1.5, set=dict(split, filterLink=link, **{k: 1 for k in every.values()}), midi=[on(0.02, 45)]))
        for k, ident in every.items(): jobs.append(dict(name=f"sola_{k}{link}", seconds=1.5, set=dict(split, filterLink=link, **{x: int(x == ident) for x in every.values()}), midi=[on(0.02, 45)]))
    # Cambiar de modelo un filtro con la nota puesta no toca lo que lleva el otro
    swaps = {(a, b): f"cambio{a}_{b}" for a in (0, 5, 11, 12) for b in (0, 5, 11, 12) if a != b}
    for (a, b), tag in swaps.items():
        for which in ("filterModel", "filter2Model"):
            for k, ident in {"los dos": None, "A": "oscAOn", "B": "oscBOn"}.items():
                s = dict(split, oscCOn=0, subOn=0, filterModel=a if which == "filterModel" else 0, filter2Model=a if which == "filter2Model" else 0, filterRes=60, **({"oscAOn": 1, "oscBOn": 1} if ident is None else {x: int(x == ident) for x in ("oscAOn", "oscBOn")}))
                jobs.append(dict(name=f"{tag}{which}{k}", seconds=0.6, set=s, midi=[on(0.02, 45)], moves=[[0.3, which, b]]))
    # Encender cosas que no hacen nada no cambia nada: ni el nivel ni el momento
    plain = dict(BARE, oscAPos=50, filterOn=1, filterModel=4, filterCutoff=CUT(2000))
    idle = {"el segundo, sin mezcla": dict(filter2On=1, filter2Mix=0), "la saturación, sin mezcla": dict(satOn=1, satMix=0), "todo, sin mezcla": dict(filter2On=1, filter2Mix=0, satOn=1, satMix=0), "en paralelo, con el segundo apagado": dict(filterLink=1)}
    jobs.append(dict(name="tal cual", seconds=1.2, set=plain, midi=[on(0.02, 45)]))
    jobs += [dict(name=f"quieto{i}", seconds=1.2, set=dict(plain, **v), midi=[on(0.02, 45)]) for i, v in enumerate(idle.values())]
    # Lo directo llega a la vez que lo filtrado: con los filtros apagados, los dos caminos son el mismo
    for q in (2, 4):
        for sr in (44100, 48000, 96000):
            for r in (0, 1): jobs.append(dict(name=f"camino{r}_{q}_{sr}", rate=sr, over=q, seconds=0.8, set=dict(BARE, filterOn=0, oscAPos=50, oscARoute=r), midi=[on(0.02, 45)]))
    _, wav = p.run("rutas", jobs)

    n = 65536
    lines = np.arange(1, int(12000 / f0)) * f0
    def level(name):
        m = spectrum(wav(name)[SR // 2:SR // 2 + n, 0])
        return np.array([m[max(0, int((x - 8) * n / SR)):int((x + 8) * n / SR) + 1].max() for x in lines])
    ref = level("nada")
    for i, (k, (a, fa, b, fb)) in enumerate(pairs.items()):
        ha, hb = transfer(a, lines / fa), transfer(b, lines / fb)
        want = {(0, "dos"): ha * hb, (0, "uno"): ha * hb, (0, "otro"): hb, (1, "dos"): ha + hb, (1, "uno"): ha, (1, "otro"): hb}
        errors = {}
        for (link, tag), h in want.items():
            got, target = db(level(f"p{i}_{link}_{tag}") / ref), 20 * np.log10(np.abs(h) + 1e-9)
            loud = target > max(-40, target.max() - 45)
            errors[link, tag] = float(np.abs(got - target)[loud].max())
        print(f"  {k}: en serie a {errors[0, 'dos']:.2f} dB del producto, en paralelo a {errors[1, 'dos']:.2f} dB de la suma, solos a {max(errors[1, 'uno'], errors[1, 'otro'], errors[0, 'otro']):.2f} dB" + check(max(errors.values()) < 0.5, f"los dos filtros no dan lo que tienen que dar: {k}, {max(errors.values()):.2f} dB"))
    for link in (0, 1):
        d = apart(wav(f"todas{link}"), sum(wav(f"sola_{k}{link}") for k in every))
        print(f"  cuatro fuentes por sitios distintos {'en paralelo' if link else 'en serie'}: juntas son la suma de cada una a {d:.0f} dB" + check(d < -90, f"las fuentes se mezclan entre caminos: {d:.0f} dB"))
    worst = max((apart(wav(f"{tag}{which}los dos"), wav(f"{tag}{which}A") + wav(f"{tag}{which}B")), a, b, which) for (a, b), tag in swaps.items() for which in ("filterModel", "filter2Model"))
    print(f"  cambiar el modelo de un filtro no toca lo que va por el otro: {worst[0]:.0f} dB la peor (de {worst[1]} a {worst[2]})" + check(worst[0] < -90, f"al cambiar de modelo un filtro se ensucia el otro: {worst}"))
    for i, k in enumerate(idle):
        d = apart(wav("tal cual"), wav(f"quieto{i}"))
        print(f"  {k}: {d:.0f} dB" + check(d < -100, f"cambia el sonido sin hacer nada: {k}, {d:.0f} dB"))
    # (pasado el ataque: la envolvente de lo filtrado va 60 µs por delante de la onda)
    worst = max((apart(wav(f"camino1_{q}_{sr}")[sr // 5:], wav(f"camino0_{q}_{sr}")[sr // 5:], 18000, sr), q, sr) for q in (2, 4) for sr in (44100, 48000, 96000))
    print(f"  directo y por los filtros apagados, hasta 18 kHz: la mayor diferencia {worst[0]:.0f} dB (a {worst[1]}x y {worst[2]} Hz)" + check(worst[0] < -55, f"lo directo no llega a la vez que lo filtrado: {worst[0]:.0f} dB"))

    # Los modelos nuevos: Morph pasa por los tres de siempre, Formant pone los picos donde las vocales y Comb afina con el teclado
    morph = [dict(name=f"m{m}", seconds=1.2, set=dict(plain, filterModel=10, filterMorph=m, filterRes=30), midi=[on(0.02, 45)]) for m in (0, 50, 100)] + [dict(name=f"s{m}", seconds=1.2, set=dict(plain, filterModel=x, filterRes=30), midi=[on(0.02, 45)]) for m, x in ((0, 4), (50, 6), (100, 7))]
    vowels = {"A": (0, 730, 1090, 2440), "E": (25, 530, 1840, 2480), "I": (50, 270, 2290, 3010), "O": (75, 570, 840, 2410), "U": (100, 300, 870, 2240)}
    voices = [dict(name="fuente", seconds=2.2, set=dict(quiet, filterOn=0), midi=[on(0, 24)])]
    voices += [dict(name=f"v{k}", seconds=2.2, set=dict(quiet, filterModel=11, filterMorph=v[0], filterRes=100, filterCutoff=CUT(1000)), midi=[on(0, 24)]) for k, v in vowels.items()]
    # La nota se apaga y se queda sonando su línea
    strings = [dict(name=f"c{m}_{x}_{sr}_{t}", rate=sr, seconds=1.8, set=dict(BARE, oscAPos=50, filterOn=1, filterModel=m, filterRes=100, filterMorph=t, filterKey=100, filterCutoff=60), midi=[on(0.02, x)], moves=[[0.3, "oscALevel", -60]]) for sr in (44100, 48000, 96000) for m in (12, 13) for x in (36, 48, 60, 72, 84, 96) for t in (0, 50)]
    _, wav = p.run("modelos", morph + voices + strings)
    d = max(apart(wav(f"s{m}"), wav(f"m{m}")) for m in (0, 50, 100))
    print(f"  Morph a 0, 50 y 100 es LP12, BP12 y HP12 a {d:.0f} dB" + check(d < -90, f"Morph no pasa por LP12, BP12 y HP12: {d:.0f} dB"))
    low, at = hz(24), np.arange(1, 160) * hz(24)
    line = lambda name: np.array([spectrum(wav(name)[SR // 2:SR // 2 + n, 0])[max(0, int((x - 5) * n / SR)):int((x + 5) * n / SR) + 1].max() for x in at])
    source, off_by = line("fuente"), 0
    for k, (_, *formants) in vowels.items():
        curve, fine = db(line(f"v{k}") / source), np.geomspace(150, 4000, 4000)
        smooth_ = np.interp(fine, at, curve)
        for f in formants:
            near = np.abs(np.log(fine / f)) < 0.12
            found = fine[near][np.argmax(smooth_[near])]
            off_by = max(off_by, abs(found - f) / low)          # solo se ve donde hay armónicos: a un armónico y medio como mucho
    print(f"  Formant: los quince picos, a {off_by:.1f} armónicos de su sitio como mucho" + check(off_by < 1.5, f"Formant no pone los picos en su sitio: {off_by:.1f} armónicos"))
    cents = 0
    for j in strings:
        sr, x = j["rate"], int(j["name"].split("_")[1])
        start, long = (0.45, 1.0) if x < 84 else (0.36, 0.25)           # las agudas se apagan enseguida
        y = wav(j["name"])[int(start * sr):int((start + long) * sr), 0]
        cents = max(cents, abs(1200 * np.log2(fundamental(y, sr, hz(x)) / hz(x))))
    print(f"  Comb con Key Track: el peor a {cents:.2f} cents de la nota" + check(cents < 1, f"el Comb desafina {cents:.2f} cents"))


def saturation(p):
    """La saturación: sin silbidos, sin continua, al mismo volumen, con el grave intacto y con más cuerpo que filo."""
    wide = dict(satOn=1, satTone=135.076, satProtect=15.48682)
    saw, notes = dict(BARE, oscAPos=50, volume=-12), (36, 60, 72, 84, 96, 103, 108)
    kinds = {"Warm": 0, "Soft Clip": 1, "Fold": 2}
    jobs = [dict(name=f"a_{k}_{d}_{n}", seconds=1.9, set=dict(saw, **wide, satType=t, satDrive=d), midi=[on(0.02, n)]) for k, t in kinds.items() for d in (12, 24, 36) for n in notes]
    # Continua: Bias a los dos lados, con el Protect más bajo, que es cuando menos la quita
    jobs += [dict(name=f"dc_{k}_{b}_{d}", seconds=2.2, set=dict(saw, **wide, satType=t, satDrive=d, satBias=b), midi=[on(0.0, 45)]) for k, t in kinds.items() for b in (-100, 100) for d in (6, 24, 36)]
    basses = {"seno A1": (dict(BARE, oscAPos=0), 33), "sierra A1 a 800 Hz": (dict(BARE, oscAPos=50, filterOn=1, filterCutoff=CUT(800), filterRes=20), 33), "sierra F1 a 300 Hz": (dict(BARE, oscAPos=50, filterOn=1, filterCutoff=CUT(300), filterRes=30), 29),
              "dos sierras A1 a 1,5 kHz": (dict(BARE, oscAPos=50, oscBOn=1, oscBPos=50, oscBFine=12, oscALevel=-3, oscBLevel=-3, filterOn=1, filterCutoff=CUT(1500)), 33), "PM G1": (dict(BARE, oscAPos=0, oscBPos=0, oscBOn=1, oscBLevel=-60, oscBSemi=12, oscAModType=1, oscAModAmt=48), 31),
              "sierra C3 a 3 kHz": (dict(BARE, oscAPos=50, filterOn=1, filterCutoff=CUT(3000)), 48)}
    states = {"limpio": {}, **{f"{k} {d}": dict(satOn=1, satType=t, satDrive=d) for k, t in kinds.items() for d in (12, 24, 36)}, **{f"plena {d}": dict(wide, satType=1, satDrive=d) for d in (12, 24, 36)}}
    jobs += [dict(name=f"b{i}_{v}", seconds=2.6, set=dict(s, volume=-10, **x), midi=[on(0.02, n)]) for i, (s, n) in enumerate(basses.values()) for v, x in states.items()]
    # Dynamics: la misma nota floja y fuerte
    jobs += [dict(name=f"dyn{y}_{v}", seconds=1.2, set=dict(BARE, velocity=100, oscAPos=0, satOn=1, satType=1, satDrive=18, satDyn=y), midi=[on(0.02, 57, v)]) for y in (0, 100) for v in (40, 127)]
    # Mezcla: a la mitad, justo entre lo limpio y lo saturado (nada se retrasa ni se cancela cerca del cruce)
    jobs += [dict(name=f"mix{m}", seconds=1.2, set=dict(basses["sierra A1 a 800 Hz"][0], satOn=1, satDrive=24, satMix=m, satDyn=0), midi=[on(0.02, 33)]) for m in (0, 50, 100)]
    _, wav = p.run("saturacion", jobs)
    for k in kinds:
        got = {d: [] for d in (12, 24, 36)}
        for d in got:
            for n in notes:
                x = wav(f"a_{k}_{d}_{n}")[int(0.4 * SR):int(0.4 * SR) + 65536, 0]
                got[d].append(aliasing(x, SR, fundamental(x, SR, hz(n)))[0])
        print(f"  {k:9s} " + " · ".join(f"Drive {d}: " + " ".join(f"{x:.0f}" for x in v) for d, v in got.items()) + " dB" + check(max(max(v) for v in got.values()) < -55, f"aliasing de la saturación {k}: {max(max(v) for v in got.values()):.0f} dB"))
    def still(name):            # la media, con una ventana sin lóbulos: lo que quede es continua
        x = wav(name)[int(1.0 * SR):int(1.0 * SR) + 48000, 0]
        w = signal.windows.kaiser(len(x), 20)
        return float(db(abs((x * w).sum() / w.sum()) / np.sqrt(np.mean(x ** 2))))
    worst = max((still(f"dc_{k}_{b}_{d}"), k, b, d) for k in kinds for b in (-100, 100) for d in (6, 24, 36))
    print(f"  continua con el Bias a fondo: la peor {worst[0]:.0f} dB ({worst[1]}, Bias {worst[2]}, Drive {worst[3]})" + check(worst[0] < -60, f"continua de la saturación: {worst[0]:.0f} dB"))

    def bands(x):
        m, f = spectrum(x[:, 0]) ** 2, np.arange(32769) * SR / 65536
        return {k: m[(f >= a) & (f < b)].sum() for k, a, b in (("grave", 20, 100), ("cuerpo", 100, 350), ("filo", 3000, 8000), ("todo", 15, 20000))}
    gaps, lows, edges, tops = [], [], {}, []
    for i, (name, (s, n)) in enumerate(basses.items()):
        cut_ = lambda v: wav(f"b{i}_{v}")[int(0.6 * SR):int(0.6 * SR) + 65536]
        clean, first = cut_("limpio"), None
        row = []
        for v in states:
            x = cut_(v)
            gap, b = lufs(x, SR) - lufs(clean, SR), bands(x)
            body, edge = float(db(np.sqrt(b["cuerpo"] / b["todo"]))), float(db(np.sqrt(b["cuerpo"] / max(b["filo"], 1e-20))))
            m = spectrum(x[:, 0]); at = int(round(hz(n) * 65536 / SR)); own = float(db(m[at - 6:at + 7].max()))
            first = own if first is None else first
            edges[name, v] = (body, edge)
            if v != "limpio" and not v.startswith("plena"):
                if not v.startswith("Fold"): gaps.append((abs(gap), gap, name, v))
                if hz(n) < 60: lows.append((abs(own - first), own - first, name, v))
                tops.append((float(db(np.abs(x).max() / np.abs(clean).max())), name, v))
            if v in ("Warm 24", "Soft Clip 24", "Fold 24", "plena 24"): row.append(f"{v} {gap:+.1f} LU, cuerpo {body - edges[name, 'limpio'][0]:+.1f}, cuerpo/filo {edge:.0f}")
        print(f"  {name}: " + " · ".join(row))
    g, l, t = max(gaps), max(x for x in lows if not x[3].startswith("Fold")), max(tops)
    fold = max(x for x in lows if x[3].startswith("Fold"))
    print(f"  mismo volumen (Warm y Soft Clip, de 12 a 36 dB): el que más se va, {g[1]:+.1f} LU ({g[2]}, {g[3]})" + check(g[0] < 3, f"la saturación cambia el volumen {g[1]:+.1f} LU en {g[2]} con {g[3]}"))
    print(f"  la fundamental de los graves: la que más se mueve, {l[1]:+.2f} dB ({l[2]}, {l[3]}); con el Fold, {fold[1]:+.2f} dB ({fold[2]}, {fold[3]})" + check(l[0] < 1.5 and fold[0] < 4, f"la saturación mueve el grave {l[1]:+.1f} dB en {l[2]}; el Fold, {fold[1]:+.1f} dB en {fold[2]}"))
    print(f"  picos al sumar las bandas: como mucho {t[0]:+.1f} dB sobre los del limpio ({t[1]}, {t[2]})" + check(t[0] < 6, f"la saturación sube los picos {t[0]:+.1f} dB"))
    # Más cuerpo que filo: a igual volumen, Warm deja menos agudos por cada dB de cuerpo que saturarlo todo
    saws = [k for k in basses if "sierra" in k]
    gains = [edges[k, f"Warm {d}"][1] - edges[k, f"plena {d}"][1] for k in saws for d in (24, 36)]
    richer = [edges[k, f"Warm {d}"][0] - edges[k, "limpio"][0] for k in ("sierra A1 a 800 Hz",) for d in (24, 36)]
    print(f"  Warm frente a saturarlo todo: de {min(gains):+.1f} a {max(gains):+.1f} dB más de cuerpo frente a filo; el cuerpo de la sierra de A1 sube {min(richer):+.1f} a {max(richer):+.1f} dB" + check(min(gains) > 3 and min(richer) > 0, f"Warm no tiene más cuerpo que filo: {min(gains):+.1f}, {min(richer):+.1f} dB"))
    def third(name):
        m, at = spectrum(wav(name)[SR // 4:SR // 4 + 32768, 0]), hz(57) * 32768 / SR
        return float(db(m[int(3 * at) - 5:int(3 * at) + 7].max() / m[int(at) - 5:int(at) + 7].max()))
    fixed, moving = third("dyn0_127") - third("dyn0_40"), third("dyn100_127") - third("dyn100_40")
    print(f"  Dynamics: del pianissimo al fortissimo, el tercer armónico cambia {fixed:+.1f} dB a 0 % y {moving:+.1f} dB al 100 %" + check(abs(fixed) < 0.5 and moving > 10, f"Dynamics no hace lo que dice: {fixed:+.1f} y {moving:+.1f} dB"))
    d = apart(0.5 * (wav("mix0") + wav("mix100")), wav("mix50"))
    print(f"  Mix al 50 % es la mitad de cada uno a {d:.0f} dB" + check(d < -80, f"Mix no mezcla a la vez lo limpio y lo saturado: {d:.0f} dB"))


def toDest(name):
    o = ["Position", "Tune", "Fine", "Level", "Pan"]
    names = ["Off", "Pitch"] + [f"{c} {w}" for w in o for c in "ABC"] + ["Sub Level"] + [f"Filter 1 {w}" for w in FILTER]
    names += [f"ENV {e} {w}" for e in range(1, 5) for w in ("Attack", "Decay", "Sustain", "Release")] + [f"LFO {l} Rate" for l in range(1, 9)] + ["Volume"]
    names += [f"{c} {w}" for w in LATER for c in "ABC"] + ["Drift"] + [f"Filter 2 {w}" for w in FILTER] + [f"Sat {w}" for w in ("Drive", "Bias", "Tone", "Dynamics", "Mix", "Output")] + ["Filter 1 Morph", "Filter 2 Morph"] + list(FX_DESTS)
    names += [f"Insert Control {i}" for i in range(1, 9)]
    return names.index(name) if name else len(names) - 1


FILTER = ("Cutoff", "Resonance", "Drive", "Env", "Mix")
# Los destinos de los efectos, con el mando que mueven
FX_DESTS = {"FX Drive Amount": "fxDriveAmount", "FX Drive Tone": "fxDriveTone", "FX Drive Mix": "fxDriveMix", "EQ Mid 1 Freq": "fxEqMid1Hz", "EQ Mid 1 Gain": "fxEqMid1Gain", "EQ Mid 2 Freq": "fxEqMid2Hz", "EQ Mid 2 Gain": "fxEqMid2Gain",
            "Multiband Mix": "fxMultiMix", "Chorus Rate": "fxChorusRate", "Chorus Depth": "fxChorusDepth", "Chorus Mix": "fxChorusMix", "Phaser Center": "fxPhaserCenter", "Phaser Depth": "fxPhaserDepth", "Phaser Mix": "fxPhaserMix",
            "Delay Time": "fxDelayTime", "Delay Feedback": "fxDelayFeedback", "Delay Mix": "fxDelayMix", "Reverb Size": "fxReverbSize", "Reverb Decay": "fxReverbDecay", "Reverb Mix": "fxReverbMix", "FX Lane B Level": "fxParallel",
            **{f"Insert {i} Mix": f"fxInsert{i}Mix" for i in range(1, 5)}}
FX = ("Drive", "Eq", "Multi", "Chorus", "Phaser", "Delay", "Reverb")
SEQ, FOLLOWER = 28, 29          # sus números como origen


LATER = ("Mod Amount", "Warp", "Fold", "Detune", "Width", "Grain Size", "Density", "Spray", "Grain Pitch", "Tilt", "Odd/Even", "Focus", "Stretch")


def level(p):
    """Nivel de serie, continua, simetría y repetibilidad con cualquier tamaño de bloque."""
    notes = [on(0.05, 36, 100), off(0.8, 36), on(0.9, 48, 100), on(0.95, 55, 80), on(1.0, 60, 60), off(1.8, 48), off(1.8, 55), off(1.9, 60)]
    busy = dict(oscAPos=40, oscBOn=1, oscBSemi=7, oscBPos=60, oscBPan=-50, subOn=1, filterCutoff=70, filterRes=60, filterDrive=12, filterEnv=30, env2Decay=400,
                lfo1Sync=0, lfo1Hz=3, mod1Source=1, mod1Dest=toDest("A Position"), mod1Amount=30, lfo2Shape=6, lfo2Trigger=1, mod2Source=2, mod2Dest=toDest("Filter 1 Cutoff"), mod2Amount=15,
                mod3Source=27, mod3Dest=toDest("A Pan"), mod3Amount=60, glide=40,
                lfo3Trigger=1, lfo3Sync=0, lfo3Hz=5, mod4Source=3, mod4Dest=toDest("B Position"), mod4Amount=25, macro1=50, mod5Source=13, mod5Dest=toDest("LFO 3 Rate"), mod5Amount=40,
                mod6Source=21, mod6Dest=toDest("LFO 3 Rate"), mod6Amount=-20)
    crowd = dict(busy, oscAUnison=5, oscADetune=25, oscAModType=1, oscAModFrom=1, oscAModAmt=25, oscAWarp=1, oscAWarpAmt=30, oscAFold=20, oscBEngine=2, oscBUnison=2, oscBStretch=8, oscBModType=1, oscBModFrom=1, oscBModAmt=30,
                 oscCOn=1, oscCEngine=1, oscCSpray=300, oscCGrainPitch=0.2, oscCLevel=-6, drift=60, variance=50, glide=0,
                 mod7Source=1, mod7Dest=toDest("A Mod Amount"), mod7Amount=20, mod8Source=2, mod8Dest=toDest("B Tilt"), mod8Amount=20, mod9Source=1, mod9Dest=toDest("C Density"), mod9Amount=30, mod10Source=2, mod10Dest=toDest("A Warp"), mod10Amount=30)
    synced = dict(busy, oscAModType=5, oscAModFrom=1, oscAModAmt=45, oscAFold=25, oscAUnison=3, oscBModType=2, oscBModFrom=2, oscBModAmt=20, oscCOn=1, oscCWarp=3, oscCWarpAmt=4, mod7Source=1, mod7Dest=toDest("A Mod Amount"), mod7Amount=20)
    jobs = [dict(name=f"b{b}", seconds=2.5, block=b, set=busy, midi=notes, playing=1) for b in (128, 1, 7, 64, 441, 512, 2048)]
    # Todos los efectos a la vez, en los dos caminos y movidos por la matriz; con el secuenciador, el Follower y un LFO dibujado
    rack = dict(busy, **{f"fx{k}On": 1 for k in FX}, fxLane3=1, fxLane6=1, fxParallel=-6, fxSlot1=4, fxSlot2=0, fxSlot3=1, fxDriveAmount=20, fxEqMid1Gain=9, fxDelaySync=0, fxDelayTime=140, fxDelayMix=40, fxReverbMix=30,
                **{f"seqStep{i}": 100 * (-1) ** i / (1 + i % 3) for i in range(1, 17)}, seqBeats=15, seqGlide=30, seqSwing=40, lfo4Shape=7, lfo4Smooth=30, lfo4Sync=0, lfo4Hz=2.3,
                mod7Source=SEQ, mod7Dest=toDest("Filter 1 Cutoff"), mod7Amount=20, mod8Source=FOLLOWER, mod8Dest=toDest("FX Drive Amount"), mod8Amount=40, mod8Curve=40, mod9Source=4, mod9Dest=toDest("EQ Mid 1 Freq"), mod9Amount=30, mod9Via=SEQ,
                mod10Source=1, mod10Dest=toDest("Delay Time"), mod10Amount=4, mod11Source=9, mod11Dest=toDest("Reverb Mix"), mod11Amount=30, mod12Source=FOLLOWER, mod12Dest=toDest("B Position"), mod12Amount=40, mod13Source=5, mod13Dest=toDest("Volume"), mod13Amount=-20)
    draw = {"4": [((7 * i) % 32) / 16 - 1 for i in range(32)]}
    jobs += [dict(name=f"{n}{b}", seconds=2.5, block=b, set=s, midi=notes, playing=1, draw=draw) for n, s in (("fuentes", crowd), ("sync", synced), ("efectos", rack)) for b in (128, 1, 64, 441, 2048)]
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
    for name in ("fuentes", "sync", "efectos"):
        for b in (1, 64, 441, 2048):
            d = float(db(np.abs(wav(f"{name}{b}") - wav(f"{name}128")).max()))
            print(f"  {name}, bloque {b}: diferencia {d:.1f} dBFS" + check(d < -120, f"el sonido depende del bloque: {name} con {b}, {d:.1f} dBFS"))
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

    # Una nota en la primera muestra de la canción suena como cualquier otra, sin nada de lo que hubiera antes
    late = SR // 20
    for name, mine in {"un filtro": dict(filterModel=5, filterCutoff=66, filterRes=40, filterDrive=12, oscBOn=1, oscBSemi=7),
                       "un comb": dict(filterModel=12, filterCutoff=60, filterRes=90, filterKey=100),
                       "dos en paralelo y saturación": dict(filterModel=11, filterCutoff=83, filterRes=60, filterLink=1, oscBOn=1, oscBRoute=2, filter2On=1, filter2Model=13, filter2Cutoff=62, filter2Res=70, satOn=1, satType=2, satDrive=20)}.items():
        mine = dict(BARE, filterOn=1, **mine)
        _, wav = p.run("primera", [dict(name="lo_de_antes", seconds=0.3, set=dict(BARE, filterOn=1, filterModel=7, filterCutoff=100, volume=-20), midi=[on(0, 60)]),
                                   dict(name="en_cero", seconds=0.5, set=mine, midi=[on(0, 45)]), dict(name="luego", seconds=0.55, set=mine, midi=[on(0.05, 45)])])
        gap = float(db(np.abs(wav("en_cero")[:16000] - wav("luego")[late:late + 16000]).max()))
        print(f"  una nota en la primera muestra y otra más tarde, con {name}, se diferencian en {gap:.0f} dBFS" + check(gap < -100, f"la primera nota de la canción sale distinta, con {name}: {gap:.0f} dBFS"))


def everything(p):
    """Nada de adorno: cada mando, cada origen y cada destino de la matriz cambian el sonido."""
    notes = [on(0.05, 48, 100), [0.1, 0xb0, 1, 90], [0.1, 0xb0, 74, 70], [0.1, 0xd0, 80, 0], on(0.3, 55, 60), [0.4, 0xe0, 0, 90], off(0.6, 48), off(0.8, 55), on(0.85, 60, 100), off(1.1, 60)]
    base = dict(velocity=50, glide=0, oscAPos=30, oscBOn=1, oscCOn=1, oscBPos=60, oscCPos=45, tableB=3, tableC=8, oscBSemi=7, oscCSemi=12, oscBPan=-40, oscCPan=40, oscARoute=0, subOn=1, subRoute=0,
                filterModel=0, filterCutoff=78, filterRes=30, filterDrive=8, filterKey=30, filterEnv=24, filterMix=90, volume=-12,
                filter2On=1, filter2Model=7, filter2Cutoff=52, filter2Res=20, filter2Drive=6, filter2Key=30, filter2Env=12, filter2Mix=80,
                satOn=1, satType=0, satDrive=12, satBias=20, satTone=90, satDyn=50, satMix=80, satOut=-2, satProtect=45, satAuto=1)
    for e in range(1, 5): base.update({f"env{e}Attack": 30, f"env{e}Decay": 150, f"env{e}Sustain": 50, f"env{e}Release": 120, f"env{e}CurveA": 20, f"env{e}CurveD": 30, f"env{e}CurveR": 30})
    for l in range(1, 9): base.update({f"lfo{l}Shape": l % 5, f"lfo{l}Sync": 1, f"lfo{l}Beats": 12, f"lfo{l}Hz": 3})
    links = [("LFO %d" % l, d) for l, d in zip(range(1, 9), ("A Position", "Filter 1 Cutoff", "B Position", "C Position", "A Pan", "B Pan", "C Pan", "Filter 1 Drive"))] + [("ENV 3", "B Level"), ("ENV 4", "C Level")]
    source = lambda name: (["Off"] + [f"LFO {i}" for i in range(1, 9)] + [f"ENV {i}" for i in range(1, 5)] + [f"Macro {i}" for i in range(1, 9)] + ["Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random"]).index(name)
    for i, (s, d) in enumerate(links, 1): base.update({f"mod{i}Source": source(s), f"mod{i}Dest": toDest(d), f"mod{i}Amount": 25})
    plain = {k: v for k, v in base.items() if not k.startswith("mod")}

    jobs, pairs = [], []
    # Los sitios para efectos de fuera no hacen nada vacíos: llevan cuatro de mentira, y el primero con los mandos que mueve la matriz (con el motor suelto; en Valley se miran en su autoprueba)
    alone = "ORIGIN" in os.path.basename(p.exe).upper().replace("VALLEY", "")
    def compare(name, one, other, midi=notes, knob=0):
        if name.startswith(("fxInsert", "Insert")) or name in [f"fx{w}{i}" for w in ("Slot", "Lane") for i in range(8, 12)]:
            if not alone: return
            extra = dict(guests=[dict(insert=i, kind="clip", value=[1.5, 2, 3, 0.7][i], **({"knob": knob} if i == 0 else {})) for i in range(4)])
        else: extra = {}
        for tag, s in (("a", one), ("b", other)): jobs.append(dict(name=f"{len(pairs)}{tag}", seconds=1.3, set=s, midi=midi, **extra))
        pairs.append(name)
    def fitting(ident):
        """Lo que hay que tener puesto para que ese mando (o ese destino) haga algo."""
        s = dict(base)
        o = ident[3] if ident.startswith("osc") else ident[-1] if ident.startswith("texture") else ""
        what = ident[4:] if ident.startswith("osc") else ""
        if ident.startswith("texture") or what in ("GrainSize", "Density", "Jitter", "Spray", "GrainPitch", "GrainShape", "Freeze", "Seed"): s[f"osc{o}Engine"] = 1
        if what in ("Partials", "Tilt", "OddEven", "Focus", "Stretch"): s.update({f"osc{o}Engine": 2, f"osc{o}Focus": 30, f"osc{o}Tilt": -3})
        if what in ("Detune", "Width"): s.update({f"osc{o}Unison": 5, f"osc{o}Detune": 20, f"osc{o}Width": 40})
        if what in ("ModFrom", "ModAmt"): s.update({f"osc{o}ModType": 1, f"osc{o}ModAmt": 30, f"osc{o}ModFrom": {"A": 1, "B": 2, "C": 0}[o]})
        if what == "WarpAmt": s[f"osc{o}Warp"] = 1
        if what in ("Solo", "Freeze"): s.update({f"osc{o}Spray": 0})
        if ident.endswith("Morph"): s[ident[:-5] + "Model"] = 10
        if ident.startswith("seq"): s.update({f"seqStep{i}": (90, -60, 40, -100)[i % 4] for i in range(1, 17)}, seqBeats=17, seqLength=16, seqGlide=20, seqSwing=30, mod12Source=SEQ, mod12Dest=toDest("Filter 1 Cutoff"), mod12Amount=30)
        if ident.startswith("seqTrigger"): s.update(seqLength=3, seqTrigger=1)
        if ident.startswith("follow"): s.update(mod12Source=FOLLOWER, mod12Dest=toDest("Filter 1 Cutoff"), mod12Amount=30, followGain=0, followAttack=5, followRelease=150)
        if ident.startswith("fx"):
            mine = next((k for k in FX if ident.startswith("fx" + k)), None)
            s.update({f"fx{k}On": 1 for k in ([mine] if mine else FX)}, **dict(fxDriveAmount=18, fxEqMid1Gain=8, fxEqMid2Gain=-8, fxEqLowGain=6, fxEqHighGain=6, fxEqMid1Hz=CUT(400), fxEqMid2Hz=CUT(2500), fxEqCut=CUT(60), fxEqLowHz=CUT(110), fxEqHighHz=CUT(8000), fxEqMid1Q=1, fxEqMid2Q=1,
                     fxDriveMix=80, fxDriveLow=CUT(90), fxDriveTone=CUT(8000), fxMultiDown=60, fxMultiUp=30, fxMultiTime=100, fxMultiMix=80, fxMultiLowHz=CUT(150), fxMultiHighHz=CUT(2500),
                     fxChorusRate=0.5, fxChorusDepth=40, fxChorusDelay=8, fxChorusFeedback=20, fxChorusWidth=80, fxChorusMix=50, fxPhaserStages=1, fxPhaserRate=0.3, fxPhaserDepth=50, fxPhaserCenter=CUT(900), fxPhaserFeedback=30, fxPhaserWidth=50, fxPhaserMix=50,
                     fxDelaySync=0, fxDelayBeats=13, fxDelayTime=120, fxDelayFeedback=40, fxDelayLow=CUT(180), fxDelayHigh=CUT(6500), fxDelayMix=30, fxReverbSize=40, fxReverbDecay=1500, fxReverbPre=12, fxReverbLow=CUT(180), fxReverbDamp=CUT(5500), fxReverbWidth=80, fxReverbMix=30, fxTails=1, fxMono=CUT(120)))
            for i in range(1, 12): s[f"fxSlot{i}"] = i - 1
            if ident.startswith("fxInsert"): s[ident[:9] + "Mix"], s[ident[:9] + "On"] = 80, 1
            for i in range(1, 5): s.setdefault(f"fxInsert{i}Mix", 100), s.setdefault(f"fxInsert{i}On", 1)
            if ident == "fxSlot7": s.update(fxSlot1=2, fxSlot2=3, fxSlot3=4, fxSlot4=5, fxSlot5=6, fxSlot6=6, fxSlot7=0)      # los que no salen van detrás: sin nada metido, los de más allá del séptimo no cuentan
            if ident == "fxSlot11": s.update({f"fxSlot{i}": (i if i < 11 else 0) for i in range(1, 11)}, fxSlot10=10, fxSlot9=10, fxSlot11=9)      # el último solo manda si hay sitios repetidos
            if ident == "fxDelayBeats": s["fxDelaySync"] = 1
            if ident == "fxParallel": s.update(fxLane3=1, fxLane7=1, fxParallel=-12)
        return s
    for ident, lo, hi, choices in parameters():
        if ident.startswith(("mod", "macro")): continue
        s = fitting(ident)
        if ident.startswith("lfo") and ident.endswith("Hz"): s[ident[:4] + "Sync"] = 0
        if ident == "glide": s.update(voiceMode=2)
        now = s.get(ident, dict(oscAOn=1, filterOn=1, polyphony=16, subOctave=1, filterMix=100).get(ident, DEFAULTS.get(ident[4:], 0) if ident.startswith("osc") else 0))
        if ident == "fxTails":              # se nota al apagar algo que tiene cola
            for tag, t in (("a", 1), ("b", 0)): jobs.append(dict(name=f"{len(pairs)}{tag}", seconds=1.3, set={**s, "fxTails": t}, midi=notes, moves=[[0.7, "fxDelayOn", 0]]))
            pairs.append(ident)
            continue
        new = (0 if now else 1) if choices and hi == 1 else ((now + 1) % (hi + 1) if choices else (lo + 0.25 * (hi - lo) if now > (lo + hi) / 2 else hi - 0.3 * (hi - lo)))
        if ident == "polyphony": new = 1
        if ident.startswith("table"): new = 14
        compare(ident, s, {**s, ident: new})
    later = dict(zip(LATER, ("ModAmt", "WarpAmt", "Fold", "Detune", "Width", "GrainSize", "Density", "Spray", "GrainPitch", "Tilt", "OddEven", "Focus", "Stretch")))
    for d in range(1, toDest("") + 1):
        for free in ((0, 1) if toDest("LFO 1 Rate") <= d <= toDest("LFO 8 Rate") else (0,)):
            new = toDest("A Mod Amount") <= d < toDest("Drift")
            context = fitting(f"osc{'ABC'[(d - toDest('A Mod Amount')) % 3]}{later[LATER[(d - toDest('A Mod Amount')) // 3]]}") if new else base
            if toDest("FX Drive Amount") <= d < toDest("Insert Control 1"): context = fitting(list(FX_DESTS.values())[d - toDest("FX Drive Amount")])
            if d >= toDest("Insert 1 Mix"):
                s = dict(fitting("fxInsert1Mix"), mod16Source=source("Macro 1"), mod16Dest=d, macro1=100)
                name = f"Insert {d - toDest('Insert 1 Mix') + 1} Mix" if d < toDest("Insert Control 1") else f"Insert Control {d - toDest('Insert Control 1') + 1}"
                compare(name, s, dict(s, mod16Amount=-20 if d < toDest("Insert Control 1") else 20), knob=d - toDest("Insert Control 1"))
                continue
            if d in (toDest("Filter 1 Morph"), toDest("Filter 2 Morph")): context = fitting("filterMorph" if d == toDest("Filter 1 Morph") else "filter2Morph")
            s = dict(context, mod16Source=source("Macro 1"), mod16Dest=d, macro1=100)
            if toDest("LFO 1 Rate") <= d <= toDest("LFO 8 Rate"): s.update({f"lfo{d - toDest('LFO 1 Rate') + 1}Sync": 0, f"lfo{d - toDest('LFO 1 Rate') + 1}Trigger": free})
            compare(f"destino {d}{' con el LFO libre' if free else ''}", s, dict(s, mod16Amount=20 if d != toDest("Pitch") else 5))
    for i in range(1, FOLLOWER + 1):
        s = dict(plain, **{f"seqStep{k}": (90, -60, 40, -100)[k % 4] for k in range(1, 17)}, seqBeats=16, mod1Source=i, mod1Dest=toDest("Filter 1 Cutoff"), **{f"macro{m}": 60 for m in range(1, 9)})
        compare(f"origen {i}", s, dict(s, mod1Amount=30))
    for r in range(1, 17):
        s = {**plain, f"mod{r}Source": source("LFO 1"), f"mod{r}Dest": toDest("Filter 1 Cutoff"), f"mod{r}Amount": 40}
        compare(f"ruta {r}, su interruptor", s, {**s, f"mod{r}On": 0})
        compare(f"ruta {r}, Curve", s, {**s, f"mod{r}Curve": 60})
        compare(f"ruta {r}, Via", s, {**s, f"mod{r}Via": source("Mod Wheel")})
    _, wav = p.run("mandos", jobs)
    dead, least = [], (0, "")
    for i, name in enumerate(pairs):
        a, b = wav(f"{i}a"), wav(f"{i}b")
        change = float(db(np.sqrt(np.mean((a - b) ** 2)) / np.sqrt(np.mean(a ** 2))))
        if change < -60: dead.append(f"{name} ({change:.0f} dB)")
        else: least = min(least, (change, name))
    print(f"  {len(pairs)} cosas que se mueven, {len(dead)} no cambian nada; la que menos cambia, {least[1]} ({least[0]:.0f} dB)" + check(not dead, "no cambian el sonido: " + ", ".join(dead)))


DEFAULTS = dict(Unison=1, Detune=14, Width=60, ModAmt=30, WarpAmt=30, GrainSize=120, Density=25, Jitter=40, Spray=40, GrainShape=100, Freeze=1, Seed=1, Partials=64, Tilt=-6, Focus=30)


def fuzz(p, cases=600):
    """Todo al azar: sin NaN, sin notas mudas y sin pasar de 0 dBFS."""
    rng = np.random.default_rng(20261229)
    specs = parameters()
    jobs = []
    for i in range(cases):
        s = {}
        for ident, lo, hi, choices in specs:
            if rng.random() < 0.4: continue
            if ident.endswith("Solo"): continue         # un Solo en quien está flojo o a −60 dB deja la nota muda, y está bien
            s[ident] = int(rng.integers(0, hi + 1)) if choices else float(lo + (hi - lo) * (rng.random() if rng.random() < 0.8 else rng.integers(0, 2)))
        s.update(oscAOn=1, oscALevel=0, volume=0, env1Attack=5, env1Sustain=80, velocity=30, filterMix=80, filterOn=int(rng.integers(0, 2)), filter2Mix=80)
        s.update(oscADensity=max(12.0, s.get("oscADensity", 25)), oscAGrainSize=max(60.0, s.get("oscAGrainSize", 120)))       # que haya granos: medio por segundo es casi todo silencio
        s.update(fxDelayMix=min(70.0, s.get("fxDelayMix", 25)), fxReverbMix=min(70.0, s.get("fxReverbMix", 22)))       # con el eco solo, lo que hay antes del primero es silencio
        wild = i % 4 == 3               # uno de cada cuatro, también con la afinación al azar: puede acabar por encima de lo que se oye
        if not wild:
            s.update(transpose=float(rng.integers(-12, 13)), oscASemi=float(rng.integers(-12, 13)), bendRange=2)
            for r in range(1, 17):
                if s.get(f"mod{r}Dest", 0) in (toDest("Pitch"), toDest("A Tune")): s[f"mod{r}Amount"] = float(rng.uniform(-10, 10))
        for r in range(1, 17):          # nada que apague la nota a propósito
            if s.get(f"mod{r}Dest", 0) in (toDest("A Level"), toDest("Volume"), toDest("ENV 1 Sustain"), toDest("ENV 1 Attack"), toDest("Filter 1 Mix"), toDest("Filter 2 Mix"), toDest("A Mod Amount")): s[f"mod{r}On"] = 0
        a, b = 36 + i % 48, 40 + i % 40
        moves = [[float(rng.random() * 0.9), specs[k][0], float(specs[k][1] + (specs[k][2] - specs[k][1]) * rng.random()) if not specs[k][3] else int(rng.integers(0, specs[k][2] + 1))]
                 for k in rng.integers(0, len(specs), 12) if not specs[k][0].startswith(("oscA", "env1", "volume", "filterMix", "filterOn", "filter2Mix", "filter2On", "mod", "transpose", "bendRange")) and not specs[k][0].endswith("Solo")]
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


FILTER_MODELS = 113


def parameters():
    """De Source/Engine/Origin2/OriginParams.cpp no se puede leer sin compilar: los ids se arman igual aquí y el motor avisa si alguno no existe."""
    out = [("volume", -60, 12, 0), ("velocity", 0, 100, 0), ("voiceMode", 0, 2, 1), ("polyphony", 1, 16, 0), ("glide", 0, 5000, 0), ("bendRange", 0, 48, 0), ("transpose", -48, 48, 0), ("masterTune", -100, 100, 0)]
    out += [(f"macro{m}", 0, 100, 0) for m in range(1, 9)]
    for o in "ABC":
        i = "osc" + o
        out += [(i + "On", 0, 1, 1), ("table" + o, 0, TABLES - 1, 1), (i + "Pos", 0, 100, 0), (i + "Semi", -48, 48, 0), (i + "Fine", -100, 100, 0), (i + "Level", -60, 6, 0), (i + "Pan", -100, 100, 0), (i + "Phase", 0, 360, 0), (i + "Rand", 0, 100, 0), (i + "Route", 0, 3, 1)]
        out += [(i + "Engine", 0, 2, 1), (i + "Solo", 0, 1, 1), (i + "Unison", 1, 16, 0), (i + "Detune", 0, 100, 0), (i + "Width", 0, 100, 0), (i + "ModType", 0, 5, 1), (i + "ModFrom", 0, 3, 1), (i + "ModAmt", 0, 100, 0),
                (i + "Warp", 0, 3, 1), (i + "WarpAmt", -100, 100, 0), (i + "Fold", 0, 100, 0),
                ("texture" + o, 0, TEXTURES - 1, 1), (i + "GrainSize", 5, 1000, 0), (i + "Density", 0.5, 200, 0), (i + "Jitter", 0, 100, 0), (i + "Spray", 0, 2000, 0), (i + "GrainPitch", 0, 24, 0), (i + "GrainShape", 0, 100, 0),
                (i + "Freeze", 0, 1, 1), (i + "Seed", 0, 999, 0),
                (i + "Partials", 1, 128, 0), (i + "Tilt", -24, 6, 0), (i + "OddEven", -100, 100, 0), (i + "Focus", 0, 100, 0), (i + "Stretch", -50, 100, 0)]
    out += [("subOn", 0, 1, 1), ("subLevel", -60, 6, 0), ("subOctave", 0, 2, 1), ("subRoute", 0, 3, 1), ("subPhase", 0, 360, 0), ("subSolo", 0, 1, 1), ("drift", 0, 100, 0), ("variance", 0, 100, 0)]
    for f in ("filter", "filter2"):
        out += [(f + "On", 0, 1, 1), (f + "Model", 0, FILTER_MODELS - 1, 1), (f + "Cutoff", 15.48682, 135.076233, 0), (f + "Res", 0, 100, 0), (f + "Drive", 0, 36, 0), (f + "Key", -100, 100, 0), (f + "Env", -96, 96, 0), (f + "Mix", 0, 100, 0), (f + "Morph", 0, 100, 0)]
    out += [("filterLink", 0, 1, 1), ("satOn", 0, 1, 1), ("satType", 0, 2, 1), ("satDrive", 0, 36, 0), ("satBias", -100, 100, 0), ("satTone", 62.37, 135.076233, 0), ("satDyn", 0, 100, 0), ("satMix", 0, 100, 0), ("satOut", -24, 24, 0),
            ("satProtect", 15.48682, 71.21, 0), ("satAuto", 0, 1, 1)]
    for e in range(1, 5):
        out += [(f"env{e}Attack", 0, 20000, 0), (f"env{e}Decay", 1, 20000, 0), (f"env{e}Sustain", 0, 100, 0), (f"env{e}Release", 1, 20000, 0), (f"env{e}CurveA", -100, 100, 0), (f"env{e}CurveD", -100, 100, 0), (f"env{e}CurveR", -100, 100, 0)]
    for l in range(1, 9):
        out += [(f"lfo{l}Shape", 0, 7, 1), (f"lfo{l}Sync", 0, 1, 1), (f"lfo{l}Hz", 0.01, 40, 0), (f"lfo{l}Beats", 0, 19, 1), (f"lfo{l}Phase", 0, 360, 0), (f"lfo{l}Trigger", 0, 2, 1), (f"lfo{l}Polarity", 0, 1, 1), (f"lfo{l}Smooth", 0, 100, 0), (f"lfo{l}Delay", 0, 10000, 0), (f"lfo{l}Rise", 0, 10000, 0)]
    for r in range(1, 17):
        out += [(f"mod{r}On", 0, 1, 1), (f"mod{r}Source", 0, FOLLOWER, 1), (f"mod{r}Dest", 0, toDest(""), 1), (f"mod{r}Amount", -100, 100, 0), (f"mod{r}Curve", -100, 100, 0), (f"mod{r}Via", 0, FOLLOWER, 1)]
    out += [(f"seqStep{s}", -100, 100, 0) for s in range(1, 17)] + [("seqLength", 1, 16, 0), ("seqBeats", 0, 19, 1), ("seqGlide", 0, 100, 0), ("seqSwing", 0, 100, 0), ("seqTrigger", 0, 1, 1), ("followGain", -24, 24, 0), ("followAttack", 0.5, 200, 0), ("followRelease", 5, 2000, 0)]
    low, high, pc = 15.48682, 135.076233, (0, 100, 0)
    fx = dict(DriveOn=(0, 1, 1), DriveType=(0, 3, 1), DriveAmount=(0, 36, 0), DriveLow=(low, CUT(1000), 0), DriveTone=(CUT(500), high, 0), DriveMix=pc, DriveOut=(-24, 12, 0),
              EqOn=(0, 1, 1), EqCut=(low, CUT(1000), 0), EqLowHz=(CUT(30), CUT(1000), 0), EqLowGain=(-18, 18, 0), EqMid1Hz=(CUT(40), CUT(16000), 0), EqMid1Gain=(-18, 18, 0), EqMid1Q=(0.3, 12, 0),
              EqMid2Hz=(CUT(40), CUT(16000), 0), EqMid2Gain=(-18, 18, 0), EqMid2Q=(0.3, 12, 0), EqHighHz=(CUT(1000), CUT(18000), 0), EqHighGain=(-18, 18, 0),
              MultiOn=(0, 1, 1), MultiLowHz=(CUT(40), CUT(800), 0), MultiHighHz=(CUT(1000), CUT(12000), 0), MultiDown=pc, MultiUp=pc, MultiTime=(10, 1000, 0), MultiLowGain=(-18, 18, 0), MultiMidGain=(-18, 18, 0), MultiHighGain=(-18, 18, 0), MultiMix=pc,
              ChorusOn=(0, 1, 1), ChorusRate=(0.01, 10, 0), ChorusDepth=pc, ChorusDelay=(0.5, 30, 0), ChorusFeedback=(-95, 95, 0), ChorusWidth=pc, ChorusMix=pc,
              PhaserOn=(0, 1, 1), PhaserStages=(0, 3, 1), PhaserRate=(0.01, 10, 0), PhaserDepth=pc, PhaserCenter=(CUT(100), CUT(10000), 0), PhaserFeedback=(-95, 95, 0), PhaserWidth=pc, PhaserMix=pc,
              DelayOn=(0, 1, 1), DelayMode=(0, 1, 1), DelaySync=(0, 1, 1), DelayBeats=(0, 19, 1), DelayTime=(1, 2000, 0), DelayFeedback=pc, DelayLow=(low, CUT(2000), 0), DelayHigh=(CUT(500), high, 0), DelayMix=pc,
              ReverbOn=(0, 1, 1), ReverbSize=pc, ReverbDecay=(100, 30000, 0), ReverbPre=(0, 250, 0), ReverbLow=(low, CUT(1000), 0), ReverbDamp=(CUT(500), high, 0), ReverbWidth=pc, ReverbMix=pc)
    out += [("fx" + k, *v) for k, v in fx.items()] + [(f"fxSlot{i}", 0, 10, 1) for i in range(1, 12)] + [(f"fxLane{i}", 0, 1, 1) for i in range(1, 12)]
    out += [("fxParallel", -60, 6, 0), ("fxMono", low, CUT(400), 0), ("fxTails", 0, 1, 1)] + [(f"fxInsert{i}On", 0, 1, 1) for i in range(1, 5)] + [(f"fxInsert{i}Mix", *pc) for i in range(1, 5)]
    return out



NOTES = (36, 48, 60, 72, 84, 96)          # de C2 a C7
KINDS = dict(PM=1, FM=2, AM=3, Ring=4, Sync=5)
WARPS = dict(Bend=1, Asym=2, Formant=3)


def modulation(p):
    """PM, FM, AM, Ring, Sync, Warp y Fold: aliasing por debajo de −60 dB hasta C7, afinados y sin saltos de volumen. Solos, combinados y encadenados al azar."""
    base = dict(BARE, oscBOn=1, oscBLevel=-60, volume=-12)
    cases = {}
    shapes = (("seno", 0), ("sierra", 50))
    for kind in ("PM", "FM", "AM", "Ring"):
        for cn, cp in shapes:
            for mn, mp in shapes:
                for amount in ((15, 35, 60, 100) if kind in ("PM", "FM") else (50, 100)):
                    cases[f"{kind}|{cn}<{mn}|{amount}"] = dict(oscAModType=KINDS[kind], oscAModFrom=1, oscAModAmt=amount, oscAPos=cp, oscBPos=mp, oscBSemi=12)
    for cn, cp in shapes:
        for amount in (25, 60, 100): cases[f"PM propio|{cn}|{amount}"] = dict(oscAModType=1, oscAModFrom=0, oscAModAmt=amount, oscAPos=cp)
        for amount in (20, 55, 83, 100): cases[f"Sync|{cn}|{amount}"] = dict(oscAModType=5, oscAModFrom=0, oscAModAmt=amount, oscAPos=cp)
        for w in WARPS:
            for amount in (-100, -50, 5, 50, 100): cases[f"{w}|{cn}|{amount}"] = dict(oscAWarp=WARPS[w], oscAWarpAmt=amount, oscAPos=cp)
        for amount in (15, 35, 60, 100): cases[f"Fold|{cn}|{amount}"] = dict(oscAFold=amount, oscAPos=cp)
    for kind in KINDS:
        for w in list(WARPS) + ["nada"]:
            for fold in (0, 60):
                for engine in (0, 2):
                    cases[f"mezcla|{kind}+{w}+Fold {fold}, {'tabla' if engine == 0 else 'armónico'}|50"] = dict(volume=-18, oscAEngine=engine, oscAModType=KINDS[kind], oscAModFrom=1 if kind != "Sync" else 0, oscAModAmt=50 if kind != "Sync" else 55,
                                                                                                                        oscAWarp=WARPS.get(w, 0), oscAWarpAmt=50, oscAFold=fold, oscBSemi=12)
    names = list(cases)
    jobs = [dict(name=f"{i}_{n}", seconds=1.9, set=dict(base, **cases[c]), midi=[on(0.02, n)]) for i, c in enumerate(names) for n in NOTES]
    _, wav = p.run("modulacion", jobs)
    groups, cents = {}, 0
    for i, c in enumerate(names):
        kind = c.split("|")[0]
        for n in NOTES:
            x = wav(f"{i}_{n}")[int(0.4 * SR):int(0.4 * SR) + 65536, 0]
            dirt, loud = aliasing(x, SR, hz(n))[0], float(db(np.sqrt(np.mean(x ** 2))))
            groups.setdefault(kind, []).append((dirt, loud - (0 if kind != "mezcla" else -6), c, n))
            if kind in ("PM", "FM") and "seno<" in c and not c.endswith("|100"):
                m = spectrum(x)
                k = int(round(hz(n) * 65536 / SR))
                if m[k - 9:k + 10].max() > 0.05 * m.max(): cents = max(cents, abs(1200 * np.log2(fundamental(x, SR, hz(n)) / hz(n))))
    for kind, rows in groups.items():
        dirt, _, c, n = max(rows)
        loud = [r[1] for r in rows]
        print(f"  {kind:10s} la peor {dirt:6.1f} dB ({c.split('|', 1)[1]}, nota {n}) · nivel de {min(loud):.1f} a {max(loud):.1f} dB" + check(dirt < -60, f"aliasing de {kind}: {dirt:.1f} dB en {c}, nota {n}"))
        if kind in ("PM", "FM", "AM", "Ring", "Sync", "Fold"): check(max(loud) - min(loud) < 8, f"{kind} cambia el volumen {max(loud) - min(loud):.1f} dB")
    print(f"  PM y FM mueven la nota {cents:.4f} cents como mucho" + check(cents < 0.1, f"PM o FM desafinan {cents:.3f} cents"))

    # Los más justos, a las otras frecuencias de muestreo
    tight = [c for c in names if c in ("PM|sierra<sierra|15", "PM|sierra<sierra|60", "FM|sierra<sierra|100", "Sync|sierra|83", "Bend|sierra|-100", "Fold|sierra|100", "mezcla|FM+nada+Fold 0, armónico|50", "mezcla|Sync+nada+Fold 60, tabla|50")]
    jobs = [dict(name=f"{i}_{n}_{sr}", rate=sr, seconds=1.9, set=dict(base, **cases[c]), midi=[on(0.02, n)]) for i, c in enumerate(tight) for n in NOTES for sr in (44100, 96000)]
    _, wav = p.run("frecuencias", jobs)
    for sr in (44100, 96000):
        rows = []
        for i, c in enumerate(tight):
            for n in NOTES:
                x = wav(f"{i}_{n}_{sr}")[int(0.4 * sr):int(0.4 * sr) + 65536, 0]
                rows.append((aliasing(x, sr, fundamental(x, sr, hz(n)) if n > 40 else hz(n))[0], c, n))
        print(f"  a {sr}: la peor {max(rows)[0]:.1f} dB ({max(rows)[1]}, nota {max(rows)[2]})" + check(max(rows)[0] < -60, f"aliasing a {sr}: {max(rows)[0]:.1f} dB en {max(rows)[1]}"))

    # Bend y Asym no cambian el volumen a medio recorrido, en ninguna tabla
    jobs = [dict(name=f"t{t}_{w}_{a}", seconds=1, set=dict(BARE, volume=-12, tableA=t, oscAPos=60, oscAWarp=w, oscAWarpAmt=a), midi=[on(0.02, 48)]) for t in range(TABLES) for w in (1, 2) for a in (-50, 0, 50)]
    _, wav = p.run("volumen", jobs)
    loud = {j["name"]: lufs(wav(j["name"])[SR // 4:], SR) for j in jobs}
    moves = [loud[f"t{t}_{w}_{a}"] - loud[f"t{t}_{w}_0"] for t in range(TABLES) for w in (1, 2) for a in (-50, 50)]
    print(f"  Bend y Asym al 50 % mueven el volumen de {min(moves):+.1f} a {max(moves):+.1f} dB en las {TABLES} tablas" + check(max(map(abs, moves)) < 3, f"Bend o Asym cambian el volumen {max(moves, key=abs):+.1f} dB"))

    # Cadenas al azar: C modula a B, y B, a A
    rng = np.random.default_rng(20261229)
    jobs = []
    for i in range(400):
        n, s = int(rng.choice(NOTES)), dict(BARE, volume=-24, oscBOn=1, oscBLevel=-60, oscCOn=1, oscCLevel=-60, subOctave=2)
        for k, o in enumerate("ABC"):
            s.update({f"table{o}": int(rng.integers(0, TABLES)), f"osc{o}Pos": float(rng.uniform(0, 100)), f"osc{o}Engine": int(rng.choice([0, 0, 2])), f"osc{o}Tilt": float(rng.uniform(-18, 0)), f"osc{o}Focus": float(rng.uniform(0, 60)),
                      f"osc{o}ModType": int(rng.integers(0, 6)) if k < 2 else 0, f"osc{o}ModFrom": int(rng.integers(k + 1, 4)) if k < 2 else 3, f"osc{o}ModAmt": float(rng.uniform(5, 100)),
                      f"osc{o}Warp": int(rng.choice([0, 0, 1, 2, 3])), f"osc{o}WarpAmt": float(rng.uniform(-100, 100)), f"osc{o}Fold": float(rng.choice([0, 0, 1]) * rng.uniform(0, 100))})
            if o != "A": s[f"osc{o}Semi"] = int(rng.choice([0, 12]))
        jobs.append(dict(name=f"c{i}_{n}", seconds=1.9, set=s, midi=[on(0.02, n)]))
    _, wav = p.run("cadenas", jobs)
    dirt, mute = [], 0
    for j in jobs:
        x = wav(j["name"])[int(0.4 * SR):int(0.4 * SR) + 65536, 0]
        mute += int(np.abs(x).max() < 1e-4)
        dirt.append(aliasing(x, SR, hz(j["midi"][0][2]))[0])
    dirt = np.sort(dirt)
    print(f"  400 cadenas al azar: mediana {np.median(dirt):.0f} dB, el 95 % por debajo de {dirt[379]:.0f}, {int((dirt > -60).sum())} pasan de −60 (la peor {dirt[-1]:.0f}), {mute} mudas"
          + check(dirt[379] < -60 and mute == 0, f"cadenas: el 95 % se queda en {dirt[379]:.0f} dB, {mute} mudas"))


def sweeps(p):
    """Un LFO de unos 11 Hz que recorre medio mando. Todo lo que suena se repite cada vuelta del LFO: lo que no caiga en sus múltiplos es ruido del propio movimiento."""
    from scipy.signal.windows import kaiser
    base = dict(BARE, volume=-12, oscBOn=1, oscBPos=0, oscBLevel=-60, lfo1Sync=0, mod1Source=1, mod1Amount=25)
    amount, warp = dict(oscAModAmt=50, mod1Dest=toDest("A Mod Amount")), dict(oscAWarpAmt=0, mod1Dest=toDest("A Warp"))
    table = {
        "PM": (dict(amount, oscAModType=1), -65), "FM": (dict(amount, oscAModType=2), -65), "PM propio": (dict(amount, oscAModType=1, oscAModFrom=0), -80), "AM": (dict(amount, oscAModType=3), -80), "Ring": (dict(amount, oscAModType=4), -80),
        "Sync": (dict(amount, oscAModType=5, oscAModFrom=0), -60), "Bend": (dict(warp, oscAWarp=1), -60), "Asym": (dict(warp, oscAWarp=2), -60), "Formant": (dict(warp, oscAWarp=3), -50), "Fold": (dict(oscAFold=50, mod1Dest=toDest("A Fold")), -55),
        "Position": (dict(mod1Dest=toDest("A Position")), -80), "Level": (dict(oscALevel=-6, mod1Dest=toDest("A Level")), -80), "Cutoff": (dict(filterOn=1, filterCutoff=90, mod1Dest=toDest("Filter 1 Cutoff")), -75),
        "Focus": (dict(oscAEngine=2, oscAFocus=50, mod1Dest=toDest("A Focus")), -80), "Tilt": (dict(oscAEngine=2, mod1Dest=toDest("A Tilt")), -40),
        "Ladder": (dict(filterOn=1, filterRes=70, filterDrive=24, filterCutoff=90, mod1Dest=toDest("Filter 1 Cutoff")), -75), "Drive": (dict(filterOn=1, filterDrive=18, filterCutoff=100, mod1Dest=toDest("Filter 1 Drive")), -85),
        "Filtro 2": (dict(filterOn=1, filterCutoff=100, filter2On=1, filter2Model=8, filter2Cutoff=60, mod1Dest=toDest("Filter 2 Cutoff")), -85),
        "Morph": (dict(filterOn=1, filterModel=10, filterMorph=50, filterCutoff=85, mod1Dest=toDest("Filter 1 Morph")), -60), "Vocal": (dict(filterOn=1, filterModel=11, filterMorph=50, filterRes=60, filterCutoff=CUT(1000), mod1Dest=toDest("Filter 1 Morph")), -60),
        "Comb": (dict(filterOn=1, filterModel=12, filterCutoff=60, filterRes=60, mod1Amount=10, mod1Dest=toDest("Filter 1 Cutoff")), -50),
        # De cada núcleo nuevo, lo que más se mueve
        **{x: (dict(filterOn=1, filterModel=m, filterCutoff=c, filterRes=r, filterMorph=o, mod1Amount=a, mod1Dest=toDest(f"Filter 1 {d}")), limit) for x, m, c, r, o, a, d, limit in (
            ("Diodos", 20, 85, 60, 30, 25, "Cutoff", -70), ("OTA", 23, 85, 60, 0, 25, "Cutoff", -70), ("Sallen-Key", 28, 85, 60, 30, 25, "Cutoff", -70), ("CMOS", 30, 85, 60, 0, 25, "Cutoff", -70), ("Scream", 31, 85, 50, 60, 25, "Morph", -60),
            ("LP 48", 36, 85, 60, 0, 25, "Cutoff", -60), ("Dual Offset", 51, 85, 60, 40, 25, "Morph", -60), ("Bell Gain", 68, 85, 40, 60, 25, "Morph", -50), ("Dibujado", 112, 85, 40, 50, 25, "Morph", -60),
            ("Twin Interval", 80, 60, 60, 60, 5, "Morph", -50), ("Dirty Comb", 82, 85, 50, 50, 8, "Morph", -50), ("Flanger", 86, 72, 50, 20, 10, "Cutoff", -50), ("Phaser", 92, 85, 50, 20, 25, "Cutoff", -60), ("Modal Body", 104, 60, 50, 40, 25, "Cutoff", -50))},
        **{x: (dict(satOn=1, satDrive=18, mod1Dest=toDest(x)), -70) for x in ("Sat Drive", "Sat Bias", "Sat Tone", "Sat Dynamics")},
        # Los efectos: sus mandos se miran cada 32 muestras y entre medias van en recta. (Chorus y Reverb no están: se mueven solos, y eso no se repite con el LFO)
        **{x: (dict(oscAPos=50, oscALevel=-6, **{f"fx{o}On": 1}, **k, mod1Dest=toDest(x)), -60) for x, o, k in (("FX Drive Amount", "Drive", dict(fxDriveAmount=18)), ("FX Drive Mix", "Drive", dict(fxDriveAmount=18, fxDriveMix=50)),
           ("EQ Mid 1 Freq", "Eq", dict(fxEqMid1Gain=12, fxEqMid1Hz=CUT(700), fxEqMid1Q=3)), ("EQ Mid 1 Gain", "Eq", {}), ("Multiband Mix", "Multi", dict(fxMultiMix=50)), ("Phaser Center", "Phaser", dict(fxPhaserDepth=0, fxPhaserWidth=0)),
           ("Delay Mix", "Delay", dict(fxDelaySync=0, fxDelayTime=30, fxDelayMix=30)), ("Delay Time", "Delay", dict(fxDelaySync=0, fxDelayTime=30, fxDelayMix=30, fxDelayFeedback=20, mod1Amount=4)))},
    }
    jobs, turns = [], {}
    for k, (s, _) in table.items():
        for n in (36, 60, 84):
            turns[f"{k}_{n}"] = r = hz(n) / round(hz(n) / 11)           # la nota, un múltiplo exacto del LFO
            jobs.append(dict(name=f"{k}_{n}", seconds=6.2, set={**base, **s, "lfo1Hz": r}, midi=[on(0.02, n)]))
    _, wav = p.run("barridos", jobs)
    size, first = 262144, SR // 2
    window, f = kaiser(size, 22), np.arange(size // 2 + 1) * SR / size
    for k, (_, limit) in table.items():
        dirt = []
        for n in (36, 60, 84):
            power, r = np.abs(np.fft.rfft(wav(f"{k}_{n}")[first:first + size, 0] * window)) ** 2, turns[f"{k}_{n}"]
            heard = (f > 30) & (f < 20000)
            between = heard & (np.abs(f / r - np.round(f / r)) * r > 2)
            dirt.append(float(10 * np.log10(power[between].sum() * heard.sum() / between.sum() / power[heard].sum() + 1e-30)))
        print(f"  {k:15s} C2 {dirt[0]:6.1f} · C4 {dirt[1]:6.1f} · C6 {dirt[2]:6.1f} dB" + check(max(dirt) < limit, f"barrido de {k}: {max(dirt):.1f} dB"))


def sources(p):
    """Armónico, granos y unison: que hagan lo que dice cada mando, sin cambiar de volumen ni de nota."""
    lines = lambda x, f0, n: np.array([np.sqrt(np.sum(spectrum(x[:65536])[int(h * f0 * 65536 / SR) - 9:int(h * f0 * 65536 / SR) + 11] ** 2)) for h in range(1, n + 1)])
    tone = dict(BARE, oscAEngine=2, oscAFocus=0, oscAWidth=0)
    jobs = [dict(name=f"tilt{t}", seconds=1.9, set=dict(tone, oscATilt=t), midi=[on(0.02, 48)]) for t in (-12, -6, 0)]
    jobs += [dict(name="impar", seconds=1.9, set=dict(tone, oscAOddEven=100), midi=[on(0.02, 48)]), dict(name="estira", seconds=1.9, set=dict(tone, oscAStretch=41.4, oscAPartials=8), midi=[on(0.02, 48)])]
    jobs += [dict(name=f"agudo{n}", seconds=1.9, set=dict(tone, oscATilt=0, oscAPartials=128), midi=[on(0.02, n)]) for n in NOTES + (103,)]
    cloud = dict(BARE, oscAEngine=1, env1Attack=5)
    jobs += [dict(name=f"textura{t}", seconds=3, set=dict(cloud, textureA=t, oscAPos=30), midi=[on(0.02, 60)]) for t in range(TEXTURES)]
    jobs += [dict(name=f"grano{z}_{d}", seconds=4, set=dict(cloud, textureA=1, oscADensity=d, oscAGrainSize=z, oscAPos=40), midi=[on(0.02, 60)]) for z in (120, 500) for d in (25, 80, 200)]
    twice = [on(0.02, 60), off(1.0, 60), on(2.02, 60), off(3.0, 60)]
    jobs += [dict(name=f"semilla{k}", seconds=3.2, set=dict(cloud, oscASeed=k), midi=twice) for k in (1, 2, 0)]
    jobs += [dict(name=f"unison{u}", seconds=4.2, set=dict(BARE, oscAPos=50, oscAUnison=u, oscADetune=20, oscAWidth=100), midi=[on(0.02, 48)]) for u in (1, 2, 3, 5, 7, 12, 16)]
    _, wav = p.run("fuentes", jobs)
    f0, late = hz(48), int(0.4 * SR)
    error = 0
    for t in (-12, -6, 0):
        l = lines(wav(f"tilt{t}")[late:, 0], f0, 64)
        error = max(error, float(np.abs(db(l / l[0]) - np.array([t * np.log2(h) for h in range(1, 65)])).max()))
    odd = lines(wav("impar")[late:, 0], f0, 20)
    s = spectrum(wav("estira")[late:late + 65536, 0])
    apart = all(s[int(round(f * 65536 / SR)) - 3:int(round(f * 65536 / SR)) + 4].max() > 1e-4 for f in (f0 * (1 + (h - 1) * 1.414) for h in range(1, 9)))
    dirt = max(aliasing(wav(f"agudo{n}")[late:late + 65536, 0], SR, hz(n))[0] for n in NOTES + (103,))
    print(f"  armónico: Tilt se aparta {error:.3f} dB de lo que dice; impares, los pares a {db(odd[1::2].max() / odd[0]):.0f} dB; Stretch en su sitio: {'sí' if apart else 'no'}; 128 parciales, aliasing {dirt:.0f} dB"
          + check(error < 0.1 and db(odd[1::2].max() / odd[0]) < -80 and apart and dirt < -80, "el armónico no da los parciales que dice"))
    loud = [lufs(wav(f"textura{t}")[SR // 2:], SR) for t in range(TEXTURES)]
    dense = {z: [lufs(wav(f"grano{z}_{d}")[SR // 2:], SR) for d in (25, 80, 200)] for z in (120, 500)}
    spread = max(max(v) - min(v) for v in dense.values())
    print(f"  granos: las {TEXTURES} texturas, de {min(loud):.1f} a {max(loud):.1f} LUFS; de 25 a 200 granos por segundo el volumen cambia {spread:.1f} dB" + check(max(loud) - min(loud) < 6 and spread < 3, f"los granos cambian de volumen {spread:.1f} dB"))
    first, second = slice(int(0.02 * SR), int(1.0 * SR)), slice(int(2.02 * SR), int(3.0 * SR))
    gap = lambda k: float(db(np.abs(wav(f"semilla{k}")[first] - wav(f"semilla{k}")[second]).max()))
    print(f"  la misma semilla repite los granos ({gap(1):.0f} dBFS entre dos golpes); con Seed 0 son otros ({gap(0):.0f})" + check(gap(1) < -120 and gap(0) > -40 and db(np.abs(wav("semilla1")[first] - wav("semilla2")[first]).max()) > -40, "la semilla de los granos no repite"))
    ref = lufs(wav("unison1")[SR // 5:], SR)
    levels = {u: lufs(wav(f"unison{u}")[SR // 5:], SR) - ref for u in (2, 3, 5, 7, 12, 16)}
    sides = max(abs(float(db(np.sqrt((x[:, 0] ** 2).mean()) / np.sqrt((x[:, 1] ** 2).mean())))) for x in (wav(f"unison{u}")[SR // 5:] for u in levels))
    mono = min(float(db(np.sqrt((x.mean(1) ** 2).mean()) / np.sqrt((x ** 2).mean()))) for x in (wav(f"unison{u}")[SR // 5:] for u in levels))
    print("  unison: volumen frente a una voz " + " · ".join(f"{u}: {v:+.1f}" for u, v in levels.items()) + f" dB; los dos lados, a {sides:.2f} dB; en mono pierde {-mono:.1f} dB"
          + check(max(map(abs, levels.values())) < 1.5 and sides < 1 and mono > -3.6, "el unison cambia el volumen, se va a un lado o se pierde en mono"))


def organic(p):
    """Modo estable: el mismo golpe, idéntico. Modo orgánico: Drift conserva la afinación media de un acorde (menos de 1 cent en 20 s)."""
    sine = dict(BARE, oscAPos=0)
    hits = [m for i in range(4) for m in (on(0.02 + 0.5 * i, 45), off(0.3 + 0.5 * i, 45))]
    full = dict(BARE, velocity=50, oscAUnison=7, oscADetune=20, oscBOn=1, oscBEngine=2, oscBModType=1, oscBModFrom=0, oscCOn=1, oscCEngine=1, subOn=1, filterOn=1, filterCutoff=80, filterRes=40, filterDrive=12, env1Release=20)
    chord = (57, 64, 69)
    jobs = [dict(name="golpes", seconds=2.1, set=full, midi=hits), dict(name="vivos", seconds=2.1, set=dict(full, variance=100, drift=100), midi=hits)]
    jobs += [dict(name=f"drift{d}", seconds=21, set=dict(sine, drift=d), midi=[on(0.02, n) for n in chord]) for d in (0, 50, 100)]
    jobs += [dict(name="unison", seconds=21, set=dict(sine, oscAUnison=7, oscADetune=25, drift=100), midi=[on(0.02, 57)])]
    _, wav = p.run("deriva", jobs)
    cut = lambda name, i: wav(name)[int((0.02 + 0.5 * i) * SR):int((0.45 + 0.5 * i) * SR)]
    same = max(float(db(np.abs(cut("golpes", i) - cut("golpes", 1)).max())) for i in (2, 3))
    other = float(db(np.abs(cut("vivos", 2) - cut("vivos", 1)).max()))
    print(f"  modo estable: un golpe y el siguiente se diferencian en {same:.0f} dBFS; con Variance y Drift, en {other:.0f}" + check(same < -120 and other > -40, f"el mismo golpe cambia: {same:.0f} dBFS"))
    low = signal.butter(4, 8, "low", fs=SR, output="sos")
    for d in (0, 50, 100):
        x = wav(f"drift{d}")[int(0.2 * SR):int(20.2 * SR), 0]
        means, moves = [], []
        for n in chord:
            t = np.arange(len(x)) / SR
            phase = np.unwrap(np.angle(signal.sosfiltfilt(low, x * np.exp(-2j * np.pi * hz(n) * t))))
            means.append(1200 * np.log2(1 + (phase[-1] - phase[0]) / (2 * np.pi * hz(n) * 20)))
            moves.append(np.abs(1200 * np.log2(1 + np.gradient(phase, 1 / SR)[SR:-SR] / (2 * np.pi * hz(n)))).max())
        worst = max(map(abs, means))
        print(f"  Drift {d:3d} %: la media se aparta {worst:.2f} cents en 20 s; cada nota se pasea hasta ±{max(moves):.1f}" + check(worst < 1 and (max(moves) > 3 if d else max(moves) < 0.1), f"Drift {d}: la media se aparta {worst:.2f} cents"))


def ceiling(p, passes=4):
    """Los peores sonidos que se pueden pedir: el tope de voces tiene que dejar sitio al resto del DAW."""
    notes = [on(0.01 + 0.001 * i, 30 + 3 * i) for i in range(16)]
    every = lambda **k: {f"osc{o}{n}": v for o in "ABC" for n, v in dict(On=1, **k).items()}
    itself = dict(oscAModFrom=0, oscBModFrom=1, oscCModFrom=2)
    base = dict(volume=-20)
    cases = {
        "3 x 7 de unison": every(Unison=7), "3 x 16": every(Unison=16), "3 x 16, Bend y Fold": every(Unison=16, Warp=1, Fold=50), "3 armónicos de 128 x 16": every(Unison=16, Engine=2, Partials=128),
        "3 x 32 granos": every(Engine=1, Density=200, GrainSize=1000), "en círculo x 16": dict(every(Unison=16, ModType=1), oscCModFrom=0), "cada uno consigo mismo": dict(every(ModType=1), **itself),
        "Sync y Fold, agudo x 16": dict(every(Unison=16, ModType=5, Fold=50, ModAmt=55, Semi=24), **itself), "armónico, Sync y Fold x 16": dict(every(Unison=16, Engine=2, ModType=5, Fold=50, ModAmt=55, Semi=24), **itself),
    }
    jobs = [dict(name=k, seconds=1.5, set=dict(base, **s), midi=notes, timing=1) for k, s in cases.items()] + [dict(name="referencia", seconds=1.5, set=dict(base, **every()), midi=notes[:8], timing=1)]
    runs = [p.run("tope", jobs)[0] for _ in range(passes)]
    cost = {j["name"]: min(r[j["name"]]["mean"] for r in runs) / (128 / SR) * 100 for j in jobs}
    for k in cases: print(f"  {k:28s} {cost[k]:5.1f} % de un núcleo")
    # En veces lo que cuestan ocho voces de tres osciladores: el ordenador no cuenta
    worst = max(cost[k] for k in cases) / cost["referencia"]
    print(f"  el peor cuesta {worst:.1f} veces lo que ocho voces normales de tres osciladores ({cost['referencia']:.1f} %)" + check(worst < 12, f"el tope de CPU deja pasar {worst:.1f} veces lo normal"))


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
    add("unison7_8", 8, **three, oscAUnison=7, oscBUnison=7)
    add("granos_8", 8, oscAEngine=1)
    add("armonico_8", 8, oscAEngine=2)
    add("pm_fold_8", 8, oscBOn=1, oscAModType=1, oscAModFrom=1, oscAFold=30, oscAWarp=1)
    add("uno_1", 1)
    for k in FX: add(f"fx_{k}", 1, **{f"fx{k}On": 1})
    add("fx_todos", 1, **{f"fx{k}On": 1 for k in FX})
    runs = [p.run("cpu", jobs)[0] for _ in range(passes)]
    for j in jobs:
        v = {k: min(r[j["name"]][k] for r in runs) / (128 / SR) * 100 for k in ("mean", "median", "p99")}
        print(f"  {j['name']:10s} media {v['mean']:5.2f} % · mediana {v['median']:5.2f} % · p99 {v['p99']:5.2f} %")


GROUPS = dict(afinacion=pitch, nivel=level, descanso=rested, filtros=filters, rutas=routing, saturacion=saturation, clics=clicks, mandos=everything, azar=fuzz, aliasing=alias, modulacion=modulation, barridos=sweeps, fuentes=sources, deriva=organic, tope=ceiling, cpu=cpu)

# La fase 4 (matriz, transporte, secuenciador, LFO, efectos) va en su archivo, con lo que hay en este
import medir_fase4
GROUPS.update(medir_fase4.groups(globals()))
import medir_banco
GROUPS.update(medir_banco.groups(globals()))
import medir_filtros
GROUPS.update(medir_filtros.groups(globals()))
import medir_insertados
GROUPS.update(medir_insertados.groups(globals()))

if __name__ == "__main__":
    args = sys.argv[1:]
    if len(args) < 2 or any(a not in GROUPS for a in args[2:]): sys.exit(__doc__ + "\nGrupos: " + ", ".join(GROUPS))
    motor = Motor(args[0], args[1])
    for g in args[2:] or GROUPS: GROUPS[g](motor)
    for t in problems: print("NO LLEGA:", t)
    print("== MOTOR DE ORIGIN BIEN ==" if not problems else f"== {len(problems)} COSAS POR DEBAJO DE LO PEDIDO ==")
    sys.exit(1 if problems else 0)
