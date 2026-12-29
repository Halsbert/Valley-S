"""Los modelos de filtro de ORIGIN: que cada uno haga lo que dibuja la ventana, que estén afinados y que se puedan cambiar y mover sin clics. Lo usa medir_motor.py."""
import json, os
import numpy as np
from scipy import signal


def groups(names):
    globals().update({k: v for k, v in names.items() if not k.startswith("__")})
    return dict(modelos=shapes, inclinacion=slopes, tonos=tones, propios=own, relevo=changes, manos=hands, dentro=inside, coste=costs)


def say(ok, text):
    print("  " + text + check(ok, text))


def models(p):
    p.play("modelos", [dict(name="modelos", models=1)])
    with open(os.path.join(p.folder, "modelos", "modelos.jsonl"), encoding="utf8") as f: all_ = [json.loads(line) for line in f]
    for m in all_:
        if m["name"] == "DJ Filter": m["hz"] = 250          # donde empieza no filtra nada: para medirlo, a un lado
    return all_


def curves(p, jobs):
    p.play("curvas", jobs)
    with open(os.path.join(p.folder, "curvas", "curvas.jsonl"), encoding="utf8") as f: return {r["name"]: np.array(r["dB"]) for r in map(json.loads, f)}


CUT_AT = lambda f: 69 + 12 * np.log2(f / 440)
# Los que hacen algo que no es una curva: cada uno lleva su prueba (own)
SPECIAL = ("ring", "shifter", "hold", "tank")
# Los que hacen agudos propios: ahí un clic no se distingue por ellos
NOISY = ("ring", "shifter", "hold", "scream", "dirty", "state", "sallen", "diode", "ota")


def shapes(p):
    """Lo que suena, con lo que se dibuja. Una sierra grave y floja, que no sature, armónico a armónico: a 60 dB del más alto, menos de 1 dB de diferencia."""
    note, f0 = 24, hz(24)
    base = dict(BARE, oscAPos=50, filterOn=1, volume=6, oscALevel=-36)
    lines = np.arange(1, int(16000 / f0)) * f0
    around = np.concatenate([lines, lines * 0.996, lines * 1.004])
    jobs, asked = [dict(name="ref", seconds=2.4, set=dict(base, filterOn=0), midi=[on(0, note)])], []
    all_ = models(p)
    for m in all_:
        if not m["curve"] or m["kernel"] in SPECIAL: continue
        half, most = (50, 55) if m["kernel"] == "scream" else (25, 38) if m["kernel"] == "dirty" else (50, 75)      # más allá, esos ya suenan solos
        for cut_ in (110, 900, 6000):
            for res, morph in ((0, m["start"]), (half, m["start"]), (most, 30 if m["start"] > 40 else 80)):
                if m["morph"] in ("Fat", "Grit"): morph = 0            # eso satura: no es una curva
                name = f"{m['model']}_{cut_}_{res}"
                s = dict(base, filterModel=m["model"], filterCutoff=CUT_AT(cut_), filterRes=res, filterMorph=morph)
                jobs.append(dict(name=name, seconds=2.4, set=s, midi=[on(0, note)]))
                asked.append(dict(name=name, set=s, curve=[float(x) for x in around]))
    drawn_ = curves(p, asked)
    _, wav = p.run("formas_filtro", jobs)
    level = lambda name: peaks(wav(name)[SR:SR + 65536, 0], lines)
    ref, worst, count = level("ref"), {}, 0
    for j in asked:
        want, low, high = np.split(drawn_[j["name"]], 3)
        got = db(level(j["name"]) / ref)
        m = int(j["name"].split("_")[0])
        loud = want > max(want.max() - 60, -70)
        if all_[m]["kernel"] == "diffusor": loud &= lines < 10000          # más arriba, cada línea pierde un poco al leerse entre muestras
        if m == 30: loud &= want > want.max() - 45                         # el CMOS satura más por un lado que por el otro: hasta flojo deja algo en los huecos
        # Junto a un hueco o a un pico muy finos, lo que cambia en un 0,4 % del corte es lo que se deja
        slack = np.maximum(np.abs(low - want), np.abs(high - want))
        error = np.maximum(0, np.abs(got - want) - slack)[loud]
        count += int(loud.sum())
        if error.max() > worst.get(m, (-1, ""))[0]: worst[m] = (float(error.max()), j["name"], float(lines[loud][error.argmax()]))
    bad = [(e, all_[m]["name"], n, f) for m, (e, n, f) in worst.items()]
    for e, name, n, f in sorted(bad, reverse=True)[:4]: print(f"    {name:22s} {e:.2f} dB ({n.split('_', 1)[1]}, en {f:.0f} Hz)")
    say(max(bad)[0] < 1.0, f"{len(worst)} modelos suenan como se dibujan: el que más se aparta, {max(bad)[1]}, {max(bad)[0]:.2f} dB en {count} armónicos")


