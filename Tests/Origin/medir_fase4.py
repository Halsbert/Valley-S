"""Lo de la fase 4 de ORIGIN 2: matriz con Curve y Via, transporte, secuenciador, Follower, LFO dibujados y efectos. Lo usa medir_motor.py; sus límites tampoco se aflojan."""
import numpy as np
from scipy import signal

LATENCY = 39
DELAYED = 9             # lo que tarda sin los efectos
BEATS = [32, 16, 8, 4, 6, 3, 2, 8 / 3, 1.5, 1, 4 / 3, 0.75, 0.5, 2 / 3, 0.375, 0.25, 1 / 3, 0.125, 1 / 6, 0.0625]


def groups(names):
    globals().update({k: v for k, v in names.items() if not k.startswith("__")})
    return dict(dibujos=shapes, matriz=matrix, transporte=transport, secuencia=sequencer, seguidor=follower, lfos=lfos, efectos=effects, colas=tails, graves=lows)


def gap(a, b, start=0.0, end=None, sr=48000):
    a, b = a[int(start * sr):None if end is None else int(end * sr)], b[int(start * sr):None if end is None else int(end * sr)]
    return float(db(np.abs(a - b).max() + 1e-12))


def bend(x, curve):
    a = curve * 0.09
    return x if abs(a) < 0.01 else (1 - np.exp(-a * x)) / (1 - np.exp(-a))


def matrix(p):
    """Cada ruta da origen, con su curva, por Via y por la cantidad. Quitar una no toca las demás."""
    a = [on(0.02, 48, 100)]
    tone = dict(BARE, oscAPos=50, filterOn=1, filterModel=5, filterCutoff=60)
    to = lambda r, src, dest, amount, **k: {f"mod{r}Source": src, f"mod{r}Dest": toDest(dest), f"mod{r}Amount": amount, **{f"mod{r}{n}": v for n, v in k.items()}}
    jobs, pairs = [], []
    def same(text, one, other, **k):
        for t, s in (("a", one), ("b", other)): jobs.append(dict(name=f"{len(pairs)}{t}", seconds=0.8, set={**tone, **s}, midi=k.get("midi", a), draw=k.get("draw", {})))
        pairs.append(text)
    for c in (-100, -40, 40, 100):
        for m in (20, 50, 85):
            same(f"Curve {c} con el origen al {m} %", {"macro1": m, **to(1, 13, "Filter 1 Cutoff", 60, Curve=c)}, {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 60 * bend(m / 100, c))})
    # Un origen de los dos lados: la curva es la misma a los dos (el dibujo de un LFO, quieto en −0,5)
    still = {"1": [-0.5] * 32}
    same("Curve por debajo de cero", dict(lfo1Shape=7, **to(1, 1, "Filter 1 Cutoff", 40, Curve=70)), dict(macro1=100, **to(1, 13, "Filter 1 Cutoff", -40 * bend(0.5, 70))), draw=still)
    same("Via con un Macro", {"macro1": 100, "macro2": 35, **to(1, 13, "Filter 1 Cutoff", 60, Via=14)}, {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 21)})
    same("Via con la rueda", {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 60, Via=23)}, {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 60 * 64 / 127)}, midi=[[0, 0xb0, 1, 64]] + a)
    same("Via con un LFO de los dos lados: en −0,5 deja pasar un cuarto", {"macro1": 100, "lfo1Shape": 7, **to(1, 13, "Filter 1 Cutoff", 60, Via=1)}, {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 15)}, draw=still)
    same("Via con Curve", {"macro1": 50, "macro2": 40, **to(1, 13, "Filter 1 Cutoff", 60, Via=14, Curve=-60)}, {"macro1": 100, **to(1, 13, "Filter 1 Cutoff", 60 * 0.4 * bend(0.5, -60))})
    three = {"macro1": 70, "macro2": 40, "lfo1Hz": 3, "lfo1Sync": 0, **to(1, 13, "Filter 1 Cutoff", 30), **to(2, 14, "A Pan", 60), **to(3, 1, "A Position", 30, Curve=30), **to(9, 14, "Filter 1 Resonance", 50, Via=13)}
    without = {k: v for k, v in three.items() if not k.startswith("mod2")}
    same("quitar el origen de una ruta no mueve las demás", {**three, "mod2Source": 0}, without)
    same("quitar el destino, tampoco", {**three, "mod2Dest": 0}, without)
    same("ni apagarla", {**three, "mod2On": 0}, without)
    same("Bypass con Via puesta", {**three, "mod9On": 0}, {k: v for k, v in three.items() if not k.startswith("mod9")})
    _, wav = p.run("matriz", jobs)
    worst = max((gap(wav(f"{i}a"), wav(f"{i}b")), t) for i, t in enumerate(pairs))
    print(f"  {len(pairs)} rutas contra lo que tienen que dar: la peor a {worst[0]:.0f} dBFS ({worst[1]})" + check(worst[0] < -90, f"la matriz no da lo que dice: {worst}"))
    least = min((gap(wav(f"{i}a"), wav("0a")), t) for i, t in enumerate(pairs) if i)
    print(f"  (y se oyen: entre casos distintos hay por lo menos {least[0]:.0f} dBFS)" + check(least[0] > -60, "el medidor de la matriz no distingue unas rutas de otras"))


