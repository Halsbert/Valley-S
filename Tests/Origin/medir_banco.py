"""El banco de escucha del encargo (fase 5 de ORIGIN): lo que se pide de cada uno de los seis sonidos y se puede medir. Lo usa medir_motor.py."""
import json, os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE_IDS = "basic pwm sync fold bend vowels throat reese neuro fmbell fmgrowl peak organ digital glass metal breath comb tilt".split()
TEXTURE_IDS = ["choir", "strings", "glass", "breath", "metal", "felt", "circuit", "rain", "glasses", "piano"]


def groups(names):
    globals().update({k: v for k, v in names.items() if not k.startswith("__")})
    return dict(banco=bank, variaciones=variations)


def say(ok, text):
    print("  " + text + check(ok, text))


PRESETS = {x["name"]: x for x in json.load(open(os.path.join(HERE, "..", "..", "Resources", "Origin", "Origin2Presets.json"), encoding="utf8"))}


def job(name, preset, seconds, midi, bpm=120, moves=None, **more):
    """Un preset de fábrica, con lo que se le cambie encima."""
    x = PRESETS[preset]
    j = dict(name=name, seconds=seconds, bpm=bpm, playing=1, midi=midi, set={**{f"table{'ABC'[k]}": TABLE_IDS.index(t) for k, t in enumerate(x["tables"])}, **{f"texture{'ABC'[k]}": TEXTURE_IDS.index(t) for k, t in enumerate(x.get("textures", []))}, **x["params"], **more})
    j["draw"] = {str(l): t if t.startswith("#") else [int(v) / 1000 for v in t.split()] for l, t in enumerate(x.get("shapes", []), 1) if t}
    if x.get("filters"): j["filters"] = x["filters"]
    if moves: j["moves"] = moves
    return j


LOCKS = dict(Sources=1, Filters=2, Modulation=4, Effects=8, Sub=16, Tuning=32, Level=64)


def variations(p):
    """Doscientas variaciones de los presets de fábrica: ninguna muda ni disparada, la misma semilla da lo mismo y cada candado guarda lo suyo."""
    note = [on(0.02, 48, 100), off(1.2, 48)]
    jobs, recipes = [job(f"base{i}", name, 1.8, note) for i, name in enumerate(PRESETS)], {}
    for i, name in enumerate(PRESETS):
        for k, (amount, locks) in enumerate(((20, 112), (45, 112), (45, 48), (100, 112))):
            n = f"v{i}_{k}"
            recipes[n] = dict(seed=100 * i + k + 1, amount=amount, locks=locks)
            jobs.append(dict(job(n, name, 1.8, note), variation=recipes[n]))
    some = [f"v{i}_{k}" for i in (4, 17, 30) for k in range(4)]
    jobs += [dict(j, name="otra_" + j["name"]) for j in jobs if j["name"] in some]
    # Los candados, uno a uno, sobre el que más cosas lleva encendidas
    busy = max(PRESETS, key=lambda n: len(PRESETS[n]["params"]))
    jobs += [dict(job(f"candado_{l}", busy, 1.8, note), variation=dict(seed=9, amount=80, locks=v)) for l, v in [("ninguno", 0), *LOCKS.items(), ("todos", 127)]]
    _, wav = p.run("variaciones", jobs)
    loud = lambda name: max(lufs(wav(name)[int(t * SR):int((t + 0.4) * SR)], SR) for t in np.arange(0, 1.4, 0.1))
    far, peaks, same = [], [], []
    base = {i: loud(f"base{i}") for i in range(len(PRESETS))}
    for n in recipes:
        i = int(n[1:].split("_")[0])
        far.append((abs(loud(n) - base[i]), n))
        peaks.append((float(db(np.abs(wav(n)).max())), n))
        same.append(float(db(np.abs(wav(n) - wav(f"base{i}")).max() / np.abs(wav(f"base{i}")).max())))
    say(max(far)[0] < 7.5, f"variaciones: {len(recipes)}, y la que más se aleja en volumen de su original, {max(far)[0]:.1f} dB ({max(far)[1]}); el pico más alto, {max(peaks)[0]:.1f} dBFS")
    say(max(peaks)[0] < 0, f"y ninguna pasa de 0 dBFS ({max(peaks)[0]:.1f})")
    say(sum(s > -20 for s in same) > 0.95 * len(same), f"y {sum(s > -20 for s in same)} de {len(same)} suenan distintas de su original")
    say(all(np.array_equal(wav(n), wav("otra_" + n)) for n in some), "y con la misma semilla sale exactamente la misma")
    path = os.path.join(p.folder, "variaciones", "variaciones.jsonl")
    if not os.path.exists(path): return             # dentro de Valley, los candados se miran en la autoprueba
    rows = {r["name"]: r for r in map(json.loads, open(path, encoding="utf8"))}
    free = set(rows["candado_ninguno"]["changed"])
    kept = {l: free - set(rows[f"candado_{l}"]["changed"]) for l in LOCKS}
    looks = dict(Sources=lambda k: k.startswith(("osc", "table", "sub")), Filters=lambda k: k.startswith(("filter", "sat")), Modulation=lambda k: k.startswith(("env", "lfo", "route", "mod", "seq", "drift", "variance", "follow")), Effects=lambda k: k.startswith("fx"))
    wrong = {l: sorted(k for k in rows[f"candado_{l}"]["changed"] if looks[l](k)) for l in looks}
    say(not any(wrong.values()) and all(kept[l] for l in looks), f"y cada candado guarda lo suyo {({k: v for k, v in wrong.items() if v} or '')}")
    say(not rows["candado_todos"]["changed"], "y con todos puestos no cambia nada")
    ms = sorted(r["ms"] for r in rows.values())
    print(f"  mandos que cambian: {np.median([len(r['changed']) for n, r in rows.items() if n in recipes]):.0f} de mediana · {ms[len(ms) // 2]:.0f} ms de mediana, {ms[-1]:.0f} la que más")