def peaks(x, lines, sr=48000):
    m = spectrum(x)
    k = np.round(lines * len(x) / sr).astype(int)
    return np.max([m[np.clip(k + d, 0, len(m) - 1)] for d in range(-3, 4)], axis=0)


def slopes(p):
    """Los decibelios por octava que dice el nombre, medidos entre una y dos octavas más allá del corte."""
    all_, jobs, wanted = models(p), [], []
    base = dict(BARE, oscAPos=50, filterOn=1, volume=6, oscALevel=-24)
    jobs.append(dict(name="ref", seconds=2.4, set=dict(base, filterOn=0), midi=[on(0, 24)]))
    for m in all_:
        words = m["name"].split()
        if words[-1] not in ("6", "12", "18", "24", "36", "48") or not any(w in ("Lowpass", "Highpass") for w in words): continue
        low = "Lowpass" in words
        cut_ = 700 if low else 1600
        jobs.append(dict(name=f"p{m['model']}", seconds=2.4, set=dict(base, filterModel=m["model"], filterCutoff=CUT_AT(cut_), filterRes=0), midi=[on(0, 24)]))
        wanted.append((m, int(words[-1]), low, cut_))
    _, wav = p.run("inclinacion", jobs)
    lines = np.arange(1, 500) * hz(24)
    ref, off_ = peaks(wav("ref")[SR:SR + 65536, 0], lines), []
    for m, per, low, cut_ in wanted:
        got = db(peaks(wav(f"p{m['model']}")[SR:SR + 65536, 0], lines) / ref)
        # Lejos del corte la pendiente ya es la que será: de tres a cuatro octavas en los suaves, de una a dos en los de 36 y 48, que ahí ya se pierden en el fondo
        near = 2 ** (1.2 if per >= 36 else 2.2 if per >= 18 else 3.0)
        a, b = (cut_ * near, cut_ * near * 2) if low else (cut_ / near, cut_ / near / 2)
        at = lambda f: float(np.interp(f, lines, got))
        off_.append((at(a) - at(b) - per, m["name"], per))
    for e, name, per in sorted(off_, key=lambda x: -abs(x[0]))[:5]: print(f"    {name:24s} {per + e:.1f} dB por octava, pide {per}")
    # El ladder de diodos es así: su codo tarda en llegar a la pendiente de cada etapa
    say(all(abs(e) < (3.0 if per >= 18 else 1.5) for e, _, per in off_), f"{len(off_)} pendientes, y la que más se aparta, {max(off_, key=lambda x: abs(x[0]))[1]}")


def tones(p):
    """Los que cantan solos: a fondo de resonancia y con Key Track, afinados. Y las cuerdas, los modos y los acordes, donde dicen."""
    all_ = {m["name"]: m for m in models(p)}
    singers = ["Ladder Lowpass 24", "Ladder Lowpass 12", "Ladder Lowpass 18", "Diode Lowpass 24", "Acid Lowpass 18", "OTA Lowpass 24", "OTA Lowpass 12", "Sallen-Key Lowpass", "Sallen-Key Highpass", "Scream Lowpass", "Scream Bandpass"]
    jobs = [dict(name=f"{all_[s]['model']}_{n}_{sr}", rate=sr, seconds=1.8, set=dict(BARE, oscAPos=50, filterOn=1, filterModel=all_[s]["model"], filterRes=100, filterKey=100, filterCutoff=60, filterMorph=all_[s]["start"]), midi=[on(0.02, n)], moves=[[0.3, "oscALevel", -60]])
            for s in singers for n in (36, 60, 84, 108) for sr in (44100, 48000, 96000)]
    _, wav = p.run("tonos", jobs)
    worst = (0, "")
    for s in singers:
        cents = [1200 * np.log2(fundamental(wav(f"{all_[s]['model']}_{n}_{sr}")[int(0.8 * sr):int(1.7 * sr), 0], sr, hz(n)) / hz(n)) for n in (36, 60, 84, 108) for sr in (44100, 48000, 96000)]
        far = max(cents, key=abs)
        worst = max(worst, (abs(far), s))
        print(f"    {s:22s} de C2 a C8: como mucho {far:+.0f} cents")
    say(worst[0] < 20, f"los que autooscilan se afinan: el peor, {worst[1]}, a {worst[0]:.0f} cents")

    # Un golpe de ruido y lo que queda sonando
    strings = [("Comb HP +", 0, {0: 1}), ("Comb HP -", 0, {0: 1}), ("Comb BP +", 0, {0: 1}), ("Twin Comb +", 100 * 31 / 48, {0: 1, 7: 1}), ("Twin Comb -", 100 * 28 / 48, {0: 1, 4: 1}),
               ("Chord", 37.5, {0: 1, 3: 1, 7: 1, 12: 1}), ("Chord", 87.5, {0: 1, 4: 1, 7: 1, 11: 1}), ("Chord", 12.5, {-12: 1, 0: 1, 7: 1, 12: 1})]
    bodies = [("Modal", 40, (1, 2.756, 5.404, 8.933)), ("Modal", 80, (1, 1.594, 2.136, 2.653)), ("Modal", 20, (1, 3, 5, 7))]
    hit = dict(BARE, oscAPos=50, oscAEngine=0, tableA=16, filterOn=1, filterRes=90, filterKey=100, filterCutoff=60, volume=6)
    jobs = [dict(name=f"c{i}_{n}_{sr}", rate=sr, seconds=1.6, set=dict(hit, filterModel=all_[name]["model"], filterMorph=morph), midi=[on(0.02, n)], moves=[[0.1, "oscALevel", -60]]) for i, (name, morph, _) in enumerate(strings + bodies) for n in (48, 60, 72) for sr in (48000, 96000)]
    _, wav = p.run("cuerdas", jobs)
    worst = (0, "")
    for i, (name, morph, notes) in enumerate(strings + bodies):
        far = 0
        for n in (48, 60, 72):
            for sr in (48000, 96000):
                x = wav(f"c{i}_{n}_{sr}")[int(0.35 * sr):int(1.55 * sr), 0]
                wanted = [hz(n) * 2 ** (k / 12) for k in notes] if isinstance(notes, dict) else [hz(n) * k for k in notes]
                far = max([far] + [1200 * np.log2(near(x, sr, f) / f) for f in wanted if f < 9000], key=abs)
        worst = max(worst, (abs(far), name))
        print(f"    {name} ({morph:.0f} %): como mucho {far:+.1f} cents")
    say(worst[0] < 6, f"las cuerdas y los modos caen donde dicen: el peor, {worst[1]}, a {worst[0]:.1f} cents")


