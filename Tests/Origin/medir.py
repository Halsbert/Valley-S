#!/usr/bin/env python3
"""La sonda y las cuentas que comparten las medidas de ORIGIN (medir_motor.py, medir_fase4.py, medir_banco.py, demo_origin2.py).

    python Tests/Origin/medir.py "<Valley S>" <carpeta de salida>

Suelto, comprueba que un proyecto antiguo con Granite Keys se abre con los mismos valores y suena igual que la referencia (README.md):
ese instrumento ya no se ofrece, pero lleva lo que queda del primer motor de ORIGIN. Sale con 1 si algo no coincide.
Necesita numpy y scipy. El programa solo toca y guarda el audio (--origin-probe, Source/UI/Origin2/OriginProbe.cpp): las cuentas van aquí.
"""
import json, os, subprocess, sys, time, warnings
import numpy as np
from scipy import signal
from scipy.io import wavfile

warnings.filterwarnings("ignore", category=wavfile.WavFileWarning)      # los trozos del WAV que no son audio

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
REFERENCE = os.path.join(HERE, "referencia.json")
problems = []      # lo que no coincide con la referencia


def fail(text):
    problems.append(text)
    print("  DISTINTO", text)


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


def projects(p):
    kept = os.path.join(HERE, "proyectos")
    work = os.path.join(p.folder, "proyectos")
    os.makedirs(work, exist_ok=True)
    names = sorted(n[:-8] for n in os.listdir(kept) if n.endswith(".valleys"))
    for n in names:
        text = open(os.path.join(kept, n + ".valleys"), encoding="utf8").read()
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
        out[n] = dict(type=r["type"], curves=r["curves"], values=r["values"], seconds=len(x) / sr,
                      lufs=lufs(x, sr), low=band_energy(mid, sr, 20, 100), body=band_energy(mid, sr, 100, 350), mids=band_energy(mid, sr, 350, 3000), presence=band_energy(mid, sr, 3000, 8000),
                      air=band_energy(mid, sr, 8000, 20000), width=float(db(np.sqrt(np.mean(side ** 2))) - db(np.sqrt(np.mean(mid ** 2)))), dc=float(x[:, 0].mean()))
        print(f"  {n:18s} {out[n]['type']:18s} {len(r['values']):3d} valores propios · {sum(r['curves'].values()):2d} puntos de automatización · {out[n]['seconds']:.1f} s · {out[n]['lufs']:.1f} LUFS")
    return out


def check_projects(rows):
    old = json.load(open(REFERENCE, encoding="utf8"))["proyectos"]
    worst = 0.0
    for name, ref in old.items():
        now = rows.get(name)
        if now is None:
            fail(f"falta el proyecto {name}")
            continue
        for key in ("type", "curves"):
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


if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    check_projects(projects(Probe(sys.argv[1], sys.argv[2])))
    print(f"== {len(problems)} DIFERENCIAS CON LA REFERENCIA ==" if problems else "== GRANITE KEYS COMO LA REFERENCIA ==")
    sys.exit(1 if problems else 0)