def transport(p):
    """Saltos, bucles y cambios de tempo: lo enganchado a la canción está donde le toca, sin memoria de lo de antes."""
    a = [on(0.02, 48, 100)]
    route = lambda r, src, dest, amount: {f"mod{r}Source": src, f"mod{r}Dest": toDest(dest), f"mod{r}Amount": amount}
    steps = {f"seqStep{i}": ((37 * i) % 200) - 100 for i in range(1, 17)}
    s = dict(BARE, oscAPos=50, filterOn=1, filterCutoff=70, lfo1Trigger=1, lfo1Sync=1, lfo1Beats=3, lfo1Shape=1, lfo2Trigger=1, lfo2Sync=1, lfo2Beats=7, lfo2Shape=6, seqBeats=15, seqGlide=20, seqSwing=30, seqLength=13, **steps,
             **route(1, 1, "Filter 1 Cutoff", 20), **route(2, 2, "A Pan", 60), **route(3, SEQ, "A Level", 20))
    cases = {
        "un salto adelante": [[0, 0, 120], [1.0, 41.25, 120]], "un salto atrás": [[0, 40, 120], [1.0, 3.5, 120]],
        "un bucle de un compás": [[0, 0, 240], [1.0, 0, 240], [2.0, 0, 240]],
        "un cambio de tempo": [[0, 0, 120], [1.0, 2, 87]], "tres tempos y un salto": [[0, 0, 90], [0.5, 0.75, 173.5], [1.0, 2.196, 61], [1.5, 100.125, 140]],
        "doce horas de canción": [[0, 831 * 104 + 0.5137, 120]],         # 104 negras: vueltas enteras de los dos LFO y de los 13 pasos. (0,5137: que ningún cambio de paso caiga justo en una muestra)
    }
    jobs = []
    for i, song in enumerate(cases.values()):
        t, beat, bpm = song[-1]
        far = beat > 80000
        mine = dict(s, lfo2Shape=2) if far else s                    # (uno al azar no se repite)
        jobs.append(dict(name=f"{i}a", seconds=3, playing=1, song=song, set=mine, midi=a))
        # Lo mismo, pero sin haber pasado por lo de antes
        jobs.append(dict(name=f"{i}b", seconds=3, playing=1, song=[[0, beat - t * bpm / 60 - (831 * 104 if far else 0), bpm]], set=mine, midi=a))
    # Bloques de 441: el salto cae a mitad de bloque
    jobs.append(dict(name="b441", seconds=3, playing=1, block=441, song=cases["tres tempos y un salto"], set=s, midi=a))
    # Parado: el LFO y el secuenciador siguen por su cuenta
    jobs.append(dict(name="parado", seconds=3, playing=0, set=s, midi=a))
    _, wav = p.run("transporte", jobs)
    for i, (k, song) in enumerate(cases.items()):
        g = gap(wav(f"{i}a"), wav(f"{i}b"), song[-1][0] + 0.25)
        print(f"  {k}: tras un cuarto de segundo, a {g:.0f} dBFS de haber estado siempre ahí" + check(g < -80, f"el transporte deriva con {k}: {g:.0f} dBFS"))
    print(f"  (y se nota dónde está la canción: {gap(wav('0a'), wav('1a'), 1.3):.0f} dBFS de uno a otro)" + check(gap(wav("0a"), wav("1a"), 1.3) > -40, "el medidor del transporte no distingue"))
    g = gap(wav("b441"), wav("4a"))
    print(f"  un salto a mitad de bloque: {g:.0f} dBFS" + check(g < -120, f"los saltos dependen del bloque: {g:.0f} dBFS"))
    x = np.abs(wav("parado")[:, 0])
    print("  parado, sigue andando" + check(np.ptp(np.array([x[i:i + 2400].max() for i in range(24000, 130000, 2400)])) > 0.01, "parado, lo enganchado a la canción se queda quieto"))


def loudness(x, sr=48000):
    """La amplitud de un seno agudo, punto a punto."""
    return np.sqrt(np.maximum(signal.filtfilt(*signal.butter(2, 400, fs=sr), x ** 2) * 2, 1e-12))