def near(x, sr, around, width=0.02):
    """El pico más fuerte a menos de un 2 % de ahí."""
    n = 1 << 19
    m = np.abs(np.fft.rfft(x * signal.windows.blackmanharris(len(x), sym=False), n))
    lo, hi = int(around * (1 - width) * n / sr), int(around * (1 + width) * n / sr) + 2
    k = lo + int(np.argmax(m[lo:hi]))
    a, b, c = np.log(m[k - 1:k + 2] + 1e-30)
    return (k + 0.5 * (a - c) / (a - 2 * b + c)) * sr / n


def own(p):
    """Los que no son una curva: qué sale de un seno, cuánto dura una sala y cómo se cierra una puerta."""
    all_ = {m["name"]: m["model"] for m in models(p)}
    sine = dict(BARE, oscAPos=0, filterOn=1, volume=0)
    f0, c = hz(69), 100.0
    at = lambda name, **k: dict(sine, filterModel=all_[name], filterCutoff=CUT_AT(c), **k)
    long = lambda name, s, note=69, seconds=1.6: dict(name=name, seconds=seconds, set=s, midi=[on(0, note)])
    jobs = [long("ref", dict(sine, filterOn=0)), long("ring", at("Ring Mod", filterMorph=100)), long("am", at("Ring Mod", filterMorph=0)), long("ancho", at("Ring Mod Wide", filterMorph=100 * (7 / 12) ** 0.5)),
            long("sube", at("Frequency Shifter", filterMorph=100)), long("baja", at("Frequency Shifter", filterMorph=0)), long("ambas", at("Frequency Shifter", filterMorph=50))]
    jobs += [long(f"sube{n}", at("Frequency Shifter", filterMorph=100), n) for n in (28, 45, 93, 117)]
    _, wav = p.run("propios", jobs)
    line = lambda name, f, side=0: float(db(peaks(wav(name)[SR // 2:SR // 2 + 48000, side], np.array([f]))[0] / peaks(wav("ref")[SR // 2:SR // 2 + 48000, 0], np.array([f0]))[0]))
    a, b, k = line("ring", f0 - c), line("ring", f0 + c), line("ring", f0)
    say(abs(a + 3) < 0.3 and abs(b + 3) < 0.3 and k < -80, f"Ring Mod: las dos bandas a {a:.1f} y {b:.1f} dB, y la nota a {k:.0f}")
    a, b, k = line("am", f0 - c), line("am", f0 + c), line("am", f0)
    say(abs(a - b) < 0.1 and abs(k + 1.8) < 0.3, f"en AM, la nota se queda ({k:.1f} dB) con las bandas a {a:.1f}")
    half = 2 ** (3.5 / 12)
    a, b = line("ancho", f0 + c / half), line("ancho", f0 + c * half, 1)
    say(abs(a + 3) < 0.6 and abs(b + 3) < 0.6 and line("ancho", f0 + c * half) < -60, f"Ring Mod Wide: cada lado con su portadora, separadas siete semitonos ({a:.1f} y {b:.1f} dB)")
    up, down, same = line("sube", f0 + c), line("sube", f0 - c), line("sube", f0)
    say(abs(up) < 0.3 and down < -45 and same < -60, f"Frequency Shifter: la nota sube 100 Hz ({up:+.1f} dB), la otra banda queda a {down:.0f} y la nota a {same:.0f}")
    up, down = line("baja", f0 + c), line("baja", f0 - c)
    say(abs(down) < 0.3 and up < -45, f"y al revés baja 100 Hz ({down:+.1f} dB), con la otra a {up:.0f}")
    other = []
    for n in (28, 45, 93, 117):
        x = wav(f"sube{n}")[SR // 2:SR // 2 + 48000, 0]
        top, low = peaks(x, np.array([hz(n) + c, abs(hz(n) - c)]))
        other.append(float(db(low / top)))
    say(max(other) < -44, "la otra banda, de E1 a A8: " + " ".join(f"{o:.0f}" for o in other) + " dB")

    # Barber Pole: con el corte en 2 kHz, dos vueltas por segundo; y los huecos van siempre hacia el mismo lado
    saw_ = dict(BARE, oscAPos=50, filterOn=1, filterModel=all_["Barber Pole"], filterCutoff=CUT_AT(1000), filterRes=0, volume=-6, oscALevel=-12)
    _, wav = p.run("barbero", [dict(name=n, seconds=4, set=dict(saw_, filterMorph=m), midi=[on(0, 33)]) for n, m in (("sube", 100), ("baja", 0))])
    ways = []
    for n in ("sube", "baja"):
        x = wav(n)[SR:, 0]
        lines = np.arange(4, 60) * hz(33)
        t = np.arange(0, len(x) - 8192, 1200)
        levels = np.array([peaks(x[i:i + 8192], lines) for i in t])
        # La vuelta de cada armónico: la fase de su vaivén de un ciclo por segundo. De un armónico al siguiente, a dónde va el hueco
        turn = np.array([np.sum((levels[:, h] - levels[:, h].mean()) * np.exp(-2j * np.pi * t / SR)) for h in range(len(lines))])
        depth = np.abs(turn) * 2 / len(t) / levels.mean(axis=0)
        ways.append((float(np.median(np.angle(turn[1:] / turn[:-1]))), float(np.median(depth))))
    say(ways[0][0] * ways[1][0] < 0 and min(w[1] for w in ways) > 0.5, f"Barber Pole: una vuelta por segundo con Cutoff a 1 kHz, y los huecos van hacia un lado o hacia el otro ({np.degrees(ways[0][0]):+.0f}° y {np.degrees(ways[1][0]):+.0f}° por armónico)")

    # Sample & Hold: con un seno grave, el nivel es el de un escalón; los reflejos, donde tocan. Y sin temblor: entre ellos no hay nada
    f0 = hz(57)
    s = dict(sine, filterModel=all_["Sample & Hold"], filterCutoff=CUT_AT(1000))
    _, wav = p.run("muestreo", [long("ref", dict(sine, filterOn=0), 57), long("escalon", s, 57), long("bits", dict(s, filterCutoff=CUT_AT(19000), filterMorph=100 * 12 / 14.5), 57), long("resto", dict(s, filterModel=all_["Sample & Hold -"]), 57)])
    ref = peaks(wav("ref")[SR // 2:SR // 2 + 48000, 0], np.array([f0]))[0]
    x = wav("escalon")[SR // 2:SR // 2 + 48000, 0]
    fs, sinc = 2000.0, lambda f: abs(np.sinc(f / 2000.0))
    images = [f0, fs - f0, fs + f0, 2 * fs - f0, 2 * fs + f0]
    got = [float(db(v / ref)) for v in peaks(x, np.array(images))]
    want = [float(db(sinc(f))) for f in images]
    m = spectrum(x) ** 2
    f = np.arange(len(m)) * SR / 48000
    mine = np.zeros(len(m), bool)
    for h in range(0, 12):
        for q in (h * fs - f0, h * fs + f0): mine |= np.abs(f - q) < 12
    dirt = float(10 * np.log10(m[~mine & (f > 20) & (f < 18000)].sum() / m[mine].sum()))
    say(max(abs(a - b) for a, b in zip(got, want)) < 0.5 and dirt < -50, f"Sample & Hold: los reflejos caen donde y como los da un escalón (a {max(abs(a - b) for a, b in zip(got, want)):.2f} dB), y lo que tiembla queda a {dirt:.0f} dB")
    x = wav("bits")[SR // 2:SR // 2 + 48000, 0]
    dirt = aliasing(x, SR, f0)[0]
    y = wav("resto")[SR // 2:SR // 2 + 48000, 0]
    say(float(db(peaks(y, np.array([f0]))[0] / ref)) < -8, f"Sample & Hold -: queda lo que el escalón se deja ({float(db(peaks(y, np.array([f0]))[0] / ref)):.1f} dB de la nota)")

    # Las salas: lo que tardan en apagarse 60 dB
    burst_ = dict(BARE, tableA=16, oscAPos=50, filterOn=1, filterCutoff=CUT_AT(60), filterMorph=0, env1Release=20000, volume=0)
    rooms = [(n, r) for n in ("Combs", "Allpasses", "Reverb") for r in (30, 60, 90)]
    _, wav = p.run("salas", [dict(name=f"{n}{r}", seconds=5, set=dict(burst_, filterModel=all_[n], filterRes=r), midi=[on(0, 60)], moves=[[0.15, "oscALevel", -60]]) for n, r in rooms])
    text, ok = [], True
    for n, r in rooms:
        x = signal.sosfilt(signal.butter(4, (150, 1500), "bandpass", fs=SR, output="sos"), wav(f"{n}{r}")[int(0.25 * SR):, 0])
        level = 10 * np.log10(np.cumsum(x[::-1] ** 2)[::-1] / np.sum(x ** 2) + 1e-14)
        t = np.arange(len(level)) / SR
        a, b = t[np.nonzero(level < -5)[0][0]], t[np.nonzero(level < -25)[0][0]]
        got, want = 3 * (b - a), 0.08 * 2 ** (6.6 * 0.01 * r)
        text.append(f"{n} {r} %: {got:.2f} s")
        ok = ok and 0.65 < got / want < 1.5
    say(ok, "las salas se apagan en lo que dicen: " + " · ".join(text))
    wide = [float(np.corrcoef(wav(f"{n}60")[int(0.2 * SR):SR].T)[0, 1]) for n in ("Combs", "Allpasses", "Reverb")]
    say(max(map(abs, wide)) < 0.7, "y abren el estéreo: correlación entre los dos lados " + " ".join(f"{w:+.2f}" for w in wide))

    # Diffusor: reparte sin quitar
    s = dict(BARE, oscAPos=50, filterOn=1, volume=0, oscALevel=-12)
    _, wav = p.run("difusor", [dict(name="ref", seconds=2.4, set=dict(s, filterOn=0), midi=[on(0, 24)]), dict(name="ocho", seconds=2.4, set=dict(s, filterModel=all_["Diffusor"], filterCutoff=CUT_AT(200), filterRes=60, filterMorph=100), midi=[on(0, 24)])])
    lines = np.arange(1, 300) * hz(24)
    flat_ = db(peaks(wav("ocho")[SR:SR + 65536, 0], lines) / peaks(wav("ref")[SR:SR + 65536, 0], lines))
    say(np.abs(flat_).max() < 1.0, f"Diffusor: reparte en el tiempo sin tocar el nivel de nada hasta 10 kHz (±{np.abs(flat_).max():.2f} dB)")

    # Low Pass Gate: abre deprisa y cierra despacio
    s = dict(BARE, oscAPos=50, filterOn=1, filterModel=all_["Low Pass Gate"], filterCutoff=CUT_AT(8000), filterMorph=50, volume=0)
    _, wav = p.run("puerta", [dict(name="puerta", seconds=2, set=s, midi=[on(0, 48)], moves=[[0.5, "filterCutoff", 20], [1.4, "filterCutoff", CUT_AT(8000)]])])
    env = np.sqrt(signal.sosfiltfilt(signal.butter(2, 25, fs=SR, output="sos"), wav("puerta")[:, 0] ** 2).clip(1e-14))
    level = db(env / env[int(0.4 * SR)])
    shut, open_ = np.nonzero(level[int(0.5 * SR):] < -30)[0][0] / SR, np.nonzero(level[int(1.4 * SR):] > -6)[0][0] / SR
    say(0.1 < shut < 0.6 and open_ < 0.08, f"Low Pass Gate: abre en {1000 * open_:.0f} ms y tarda {1000 * shut:.0f} en caer 30 dB")

    # Fat: a poco nivel no cambia nada; a mucho, frena la resonancia y añade armónicos
    fat = [m for m in models(p) if m["morph"] == "Fat" and "Notch" not in m["name"]]
    tone = dict(BARE, oscAPos=0, filterOn=1, filterRes=85, filterCutoff=CUT_AT(hz(57)), volume=-30)
    jobs = [dict(name=f"{m['model']}_{l}_{v}", seconds=0.9, set=dict(tone, filterModel=m["model"], oscALevel=v, filterMorph=l), midi=[on(0, 57)]) for m in fat for l in (0, 100) for v in (0, -50)]
    _, wav = p.run("fat", jobs)
    quiet, held, extra = [], [], []
    for m in fat:
        rms = lambda l, v: float(db(np.sqrt(np.mean(wav(f"{m['model']}_{l}_{v}")[SR // 2:, 0] ** 2))))
        own_ = "SVF" in m["name"]
        if own_ and "OTA" not in m["name"]: quiet.append((abs(rms(100, -50) - rms(0, -50)), m["name"]))
        held.append(((rms(100, 0) - rms(100, -50)) - (rms(0, 0) - rms(0, -50)), m["name"], own_))
        h = peaks(wav(f"{m['model']}_100_0")[SR // 2:SR // 2 + 16384, 0], np.array([1, 3]) * hz(57))
        extra.append((float(db(h[1] / h[0])), m["name"]))
    clean = [h for h in held if h[2] and "OTA" not in h[1]]
    say(max(quiet)[0] < 0.6, f"Fat, en {len(fat)} modelos: a poco nivel los limpios no cambian ({max(quiet)[0]:.2f} dB)")
    say(max(clean)[0] < -3, f"a 0 dB, con la nota en el corte, frena la resonancia de los limpios, que no frenaba nada: entre {-max(clean)[0]:.0f} dB ({max(clean)[1]}) y {-min(clean)[0]:.0f} ({min(clean)[1]})")
    say(min(extra)[0] > -62, f"y añade el tercer armónico: de {min(extra)[0]:.0f} dB ({min(extra)[1]}) a {max(extra)[0]:.0f} ({max(extra)[1]})")
    # Los graves que un ladder pierde al subir la resonancia: una nota tres octavas por debajo del corte
    lows = [m for m in fat if ("Ladder" in m["name"] or m["kernel"] == "ota") and "Lowpass" in m["name"]]
    deep = dict(tone, filterCutoff=CUT_AT(8 * hz(45)), oscALevel=-40)
    _, wav = p.run("graves", [dict(name="ref", seconds=0.8, set=dict(deep, filterOn=0), midi=[on(0, 45)])] + [dict(name=f"{m['model']}_{l}", seconds=0.8, set=dict(deep, filterModel=m["model"], filterMorph=l), midi=[on(0, 45)]) for m in lows for l in (0, 100)])
    rms = lambda n: float(db(np.sqrt(np.mean(wav(n)[SR // 2:, 0] ** 2)) / np.sqrt(np.mean(wav("ref")[SR // 2:, 0] ** 2))))
    gone, back = [rms(f"{m['model']}_0") for m in lows], [rms(f"{m['model']}_100") for m in lows]
    say(max(gone) < -3 and max(map(abs, back)) < 0.5, f"y en los ladders devuelve los graves que se lleva la resonancia: sin él faltan {-min(gone):.1f} dB; con él, {max(map(abs, back)):.1f}")


def highs(x, sr=48000, cut=9000):
    return np.abs(signal.sosfiltfilt(signal.butter(6, cut, "highpass", fs=sr, output="sos"), x))


def changes(p, pairs=170):
    """De un modelo a otro con la nota puesta: ni un clic. Todos salen y entran al menos una vez, y los que comparten la línea, muchas."""
    all_ = models(p)
    rng = np.random.default_rng(12)
    lines, order = [m["model"] for m in all_ if m["line"]], list(rng.permutation(len(all_)))
    table = [(int(a), int(b)) for a, b in zip(order, order[1:] + order[:1])] + [(int(rng.choice(lines)), int(rng.choice(lines))) for _ in range(pairs - len(order))]
    table = [(a, b) for a, b in table if a != b]
    sine = dict(BARE, oscAPos=0, volume=-4.7, filterOn=1, env1Attack=5)
    jobs = []
    for i, (a, b) in enumerate(table):
        cut_ = float(rng.uniform(CUT_AT(150), CUT_AT(3000)))
        jobs.append(dict(name=f"r{i}", seconds=1.5, set=dict(sine, filterModel=a, filterCutoff=cut_, filterRes=45, filterMorph=all_[a]["start"]), midi=[on(0.02, 45)], moves=[[1.0, "filterModel", b], [1.0, "filterMorph", all_[b]["start"]]]))
    _, wav = p.run("relevo", jobs)
    bad, worst, tested = [], -200, 0
    for i, (a, b) in enumerate(table):
        y = highs(wav(f"r{i}")[:, 0])
        before, after, at_ = (float(db(y[int(s * SR):int(e * SR)].max())) for s, e in ((0.7, 0.98), (1.2, 1.45), (0.995, 1.05)))
        # Lo que haga falta oír por encima de lo que cada uno ya suena
        over = at_ - max(before, after, -80)
        tested += 1
        worst = max(worst, over)
        if over > 3: bad.append(f"{all_[a]['name']} → {all_[b]['name']} ({at_:.0f} dBFS)")
    say(not bad, f"{tested} cambios de modelo sin clic: lo peor, {worst:+.1f} dB sobre lo que ya sonaba o sobre −80 dBFS" + ("" if not bad else ": " + ", ".join(bad[:6])))


def hands(p):
    """Cada modelo, con sus mandos moviéndose de golpe, no hace clics; ninguno se queda mudo ni se dispara; y suena igual con cualquier bloque."""
    all_ = models(p)
    sine, places = dict(BARE, oscAPos=0, volume=-20, filterOn=1, env1Attack=5), ("filterCutoff", "filterRes", "filterMorph")
    away = lambda m: dict(filterCutoff=CUT_AT(m["hz"]) - 14, filterRes=80, filterMorph=20 if m["start"] > 45 else 80)
    jobs = [dict(name=f"{m['model']}_{what}", seconds=1.3, set=dict(sine, filterModel=m["model"], filterCutoff=CUT_AT(m["hz"]), filterRes=45, filterMorph=m["start"]), midi=[on(0.02, 45)], moves=[[0.9, what, away(m)[what]]]) for m in all_ for what in places]
    _, wav = p.run("manos", jobs)
    bad, worst = [], (-200, "")
    for m in all_:
        for what in places:
            x = wav(f"{m['model']}_{what}")[:, 0]
            y = highs(x)
            before, after, at_ = (float(db(y[int(s * SR):int(e * SR)].max())) for s, e in ((0.6, 0.88), (1.1, 1.25), (0.895, 0.99)))
            # Respecto a lo que suena. Quien cambia el tono al moverse (una línea que se acorta, una portadora) suena distinto por el camino: se le deja lo que tiene a cada lado
            over = at_ - max(before + 6, after + 6, float(db(np.abs(x[int(0.8 * SR):int(1.1 * SR)]).max())) - 60)
            worst = max(worst, (over, f"{m['name']}, {what[6:]}"))
            if over > 0: bad.append(f"{m['name']}, {what[6:]} ({over:+.0f} dB)")
    say(not bad, f"{len(jobs)} movimientos de Cutoff, Resonance y Morph sin clics, a más de 60 dB por debajo de lo que suena" + ("" if not bad else ": " + ", ".join(bad[:8])))

    rich = dict(BARE, oscAPos=50, volume=-12, filterOn=1)
    set_ = lambda m: dict(rich, filterModel=m["model"], filterCutoff=CUT_AT(m["hz"]), filterRes=45, filterMorph=m["start"])
    _, wav = p.run("mandos_filtro", [dict(name=f"{m['model']}_{what}", seconds=0.7, set=dict(set_(m), **({what: away(m)[what]} if what else {})), midi=[on(0.02, 45)]) for m in all_ for what in ("", *places)])
    least = min((float(db(np.sqrt(np.mean((wav(f"{m['model']}_{what}") - wav(f"{m['model']}_")) ** 2)) / np.sqrt(np.mean(wav(f"{m['model']}_") ** 2)))), f"{m['name']}, {what[6:]}") for m in all_ for what in places)
    say(least[0] > -45, f"y cada uno de los tres mandos hace algo en los {len(all_)} modelos: el que menos, {least[1]} ({least[0]:.0f} dB)")

    saw_ = dict(BARE, oscAPos=50, filterOn=1, volume=0, env1Release=30)
    set_ = lambda m, **k: dict(saw_, filterModel=m["model"], filterCutoff=CUT_AT(m["hz"]), filterRes=m["res"], filterMorph=m["start"], **k)
    jobs = [dict(name="seco", seconds=1.2, set=dict(saw_, filterOn=0), midi=[on(0.02, 48)])]
    jobs += [dict(name=f"n{m['model']}", seconds=1.2, set=set_(m), midi=[on(0.02, 48)]) for m in all_]
    jobs += [dict(name=f"f{m['model']}", seconds=1.2, set=dict(set_(m), filterRes=100, filterDrive=18), midi=[on(0.02, 48)]) for m in all_]
    _, wav = p.run("niveles", jobs)
    loud = lambda n: lufs(wav(n)[int(0.4 * SR):int(1.15 * SR)], SR)
    dry = loud("seco")
    start = sorted((loud(f"n{m['model']}") - dry, m["name"]) for m in all_)
    full = sorted((loud(f"f{m['model']}") - dry, m["name"]) for m in all_)
    print("    al elegirlos, respecto a la sierra sin filtro: " + " · ".join(f"{n} {v:+.0f}" for v, n in start[:4] + start[-4:]) + " dB")
    print("    con todo a fondo: " + " · ".join(f"{n} {v:+.0f}" for v, n in full[:3] + full[-4:]) + " dB")
    say(start[0][0] > -20 and start[-1][0] < 6 and full[-1][0] < 12, f"ninguno se queda mudo al elegirlo ({start[0][0]:+.0f} dB) ni se dispara ({start[-1][0]:+.0f}; con la resonancia y el Drive a fondo, {full[-1][0]:+.0f})")

    busy = lambda m: dict(saw_, filterModel=m["model"], filterCutoff=CUT_AT(m["hz"]), filterRes=60, filterMorph=50, filterEnv=20, filterDrive=8, oscBOn=1, oscBSemi=7, lfo1Sync=0, lfo1Hz=3, mod1Source=1, mod1Dest=toDest("Filter 1 Cutoff"), mod1Amount=12, mod2Source=2, mod2Dest=toDest("Filter 1 Morph"), mod2Amount=30)
    midi = [on(0.03, 45), on(0.1, 52), off(0.4, 45), on(0.45, 57), off(0.7, 52)]
    _, wav = p.run("bloques", [dict(name=f"{m['model']}_{b}", seconds=0.8, block=b, set=busy(m), midi=midi) for m in all_ for b in (128, 1, 441)])
    apart_ = max((float(db(np.abs(wav(f"{m['model']}_{b}") - wav(f"{m['model']}_128")).max())), m["name"]) for m in all_ for b in (1, 441))
    say(apart_[0] < -110, f"y con cualquier bloque suenan igual: el que más cambia, {apart_[1]}, {apart_[0]:.0f} dBFS")


def inside(p):
    """Lo que satura por dentro no silba: una nota aguda con Drive y resonancia, y lo que no es armónico suyo."""
    all_ = models(p)
    hot = [m for m in all_ if m["kernel"] not in SPECIAL]
    notes_ = (72, 84, 96)
    s = dict(BARE, oscAPos=50, filterOn=1, volume=-6, filterDrive=18)
    jobs = [dict(name=f"{m['model']}_{n}", seconds=1.6, set=dict(s, filterModel=m["model"], filterCutoff=CUT_AT(3000 if m["kernel"] not in ("strings", "flanger", "diffusor", "modal") else hz(n)), filterRes=40, filterMorph=m["start"] if m["morph"] != "Fat" else 60), midi=[on(0, n)]) for m in hot for n in notes_]
    _, wav = p.run("dentro", jobs)
    result = sorted(((max(aliasing(wav(f"{m['model']}_{n}")[SR // 2:SR // 2 + 32768, 0], SR, hz(n))[0] for n in notes_)), m["name"]) for m in hot)
    for v, n in result[-5:]: print(f"    {n:22s} {v:.0f} dB")
    say(result[-1][0] < -50, f"{len(hot)} modelos con 18 dB de Drive, de C5 a C7: lo que no es de la nota, como mucho a {result[-1][0]:.0f} dB ({result[-1][1]}); la mitad, por debajo de {result[len(result) // 2][0]:.0f}")


def costs(p, passes=3):
    """Lo que cuesta cada modelo, frente a lo que dice la tabla: con eso se decide cuántas voces caben."""
    all_ = models(p)
    note = [on(0.01 + 0.002 * i, 40 + 2 * i) for i in range(8)]
    s = dict(BARE, oscALevel=-12, filterOn=1)
    jobs = [dict(name="nada", timing=1, seconds=1.2, warm=0.2, set=dict(s, filterOn=0), midi=note)]
    jobs += [dict(name=str(m["model"]), timing=1, seconds=1.2, warm=0.2, set=dict(s, filterModel=m["model"], filterCutoff=CUT_AT(m["hz"]), filterRes=60, filterMorph=m["start"]), midi=note) for m in all_]
    runs = [p.run("coste", jobs)[0] for _ in range(passes)]
    cost = {j["name"]: min(r[j["name"]]["mean"] for r in runs) for j in jobs}
    # Un ladder son 5,1: lo que decía el motor antes de que llegaran los demás
    unit = (np.mean([cost[str(k)] for k in range(4)]) - cost["nada"]) / 5.1
    rows = [(m, (cost[str(m["model"])] - cost["nada"]) / unit) for m in all_]
    if os.environ.get("VER_COSTES"):
        for m, got in rows: print(f"    {m['model']:3d} {m['name']:24s} {got:5.1f} (tabla {m['cost']})")
    far = max(rows, key=lambda r: abs(np.log((r[1] + 1) / (r[0]["cost"] + 1))))
    dear = max(rows, key=lambda r: r[1])
    print(f"    ocho voces con un filtro: de {min(r[1] for r in rows):.1f} a {dear[1]:.1f} unidades ({dear[0]['name']}); una unidad son {unit / 8 / (128 / SR) * 100:.3f} % de un núcleo por voz")
    say(abs(np.log((far[1] + 1) / (far[0]["cost"] + 1))) < 0.5, f"la tabla acierta: la que más se aparta, {far[0]['name']}, cuesta {far[1]:.1f} y dice {far[0]['cost']}")