def bank(p):
    hold = [on(0.05, 36, 110)]
    sweep = [[float(t), "macro1", float(100 * t / 4)] for t in np.arange(0, 4, 0.02)]
    dry = dict(fxDelayOn=0, fxReverbOn=0)
    twice = [on(0.0, 60, 100), off(3.9, 60), on(4.0, 60, 100), off(7.9, 60)]
    chord = [on(0.0, n, 90) for n in (48, 55, 60, 63)] + [off(1.4, n) for n in (48, 55, 60, 63)]
    again = chord + [on(3.0, n, 90) for n in (48, 55, 60, 63)] + [off(4.4, n) for n in (48, 55, 60, 63)]
    steady = dict(drift=0, variance=0, macro1=0, oscARand=0, oscBRand=0, lfo1Trigger=0, fxChorusOn=0)
    _, wav = p.run("banco", [
        job("barrido", "Basalt Motion", 4.2, hold, moves=sweep, lfo1Phase=0), job("limpio", "Low Pressure Clean", 3, hold), job("calido", "Low Pressure", 3, hold), job("extremo", "Low Pressure Extreme", 3, hold),
        job("reinicio", "Split Current", 6.2, [on(0.0, 36), off(1.0, 36), on(3.0, 36), off(4.0, 36)], lfo1Trigger=0, lfo2Trigger=0, voiceMode=0, fxMultiOn=0), job("ancho", "Split Current", 3, hold, macro1=100),
        job("insectos", "Glass Insects", 8, twice, **dry), job("semilla", "Glass Insects", 8, twice, **dry, oscASeed=405, oscBSeed=78),
        job("masa", "Slow Fault", 46, [on(0.05, 36, 115), off(30, 36)]), job("estable", "Warm Circuit", 6, again, **steady), job("vivo", "Warm Circuit", 6, again)])
    fund = lambda y, a, b, hz: float(db(np.abs((y[int(a * SR):int(b * SR)].mean(1) * np.hanning(int(b * SR) - int(a * SR)) * np.exp(-2j * np.pi * hz * np.arange(int(b * SR) - int(a * SR)) / SR)).mean()) * 4))
    level = lambda y, a, b: float(db(np.sqrt((y[int(a * SR):int(b * SR)] ** 2).mean()) + 1e-12))
    mono = lambda y: lufs(np.repeat(y.mean(1)[:, None], 2, 1), SR) - lufs(y, SR)

    hz = 440 * 2 ** ((36 - 69) / 12)
    y = wav("barrido")
    base = [fund(y, t, t + 0.3, hz) for t in np.arange(0.3, 3.8, 0.25)]
    loud = [level(y, t, t + 0.25) for t in np.arange(0.3, 3.8, 0.125)]
    say(max(base) - min(base) < 3 and max(abs(a - b) for a, b in zip(loud, loud[1:])) < 3, f"Basalt Motion: al barrer Macro 1 la fundamental se mueve {max(base) - min(base):.1f} dB, y el volumen no da saltos (el mayor, {max(abs(a - b) for a, b in zip(loud, loud[1:])):.1f} dB)")

    only = lambda x: {k: v for k, v in PRESETS[x]["params"].items() if not k.startswith("sat") and k != "volume"}
    states = ["Low Pressure Clean", "Low Pressure", "Low Pressure Extreme"]
    s = [lufs(wav(n)[SR // 10:], SR) for n in ("limpio", "calido", "extremo")]
    say(only(states[0]) == only(states[1]) == only(states[2]) and all(PRESETS[n]["tables"] == PRESETS[states[0]]["tables"] for n in states), "Low Pressure: los tres estados solo cambian la saturación (y el volumen que los iguala)")
    say(max(abs(mono(wav(n))) for n in ("limpio", "calido", "extremo")) < 0.1 and max(s) - min(s) < 2, f"y suenan igual de fuertes ({', '.join(f'{v:.1f}' for v in s)} LUFS), sin perder nada en mono")

    y = wav("reinicio")
    a, b = y[:int(0.9 * SR)], y[3 * SR:3 * SR + int(0.9 * SR)]
    say(db(np.abs(a - b).max() / np.abs(a).max()) < -40, f"Split Current: cada nota empieza igual ({db(np.abs(a - b).max() / np.abs(a).max()):.0f} dB)")
    w = wav("ancho")
    low = np.fft.rfft(w[SR // 2:SR // 2 + 65536], axis=0)
    f = np.fft.rfftfreq(65536, 1 / SR)
    bass = (f > 25) & (f < 100)
    lost = 10 * np.log10((np.abs(low[bass].mean(1)) ** 2).sum() / ((np.abs(low[bass]) ** 2).sum() / 2))
    side = 10 * np.log10(((w[:, 0] - w[:, 1]) ** 2).sum() / ((w[:, 0] + w[:, 1]) ** 2).sum())
    say(lost > -0.5 and side > -14, f"y con la anchura a fondo el grave pierde {-lost:.2f} dB en mono (los lados, a {side:.0f} dB)")

    y, z = wav("insectos"), wav("semilla")
    a, b = y[:int(3.8 * SR)], y[4 * SR:4 * SR + int(3.8 * SR)]
    say(db(np.abs(a - b).max() / np.abs(a).max()) < -60 and db(np.abs(a - z[:len(a)]).max() / np.abs(a).max()) > -20, f"Glass Insects: con la misma semilla sale el mismo dibujo ({db(np.abs(a - b).max() / np.abs(a).max()):.0f} dB); con otra, otro")
    e = np.sqrt((a[:len(a) // 480 * 480].reshape(-1, 960) ** 2).mean(1))
    say((e < e.max() * 0.03).mean() > 0.12, f"y tiene silencios ({(e < e.max() * 0.03).mean() * 100:.0f} % del tiempo)")

    y = wav("masa")
    jumps = np.abs(np.diff(y.sum(1), n=2))
    steps = [float(jumps[int(t * SR):int((t + 0.25) * SR)].max()) for t in np.arange(0.3, 40, 0.25)]
    mass = [level(y, t, t + 2) for t in np.arange(2, 29, 2)]
    ending = [level(y, t, t + 1) for t in range(31, 45)]
    say(max(steps) < jumps[:SR // 4].max() and max(mass) - min(mass) < 9, f"Slow Fault: del golpe a la masa no hay clics, y dura los treinta segundos (se mueve {max(mass) - min(mass):.1f} dB)")
    say(all(b < a + 1 for a, b in zip(ending, ending[1:])) and ending[-1] < level(y, 26, 30) - 50, f"y se va sin escalones hasta {ending[-1]:.0f} dBFS")

    turn = lambda name: float(db(np.abs(wav(name)[:int(1.3 * SR)] - wav(name)[3 * SR:3 * SR + int(1.3 * SR)]).max() / np.abs(wav(name)).max()))
    say(turn("estable") < -50 and turn("vivo") > -25, f"Warm Circuit: sin Drift ni Variance, el mismo acorde sale igual ({turn('estable'):.0f} dB); con ellos, cada vez distinto ({turn('vivo'):.0f} dB)")
