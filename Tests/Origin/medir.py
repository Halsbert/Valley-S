#!/usr/bin/env python3
"""Mide ORIGIN tocándolo fuera de la tarjeta: afinación, aliasing, filtros, clics, continua, presets, proyectos, CPU.

    python Tests/Origin/medir.py "<Valley S>" <carpeta de salida> [grupo ...] [--rapido] [--guardar]

Necesita numpy y scipy. Los grupos están al final (GROUPS); sin ninguno, los hace todos. --rapido hace solo lo que
debe salir siempre igual (parámetros, afinación, bloques, presets, proyectos, deshacer y ajustes al azar). --guardar deja estas medidas como
referencia. Escribe medidas.json en la carpeta y sale con 1 si algo no coincide con la referencia (README.md).
El programa solo toca y guarda el audio (--origin-probe, Source/UI/OriginProbe.inc): las cuentas van aquí.
"""
import json, os, subprocess, sys, time, warnings
import numpy as np
from scipy import signal
from scipy.io import wavfile

warnings.filterwarnings("ignore", category=wavfile.WavFileWarning)      # los trozos del WAV que no son audio

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
PARAMS, REFERENCE = os.path.join(HERE, "parametros.tsv"), os.path.join(HERE, "referencia.json")
problems = []      # lo que no coincide con la referencia


def fail(text):
    problems.append(text)
    print("  DISTINTO", text)


# Un oscilador solo, sin nada que lo mueva ni lo coloree: lo que se mida es de la pieza que se cambie
CLEAN = dict(subLevel=0, weight=49, vocal=0, space=0, drift=0, level=67, oscAmode=1, oscAlevel=20, oscApitch=0, oscAfine=0,
             oscAshape=0, oscApan=0, oscBlevel=0, oscClevel=0, cut=16000, res=0, drive=0, vel=0, fm=0, air=0, attack=1, decay=5000,
             sustain=100, release=50, env=0, tune=0, lfoCut=0, lfoFM=0, lfoForm=0, tableDepth=0, slope=0, tracking=0)
# El paso alto a 40 Hz deja pasar todo lo demás: así se oye el oscilador sin el filtro paso bajo
OPEN = dict(CLEAN, response=2, cut=40)
MODES = ["Saw", "Sine", "Pulse", "Additive", "Grains", "Sample", "Wavetable", "Spectral"]


def on(t, note, vel=127, ch=0):
    return [t, 0x90 | ch, note, vel]


def off(t, note, ch=0):
    return [t, 0x80 | ch, note, 0]


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def db(x, floor=1e-12):
    return 20 * np.log10(np.maximum(np.abs(x), floor))


class Probe:
    def __init__(self, exe, folder):
        self.exe, self.folder = os.path.abspath(exe), os.path.abspath(folder)
        os.makedirs(self.folder, exist_ok=True)

    def run(self, group, jobs, **extra):
        out = os.path.join(self.folder, group)
        os.makedirs(out, exist_ok=True)
        path = os.path.join(out, "trabajos.json")
        for j in jobs:
            j["midi"] = sorted(j.get("midi", []), key=lambda e: e[0])
        with open(path, "w", encoding="utf8") as f:
            json.dump(dict(jobs=jobs, **extra), f)
        env = dict(os.environ, VALLEY_PERFIL="origin-medir")
        t = time.time()
        r = subprocess.run([self.exe, "--origin-probe", path, out], capture_output=True, text=True, env=env)
        if "Sanitizer" in r.stderr or "runtime error" in r.stderr:      # sanitizar.sh
            with open(os.path.join(self.folder, f"avisos_{group}.txt"), "w", encoding="utf8") as f:
                f.write(r.stderr)
        if "ORIGIN_PROBE" not in r.stdout or r.returncode:
            sys.exit(f"El programa ha fallado ({r.returncode}):\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}")
        for line in r.stdout.splitlines():
            if "no existe" in line or "no se puede" in line:
                print("  AVISO", line.strip())
        print(f"[{group}] {len(jobs)} trabajos, {time.time() - t:.1f} s", flush=True)
        with open(os.path.join(out, "resultado.jsonl"), encoding="utf8") as f:
            rows = {r["name"]: r for r in map(json.loads, f)}
        return rows, lambda name: np.fromfile(os.path.join(out, name + ".f32"), dtype=np.float32).reshape(-1, 2).astype(np.float64)


# ── análisis ─────────────────────────────────────────────────────────────────────────────────────────────────────
def spectrum(x):
    w = signal.windows.kaiser(len(x), 16, sym=False)
    return np.abs(np.fft.rfft(x * w)) / (np.sum(w) / 2)


def fundamental(x, sr, around):
    """Frecuencia del pico más fuerte cerca de `around`, con una parábola sobre el logaritmo."""
    n = len(x) * 4
    m = np.abs(np.fft.rfft(x * signal.windows.blackmanharris(len(x), sym=False), n))
    lo, hi = int(around * 0.94 * n / sr), int(around * 1.06 * n / sr) + 2
    k = lo + int(np.argmax(m[lo:hi]))
    a, b, c = np.log(m[k - 1:k + 2] + 1e-30)
    return (k + 0.5 * (a - c) / (a - 2 * b + c)) * sr / n


