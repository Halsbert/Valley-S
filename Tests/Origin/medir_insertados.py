"""Los efectos de fuera metidos en la cadena de ORIGIN, con efectos de mentira (Toy, en motor_test.cpp) que hacen una cuenta exacta. Lo usa medir_motor.py, y solo con el motor suelto:
con efectos de verdad se prueba en Valley (VALLEY_SELFTEST_SOLO=insertados)."""
import os
import numpy as np
from scipy import signal

LATENCY = 39


def groups(names):
    globals().update({k: v for k, v in names.items() if not k.startswith("__")})
    return dict(insertados=inside)


def inside(p):
    if "ORIGIN" not in os.path.basename(p.exe).upper().replace("VALLEY", ""): return print("[insertados] solo con el motor suelto")
    toy = lambda insert, kind="none", value=1, **k: dict(insert=insert, kind=kind, value=value, **k)
    a = [on(0.02, 45, 100), on(0.12, 52, 100), off(0.6, 45), off(0.7, 52)]
    # Con algo que mover en los siete propios, por si un cambio de sitio se los lleva por delante
    busy = dict(BARE, oscAPos=60, fxDriveOn=1, fxDriveAmount=12, fxEqOn=1, fxEqMid1Gain=6, fxChorusOn=1, fxReverbOn=1, fxReverbMix=25)
    last = {f"fxSlot{i + 1}": k for i, k in enumerate([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10])}
    order = lambda *kinds: {f"fxSlot{i + 1}": k for i, k in enumerate([*kinds, *[k for k in range(11) if k not in kinds]])}
    jobs, pairs = [], []

    def same(text, one, other, delay=0, limit=-200, start=0.0, scale=1.0):
        """one, retrasado `delay` muestras, tiene que ser other por `scale`."""
        n = len(pairs)
        for t, j in (("a", one), ("b", other)): jobs.append(dict(dict(seconds=1.6, midi=a), **j, name=f"{n}{t}"))
        pairs.append((text, delay, limit, start, scale))

    plain = dict(set=busy)
    same("uno que no hace nada", dict(plain, guests=[toy(0)]), plain)
    same("y cuatro", dict(plain, guests=[toy(i) for i in range(4)]), plain)
    same("uno que retrasa 1000", dict(plain, guests=[toy(0, latency=1000)]), plain, 1000)
    same("el mismo, apagado", dict(set=dict(busy, fxInsert1On=0), guests=[toy(0, "gain", 3, latency=1000)]), plain, 1000)
    same("a la mitad de Mix: no hay filtro peine", dict(set=dict(busy, fxInsert1Mix=50), guests=[toy(0, latency=1000)]), plain, 1000)
    same("Mix a cero", dict(set=dict(busy, fxInsert1Mix=0), guests=[toy(0, "gain", 3, latency=77)]), plain, 77)
    same("dos seguidos: 300 y 41", dict(plain, guests=[toy(1, latency=300), toy(3, latency=41)]), plain, 341)
    same("con más retraso que la rejilla y bloques de 441", dict(plain, block=441, guests=[toy(1, latency=300), toy(3, latency=41)]), plain, 341)
    # Un camino y el otro: lo que va por B se suma en su sitio. Sin nada propio encendido, para que la suma sea exacta
    bare = dict(BARE, oscAPos=60, volume=-12)
    both = dict(bare, fxLane9=1, fxParallel=0)
    same("uno en cada camino, con retrasos distintos", dict(set=both, guests=[toy(0, latency=300), toy(1, latency=41)]), dict(set=bare), 341, scale=2, limit=-150)
    same("los dos en B", dict(set=dict(both, fxLane8=1), guests=[toy(0, latency=300), toy(1, latency=41)]), dict(set=bare), 341, scale=2, limit=-150)
    same("en B, y Drive también", dict(set=dict(both, fxLane1=1, fxDriveOn=1, fxDriveMix=0), guests=[toy(1, latency=41)]), dict(set=bare), 41, scale=2, limit=-120)
    same("Drive en B y el de fuera en A", dict(set=dict(bare, fxLane1=1, fxDriveOn=1, fxDriveMix=0, fxParallel=0), guests=[toy(1, latency=41)]), dict(set=bare), 41, scale=2, limit=-120)
    same("en B y apagado: B no suena", dict(set=dict(both, fxInsert2On=0), guests=[toy(1, "gain", 5, latency=41)]), dict(set=bare), 41)
    # Van en el orden que dice la fila
    loud = dict(bare, fxDriveOn=1, fxDriveAmount=18, fxDriveType=2)
    same("ganancia y luego suma", dict(set=dict(bare, **order(7, 8)), guests=[toy(0, "gain", 0.5), toy(1, "add", 0.0625)]), dict(set=bare, guests=[toy(0, "add", 0.125), toy(1, "gain", 0.5)]), start=0.03)
    same("y al revés, por los sitios y no por el número", dict(set=dict(bare, **order(8, 7)), guests=[toy(0, "gain", 0.5), toy(1, "add", 0.125)]), dict(set=bare, guests=[toy(0, "add", 0.125), toy(1, "gain", 0.5)]), start=0.03)
    same("delante de Drive no es lo mismo que detrás", dict(set=dict(loud, **order(7, 0)), guests=[toy(0, "gain", 0.25)]), dict(set=dict(loud, **order(0, 7)), guests=[toy(0, "gain", 0.25)]), limit=None)
    # La matriz mueve lo suyo, y al quitarla vuelve
    route = lambda dest, amount: dict(macro1=100, mod1Source=13, mod1Dest=toDest(dest), mod1Amount=amount)
    same("un mando suyo, con la matriz", dict(set=dict(bare, **route("Insert Control 1", 50)), guests=[toy(2, "gain", 0.25, knob=0)]), dict(set=bare, guests=[toy(2, "gain", 0.75)]))
    same("y su Mix", dict(set=dict(bare, **route("Insert 3 Mix", -60)), guests=[toy(2, "gain", 0)]), dict(set=dict(bare, fxInsert3Mix=40), guests=[toy(2, "gain", 0)]), limit=-120)
    same("al quitar la ruta, el mando vuelve", dict(set=dict(bare, **route("Insert Control 1", 50)), moves=[[0.3, "mod1On", 0]], guests=[toy(2, "gain", 0.25, knob=0)]), dict(set=bare, guests=[toy(2, "gain", 0.25)]), start=0.35)
    # Uno roto no se lleva por delante lo que va detrás
    same("uno que da números rotos: en cuanto deja, todo sigue", dict(set=dict(busy, **order(7)), guests=[toy(0, "broken")]), plain, limit=None)
    rows, wav = p.run("insertados", jobs)
    for i, (text, delay, limit, start, scale) in enumerate(pairs):
        x, y = wav(f"{i}a"), wav(f"{i}b") * scale
        x, y = x[delay:], y[:len(y) - delay] if delay else y
        g = float(db(np.abs(x[int(start * SR):] - y[int(start * SR):]).max() + 1e-15))
        if limit is None: print(f"  {text}: distinto a {g:.0f} dBFS" + check(g > -60 and np.isfinite(x).all() and np.abs(x).max() <= 1, f"{text}: {g:.0f} dBFS"))
        else: print(f"  {text}: {g:.0f} dBFS" + check(g < limit and np.abs(y).max() > 0.02, f"{text}: a {g:.0f} dBFS"))
    broken = wav(f"{len(pairs) - 1}a")
    print("  y su reverb sigue viva detrás" + check(np.abs(broken[int(1.2 * SR):]).max() > 1e-4, "un efecto roto deja muda la reverb"))
    lost = sum(r.get("lost", 0) for r in rows.values())
    print(f"  saben por dónde va el bloque: {lost} fallos" + check(lost == 0, f"los de fuera no saben por dónde va el bloque: {lost}"))

    # Ponerlos, quitarlos y moverlos sonando
    still = dict(set=dict(bare, oscAPos=0, env1Release=200), seconds=2.4, midi=[on(0.02, 33, 100)])       # un seno grave: por encima de 9 kHz no tiene nada
    cases = {
        "poner uno": ([[1.0, [toy(0, "gain", 0.7)]]], {}, []),
        "cambiarlo por otro": ([[1.0, [toy(0, "gain", 0.4)]]], dict(guests=[toy(0, "gain", 0.8)]), []),
        "quitarlo": ([[1.0, []]], dict(guests=[toy(0, "gain", 0.6)]), []),
        "poner uno que retrasa": ([[1.0, [toy(0, "gain", 0.7, latency=2000)]]], {}, []),
        "poner otro al lado de uno que retrasa": ([[1.0, [toy(0, "gain", 0.7, latency=700, same=1), toy(1, latency=90)]]], dict(guests=[toy(0, "gain", 0.7, latency=700)]), []),
        "cambiar de camino uno que retrasa": ([], dict(guests=[toy(0, "gain", 0.7, latency=700)]), [[1.0, "fxLane8", 1]]),
        "encender y apagar uno que retrasa": ([], dict(guests=[toy(0, "gain", 0.3, latency=700)]), [[1.0, "fxInsert1On", 0], [1.5, "fxInsert1On", 1]]),
        "ponerlo el primero": ([], dict(guests=[toy(0, "clip", 2, latency=0)]), [[1.0, "fxSlot1", 7]]),
    }
    jobs = [dict(still, name=str(i), guestMoves=m, moves=v, **g) for i, (m, g, v) in enumerate(cases.values())] + [dict(still, name="quieto")]
    rows, wav = p.run("insertados_cambios", jobs)
    sharp = signal.butter(6, 9000, "highpass", fs=SR, output="sos")
    burst = lambda x, a_, b_: float(db(np.abs(signal.sosfiltfilt(sharp, x)[int(a_ * SR):int(b_ * SR)]).max() + 1e-12))
    calm = burst(wav("quieto")[:, 0], 0.5, 0.95)
    for i, name in enumerate(cases):
        x = wav(str(i))[:, 0]
        b = max(burst(x, 0.97, 1.25), burst(x, 1.47, 1.75))
        r = rows[str(i)]
        print(f"  {name}: {b:.0f} dBFS por encima de 9 kHz (quieto, {calm:.0f})" + check(b < -80 and np.abs(x[int(1.9 * SR):]).max() > 0.02, f"{name}: clic de {b:.0f} dBFS, o se queda mudo")
              + (check(r["freed"] == r["lists"] - 1 or r["lists"] == 1, f"{name}: no suelta la lista vieja") if "lists" in r else ""))

    # Las colas: con Tails, lo que ya estaba dando vueltas acaba de salir; sin Tails se corta, y al volver a encenderlo no suena lo de antes
    note = [on(0.02, 57, 110), off(0.12, 57)]
    echo = [toy(0, "echo", 0.7, echo=12000, rest=14000)]
    jobs = [dict(name="colas", set=dict(bare, fxTails=1), moves=[[0.4, "fxInsert1On", 0]]), dict(name="corte", set=dict(bare, fxTails=0), moves=[[0.4, "fxInsert1On", 0], [1.0, "fxInsert1On", 1]]),
            dict(name="siempre", set=bare)]
    # Un segundo y medio entre eco y eco: en medio no hay nada, y no se puede dormir
    jobs += [dict(name="lejos", set=bare, guests=[toy(0, "echo", 0.7, echo=72000, rest=80000)], seconds=5)]
    rows, wav = p.run("insertados_colas", [dict(dict(seconds=2.5, midi=note, guests=echo), **j) for j in jobs])
    level = lambda n, a_, b_: float(np.abs(wav(n)[int(a_ * SR):int(b_ * SR)]).max())
    print(f"  apagado con Tails, los ecos siguen: {db(level('colas', 0.75, 0.95) / level('siempre', 0.75, 0.95)):.2f} dB" + check(abs(db(level("colas", 0.75, 0.95) / level("siempre", 0.75, 0.95))) < 0.1, "apagar uno de fuera corta su cola"))
    print(f"  sin Tails se corta ({db(level('corte', 0.5, 0.95) + 1e-9):.0f} dBFS), y al encenderlo no vuelve ({db(level('corte', 1.05, 2.4) + 1e-9):.0f})" + check(level("corte", 0.5, 2.4) < 1e-4, "sin Tails, uno de fuera no se corta, o vuelve lo de antes"))
    print(f"  un eco tras segundo y medio de silencio llega: {db(level('lejos', 1.5, 1.8)):.0f} dBFS, y el siguiente, {db(level('lejos', 3.0, 3.3)):.0f}" + check(level("lejos", 3.0, 3.3) > 0.4 * level("lejos", 1.5, 1.8) > 1e-3, "la cadena se duerme entre dos ecos"))

    # Da igual el tamaño de bloque, también con cambios a mitad
    jobs = [dict(name=f"b{b}", block=b, seconds=1.6, midi=a, set=dict(busy, fxLane9=1), guests=[toy(0, "clip", 2, latency=130), toy(1, "echo", 0.5, echo=5000)], guestMoves=[[0.8, [toy(0, "clip", 2, latency=130, same=1), toy(1, "echo", 0.5, echo=5000, same=1), toy(2, "gain", 0.5, latency=50)]]]) for b in (64, 128, 256, 512)]
    rows, wav = p.run("insertados_bloques", jobs)
    worst = max(float(db(np.abs(wav(f"b{b}") - wav("b64")).max() + 1e-15)) for b in (128, 256, 512))
    print(f"  bloques de 64 a 512: {worst:.0f} dBFS de diferencia" + check(worst < -120, f"los de fuera dependen del bloque: {worst:.0f} dBFS"))

    # Al azar: con cualquier sonido, y poniendo, quitando y moviendo efectos rotos y sanos, ni números rotos ni memoria de otro (con los sanitizadores)
    rng = np.random.default_rng(5)
    pick = lambda: [toy(int(i), str(rng.choice(["none", "gain", "add", "clip", "echo", "broken"])), float(rng.uniform(-1, 1)), latency=int(rng.choice([0, 0, 1, 31, 32, 33, 500, 4000])), echo=int(rng.integers(1, 9000)), rest=int(rng.integers(0, 9000)),
                        **({"knob": int(rng.integers(0, 8))} if rng.random() < 0.5 else {}), **({"same": 1} if rng.random() < 0.3 else {})) for i in rng.choice(4, int(rng.integers(0, 5)), replace=False)]
    jobs = []
    for i in range(60):
        s = dict(bare, **{k: float(rng.integers(0, 2)) for k in ("fxDriveOn", "fxEqOn", "fxChorusOn", "fxDelayOn", "fxReverbOn", "fxTails")}, **{f"fxLane{k}": int(rng.integers(0, 2)) for k in range(1, 12)}, **{f"fxSlot{k}": int(rng.integers(0, 11)) for k in range(1, 12)})
        moves = [[float(t), str(rng.choice([f"fxLane{int(rng.integers(1, 12))}", f"fxSlot{int(rng.integers(1, 12))}", f"fxInsert{int(rng.integers(1, 5))}On", "fxTails"])), int(rng.integers(0, 2))] for t in np.sort(rng.uniform(0, 1.4, 12))]
        midi = [m for t in np.sort(rng.uniform(0, 0.9, 5)) for m in (lambda n: (on(float(t), n, 100), off(float(t) + 0.1, n)))(int(rng.integers(30, 80)))]
        first = pick()
        jobs.append(dict(name=str(i), seconds=1.5, block=int(rng.choice([1, 32, 64, 441, 512])), set=dict(s, mod1Source=1, mod1Dest=toDest(f"Insert Control {int(rng.integers(1, 9))}"), mod1Amount=80, lfo1Hz=7, lfo1Sync=0), moves=moves, midi=midi,
                         guests=[dict(g, same=0) for g in first], guestMoves=[[float(t), pick()] for t in np.sort(rng.uniform(0, 1.3, 6))]))
    rows, wav = p.run("insertados_azar", jobs)
    bad = [i for i in range(60) if not np.isfinite(wav(str(i))).all() or np.abs(wav(str(i))).max() > 1.0]
    print(f"  60 casos al azar: {len(bad)} con números rotos o por encima de 0 dBFS" + check(not bad, f"al azar falla: {bad}"))