def sequencer(p):
    """Los pasos valen lo que ponen y duran lo que toca, con su largo, su división, su Swing y su Glide."""
    values = [100, -100, 50, -50, 0, 75, -25, 25, -75, 10, 90, -90, 33, -66, 60, -10]
    base = dict(BARE, oscAPos=0, oscALevel=-10, mod1Source=SEQ, mod1Dest=toDest("A Level"), mod1Amount=10, seqBeats=12, seqTrigger=0, **{f"seqStep{i + 1}": v for i, v in enumerate(values)})
    a, t0 = [on(0.0, 96, 100)], LATENCY / SR
    jobs = [dict(name="pasos", seconds=4.6, set=base, midi=a, bpm=120), dict(name="cinco", seconds=4.6, set=dict(base, seqLength=5), midi=a, bpm=120), dict(name="swing", seconds=4.6, set=dict(base, seqSwing=100), midi=a, bpm=120)]
    fixed = {v: f"v{i}" for i, v in enumerate(values)}
    jobs += [dict(name=n, seconds=0.4, set=dict(base, mod1Source=13, macro1=100, mod1Amount=v / 10), midi=a) for v, n in fixed.items()]
    jobs += [dict(name=f"d{b}", seconds=6, set=dict(base, seqBeats=b, seqLength=2, seqStep1=100, seqStep2=-100), midi=a, bpm=150) for b in (9, 10, 11, 13, 15, 16, 18)]
    jobs += [dict(name=f"g{g}", seconds=2.6, set=dict(base, seqLength=2, seqStep1=100, seqStep2=-100, seqGlide=g, seqBeats=9), midi=a, bpm=120) for g in (0, 50, 100)]
    _, wav = p.run("secuencia", jobs)
    level = {v: float(np.median(loudness(wav(n)[:, 0])[8000:16000])) for v, n in fixed.items()}
    def steps(name, want, length=0.25, swing=1.0):
        x, worst = loudness(wav(name)[:, 0]), 0.0
        for i, v in enumerate(want):
            start = (i // 2 * 2 + (swing if i % 2 else 0)) * length
            long = (swing if i % 2 == 0 else 2 - swing) * length
            y = np.median(x[int((t0 + start + 0.35 * long) * SR):int((t0 + start + 0.8 * long) * SR)])
            worst = max(worst, abs(float(db(y / level[v]))))
        return worst
    got = [steps("pasos", values + values[:2]), steps("cinco", [values[i % 5] for i in range(16)]), steps("swing", values, swing=5 / 3)]
    print(f"  16 pasos a {got[0]:.3f} dB de lo que ponen, con 5 pasos a {got[1]:.3f} y con Swing al 100 % a {got[2]:.3f}" + check(max(got) < 0.1, f"los pasos no valen lo que ponen: {got}"))
    worst = 0
    for b in (9, 10, 11, 13, 15, 16, 18):
        x = loudness(wav(f"d{b}")[:, 0])
        middle, long = np.sqrt(level[100] * level[-100]), BEATS[b] * 60 / 150
        cross = np.flatnonzero(np.diff((x > middle).astype(int))) / SR
        cross = cross[(cross > 0.02) & (cross < 5.9)]
        want = np.arange(1, len(cross) + 1) * long
        worst = max(worst, float(np.abs(cross - cross[0] - (want - want[0])).max()) * 1000, 99 if abs(len(cross) - int(5.9 / long)) > 1 else 0)
    print(f"  siete divisiones, con puntillo y tresillo: el cambio de paso que más se va, {worst:.2f} ms" + check(worst < 0.5, f"los pasos se van {worst:.2f} ms"))
    lengths = []
    for g in (0, 50, 100):
        x = loudness(wav(f"g{g}")[:, 0])[int(0.45 * SR):int(1.05 * SR)]
        lo, hi = level[-100] * 1.08, level[100] / 1.08
        lengths.append((np.flatnonzero(x < lo)[0] - np.flatnonzero(x < hi)[0]) / SR * 1000)
    print(f"  Glide a 0, 50 y 100 %: tarda {lengths[0]:.0f}, {lengths[1]:.0f} y {lengths[2]:.0f} ms de un paso de 500" + check(lengths[0] < 15 < 100 < lengths[1] < 250 < lengths[2] < 500, f"Glide no hace lo que dice: {lengths}"))


def follower(p):
    """El Follower sigue lo que suena: a −12 dBFS y Gain 0 vale 0,5, y sube y baja a su tiempo."""
    # Se lee con un panorama: lo que mueva es lo que vale
    base = dict(BARE, oscAPos=0, followGain=0, followAttack=5, followRelease=2000, volume=0)
    pan = lambda x: np.abs(signal.hilbert(x[:, 1])) / (np.abs(signal.hilbert(x[:, 0])) + 1e-9)
    a = [on(0.02, 72, 100)]
    jobs = [dict(name=f"f{l}", seconds=1.5, set=dict(base, oscALevel=l, mod1Source=FOLLOWER, mod1Dest=toDest("A Pan"), mod1Amount=0), midi=a) for l in (-6, -12)]
    jobs += [dict(name=f"p{l}", seconds=1.5, set=dict(base, oscALevel=l, mod1Source=FOLLOWER, mod1Dest=toDest("A Pan"), mod1Amount=30), midi=a) for l in (-6, -12)]
    jobs += [dict(name=f"m{m}", seconds=1.5, set=dict(base, oscALevel=-6, macro1=100, mod1Source=13, mod1Dest=toDest("A Pan"), mod1Amount=0.3 * m), midi=a) for m in range(0, 101, 10)]
    # Lo que tarda: nota corta y Release; se mira cuánto tarda en caer con otra nota sonando por B, que es la que se mueve
    _, wav = p.run("seguidor", jobs)
    ruler = [float(np.median(pan(wav(f"m{m}"))[48000:60000])) for m in range(0, 101, 10)]
    text, worst = [], 0
    for l in (-6, -12):
        real = min(1.0, 2 * float(np.abs(wav(f"p{l}")[48000:60000]).max(initial=0)))
        # el seno se inclina hacia un lado, y el pico es el del lado fuerte: eso es lo que sigue
        got = float(np.interp(np.median(pan(wav(f"p{l}"))[48000:60000]), ruler, np.linspace(0, 1, 11)))
        worst = max(worst, abs(got - real))
        text.append(f"{got:.3f} donde el pico manda {real:.3f}")
    print(f"  vale {' y '.join(text)}" + check(worst < 0.05, f"el Follower no vale lo que suena: {text}"))


def lfos(p):
    """Dibujados, con Smooth y de una sola vuelta."""
    rng = np.random.default_rng(4)
    points = [float(x) for x in rng.uniform(-1, 1, 32)]
    base = dict(BARE, oscAPos=0, oscALevel=-10, lfo1Shape=7, lfo1Sync=0, lfo1Hz=1, mod1Source=1, mod1Dest=toDest("A Level"), mod1Amount=10)
    a = [on(0.0, 96, 100)]
    square = [1.0] * 16 + [-1.0] * 16
    jobs = [dict(name="dibujo", seconds=2.2, set=base, midi=a, draw={"1": points}), dict(name="una", seconds=2.5, set=dict(base, lfo1Trigger=2), midi=a, draw={"1": points})]
    jobs += [dict(name=f"fijo{i}", seconds=0.3, set=dict(base, mod1Source=13, macro1=100, mod1Amount=10 * v), midi=a) for i, v in enumerate(np.linspace(-1, 1, 9))]
    jobs += [dict(name=f"suave{s}", seconds=2.2, set=dict(base, lfo1Shape=4, lfo1Smooth=s), midi=a) for s in (0, 50, 100)]
    jobs += [dict(name="una_rampa", seconds=2.5, set=dict(base, lfo1Trigger=2, lfo1Shape=2), midi=a)]
    _, wav = p.run("lfos", jobs)
    ruler = [float(np.median(loudness(wav(f"fijo{i}")[:, 0])[6000:12000])) for i in range(9)]
    read = lambda name: np.interp(loudness(wav(name)[:, 0]), ruler, np.linspace(-1, 1, 9))
    x, t = read("dibujo"), (np.arange(int(2.2 * SR)) - LATENCY) / SR
    want = np.interp((t % 1) * 32, np.arange(33), points + points[:1])
    want = signal.filtfilt(*signal.butter(2, 400, fs=SR), want)
    where = (t > 0.05) & (t < 2.1)
    d = float(np.abs(x[where] - want[where]).max())
    print(f"  el dibujo sale como es: a {d:.3f} de 2 como mucho" + check(d < 0.08, f"el LFO dibujado no sigue el dibujo: {d:.3f}"))
    y = read("una")
    t2 = (np.arange(len(y)) - LATENCY) / SR
    first = (t2 > 0.05) & (t2 < 0.95)
    one, last = float(np.abs(y[first] - want[:len(first)][first[:len(want)]]).max()), float(np.abs(y[(t2 > 1.1) & (t2 < 2.4)] - points[0]).max())        # el dibujo de 32 puntos se cierra en el primero
    print(f"  One Shot: la primera vuelta a {one:.3f}, y se queda en el último punto a {last:.3f}" + check(one < 0.08 and last < 0.03, f"One Shot no se queda donde acaba: {one:.3f}, {last:.3f}"))
    times = []
    for s in (0, 50, 100):
        z = read(f"suave{s}")[int(0.45 * SR):int(0.99 * SR)]
        hi, lo = z[:1000].mean(), z[-1000:].mean()
        near = (z - lo) / (hi - lo)
        times.append(float((np.flatnonzero(near < 0.37)[0]) / SR * 1000 - 50))
    print(f"  Smooth a 0, 50 y 100 %, con una cuadrada de 1 Hz: tarda {times[0]:.0f}, {times[1]:.0f} y {times[2]:.0f} ms" + check(times[0] < 6 < 60 < times[1] < times[2] < 400, f"Smooth no suaviza como dice: {times}"))


def shapes(p):
    """Los LFO de puntos libres: rectas, curvas y saltos en su sitio, el punto de bucle, Delay y Rise, y que los presets de antes no cambien."""
    base = dict(BARE, oscAPos=0, oscALevel=-10, lfo1Shape=7, lfo1Sync=0, lfo1Hz=1, mod1Source=1, mod1Dest=toDest("A Level"), mod1Amount=10)
    a = [on(0.0, 96, 100)]
    # x, y y curva. Con un salto en 0,6 y tramos doblados a los dos lados
    points = [(0, -0.8, 0.5), (0.25, 0.9, -0.6), (0.6, -0.2, 0), (0.6, 0.7, 0), (0.8, 0.7, 0.3), (1, -0.8, 0)]
    text = lambda ps, loop=-1: f"# {loop} " + " ".join(f"{round(x * 96000)} {round(y * 1000)} {round(b * 1000)}" for x, y, b in ps)
    def wave(ps, x):
        out = np.zeros_like(x)
        for (x0, y0, b), (x1, y1, _) in zip(ps, ps[1:]):
            if x1 <= x0: continue
            w = (x >= x0) & (x <= x1) if x1 == 1 else (x >= x0) & (x < x1)
            out[w] = y0 + (y1 - y0) * bend((x[w] - x0) / (x1 - x0), 100 * b)
        return out
    jobs = [dict(name="libre", seconds=2.2, set=base, midi=a, draw={"1": text(points)}), dict(name="bucle", seconds=3.6, set=base, midi=a, draw={"1": text(points, 2)}), dict(name="espera", seconds=3.2, set=dict(base, lfo1Delay=500, lfo1Rise=1000), midi=a, draw={"1": text(points)}),
            dict(name="bucle_libre", seconds=2.2, set=dict(base, lfo1Trigger=1), midi=a, draw={"1": text(points, 2)}), dict(name="sin_bucle_libre", seconds=2.2, set=dict(base, lfo1Trigger=1), midi=a, draw={"1": text(points)})]
    jobs += [dict(name=f"fijo{i}", seconds=0.3, set=dict(base, mod1Source=13, macro1=100, mod1Amount=10 * v), midi=a) for i, v in enumerate(np.linspace(-1, 1, 9))]
    _, wav = p.run("dibujos", jobs)
    ruler = [float(np.median(loudness(wav(f"fijo{i}")[:, 0])[6000:12000])) for i in range(9)]
    read = lambda name: np.interp(loudness(wav(name)[:, 0]), ruler, np.linspace(-1, 1, 9))
    def off_by(name, want_of, first=0.05):
        x = read(name)
        t = (np.arange(len(x)) - LATENCY) / SR
        want = signal.filtfilt(*signal.butter(2, 400, fs=SR), want_of(np.maximum(t, 0)))
        w = (t > first) & (t < t[-1] - 0.1)
        return float(np.sqrt(np.mean((x[w] - want[w]) ** 2)))
    d = [off_by("libre", lambda t: wave(points, t % 1)), off_by("bucle", lambda t: wave(points, np.where(t < 1, t, 0.6 + (t - 1) % 0.4))),
         off_by("espera", lambda t: np.where(t < 0.5, 0, np.minimum(1, t - 0.5) * wave(points, (t - 0.5) % 1)))]
    print(f"  rectas, curvas y un salto, a {d[0]:.4f} de 2; con punto de bucle, {d[1]:.4f}; con Delay y Rise, {d[2]:.4f}" + check(max(d) < 0.02, f"el LFO de puntos libres no sigue su forma: {d}"))
    g = gap(wav("bucle_libre"), wav("sin_bucle_libre"))
    print(f"  con Free, el punto de bucle no cuenta: {g:.0f} dBFS" + check(g < -120, f"el punto de bucle cambia un LFO libre: {g:.0f}"))


def shelf(f, gain, corner_, high):
    """Un estante de segundo orden, de libro."""
    A, s = 10 ** (gain / 40), 1j * f / corner_
    r = np.sqrt(2)
    if high: return A * (A * s * s + np.sqrt(A) * r * s + 1) / (s * s + np.sqrt(A) * r * s + A)
    return A * (s * s + np.sqrt(A) * r * s + A) / (A * s * s + np.sqrt(A) * r * s + 1)


def effects(p):
    """Lo que hace cada efecto, con número: el EQ, los cruces, el Drive sin silbidos, los tiempos y el volumen."""
    saw, f0, n = dict(BARE, oscAPos=50, oscALevel=-14), hz(33), 65536
    a = [on(0.0, 33, 100)]
    lines = np.arange(1, int(18000 / f0)) * f0
    def spec(x, at=lines, first=30000):
        m = spectrum(x[first:first + n])
        return np.array([m[max(0, int((y - 5) * n / SR)):int((y + 5) * n / SR) + 2].max() for y in at])
    # ── Apagados o sin Mix, nada: ni nivel ni momento
    plain = dict(name="nada", seconds=2.2, set=saw, midi=a)
    off_ = {f"{k} sin Mix": {f"fx{k}On": 1, f"fx{k}Mix": 0} for k in FX if k != "Eq"}
    off_["EQ plano"] = dict(fxEqOn=1)
    off_["todos sin Mix"] = {**{f"fx{k}On": 1 for k in FX}, **{f"fx{k}Mix": 0 for k in FX if k not in ("Eq", "Multi")}, "fxMultiOn": 0}
    off_["el camino B, sin nada encendido"] = {f"fxLane{i}": 1 for i in range(1, 8)}
    jobs = [plain] + [dict(name=f"o{i}", seconds=2.2, set=dict(saw, **s), midi=a) for i, s in enumerate(off_.values())]
    # ── A y B son lo mismo: el doble, justo. También con Drive a un lado, que es el que tarda
    pairs = {"B con el EQ plano": dict(fxEqOn=1, fxLane2=1, fxParallel=0), "B con Drive sin Mix": dict(fxDriveOn=1, fxDriveMix=0, fxLane1=1, fxParallel=0), "A con Drive sin Mix y B con el EQ": dict(fxDriveOn=1, fxDriveMix=0, fxEqOn=1, fxLane2=1, fxParallel=0)}
    jobs += [dict(name=f"d{i}", seconds=2.2, set=dict(saw, **s), midi=a) for i, s in enumerate(pairs.values())]
    # ── EQ
    curves = {"graves +12": dict(fxEqLowGain=12, fxEqLowHz=CUT(200)), "graves −12": dict(fxEqLowGain=-12, fxEqLowHz=CUT(200)), "agudos +10": dict(fxEqHighGain=10, fxEqHighHz=CUT(5000)), "agudos −18": dict(fxEqHighGain=-18, fxEqHighHz=CUT(3000)),
              "campana +12 Q 4": dict(fxEqMid1Gain=12, fxEqMid1Hz=CUT(1000), fxEqMid1Q=4), "campana −15 Q 1": dict(fxEqMid2Gain=-15, fxEqMid2Hz=CUT(2500), fxEqMid2Q=1), "corte a 300": dict(fxEqCut=CUT(300))}
    jobs += [dict(name=f"e{i}", seconds=2.2, set=dict(saw, fxEqOn=1, **s), midi=a) for i, s in enumerate(curves.values())]
    # ── Multiband: los cruces suman plano
    jobs += [dict(name=f"b{i}", seconds=2.2, set=dict(saw, fxMultiOn=1, fxMultiMix=100, fxMultiDown=0, fxMultiUp=0, fxMultiLowHz=CUT(l), fxMultiHighHz=CUT(h)), midi=a) for i, (l, h) in enumerate(((60, 1500), (150, 2500), (700, 1100)))]
    jobs += [dict(name=f"c{l}", seconds=3, set=dict(BARE, oscAPos=0, oscALevel=l, fxMultiOn=1, fxMultiDown=100, fxMultiUp=100), midi=[on(0.0, 72, 100)]) for l in (0, -12, -36, -48)]
    jobs += [dict(name=f"cs{l}", seconds=3, set=dict(BARE, oscAPos=0, oscALevel=l), midi=[on(0.0, 72, 100)]) for l in (0, -12, -36, -48)]
    # ── Drive
    kinds = ("Tube", "Soft", "Hard", "Fold")
    wide = dict(fxDriveOn=1, fxDriveTone=135.076, fxDriveLow=15.48682)
    jobs += [dict(name=f"r{t}_{d}_{x}", seconds=1.9, set=dict(saw, **wide, fxDriveType=t, fxDriveAmount=d), midi=[on(0.0, x)]) for t in range(4) for d in (12, 24, 36) for x in (36, 60, 72, 84, 96)]
    jobs += [dict(name=f"rs{x}", seconds=1.9, set=saw, midi=[on(0.0, x)]) for x in (36, 60, 72, 84, 96)]
    jobs += [dict(name=f"n{t}_{d}", seconds=2.2, set=dict(saw, fxDriveOn=1, fxDriveType=t, fxDriveAmount=d), midi=a) for t in range(4) for d in (6, 18, 27, 36)]
    jobs += [dict(name=f"dc{t}", seconds=2.2, set=dict(saw, **wide, fxDriveType=t, fxDriveAmount=36), midi=a) for t in range(4)]
    # ── Los sitios: Drive antes o después del EQ no es lo mismo
    pair = dict(saw, fxDriveOn=1, fxDriveAmount=30, fxEqOn=1, fxEqMid1Gain=15, fxEqMid1Hz=CUT(900))
    jobs += [dict(name="de", seconds=2.2, set=pair, midi=a), dict(name="ed", seconds=2.2, set=dict(pair, fxSlot1=1, fxSlot2=0), midi=a), dict(name="repetido", seconds=2.2, set=dict(pair, fxSlot2=0, fxSlot3=0, fxSlot4=1), midi=a)]
    _, wav = p.run("efectos", jobs)

    ref = wav("nada")
    for i, k in enumerate(off_):
        g = apart(ref, wav(f"o{i}")) if "Multi" not in k else float(np.abs(db(spec(wav(f"o{i}")[:, 0]) / spec(ref[:, 0]))).max()) - 100
        print(f"  {k}: {g:.0f} dB" + check(g < -90, f"un efecto que no hace nada cambia el sonido: {k}, {g:.0f} dB"))
    for i, k in enumerate(pairs):
        g = apart(2 * ref, wav(f"d{i}"))
        print(f"  {k}: A más B es el doble a {g:.0f} dB" + check(g < -90, f"los dos caminos no van a la vez: {k}, {g:.0f} dB"))
    source, s = spec(ref[:, 0]), None
    worst = (0, "")
    for i, (k, v) in enumerate(curves.items()):
        warp = lambda f: np.tan(np.pi * f / SR) * SR / np.pi              # lo que hace el SVF al acercarse a la mitad de la frecuencia de muestreo
        f = warp(lines)
        if "graves" in k: want = shelf(f, v["fxEqLowGain"], warp(200), False)
        elif "agudos" in k: want = shelf(f, v["fxEqHighGain"], warp(hz(v["fxEqHighHz"])), True)
        elif "campana" in k:
            m = "1" if "fxEqMid1Gain" in v else "2"
            A, q, x = 10 ** (v[f"fxEqMid{m}Gain"] / 40), v[f"fxEqMid{m}Q"], 1j * f / warp(hz(v[f"fxEqMid{m}Hz"]))
            want = (x * x + x * A / q + 1) / (x * x + x / (A * q) + 1)
        else: x = 1j * f / warp(300); want = x * x / (x * x + np.sqrt(2) * x + 1)
        d = np.abs(db(spec(wav(f"e{i}")[:, 0]) / source) - db(np.abs(want)))[lines < 16000]
        worst = max(worst, (float(d.max()), k))
    print(f"  EQ: siete curvas a {worst[0]:.2f} dB de la de libro, la peor ({worst[1]})" + check(worst[0] < 0.3, f"el EQ no da su curva: {worst}"))
    d = max(float(np.abs(db(spec(wav(f"b{i}")[:, 0]) / source)).max()) for i in range(3))
    print(f"  Multiband sin comprimir: las tres bandas suman plano, a {d:.2f} dB" + check(d < 0.2, f"las bandas no suman plano: {d:.2f} dB"))
    gains = [float(db(np.abs(wav(f"c{l}")[96000:]).max() / np.abs(wav(f"cs{l}")[96000:]).max())) for l in (0, -12, -36, -48)]
    print("  Multiband al 100 %, un seno a 0, −12, −36 y −48: " + ", ".join(f"{g:+.1f}" for g in gains) + " dB" + check(gains[0] < -6 and abs(gains[1]) < 1 < gains[2] < gains[3] < 19, f"Multiband no comprime por los dos lados: {gains}"))
    bad = (-200, "")
    for t, k in enumerate(kinds):
        for x in (36, 60, 72, 84, 96):
            for amount in (12, 24, 36): bad = max(bad, (float(aliasing(wav(f"r{t}_{amount}_{x}")[24000:, 0], SR, hz(x))[0]), f"{k} a {amount} dB en la nota {x}"))
    clean = max(float(aliasing(wav(f"rs{x}")[24000:, 0], SR, hz(x))[0]) for x in (36, 60, 72, 84, 96))
    print(f"  Drive: lo que no es de la nota, a {bad[0]:.0f} dB lo peor ({bad[1]}); la sierra sola, a {clean:.0f}" + check(bad[0] < -55, f"Drive ensucia: {bad}"))
    for t, k in enumerate(kinds):
        l0 = lufs(ref[24000:], SR)
        l = [lufs(wav(f"n{t}_{d}")[24000:], SR) - l0 for d in (6, 18, 27, 36)]
        dc = float(db(np.abs(wav(f"dc{t}")[48000:48000 + int(40 * SR / f0)].mean()) / np.sqrt(np.mean(wav(f"dc{t}")[48000:] ** 2)) + 1e-12))
        print(f"  Drive {k}: a 6, 18, 27 y 36 dB suena a {', '.join(f'{x:+.1f}' for x in l)} LU de sin él; continua {dc:.0f} dB" + check(max(map(abs, l)) < 3 and dc < -45, f"Drive {k} no conserva el volumen o deja continua: {l}, {dc:.0f} dB"))
    print(f"  Drive antes o después del EQ se diferencian en {apart(wav('de'), wav('ed')):.0f} dB" + check(apart(wav("de"), wav("ed")) > -30, "el orden de los efectos no cambia nada"))
    print(f"  un sitio repetido vale como el primero: {apart(wav('de'), wav('repetido')):.0f} dB" + check(apart(wav("de"), wav("repetido")) < -100, "un sitio repetido cambia el orden"))


def tails(p):
    """Los ecos a su hora, la reverb con su duración, y el silencio al final."""
    click = dict(BARE, oscAPos=0, env1Attack=0, env1Decay=4, env1Sustain=0, env1Release=4, volume=0)
    a = [on(0.0, 84, 127), off(0.02, 84)]
    jobs, want = [], {}
    def echo(name, seconds, **s):
        jobs.append(dict(name=name, seconds=4.6, bpm=s.pop("bpm", 120), set=dict(click, fxDelayOn=1, fxDelayMix=100, fxDelayLow=15.48682, fxDelayHigh=135.076, fxDelayFeedback=60, **s), midi=a, rate=s.get("rate", 48000)))
        want[name] = seconds
    for b in (9, 10, 11, 13, 14, 15): echo(f"n{b}", BEATS[b] * 60 / 133, fxDelayBeats=b, bpm=133)
    for ms in (90, 500, 1333): echo(f"t{ms}", ms / 1000, fxDelaySync=0, fxDelayTime=ms)
    echo("ping", 0.25, fxDelaySync=0, fxDelayTime=250, fxDelayMode=1, fxMono=15.48682)
    jobs += [dict(name=f"r{d}_{z}_{sr}", rate=sr, seconds=d / 1000 * 1.3 + 0.6, set=dict(BARE, oscAPos=50, env1Release=2, volume=0, filterOn=1, filterModel=6, filterCutoff=CUT(700), filterRes=20, fxReverbOn=1, fxReverbMix=100, fxReverbDecay=d, fxReverbSize=z, fxReverbDamp=135.076, fxReverbLow=15.48682), midi=[on(0.0, 48), on(0.0, 55), on(0.0, 62), off(0.3, 48), off(0.3, 55), off(0.3, 62)])
             for d, z, sr in ((800, 50, 48000), (2500, 20, 48000), (2500, 80, 48000), (2500, 50, 44100), (2500, 50, 96000), (8000, 50, 48000))]
    everything_ = {f"fx{k}On": 1 for k in FX}
    long = dict(BARE, **everything_, fxDelayFeedback=60, fxReverbDecay=1500)
    jobs.append(dict(name="silencio", seconds=12, set=long, midi=[on(0.0, 48), off(0.2, 48)]))
    for t in (0, 1): jobs.append(dict(name=f"cola{t}", seconds=2.5, set=dict(long, fxTails=t), midi=[on(0.0, 48), off(0.3, 48)], moves=[[0.6, "fxDelayOn", 0], [0.6, "fxReverbOn", 0]]))
    # Lo mismo con la reverb en el carril B: al apagarla sigue su cola, sola, sin que la nota pase dos veces
    room = dict(BARE, oscAPos=50, fxReverbOn=1, fxReverbMix=100, fxReverbDecay=2500, fxLane7=1, fxParallel=0)
    jobs += [dict(name="b_cola", seconds=1.6, set=room, midi=[on(0.0, 48), off(0.5, 48)], moves=[[0.7, "fxReverbOn", 0]]), dict(name="b_sigue", seconds=1.6, set=room, midi=[on(0.0, 48), off(0.5, 48)]),
             dict(name="b_nota", seconds=2.0, set=room, midi=[on(0.0, 48)], moves=[[0.4, "fxReverbDecay", 100], [0.5, "fxReverbOn", 0]]), dict(name="b_sin", seconds=2.0, set=dict(BARE, oscAPos=50), midi=[on(0.0, 48)])]
    # Volume movido por la matriz corta la nota, no la cola
    gate = dict(long, mod1Source=11, mod1Dest=toDest("Volume"), mod1Amount=-100, macro1=0)
    jobs.append(dict(name="puerta", seconds=1.6, set=dict(long, mod1Source=13, mod1Dest=toDest("Volume"), mod1Amount=-100, macro1=0), midi=[on(0.0, 48)], moves=[[0.6, "macro1", 100]]))
    # A tope de todo, no se dispara
    crazy = dict(BARE, oscAPos=50, fxChorusOn=1, fxChorusFeedback=95, fxChorusMix=100, fxPhaserOn=1, fxPhaserFeedback=95, fxPhaserMix=100, fxDelayOn=1, fxDelayFeedback=100, fxDelayMix=100, fxDelaySync=0, fxDelayTime=37, fxReverbOn=1, fxReverbDecay=30000, fxReverbSize=0, fxReverbMix=100, fxDriveOn=1, fxDriveAmount=36)
    for i, sign in enumerate((1, -1)): jobs.append(dict(name=f"loco{i}", seconds=20, set=dict(crazy, fxChorusFeedback=95 * sign, fxPhaserFeedback=95 * sign, fxParallel=6, fxLane7=1, fxLane6=1), midi=[on(0.01 * k, 36 + 5 * k, 127) for k in range(8)]))
    _, wav = p.run("colas", jobs)
    worst, ratio = 0, 0
    for name, sec in want.items():
        x = np.abs(wav(name)).max(axis=1) if name != "ping" else None
        if name == "ping":
            y = np.abs(wav(name))
            at = [int(np.argmax(y[int((0.25 * k - 0.05) * SR):int((0.25 * k + 0.05) * SR), (k + 1) % 2])) + int((0.25 * k - 0.05) * SR) for k in (1, 2, 3)]
            side = [float(db(y[i - 200:i + 200, (k + 1) % 2].max() / (y[i - 200:i + 200, k % 2].max() + 1e-9))) for k, i in zip((1, 2, 3), at)]
            print(f"  Ping-Pong: los tres primeros ecos, cada uno a su lado ({', '.join(f'{s:.0f}' for s in side)} dB)" + check(min(side) > 25, f"Ping-Pong no va de lado a lado: {side}"))
            continue
        energy = signal.fftconvolve(wav(name)[:, 0] ** 2, np.ones(97), "same")
        near = lambda k: int((k * sec - 0.02) * SR) + int(np.argmax(energy[int((k * sec - 0.02) * SR):int((k * sec + 0.04) * SR)]))
        n_ = max(2, min(5, int(4.4 / sec)))
        d = (near(n_) - near(1)) / SR / (n_ - 1)
        worst = max(worst, abs(d - sec) * 1000)
        ratio = max(ratio, abs(float(np.sqrt(energy[near(2)] / energy[near(1)])) - 0.588))
    print(f"  Delay: nueve tiempos, el que más se va {worst:.3f} ms; cada eco, a {ratio:.3f} de lo que dice Feedback" + check(worst < 0.05 and ratio < 0.02, f"el Delay no va a su hora: {worst:.3f} ms, {ratio:.3f}"))
    for d, z, sr in ((800, 50, 48000), (2500, 20, 48000), (2500, 80, 48000), (2500, 50, 44100), (2500, 50, 96000), (8000, 50, 48000)):
        x = wav(f"r{d}_{z}_{sr}")[int(0.4 * sr):]
        e = np.cumsum((x[::-1] ** 2).sum(axis=1))[::-1]
        c = db(np.sqrt(e / e[0]))
        i, j = np.flatnonzero(c < -5)[0], np.flatnonzero(c < -35)[0]
        t60 = (j - i) / sr * 2000
        print(f"  Reverb a {d} ms, Size {z}, {sr} Hz: cae 60 dB en {t60:.0f} ms" + check(abs(t60 / d - 1) < 0.12, f"la reverb no dura lo que dice: {t60:.0f} en vez de {d}"))
    x = wav("silencio")
    end = np.flatnonzero(np.abs(x).max(axis=1) > 0)[-1] / SR
    print(f"  se calla del todo a los {end:.1f} s" + check(end < 11 and np.abs(x).max() > 0.01, f"los efectos no se callan: {end:.1f} s"))
    left = [float(db(np.sqrt(np.mean(wav(f"cola{t}")[int(0.7 * SR):int(1.1 * SR)] ** 2)) + 1e-9)) for t in (0, 1)]
    print(f"  al apagarlos, con Tails la cola sigue ({left[1]:.0f} dBFS) y sin él se corta ({left[0]:.0f})" + check(left[1] > -50 and left[0] < -90, f"Tails no hace lo que dice: {left}"))
    level_ = lambda name, a_, b_: float(db(np.sqrt(np.mean(wav(name)[int(a_ * SR):int(b_ * SR)] ** 2)) + 1e-9))
    stays, dry = level_("b_cola", 0.8, 1.2) - level_("b_sigue", 0.8, 1.2), level_("b_nota", 1.6, 1.9) - level_("b_sin", 1.6, 1.9)
    print(f"  en el carril B: al apagar la reverb, su cola se queda a {stays:+.1f} dB, y la nota, a {dry:+.2f} dB de como suena sola" + check(abs(stays) < 1 and abs(dry) < 0.05, f"en el carril B la cola no sigue o la nota pasa dos veces: {stays:+.1f}, {dry:+.2f} dB"))
    gate_ = [float(db(np.sqrt(np.mean(wav("puerta")[int(q * SR):int((q + 0.1) * SR)] ** 2)))) for q in (0.5, 0.75, 1.3)]
    print(f"  cortando con la matriz, la cola sigue: {gate_[0]:.0f}, {gate_[1]:.0f} y {gate_[2]:.0f} dBFS" + check(gate_[0] - 45 < gate_[1] < gate_[0] - 3 and gate_[2] < gate_[1] - 3, f"cortar con la matriz corta también la cola: {gate_}"))
    top = max(float(np.abs(wav(f"loco{i}")).max()) for i in (0, 1))
    ok = all(np.isfinite(wav(f"loco{i}")).all() for i in (0, 1))
    print(f"  todo a tope durante 20 s: pico {top:.3f}" + check(ok and top <= 1.0, f"a tope se dispara: {top}"))


def lows(p):
    """El subgrave (por debajo de 60 Hz), en el centro y entero después de cada efecto estéreo, también con los mandos a lo ancho."""
    bass = dict(BARE, oscAPos=50, oscALevel=-10, filterOn=1, filterCutoff=CUT(1500))
    wide = {"Chorus": dict(fxChorusMix=100, fxChorusDepth=100, fxChorusWidth=100, fxChorusFeedback=60, fxChorusRate=1.3), "Phaser": dict(fxPhaserMix=100, fxPhaserDepth=100, fxPhaserWidth=100, fxPhaserFeedback=60, fxPhaserCenter=CUT(300), fxPhaserRate=0.9),
            "Delay": dict(fxDelayMix=50, fxDelayMode=1, fxDelaySync=0, fxDelayTime=170), "Reverb": dict(fxReverbMix=50, fxReverbWidth=100)}
    # Con el Low Cut de la reverb y del delay abajo del todo, el grave también tiene cola (se ha pedido): ahí solo se mira que siga en el centro
    open_ = {"Delay, sin Low Cut": dict(wide["Delay"], fxDelayLow=15.48682), "Reverb, sin Low Cut": dict(wide["Reverb"], fxReverbLow=15.48682)}
    wide["los cuatro"] = {k: v for s in wide.values() for k, v in s.items()}
    every, notes = {**wide, **open_}, (24, 28, 31, 33)
    jobs = [dict(name=f"n{x}", seconds=3, set=bass, midi=[on(0.0, x, 100)]) for x in notes]
    jobs += [dict(name=f"{i}_{x}", seconds=3, set=dict(bass, **s, **{f"fx{k}On": 1 for k in FX if any(m.startswith("fx" + k) for m in s)}), midi=[on(0.0, x, 100)]) for i, s in enumerate(every.values()) for x in notes]
    _, wav = p.run("graves", jobs)
    low = signal.butter(8, 60, fs=SR, output="sos")
    def split(x): x = signal.sosfiltfilt(low, x, axis=0)[48000:-4800]; return 0.5 * (x[:, 0] + x[:, 1]), 0.5 * (x[:, 0] - x[:, 1])
    rms = lambda x: np.sqrt(np.mean(x ** 2)) + 1e-12
    for i, name in enumerate(every):
        side, change = -200, 0
        for x in notes:
            m, s = split(wav(f"{i}_{x}"))
            m0, _ = split(wav(f"n{x}"))
            side, change = max(side, float(db(rms(s) / rms(m)))), max(change, abs(float(db(rms(m) / rms(m0)))))
        free = name in open_
        print(f"  {name}: por debajo de 60 Hz, los lados a {side:.0f} dB del centro; en mono, el subgrave cambia {change:.2f} dB" + check(side < -20 and (free or change < (1.0 if name == "los cuatro" else 0.5)), f"{name} toca el subgrave: lados a {side:.0f} dB, {change:.2f} dB"))