def aliasing(x, sr, f0, top=20000.0):
    """Lo que no es armónico de la nota, respecto a lo que sí (dB), y su línea más fuerte respecto al armónico mayor."""
    m = spectrum(x) ** 2
    f = np.arange(len(m)) * sr / len(x)
    width = 9 * sr / len(x)
    k = np.round(f / f0)
    harmonic = (np.abs(f - k * f0) <= width) & (k >= 1)
    band = (f > 30) & (f < min(top, sr / 2 - width))
    good, bad = m[band & harmonic], m[band & ~harmonic]
    return 10 * np.log10(bad.sum() / good.sum() + 1e-30), 10 * np.log10(bad.max() / good.max() + 1e-30)


def burst(x, sr, at, before=0.06, after=0.012, cut=9000):
    """Un clic es una ráfaga de agudos: pico por encima de `cut` alrededor del momento, y el de antes, en dBFS."""
    sos = signal.butter(6, cut, "highpass", fs=sr, output="sos")
    y = np.abs(signal.sosfiltfilt(sos, x))
    i = int(at * sr)
    calm = y[max(0, i - int(before * sr)):i - int(0.004 * sr)]
    return float(db(y[i - int(0.001 * sr):i + int(after * sr)].max())), float(db(calm.max() if len(calm) else 0))


def lufs(x, sr):
    """Sonoridad integrada (BS.1770) de un trozo, sin puertas."""
    b1 = signal.iirfilter(1, 38.135 / (sr / 2), btype="high", ftype="butter")
    y = np.stack([signal.lfilter(*_shelf(sr), signal.lfilter(*_rlb(sr), x[:, c])) for c in range(2)], 1)
    return float(-0.691 + 10 * np.log10(np.mean(np.sum(y ** 2, 1)) + 1e-20))


def _shelf(sr):
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K, Vh = np.tan(np.pi * f0 / sr), 10 ** (G / 20)
    Vb, a0 = Vh ** 0.4996667741545416, 1 + K / Q + K * K
    return ([(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0],
            [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0])


def _rlb(sr):
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = np.tan(np.pi * f0 / sr)
    a0 = 1 + K / Q + K * K
    return [1, -2, 1], [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]


def band_energy(x, sr, lo, hi):
    f, p = signal.welch(x, sr, nperseg=min(len(x), 16384))
    return float(10 * np.log10(np.trapezoid(np.where((f >= lo) & (f < hi), p, 0), f) + 1e-20))


# ── grupos ───────────────────────────────────────────────────────────────────────────────────────────────────────
def tuning(p):
    """Afinación de cada motor y a varias frecuencias de muestreo."""
    jobs = []
    for mode in (0, 1, 2, 3, 6, 7):
        for note in range(24, 109, 12):
            jobs.append(dict(name=f"{MODES[mode]}_{note}", seconds=2.6, set=dict(OPEN, oscAmode=mode, oscAshape=60), midi=[on(0.05, note)]))
    for sr in (44100, 96000):
        jobs.append(dict(name=f"rate{sr}", rate=sr, seconds=2.6, set=dict(OPEN, oscAmode=1), midi=[on(0.05, 69)]))
    _, wav = p.run("afinacion", jobs)
    out = {}
    for j in jobs:
        sr = j.get("rate", SR)
        note = j["midi"][0][2]
        x = wav(j["name"])[int(0.5 * sr):int(2.5 * sr), 0]
        out[j["name"]] = float(1200 * np.log2(fundamental(x, sr, hz(note)) / hz(note)))
    worst = max(out, key=lambda k: abs(out[k]))
    print(f"  peor error de afinación: {out[worst]:+.3f} cents ({worst})")
    if abs(out[worst]) > 0.1: fail(f"afinación: {worst}, {out[worst]:+.2f} cents")
    return dict(cents=out, worst=[worst, out[worst]])


def own_table(p):
    """Una tabla de onda como las del usuario: 4 ciclos de sierra con todos los armónicos que caben en 2048 muestras."""
    path, k = os.path.join(p.folder, "sierra.wav"), np.arange(1, 1024)
    if not os.path.exists(path):
        wavfile.write(path, SR, np.tile(0.6 * (np.sin(2 * np.pi * np.outer(np.arange(2048) / 2048, k)) / k).sum(1), 4).astype(np.float32))
    return path


def alias(p):
    """Aliasing de los osciladores solos, de la saturación por voz, del Reactor y del Body."""
    jobs, table = [], own_table(p)

    def add(name, note, **s):
        jobs.append(dict(name=f"{name}_{note}", seconds=2.0, set=s, midi=[on(0.02, note)]))
    for note in (48, 72, 84, 96, 103):
        for mode in (0, 1, 2, 3, 7):
            add(f"osc{MODES[mode]}", note, **dict(OPEN, oscAmode=mode, oscAshape=100 if mode in (0, 7) else 50, oscAlevel=5))
        for q in (0, 1, 2):
            add(f"drive26q{q}", note, **dict(CLEAN, oscAmode=0, oscAshape=100, oscAlevel=80, drive=26, satQuality=q))
            add(f"drive100q{q}", note, **dict(CLEAN, oscAmode=0, oscAshape=100, oscAlevel=80, drive=100, satQuality=q))
            add(f"sine100q{q}", note, **dict(CLEAN, oscAmode=1, oscAlevel=100, drive=100, satQuality=q))
        for warp, title in ((2, "sync"), (5, "fold"), (4, "asym"), (3, "mirror"), (7, "pm")):
            add(title, note, **dict(OPEN, oscAmode=1, oscAlevel=5, warpType1=warp, warpDepth1=60, warpInput1=3))
        add("reactor", note, **dict(OPEN, oscAlevel=0, rxMix=100, rxIndex=80, rxFeedback=25, rxDrive=12, rxLink2=60))
        add("body", note, **dict(CLEAN, oscAmode=0, oscAshape=100, oscAlevel=80, bodyMix=100, bodyDrive=68, bodyFold=29, bodyAir=24))
        add("fm", note, **dict(OPEN, oscAmode=1, oscAlevel=5, oscCmode=1, oscClevel=100, oscCpitch=7, fm=100, oscCpan=0))
        add("oscWavetable", note, **dict(OPEN, oscAmode=6, oscAlevel=5))
        jobs[-1]["file"] = table
    _, wav = p.run("aliasing", jobs)
    out = {}
    for j in jobs:
        note = j["midi"][0][2]
        x = wav(j["name"])[int(0.4 * SR):int(0.4 * SR) + 65536, 0]
        # Con FM/PM a una quinta, todo cae en múltiplos de la mitad de la nota
        f0 = fundamental(x, SR, hz(note)) if not j["name"].startswith(("fm", "reactor")) else hz(note)
        out[j["name"]] = aliasing(x, SR, f0 / 2 if j["name"].startswith("fm") else f0)
    for name in sorted({k.rsplit("_", 1)[0] for k in out}):
        print(f"  {name:12s}", "  ".join(f"{n}: {out[f'{name}_{n}'][0]:6.1f} dB" for n in (48, 72, 84, 96, 103)))
    return out


def filters(p):
    """Corte real del filtro A frente al que dice el mando, con ruido, a tres frecuencias de muestreo."""
    jobs = []
    noise = dict(CLEAN, oscAlevel=0, air=25)
    for sr in (44100, 48000, 96000):
        jobs.append(dict(name=f"ref_{sr}", rate=sr, seconds=6, set=dict(noise, response=2, cut=40), midi=[on(0, 60)]))
        for cut in (250, 1000, 2000, 4000, 6000, 8000, 12000, 16000):
            for model in (0, 1):
                jobs.append(dict(name=f"lp{model}_{cut}_{sr}", rate=sr, seconds=6, set=dict(noise, cut=cut, filterModel=model), midi=[on(0, 60)]))
            jobs.append(dict(name=f"res{cut}_{sr}", rate=sr, seconds=6, set=dict(noise, air=5, cut=cut, res=95), midi=[on(0, 60)]))
    _, wav = p.run("filtros", jobs)
    out = {}
    for sr in (44100, 48000, 96000):
        f, ref = signal.welch(wav(f"ref_{sr}")[sr // 2:, 0], sr, nperseg=4096)
        for cut in (250, 1000, 2000, 4000, 6000, 8000, 12000, 16000):
            for model in (0, 1):
                _, y = signal.welch(wav(f"lp{model}_{cut}_{sr}")[sr // 2:, 0], sr, nperseg=4096)
                h = signal.savgol_filter(10 * np.log10(y[1:] / ref[1:] + 1e-20), 9, 2)
                base = np.median(h[(f[1:] > 60) & (f[1:] < max(cut * 0.25, 120))])
                below = np.nonzero((h < base - 3) & (f[1:] > 60))[0]
                out[f"lp{model}_{cut}_{sr}"] = float(f[1:][below[0]]) if len(below) else None
            _, y = signal.welch(wav(f"res{cut}_{sr}")[sr // 2:, 0], sr, nperseg=8192)
            fr = np.fft.rfftfreq(8192, 1 / sr)
            out[f"res{cut}_{sr}"] = float(fr[1 + np.argmax(y[1:])])
        print(f"  {sr}: −3 dB del SVF " + "  ".join(f"{c}→{(out[f'lp0_{c}_{sr}'] or 0):.0f}" for c in (1000, 4000, 8000, 16000)))
    return out


def clicks(p, sample=None):
    """Saltos al robar voces, repetir nota, cambiar de motor, de preset o de muestra y al mover mandos."""
    sine = dict(CLEAN, oscAmode=1, oscAlevel=60, release=300, attack=5)
    chord = [on(0.02 + 0.03 * i, 40 + i) for i in range(16)]
    jobs = [
        dict(name="calma", seconds=1.5, set=sine, midi=[on(0.02, 45)]),
        dict(name="roba_voz", seconds=1.6, set=dict(sine, oscAlevel=20), midi=chord + [on(1.0, 60)]),
        dict(name="mono_solapada", seconds=1.6, set=dict(sine, keyboardMode=1), midi=[on(0.02, 45), on(1.0, 52)]),
        dict(name="legato_solapada", seconds=1.6, set=dict(sine, keyboardMode=2), midi=[on(0.02, 45), on(1.0, 52)]),
        dict(name="mono_repetida", seconds=1.6, set=dict(sine, keyboardMode=1), midi=[on(0.02, 45), off(0.95, 45), on(1.0, 45)]),
        dict(name="poly_repetida", seconds=1.6, set=sine, midi=[on(0.02, 45), off(0.95, 45), on(1.0, 45)]),
        dict(name="soltar", seconds=1.6, set=dict(sine, release=10), midi=[on(0.02, 45), off(1.0, 45)]),
        dict(name="cambia_motor", seconds=1.6, set=sine, midi=[on(0.02, 45)], moves=[[1.0, "oscAmode", 2]]),
        dict(name="cambia_filtro", seconds=1.6, set=dict(sine, oscAmode=0, oscAshape=60, cut=900), midi=[on(0.02, 45)], moves=[[1.0, "filterModel", 1]]),
        dict(name="cambia_respuesta", seconds=1.6, set=dict(sine, cut=900), midi=[on(0.02, 45)], moves=[[1.0, "response", 1]]),
        dict(name="cambia_unison", seconds=1.6, set=sine, midi=[on(0.02, 45)], moves=[[1.0, "stackSize1", 6]]),
        dict(name="cambia_calidad", seconds=1.6, set=dict(sine, drive=60), midi=[on(0.02, 45)], moves=[[1.0, "satQuality", 2]]),
        dict(name="sube_ataque", seconds=1.6, set=dict(sine, attack=5), midi=[on(0.02, 45)], moves=[[1.0, "attack", 3000]]),
        dict(name="baja_decay", seconds=1.6, set=dict(sine, sustain=20, decay=3000), midi=[on(0.02, 45)], moves=[[1.0, "decay", 50]]),
        dict(name="cambia_preset", seconds=1.6, preset=2, midi=[on(0.02, 45)], moves=[[1.0, "@preset", 9]]),
        dict(name="arpegio", seconds=1.6, set=dict(sine, arpMode=1, arpDivision=3, arpGate=95, release=300), midi=[on(0.02, 45), on(0.02, 52)]),
        dict(name="orden_efectos", seconds=1.6, set=dict(sine, echoMix=50, comb=40, tape=30), midi=[on(0.02, 45)], moves=[[1.0, "order", 3]]),
        dict(name="tono_eco", seconds=1.6, set=dict(sine, echoMix=60), midi=[on(0.02, 45)], moves=[[1.0, "echoBeat", 0.3]]),
    ]
    if sample:
        jobs += [dict(name="carga_muestra", seconds=1.6, set=dict(sine, oscAmode=5, root=45), file=sample, midi=[on(0.02, 45)], moves=[[1.0, "@file", sample]])]
    _, wav = p.run("clics", jobs)
    out = {}
    for j in jobs:
        x = wav(j["name"])[:, 0]
        # El arpegio va a semicorcheas a 120: un salto cada 125 ms
        at = 1.0 if j["name"] != "arpegio" else 1.02
        peak, calm = burst(x, SR, at)
        i = int(at * SR)
        jump = float(np.max(np.abs(np.diff(x[i - 60:i + 600]))))
        usual = float(np.max(np.abs(np.diff(x[i - 4800:i - 200]))))
        out[j["name"]] = dict(hf=peak, before=calm, jump=jump, usual=usual)
        print(f"  {j['name']:18s} agudos {peak:7.1f} dBFS (antes {calm:7.1f}) · salto entre muestras {jump:.4f} (normal {usual:.4f})")
    return out


def offset(p):
    """Continua en la salida y repetibilidad."""
    jobs = []
    for name, extra in dict(limpio={}, asimetria=dict(slope=100, drive=60), asimetria_max=dict(slope=100, drive=100, oscAlevel=100),
                            body=dict(bodyMix=100, bodyDrive=100, bodyBias=100), feedback=dict(feedbackAmt=85, drive=100, slope=100),
                            analog=dict(analogue=100, feedbackAmt=50, slope=50)).items():
        jobs.append(dict(name=f"dc_{name}", seconds=2.5, set={**CLEAN, **dict(oscAmode=0, oscAshape=100, oscAlevel=80), **extra}, midi=[on(0.02, 36)]))
    for block in (64, 128, 256, 512, 441):
        jobs.append(dict(name=f"bloque_{block}", seconds=3, block=block, preset=1, midi=[on(0.1, 36), off(1.1, 36), on(1.3, 43), off(2.4, 43)]))
    jobs.append(dict(name="otra_vez", seconds=3, block=128, preset=1, midi=[on(0.1, 36), off(1.1, 36), on(1.3, 43), off(2.4, 43)]))
    hits = [e for i in range(6) for e in (on(0.5 * i, 36), off(0.5 * i + 0.2, 36))]
    for name, preset in (("nerve", 1), ("sine", 8), ("strata", 29), ("copper", 17)):
        jobs.append(dict(name=f"golpes_{name}", seconds=3, preset=preset, set=dict(release=20), midi=hits))
    _, wav = p.run("continua", jobs)
    out = {}
    for j in jobs:
        if j["name"].startswith("dc_"):
            x = wav(j["name"])[SR:SR + 96000]
            n = int(round(hz(36) * 2)) * SR / hz(36)
            seg = x[:int(round(n))]
            out[j["name"]] = dict(mean=float(seg[:, 0].mean()), ratio=float(db(seg[:, 0].mean()) - db(np.sqrt(np.mean(seg[:, 0] ** 2)))))
            print(f"  {j['name']:18s} continua {seg[:, 0].mean():+.5f} ({out[j['name']]['ratio']:.1f} dB respecto al nivel)")
    ref = wav("bloque_128")
    for name in ("otra_vez", "bloque_64", "bloque_256", "bloque_512", "bloque_441"):
        out[name] = float(db(np.max(np.abs(wav(name) - ref))))
        print(f"  {name}: diferencia máxima con bloque 128, {out[name]:.1f} dBFS")
        if out[name] > -120: fail(f"{name}: el sonido depende del tamaño de bloque o cambia al repetir")
    for name in ("nerve", "sine", "strata", "copper"):
        x = wav(f"golpes_{name}")
        a = x[:SR // 2]
        level = np.sqrt(np.mean(a ** 2))
        diff = [float(db(np.sqrt(np.mean((x[i * SR // 2:(i + 1) * SR // 2] - a) ** 2)) / level)) for i in range(1, 6)]
        out[f"golpes_{name}"] = diff
        print(f"  mismo golpe repetido ({name}): " + ", ".join(f"{d:.1f}" for d in diff) + " dB respecto al primero")
    return out


def presets(p, names):
    """Los presets de fábrica con la misma frase: nivel, reparto por bandas, mono, cola, continua y CPU."""
    jobs = []
    for i in range(1, len(names) + 1):
        jobs.append(dict(name=f"p{i:02d}", seconds=9, preset=i, midi=[on(0.05, 48, 100), off(2.05, 48), on(2.3, 48, 100), on(2.3, 55, 100), on(2.3, 60, 100), off(4.0, 48), off(4.0, 55), off(4.0, 60)]))
    rows, wav = p.run("presets", jobs)
    out = []
    for i, name in enumerate(names, 1):
        x = wav(f"p{i:02d}")
        note = x[int(0.05 * SR):int(2.05 * SR)]
        mid, side = (note[:, 0] + note[:, 1]) / 2, (note[:, 0] - note[:, 1]) / 2
        env = np.sqrt(np.maximum(signal.fftconvolve(np.sum(x[int(4.0 * SR):] ** 2, 1), np.ones(480) / 480, "same"), 0) + 1e-20)
        ref = env[:480].max()
        silent = np.nonzero(env > ref * 1e-3)[0]
        r = dict(name=name, peak=float(db(np.abs(x).max())), lufs=lufs(note, SR),
                 low=band_energy(mid, SR, 20, 100), body=band_energy(mid, SR, 100, 350), mids=band_energy(mid, SR, 350, 3000),
                 presence=band_energy(mid, SR, 3000, 8000), air=band_energy(mid, SR, 8000, 20000), dc=float(note[:, 0].mean()),
                 width=float(db(np.sqrt(np.mean(side ** 2))) - db(np.sqrt(np.mean(mid ** 2)))), tail=float(silent[-1] / SR) if len(silent) else 0.0,
                 cpu=rows[f"p{i:02d}"]["mean"] / (128 / SR) * 100, p99=rows[f"p{i:02d}"]["p99"] / (128 / SR) * 100,
                 finite=bool(np.isfinite(x).all()))
        out.append(r)
        print(f"  {i:2d} {name:10s} pico {r['peak']:6.1f} · {r['lufs']:6.1f} LUFS · 100–350 menos 3–8k {r['body'] - r['presence']:6.1f} dB · lados {r['width']:6.1f} dB · cola {r['tail']:.1f} s · CPU {r['cpu']:.1f} % · p99 {r['p99']:.1f} %")
    return out


def cpu(p, passes=3):
    """Coste de cada pieza a 48 kHz y bloques de 128, en porcentaje del tiempo disponible de un núcleo."""
    jobs = []

    def add(name, voices, block=128, rate=SR, **s):
        jobs.append(dict(name=name, timing=True, seconds=6, warm=0.8, block=block, rate=rate, set={**CLEAN, **s}, midi=[on(0.01 + 0.002 * i, 40 + 2 * i) for i in range(voices)]))
    add("reposo", 0)
    for v in (1, 4, 8, 16):
        add(f"voces_{v}", v, oscAmode=0, oscAshape=60, oscBmode=0, oscBlevel=30, oscCmode=1, oscClevel=30)
    three = dict(oscBlevel=30, oscClevel=30)
    add("granos_unison16", 8, oscAmode=4, oscBmode=4, oscCmode=4, stackSize1=15, stackSize2=15, stackSize3=15, **three)
    jobs[-1]["file"] = own_table(p)
    for mode in range(8):
        add(f"motor_{MODES[mode]}", 8, oscAmode=mode, oscBmode=mode, oscCmode=mode, oscAshape=60, oscBshape=60, oscCshape=60, **three)
        if mode in (4, 5, 6): jobs[-1]["file"] = own_table(p)
    for uni in (0, 6, 15):
        add(f"unison_{uni + 1}", 8, oscAmode=0, oscBmode=0, oscCmode=0, oscAshape=60, oscBshape=60, oscCshape=60, stackSize1=uni, stackSize2=uni, stackSize3=uni, **three)
    saws = dict(oscAmode=0, oscBmode=0, oscCmode=1, oscAshape=60, oscBshape=60, **three)
    add("matriz", 8, routeIn1=1, routeDepth1=30, routeIn2=2, routeOut2=4, routeDepth2=30, **saws)
    add("satur_4x", 8, satQuality=2, drive=60, **saws)
    add("ladder", 8, filterModel=1, **saws)
    add("reactor", 8, rxMix=100, rxLink2=60, **saws)
    add("matter", 8, matterMix=100, **saws)
    add("organism", 8, orgAmount=80, **saws)
    add("efectos", 8, tape=30, chorus=30, echoMix=30, ring=10, comb=20, crush=10, phaser=30, **saws)
    add("body", 8, bodyMix=100, bodyFold=30, **saws)
    add("todo", 16, rxMix=50, rxLink2=60, matterMix=50, orgAmount=50, filterModel=1, satQuality=2, bodyMix=100, tape=30, chorus=30, echoMix=30, comb=20, phaser=30,
        stackSize1=6, stackSize2=6, routeIn1=1, routeDepth1=30, routeIn2=2, routeOut2=4, routeDepth2=30, **saws)
    for block in (64, 256, 512):
        add(f"bloque_{block}", 8, block=block, **saws)
    for rate in (44100, 96000):
        add(f"rate_{rate}", 8, rate=rate, **saws)
    # Un mando moviéndose sin parar: el bloque se parte en trozos de 32 muestras
    jobs.append(dict(name="moviendo", timing=True, seconds=6, warm=0.8, set={**CLEAN, **saws}, midi=[on(0.01 + 0.002 * i, 40 + 2 * i) for i in range(8)],
                     moves=[[0.02 * k, "cut", 500 + 3000 * (k % 2)] for k in range(300)]))
    # Varias pasadas y se queda la más rápida de cada una: el ordenador hace otras cosas a la vez
    runs = [p.run("cpu", jobs)[0] for _ in range(passes)]
    out = {}
    for j in jobs:
        r = {k: min(rows[j["name"]][k] for rows in runs) for k in ("mean", "median", "p99", "max")}
        budget = j.get("block", 128) / j.get("rate", SR)
        out[j["name"]] = {k: r[k] / budget * 100 for k in ("mean", "median", "p99", "max")}
        v = out[j["name"]]
        print(f"  {j['name']:18s} media {v['mean']:6.2f} % · mediana {v['median']:6.2f} % · p99 {v['p99']:6.2f} % · máx {v['max']:6.1f} %")
    return out


def fuzz(p, params, cases=240):
    """Ajustes al azar (semilla fija): nada de NaN, voces mudas ni picos fuera de sitio."""
    rng = np.random.default_rng(20261228)
    jobs = []
    for i in range(cases):
        s = {}
        for ident, _, lo, hi, _, unit, centre, choices in params:
            if ident.startswith("keyTune") or ident.startswith("arp") or rng.random() < 0.35:
                continue
            if choices:
                s[ident] = int(rng.integers(0, len(choices.split("|"))))
            else:
                s[ident] = float(lo + (hi - lo) * (rng.random() if rng.random() < 0.8 else rng.integers(0, 2)))
        s.update(oscAlevel=80, level=67, sustain=80, attack=5, bodySolo=0)
        jobs.append(dict(name=f"azar{i:03d}", rate=[44100, 48000, 96000][i % 3], seconds=1.4, set=s, midi=[on(0.02, 36 + i % 48), on(0.3, 40 + i % 40), off(1.0, 36 + i % 48), off(1.0, 40 + i % 40)]))
    _, wav = p.run("azar", jobs)
    bad, mute, hot, peaks = [], [], [], []
    for j in jobs:
        x = wav(j["name"])
        sr = j["rate"]
        peak = float(np.abs(x).max())
        peaks.append(peak)
        if not np.isfinite(x).all(): bad.append(j["name"])
        if np.abs(x[int(0.5 * sr):int(0.95 * sr)]).max() < 1e-6: mute.append(j["name"])
        if peak > 1.0: hot.append((j["name"], peak))
    print(f"  {len(jobs)} ajustes al azar: {len(bad)} con NaN, {len(mute)} mudos con la nota puesta, {len(hot)} por encima de 0 dBFS (máximo {max(peaks):.2f})")
    for name in bad: fail(f"{name}: hay valores no numéricos")
    for name in mute: fail(f"{name}: mudo con la nota puesta")
    for name, peak in hot: fail(f"{name}: pico de {peak:.2f}")
    return dict(cases=len(jobs), bad=bad, mute=mute, hot=sorted(hot, key=lambda h: -h[1])[:12], max=max(peaks))


# Proyectos guardados con ORIGIN tal como estaba el 28-12-2026, antes de tocar el motor. No se vuelven a crear.
_BASS = [[0, 1.5, 36, 100], [1.5, 0.4, 36, 80], [2, 1.9, 43, 110], [4, 0.4, 31, 100], [4.5, 0.4, 43, 90], [5, 1, 34, 100], [6, 2, 36, 120]]
_CHORD = [[0, 3.5, 48, 90], [0, 3.5, 55, 90], [0, 3.5, 60, 90], [4, 3.5, 50, 100], [4, 3.5, 57, 100], [4, 3.5, 65, 100]]
_LEGATO = [[0, 1.2, 45, 100], [1, 1.2, 52, 100], [2, 2.2, 48, 100], [4, 1, 45, 100], [5, 2.5, 57, 100]]
PROJECTS = {
    "automatizacion": dict(preset=1, notes=_BASS, curves=dict(cut=[[0, 400], [3, 6000], [6, 500]], oscAshape=[[0, 10], [8, 95]], macro1=[[0, 0], [4, 100]]), set=dict(routeIn1=13, routeOut1=2, routeDepth1=60)),
    "rutas": dict(preset=9, notes=_BASS, set=dict(routeIn1=1, routeOut1=0, routeDepth1=40, routeIn2=9, routeOut2=4, routeDepth2=-30, routeIn3=26, routeOut3=12, routeDepth3=25, routeIn4=21, routeOut4=17, routeDepth4=50,
                                                  modShape1=5, modPeriod1=0.5, curveNode3=-80, curveNode7=65, auxAttack1=400)),
    "muestra": dict(notes=_CHORD, file="@", set=dict(oscAmode=5, oscAlevel=70, oscBmode=4, oscBlevel=40, root=45, cut=6000, tune=0, grainJitter=30)),
    "granite-keys": dict(type="valleyGraniteKeys", notes=_CHORD),
    "ab": dict(preset=29, presetB=26, notes=_BASS),
    "legato-microtonal": dict(preset=4, notes=_LEGATO, set=dict(keyboardMode=2, glideMs=140, keyTune49=-31, keyTune53=22, keyTune58=48.5)),
    "arpegio": dict(preset=11, notes=_CHORD, bpm=140, set=dict(arpMode=3, arpDivision=3, arpRange=1, shuffle=30)),
    "todo": dict(preset=31, notes=_CHORD, bpm=93, set=dict(chorus=30, echoMix=35, phaser=40, comb=15, stackSize1=6, stackSize2=3, filterModel=1, satQuality=1)),
}


def projects(p, sample, create=False):
    """Los proyectos de antes del cambio: se abren con los mismos valores y la exportación suena igual."""
    kept = os.path.join(HERE, "proyectos")
    work = os.path.join(p.folder, "proyectos")
    os.makedirs(work, exist_ok=True)
    if create:
        os.makedirs(kept, exist_ok=True)
        missing = [n for n in PROJECTS if not os.path.exists(os.path.join(kept, n + ".valleys"))]
        p.run("proyectos", [], projects=[dict({k: (sample if v == "@" else v) for k, v in PROJECTS[n].items()}, save=os.path.join(work, n + ".valleys")) for n in missing])
        for n in missing:
            text = open(os.path.join(work, n + ".valleys"), encoding="utf8").read()
            with open(os.path.join(kept, n + ".valleys"), "w", encoding="utf8", newline="\n") as f:
                f.write(text.replace(sample, "@MUESTRA@"))      # la muestra va con la ruta de cada ordenador
    names = sorted(n[:-8] for n in os.listdir(kept) if n.endswith(".valleys"))
    for n in names:
        text = open(os.path.join(kept, n + ".valleys"), encoding="utf8").read().replace("@MUESTRA@", sample)
        with open(os.path.join(work, n + ".valleys"), "w", encoding="utf8", newline="\n") as f:
            f.write(text)
    rows, _ = p.run("proyectos", [], projects=[dict(name=n, open=os.path.join(work, n + ".valleys")) for n in names])
    out = {}
    for n in names:
        r = rows[n]
        if not r["opened"] or r["error"]:
            fail(f"proyecto {n}: no se abre o no se exporta ({r['error']})")
            continue
        sr, x = wavfile.read(os.path.join(work, n + ".wav"))
        x = x.astype(np.float64) / 2 ** 31 if x.dtype == np.int32 else x.astype(np.float64)
        mid, side = (x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2
        out[n] = dict(type=r["type"], sound=r["originSoundName"], sideB=r["originSideB"], alternate=r["alternate"], curves=r["curves"], values=r["values"], seconds=len(x) / sr,
                      lufs=lufs(x, sr), low=band_energy(mid, sr, 20, 100), body=band_energy(mid, sr, 100, 350), mids=band_energy(mid, sr, 350, 3000), presence=band_energy(mid, sr, 3000, 8000),
                      air=band_energy(mid, sr, 8000, 20000), width=float(db(np.sqrt(np.mean(side ** 2))) - db(np.sqrt(np.mean(mid ** 2)))), dc=float(x[:, 0].mean()))
        print(f"  {n:18s} {out[n]['type']:18s} {len(r['values']):3d} valores propios · {sum(r['curves'].values()):2d} puntos de automatización · {out[n]['seconds']:.1f} s · {out[n]['lufs']:.1f} LUFS")
    return out


def check_projects(rows):
    if not os.path.exists(REFERENCE): return
    old = json.load(open(REFERENCE, encoding="utf8")).get("proyectos", {})
    worst = 0.0
    for name, ref in old.items():
        now = rows.get(name)
        if now is None:
            fail(f"falta el proyecto {name}")
            continue
        for key in ("type", "sound", "sideB", "alternate", "curves"):
            if now[key] != ref[key]: fail(f"proyecto {name}: {key} {ref[key]} → {now[key]}")
        for ident in set(ref["values"]) | set(now["values"]):
            a, b = ref["values"].get(ident), now["values"].get(ident)
            if a is None or b is None or abs(a - b) > 1e-4 * max(1, abs(a)): fail(f"proyecto {name}: {ident} {a} → {b}")
        if abs(now["seconds"] - ref["seconds"]) > 0.05: fail(f"proyecto {name}: dura {ref['seconds']:.2f} → {now['seconds']:.2f} s")
        worst = max(worst, compare(f"proyecto {name}", ref, now))
    print(f"  proyectos: {len(old)} comparados con la referencia, mayor diferencia {worst:.2f} dB")


def compare(title, ref, now):
    """Nivel, bandas, anchura y continua contra la referencia. Devuelve la mayor diferencia en dB."""
    worst = 0.0
    for key in ("lufs", "low", "body", "mids", "presence", "air", "width"):
        if key != "lufs" and ref[key] < (-45 if key == "width" else -75): continue      # demasiado flojo para comparar
        d = abs(now[key] - ref[key])
        worst = max(worst, d)
        if d > 0.1: fail(f"{title}: {key} {ref[key]:.1f} → {now[key]:.1f} dB")
    if abs(now["dc"] - ref["dc"]) > 0.003: fail(f"{title}: continua {ref['dc']:.4f} → {now['dc']:.4f}")
    return worst


def inventory(p):
    rows, _ = p.run("inventario", [], inventory=True)
    inv = rows["@inventory"]
    print(f"  {len(inv['params'])} parámetros · {len(inv['presets'])} presets · cargar uno, {np.median(inv['loadMs']):.0f} ms (máx. {max(inv['loadMs']):.0f}) · {inv['memoryPerInstanceMB']:.1f} MB por instancia")
    return inv


def undo(p):
    """Cada gesto de la ventana se deshace de un paso: vuelve lo que suena y lo que se guarda en el proyecto."""
    p.run("deshacer", [], undo=True)
    with open(os.path.join(p.folder, "deshacer", "resultado.jsonl"), encoding="utf8") as f:
        rows = [json.loads(line) for line in f]
    for r in rows:
        if not (r["sound"] and r["project"] and r["redo"]):
            fail(f"deshacer «{r['gesture']}»: suena igual que antes {r['sound']}, proyecto {r['project']}, rehacer {r['redo']}")
    print(f"  {len(rows)} gestos, {sum(r['sound'] and r['project'] and r['redo'] for r in rows)} se deshacen y se rehacen bien")
    return rows


def table(params):
    """El contrato con los proyectos guardados: número, identificador, recorrido, valor inicial y opciones."""
    lines = ["\t".join(("n", "id", "min", "max", "inicial", "unidad", "centro", "opciones", "nombre"))]
    for i, (ident, name, lo, hi, start, unit, centre, choices) in enumerate(params):
        lines.append("\t".join([str(i), ident] + [f"{v:g}" for v in (lo, hi, start, unit, centre)] + [choices, name]))
    return lines


def check_params(params):
    """Un proyecto antiguo solo se abre igual si no cambia nada de lo que ya había. El nombre visible sí puede cambiar."""
    if not os.path.exists(PARAMS): return
    old = open(PARAMS, encoding="utf8").read().splitlines()
    new = table(params)
    for was, now in zip(old[1:], new[1:]):
        if was.split("\t")[:8] != now.split("\t")[:8]: fail(f"parámetro: antes «{was}», ahora «{now}»")
    if len(new) < len(old): fail(f"faltan {len(old) - len(new)} parámetros")
    print(f"  parámetros: {len(old) - 1} de la referencia comprobados, {max(0, len(new) - len(old))} nuevos")


def check_presets(rows):
    """El sonido de cada preset, contra la referencia: nivel, bandas, anchura, continua y cola."""
    if not os.path.exists(REFERENCE): return
    old = {r["name"]: r for r in json.load(open(REFERENCE, encoding="utf8"))["presets"]}
    worst = 0.0
    for r in rows:
        ref = old.get(r["name"])
        if ref is None: continue
        worst = max(worst, compare(f"preset {r['name']}", ref, r))
        if abs(r["tail"] - ref["tail"]) > 0.35: fail(f"preset {r['name']}: cola {ref['tail']:.2f} → {r['tail']:.2f} s")
    missing = set(old) - {r["name"] for r in rows}
    if missing: fail("faltan presets: " + ", ".join(sorted(missing)))
    print(f"  presets: {len(old)} comparados con la referencia, mayor diferencia {worst:.2f} dB")


GROUPS = ["inventario", "afinacion", "aliasing", "filtros", "clics", "continua", "presets", "proyectos", "deshacer", "cpu", "azar"]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) < 2:
        sys.exit(__doc__)
    sys.stdout.reconfigure(encoding="utf8")
    quick, save = "--rapido" in sys.argv, "--guardar" in sys.argv
    p = Probe(args[0], args[1])
    wanted = args[2:] or (["inventario", "afinacion", "continua", "presets", "proyectos", "deshacer", "azar"] if quick else GROUPS)
    path = os.path.join(p.folder, "medidas.json")
    result = json.load(open(path, encoding="utf8")) if os.path.exists(path) else {}
    if "inventario" in wanted or "inventario" not in result:
        result["inventario"] = inventory(p)
        if not save: check_params(result["inventario"]["params"])
    names, params = result["inventario"]["presets"], result["inventario"]["params"]
    sample = os.path.join(p.folder, "tono.wav")
    t = np.arange(4 * SR) / SR
    wavfile.write(sample, SR, (0.6 * np.sin(2 * np.pi * hz(45) * t)).astype(np.float32))
    todo = dict(afinacion=lambda: tuning(p), aliasing=lambda: alias(p), filtros=lambda: filters(p), clics=lambda: clicks(p, sample),
                continua=lambda: offset(p), presets=lambda: presets(p, names),
                proyectos=lambda: projects(p, sample, "--crear-proyectos" in sys.argv), deshacer=lambda: undo(p), cpu=lambda: cpu(p, 1 if quick else 3), azar=lambda: fuzz(p, params, 60 if quick else 240))
    for g in wanted:
        if g in todo:
            result[g] = todo[g]()
            if g == "presets" and not save: check_presets(result[g])
            if g == "proyectos" and not save: check_projects(result[g])
        with open(path, "w", encoding="utf8") as f:
            json.dump(result, f, ensure_ascii=False, indent=1)
    if save:
        with open(PARAMS, "w", encoding="utf8", newline="\n") as f:
            f.write("\n".join(table(params)) + "\n")
        keep = {k: v for k, v in result.items() if k not in ("inventario", "cpu", "deshacer")}
        for r in keep.get("presets", []):
            for key in ("cpu", "p99"): r.pop(key, None)
        with open(REFERENCE, "w", encoding="utf8", newline="\n") as f:
            json.dump(rounded(keep), f, ensure_ascii=False, indent=1)
            f.write("\n")
        print("Referencia guardada en", HERE)
    print("Guardado en", path)
    print(f"== {len(problems)} DIFERENCIAS CON LA REFERENCIA ==" if problems else "== ORIGIN COMO LA REFERENCIA ==")
    sys.exit(1 if problems else 0)


def rounded(v):
    if isinstance(v, float): return round(v, 5)
    if isinstance(v, dict): return {k: rounded(x) for k, x in v.items()}
    return [rounded(x) for x in v] if isinstance(v, (list, tuple)) else v


if __name__ == "__main__":
    main()
