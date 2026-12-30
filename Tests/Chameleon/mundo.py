#!/usr/bin/env python3
"""Añade a Resources/Chameleon/Library.json los instrumentos del mundo y experimentales.

    python3 Tests/Chameleon/mundo.py <carpeta con los repositorios> <Chameleon_motor_test> Resources/Chameleon/Library.json

La carpeta lleva cada repositorio con su nombre, en la versión de SETS. Se puede repetir: quita los suyos y los vuelve a poner.

Tres clases: los que traen un SFZ que vale; los que solo son muestras sueltas o traen un mapa desafinado, con un SFZ hecho aquí (campo «sfz»), y los que
vienen en un SoundFont (campo «sf2»). Las afinaciones corregidas (TUNE) están medidas con autocorrelación sobre las muestras. Todo CC0 o de dominio público,
menos el gamelán, que es Artistic License 2.0. Lo que se queda fuera y por qué, en docs/CHAMELEON.md.
"""
import json, math, os, posixpath, re, subprocess, sys, urllib.parse
import soundfile

ROOT, TOOL, OUT = sys.argv[1:4]
W, S, P, X = "World Winds", "World Strings", "World Percussion", "Experimental"
CC0 = "CC0 1.0"
read = lambda repo, f: open(os.path.join(ROOT, repo.split("/")[1], f), encoding="utf-8", errors="replace").read()


def shifted(sfz, keys, cents=0, volume=0):
    """El mismo instrumento, con las teclas donde de verdad suena; o más bajo, si una sola nota se pasa de 0 dB."""
    def make(repo, at):
        if cents == 0 and volume == 0: return f"// {sfz}, {keys} keys up: the key played is the note heard\n<control>\nnote_offset={keys}\n#include \"{sfz}\"\n"
        text = "\n".join(l.split("//")[0].rstrip() for l in read(repo, posixpath.join(at, sfz)).replace("\r", "").split("\n") if l.split("//")[0].strip())
        if "<global>" not in text: text = "<global>\n" + text
        return f"<control>\nnote_offset={keys}\n" + text.replace("<global>", f"<global>\nglobal_tune={cents}\nglobal_volume={volume}") + "\n"
    make.where = True
    return make


def tuned(sfz, cents):
    """El mismo SFZ con cada muestra afinada. cents: por muestra (un trozo de su nombre), o un número para todas."""
    def make(repo):
        def fix(m):
            name = m.group(1).strip()
            c = cents if isinstance(cents, (int, float)) else next((v for k, v in cents.items() if k in name), 0)
            return f"sample={name.replace(chr(92), '/')}" + (f"\ntune={c}" if c else "")
        text = read(repo, sfz).replace("\r", "")
        assert "tune=" not in text, sfz
        return re.sub(r"sample=(.*)", fix, "\n".join(l.split("//")[0].rstrip() for l in text.split("\n") if l.split("//")[0].strip())) + "\n"
    return make


def keys(folder, files, first=36, extra=""):
    """Una muestra por tecla."""
    def make(repo):
        out = f"<global> loop_mode=no_loop pitch_keytrack=0 {extra}\n"
        for i, f in enumerate(files):
            if f: out += f"<region> sample={folder}{f} key={first + i}{' group=1 off_by=1' if f.startswith('*') else ''}\n".replace("*", "")
        return out
    return make


def held(file, root, cents, start, end, fade, more=""):
    """Un sonido suelto que se toca por todo el teclado, con un bucle en su parte estable."""
    return lambda repo: f"<region> sample={file} pitch_keycenter={root} tune={cents} loop_mode=loop_continuous loop_start={start} loop_end={end} loop_crossfade={fade} ampeg_release=0.6 {more}\n"


# --- Gamelán: sus dos escalas no caben en las doce teclas. Pelog (1 a 7), en las blancas; slendro (1, 2, 3, 5, 6), en las negras. Sin cambiar su afinación.
WHITE, BLACK = {1: 0, 2: 2, 3: 4, 4: 5, 5: 7, 6: 9, 7: 11}, {1: 1, 2: 3, 3: 6, 5: 8, 6: 10}
GAMELAN = "Gamelao_CdM/WAV/Gamela\u0303o da Casa Da Mu\u0301sica - Porto, Portugal/"      # la tilde va aparte de la letra, como en el repositorio


def gamelan(folder, code, octave, extra=""):
    def make(repo):
        base = os.path.join(ROOT, repo.split("/")[1], GAMELAN, folder)
        found, peak = [], 0
        for f in sorted(os.listdir(base)):
            m = re.fullmatch(code + r"([PS])L(\d)([hl]*)([fps]?)\.wav", f)
            if not m: continue
            x, _ = soundfile.read(os.path.join(base, f))
            peak = max(peak, abs(x).max())
            step = (WHITE if m[1] == "P" else BLACK)[int(m[2])] + 12 * (m[3].count("h") - m[3].count("l"))
            found.append((octave * 12 + 12 + step, m[4], f))
        assert found, (folder, code)
        out = f"<global> loop_mode=no_loop pitch_keytrack=0 ampeg_release=1.2 volume={-1 - 20 * math.log10(peak):.1f} {extra}\n"
        for k, kind, f in sorted(found):
            both = {"f": " lovel=72", "p": " hivel=71"}.get(kind, "")
            if folder == "KENONG": k -= 0 if kind == "s" else 24                  # las apagadas, dos octavas por debajo
            out += f"<region> sample={GAMELAN}{folder}/{f} key={k}{both}\n"
        return out
    return make


def gongs(repo):
    out = gamelan("GONG", "GK", 3)(repo).replace("ampeg_release=1.2", "ampeg_release=4")
    for k, n in ((31, "GA"), (33, "GS")):
        for kind, vel in (("f", "lovel=72"), ("p", "hivel=71")): out += f"<region> sample={GAMELAN}GONG/{n}{kind}.wav key={k} {vel}\n"
    return out


def kenong(repo):
    out = gamelan("KENONG", "K", 4)(repo)
    for i, f in enumerate(("KETHUK/KtPL6", "KETHUK/KtPL6s", "KETHUK/KtSL2", "KETHUK/KtSL2s", "KEMPYANG/KpPL6", "KEMPYANG/KpPL6s", "KEMPYANG/KpSL1", "KEMPYANG/KpSL1s")): out += f"<region> sample={GAMELAN}{f}.wav key={84 + i}\n"
    return out


def bottles(repo):
    out = "<global> amp_veltrack=50 ampeg_release=0.5 loop_mode=loop_continuous seq_length=4 volume=-3\n"
    for m in re.findall(r"<sample ([^>]*)>", read(repo, "Bottles/Bottles.dspreset")):
        a = dict(re.findall(r'(\w+)="([^"]*)"', m))
        side = -60 if "/L_" in a["path"] else 60
        lo, hi, root, end = (int(a[k]) for k in ("loNote", "hiNote", "rootNote", "end"))
        # Suena una octava por debajo de lo que dice su nombre
        out += f"<region> sample={a['path']} pan={side} lokey={max(24, lo - 12)} hikey={min(96, hi - 12)} pitch_keycenter={root - 12} seq_position={a['seqPosition']} loop_start={end // 3} loop_end={end - 200} loop_crossfade=0.35\n"
    return out


def kouxian(notes):
    """Birimbao de boca: pocas notas, cada una en su sitio. notes: muestra, nota, centésimas y hasta qué tecla."""
    def make(repo):
        out, low = "<global> loop_mode=loop_continuous ampeg_release=0.15\n", 36
        for name, root, cents, high in notes:
            out += f"<region> sample=$Samples/{name}.wav lokey={low} hikey={high} pitch_keycenter={root} tune={cents}\n"
            low = high + 1
        return out
    return make


DGM = "Discord GM/Melodic/"
TABLA = ["ghe1", "ghe2", "ghe3", "ghe4", "ghe5", "ghe6", "ghe7", "ghe8", "dhec", "ke1", "ke2", "ke3", "na", "na_o", "na_s", "re", "tas1", "tas2", "tas3", "te1", "te2", "te_m", "te_ne", "tun1", "tun2", "tun3"]
GLITCH = [f"glitch_perc{i}" for i in range(1, 6)] + ["glitch_bass_g", "glitch_robot1", "glitch_robot2"] + [f"mehackit_robot{i}" for i in range(1, 8)] + [f"mehackit_phone{i}" for i in range(1, 5)] \
       + ["elec_" + n for n in "beep bell blip blip2 blup bong chime flip fuzz_tom ping plip pop tick triangle twang twip wood".split()] + ["misc_cineboom", "misc_crow", "misc_burp", "perc_impact1", "perc_impact2", "perc_swash", "perc_swoosh", "perc_door"]
AMBI = ["dark_woosh", "lunar_land", "sauna", "haunted_hum", "glass_hum", "glass_rub", "drone", "soft_buzz", "swoosh", "choir", "piano"]
flac = lambda prefix, names: [prefix + n + ".flac" for n in names]
KARO = "Karoryfer Samples"

# (carpeta en el disco, quién, licencia, repositorio, versión, [(nombre, grupo, ruta del SFZ, None o cómo se hace, None o su SoundFont)])
SETS = [
    ("Aliexpress Erhu", KARO, CC0, "sfzinstruments/aliexpress-erhu", "6615047b2fd06126877483e97b8bb4af9d00b080",
        [(f"Erhu {n}", S, f"Programs/Erhu {n}.sfz", shifted(f"{f}.sfz", 12, -36 if n == "Sul Tasto" else 0), None) for n, f in (("Long", "02-erhu_long"), ("Short", "03-erhu_short"), ("Marcato", "04-erhu_marcato"), ("Sul Tasto", "05-erhu_sul_tasto"))]),
    ("Cithara Barbarica", KARO, CC0, "sfzinstruments/cithara-barbarica", "a47c10dc4a26538a8a56d31d3436488138292ca2",
        [(f"Cithara Barbarica {n}", S, f"Programs/Cithara {n}.sfz", shifted(f"{f}.sfz", 12), None) for n, f in (("Finger", "02-cithara_barbarica_finger"), ("Nail", "03-cithara_barbarica_nail"), ("Finger Muted", "04-cithara_barbarica_finger_muted"), ("Nail Muted", "05-cithara_barbarica_nail_muted"), ("Sul Tasto", "06-cithara_barbarica_sul_tasto"))]),
    ("Hungarian Zither", "Karoryfer Samples", CC0, "sfzinstruments/hungarian_zither", "973d9445ba890661a4f4cd8e417d36134fb5f337",
        [("Hungarian Zither Strums", S, "Programs/hungarian_zither.sfz", None, None), ("Hungarian Zither Melody Strings", S, "Programs/Melody Strings.sfz", shifted("hungarian_zither_mel_strings_poly.sfz", 24, 23), None)]),
    ("Horse Pulse", KARO, CC0, "sfzinstruments/Karoryfer.HorsePulse", "6f4749d54512d762098ca726a3cbd13444562904",
        [(f"Bass Tagelharpa {n}", S, f"Programs/{f}.sfz", None, None) for n, f in (("Pluck", "03-pluck"), ("Scrape", "04-scrape"), ("Soft Scrape", "05-soft_scrape"), ("Nail", "06-nail"), ("Flam", "07-flam"), ("FX", "08-fx"))]),
    ("Ganjo", "SFZ Instruments", CC0, "sfzinstruments/ganjo", "ccff5cd5cd3b513873a48994c07724d9d3c39e1c", [("Ganjo (Guitar Banjo)", S, "Ganjo Tuned.sfz", tuned("ganjo.sfz", -42), None)]),
    ("Steel Drum", "Jeff Learman", "Public Domain (Unlicense)", "sfzinstruments/jlearman.SteelDrum", "dc15a36ad69a43b0d240fcbd0cc78fbc61b2b47e", [("Steel Drum", P, "jSteelDrum.sfz", None, None)]),
    ("Body Percussion", KARO, CC0, "sfzinstruments/body_percussion", "4ac9d8966679c648b62fa10a188179e186b97f24", [("Body Percussion", P, "Programs/body.sfz", None, None)]),
    ("Gogodze Phu", KARO, CC0, "sfzinstruments/karoryfer.gogodze-phu-vol-i", "7452f62060cd3a468c78bc361d96a4dfb30879c9", [("Bobobo Drums (Ghana)", P, "Programs/Bobobo.sfz", None, None), ("Cajon (Gogodze Phu)", P, "Programs/Cajon.sfz", None, None)]),
    ("Squidpipes", KARO, CC0, "sfzinstruments/karoryfer.squidpipes", "b258528c8f49d6389ec2b4ec04a8b10013169dd9",
        [("Squidpipes (Bagpipes on a Squid)", W, "Programs/01-squidpipes.sfz", None, None), ("Squidotron", X, "Programs/02-squidotron.sfz", None, None), ("Squynth", X, "Programs/03-squynth.sfz", None, None)]),
    ("Cowsynth", KARO, CC0, "sfzinstruments/karoryfer.cowsynth", "5a5b5afc2dabbe54cf9d75ab64711ce01862b42c",
        [("Medieval Bagpipes", W, "Medieval Bagpipes.sfz", shifted("cowsynth_baggy.sfz", 0, 0, -6), None)] + [(f"Cowsynth {n.title()} Pad", X, f"Cowsynth {n.title()} Pad.sfz", shifted(f"cowsynth_{n}_pad.sfz", 0, 0, -6), None) for n in ("asthmatic", "fancy", "lonely", "shifty")]),
    ("String Cyborgs", KARO, CC0, "sfzinstruments/karoryfer.string-cyborgs", "f2238b3e36ae64c6383356221dc89c9c476c7b11",
        [("String Cyborg Blackheart", X, "Programs/blackheart_one.sfz", None, None), ("String Cyborg Ironface", X, "Programs/ironface_clean.sfz", None, None), ("String Cyborg Zinc", X, "Programs/zinc_one_voice.sfz", None, None)]),
    ("Scarypiano", KARO, CC0, "sfzinstruments/karoryfer.scarypiano", "46305e8cb71239bfa861fbe8487dd12b8d8de40c", [("Scary Piano", X, "Programs/Scarypiano.sfz", None, None)]),
    ("Caveman Cosmonaut", KARO, CC0, "sfzinstruments/karoryfer.caveman-cosmonaut", "9de9bcfcbc6d2b20bea5c1116cd07a310febc339", [("Caveman Cosmonaut (Transistor Organ)", X, "Programs/main.sfz", None, None)]),
    ("Merry Orks", KARO, CC0, "sfzinstruments/karoryfer.272-merry-orks", "a437e2c02014e02710a104a6692193eab8672d0a",
        [("Ork Vocals", X, "ork_vocals.sfz", None, None), ("Ork Pre-Drops", X, "ork_predrops.sfz", None, None), ("Ork Dialogue", X, "ork_dialogue.sfz", None, None)]),
    ("War Tuba", KARO, CC0, "sfzinstruments/karoryfer.war-tuba", "5b62dd6ef6b00281bb734769e44a63f5e013018a", [("War Tuba", "Brass", "Programs/War Tuba.sfz", shifted("2-solo-poly.sfz", 0, 0, -9), None), ("Tubaborg", X, "Programs/Tubaborg.sfz", shifted("7-tubaborg.sfz", 0, 0, -8), None)]),
    ("Weresax", KARO, CC0, "sfzinstruments/karoryfer.weresax", "a4d756b21d2a573aca0d840cce7e71ba5effd4c6",
        [("Weresax Alto", "Woodwinds", "Programs/Weresax Alto.sfz", shifted("Sax.sfz", 0, 0, -5), None), ("Saxcordion", X, "Programs/saxcordion.sfz", None, None), ("Sxnth", X, "Programs/Sxnth Soft.sfz", shifted("sxnth.sfz", 0, 0, -8), None)]),
    ("Zamenhof Stickmusterstuch", "Zamenhof", CC0, "sfzinstruments/zamenhof_stickmusterstuch_error", "338133ee7fe6a429576c0dea3edfa1b9270201b6",
        [(f"Stickmusterstuch Error {n}", X, f"Zamenhof Stickmusterstuch Error {n}.sfz", None, None) for n in ("Eins", "Zwei")]),
    ("Discord GM Bank", "Dr. Narayan Bhagawan Raikar", CC0, "sfzinstruments/Discord-SFZ-GM-Bank", "7a9c478fe331f94f246d33332f0adedb25bbbe27",
        [("Sitar", S, DGM + "105-Sitar/Sitar.sfz", None, None), ("Sitar Slides", S, DGM + "105-Sitar/Slides.sfz", lambda repo: read(repo, DGM + "105-Sitar/SitarSliding.sfz").replace("IndianStrings/Sitar/", "").replace("\r", ""), None),
         ("Shehnai", W, DGM + "112-Shanai/Shehnai.sfz", shifted("Shanai.sfz", 24, 0), None)]),
    ("FreePats Bagpipe", "FreePats", CC0, "freepats/bagpipe", "496f2f6e82f226d650e270c0f0ad5febbebec249", [("Bagpipe", W, "Bagpipe 20260806.sfz", None, None)]),
    ("FreePats Hang", "FreePats", CC0, "freepats/hang-D-minor", "fdeca2ec981ab374607f250bccb1452b531ac13a", [("Hang (D Minor)", P, "Hang-D-minor 20220330.sfz", None, None)]),
    ("FreePats Glass", "FreePats", CC0, "freepats/glass", "8b2fd2c0dfc334b6c16eaac418c8e73020be1105", [("Struck Glasses", X, "Glass-20191227.sfz", None, None)]),
    ("FreePats World Percussion", "FreePats", CC0, "freepats/world-percussion", "e54eb2912a0d6d4444ab205d52f778e27da0fc96", [("World Percussion", P, "WorldPercussion 20200905.sfz", None, None)]),
    ("FreePats Synth Goblins", "FreePats", CC0, "freepats/synth-goblins", "f6034596936ddb8f94832106a6d13c19d7ac07ea", [("Synth Goblins", X, "SynthGoblins 20200612.sfz", None, None)]),
    ("FreePats Synth Sci-Fi", "FreePats", CC0, "freepats/synth-scifi", "b630598bd2832bcf69a8d8ff7cc61f90f2b51421", [("Synth Sci-Fi", X, "SynthSciFi 20200517.sfz", None, None)]),
    ("FreePats Bowed Pad", "FreePats", CC0, "freepats/synth-pad-bowed", "1646e448ff4cfa966496af3e07a68d7778c85d58", [("Bowed Synth Pad", X, "SynthPadBowed 20190719.sfz", None, None)]),
    ("Kalimba", "Simone Piervergili", CC0, "NeoSoundFonts/SimonePiervergili-Kalimba", "391879f1253463266e0fb58abc7b3134d5e71a3a", [("Kalimba (Moozica)", P, "Moozica Kalimba.sfz", None, None)]),
    ("Bamboo Flute", "Simone Piervergili", CC0, "NeoSoundFonts/SP-Bamboo-Flute", "bffe30a67a29c8b2dc691e1a45af78b801d57ce6",
        [("Bamboo Flute", W, "Bamboo Flute Tuned.sfz", tuned("Bamboo Flute.sfz", {" 072": 27, " 076": 45, " 079": 28, " 081": 51, " 082": -14, " 086": 24, " 087": -20, " 089": 37}), None),
         ("Bamboo Flute Trill", W, "Flute Trill 1.sfz", None, None), ("Shakuhachi-Like Breath", W, "Shaku-like 1.sfz", None, None)]),
    ("Kora", "Simone Piervergili", CC0, "NeoSoundFonts/SP-Kora", "6f549b34fccb04f21ec8dfefd8d5bd92d3b17431", [("Kora", S, "Kora Tuned.sfz", tuned("Kora 2.sfz", {" 043-2": 38, " 049": 48}), None)]),
    ("PTS Instruments", "pattingthestar", CC0, "NeoSoundFonts/pattingthestar-instruments", "24af31cfbcb2b5c91fb084ce1990efa6ebb9eb6d",
        [("Bansuri", W, "Bansuri.sfz", {"G#4": -42, "A#4": -37, "C5": 5, "C#5": 52, "G5": -25}, "Bansuri Raw.sf2"), ("Beixiao (Chinese Flute)", W, "Beixiao.sfz", None, "Beixiao Looped.sf2"),
         ("Dizi (Qudi)", W, "Qudi.sfz", None, "Qudi (Raw).sf2"), ("Pan Flute", W, "Pan Flute.sfz", None, "Pan Flute-Raw.sf2"), ("Accordion", "Harpsichords & Organs", "Accordion.sfz", None, "Accordion (Raw).sf2"),
         ("Kouxian (Jaw Harp)", X, "Kouxian.sfz", kouxian([("Kouxian E3", 52, 35, 52), ("Kouxian F#3", 53, -41, 54), ("Kouxian G#3", 56, 6, 56), ("Kouxian A#3", 58, 11, 84)]), "Kouxian Raw.sf2"),
         ("Kouxian Wah (Jaw Harp)", X, "Kouxian Wah.sfz", kouxian([("Kouxian E 1 Wao", 52, 35, 52), ("Kouxian F# 1 Wao", 54, 53, 54), ("Kouxian G# 2 Wao", 56, 0, 56), ("Kouxian A# 1 Wao", 58, 10, 84)]), "Kouxian Wao Raw.sf2"),
         ("Khim (Thai Dulcimer)", S, "Khim.sfz", None, "Khim.sf2"), ("Taisho Koto", S, "Taisho Koto.sfz", None, "Taisho Koto.sf2")]),
    ("Bottles", "Botskiz", CC0, "Botskiz/decentsampler-bottles", "bbea69269996bd8b825df69b81e0b3cae0b35b8f", [("Blown Bottles", W, "Bottles/Blown Bottles.sfz", bottles, None)]),
    ("Sonic Pi Samples", "Sonic Pi and Freesound", CC0, "sonic-pi-net/sonic-pi", "9b639d4e282561e42375a5529d0459a680eb97f5",
        [("Tabla", P, "etc/samples/Tabla.sfz", keys("", flac("tabla_", TABLA)), None), ("Glitches & Robots", X, "etc/samples/Glitches.sfz", keys("", flac("", GLITCH)), None),
         ("Dark Atmospheres", X, "etc/samples/Atmospheres.sfz", keys("", flac("ambi_", AMBI), 48, "ampeg_release=1.5"), None),
         ("Rubbed Glass", X, "etc/samples/Rubbed Glass.sfz", held("ambi_glass_rub.flac", 78, 5, 40000, 130000, 0.5), None), ("Deep Drone", X, "etc/samples/Deep Drone.sfz", held("ambi_drone.flac", 48, -23, 50000, 185000, 0.6), None)]),
    ("Gamelan Casa da Musica", "Digitopia / Casa da Música", "Artistic License 2.0", "Digitopia/CDM-GAMELAN-SAMPLE-LIBRARY", "2c71a7d49b36c4962b2421273e8cb06aeddf157e",
        [(f"Gamelan {n}", P, f"Gamelan {n}.sfz", m, None) for n, m in (
            ("Bonang Barung", gamelan("BONANG", "BB", 4)), ("Bonang Panerus", gamelan("BONANG", "BP", 5)), ("Gambang", gamelan("GAMBANG", "G", 4)), ("Gender Barung", gamelan("GENDER", "GB", 3)), ("Gender Panerus", gamelan("GENDER", "GP", 4)),
            ("Slenthem", gamelan("GENDER", "GS", 3)), ("Saron Demung", gamelan("SARON", "SD", 4)), ("Saron Barung", gamelan("SARON", "SB", 5)), ("Saron Peking", gamelan("SARON", "SP", 6)), ("Gongs", gongs), ("Kenong & Kethuk", kenong),
            ("Drums", keys(GAMELAN + "DRUMS/", ["KENDHANG AGENG/DHA.wav", "KETIPUNG_TAMBOR PEQUENO/DHUNG.wav", "KETIPUNG_TAMBOR PEQUENO/TAK.wav"] + [f"CIBLON_TAMBOR_MEDIO/{x}.wav" for x in ("DLANG", "LUNG", "THUNG", "TONG", "TAK")])))]),
]

AGAIN = [(r"didgeridoo|ocarina", W), (r"dan tranh|strumstick|psaltery", S), (r"balafon|mbira|nyunga|darbuka|kalimba", P)]


def made(here):
    """Los SFZ que se han puesto en el repositorio: los que git no conoce."""
    names = subprocess.run(["git", "-C", here, "ls-files", "-z", "--others"], capture_output=True, text=True).stdout.split("\0")
    return {os.path.join(here, n) for n in names if n}


def samples(path):
    text = subprocess.run([TOOL, "--sfz", path], capture_output=True, text=True, env={**os.environ, "LISTA": "1", "ZONAS": "1"}).stdout
    zones = [l.split("\t") for l in text.splitlines() if l.startswith("Z\t")]
    return sorted({z[1] for z in zones}), zones, text.splitlines()[-1] if text else "nada"


book = json.load(open(OUT, encoding="utf-8"))
mine = {s[0] for s in SETS}
book["sets"] = [s for s in book["sets"] if s["name"] not in mine]
for s in book["sets"]:
    for i in s["items"]:
        for r, g in AGAIN:
            if re.search(r, i["name"].lower()): i["group"] = g
bad = 0
for folder, by, licence, repo, commit, items in SETS:
    here = os.path.join(ROOT, repo.split("/")[1])
    out = []
    for name, group, path, make, font in items:
        item = {"name": name, "group": group, "path": path}
        full = os.path.join(here, path)
        if font:
            tmp = os.path.join(ROOT, "_sf2", name)
            subprocess.run([TOOL, "--sf2", os.path.join(here, font), tmp], check=True, stdout=subprocess.DEVNULL)
            text = next(open(os.path.join(tmp, f), encoding="utf-8").read() for f in os.listdir(tmp) if f.endswith(".sfz"))
            beside = path[:-4] + " Samples"
            if isinstance(make, dict):                              # el del SoundFont, con cada muestra afinada
                for k, c in make.items():
                    text, n = re.subn(r"(sample=Samples/\S+ " + re.escape(k) + r"\.wav\n)", rf"\1  tune={c}\n", text)
                    assert n == 1, (name, k)
            elif make: text = make(repo).replace("$Samples", "Samples")
            open(os.path.join(tmp, "x.sfz"), "w", encoding="utf-8").write(text)
            files, zones, last = samples(os.path.join(tmp, "x.sfz"))
            if make: item["sfz"] = text.replace("=Samples/", "=" + beside + "/")
            item["sf2"] = font
            item["files"], item["bytes"] = 1, os.path.getsize(os.path.join(here, font))
            missing = [f for f in files if not os.path.exists(os.path.join(tmp, f))]
        else:
            if make:
                item["sfz"] = make(repo, posixpath.dirname(path)) if hasattr(make, "where") else make(repo)
                assert not os.path.exists(full) or full in made(here), full
                open(full, "w", encoding="utf-8", newline="\n").write(item["sfz"])
            files, zones, last = samples(full)
            real = [os.path.normpath(os.path.join(os.path.dirname(full), f)) for f in files]
            missing = [f for f in real if not os.path.exists(f)]
            item["files"], item["bytes"] = len(files), sum(os.path.getsize(f) for f in real if os.path.exists(f))
        if missing or not zones: bad += 1; print("MAL:", name, missing[:2], last)
        lo, hi = min(int(z[4]) for z in zones), max(int(z[5]) for z in zones)
        print(f"{name}: {len(zones)} zonas, {item['files']} archivos, {item['bytes'] / 2**20:.1f} MB, teclas {lo}-{hi}")
        out.append(item)
    book["sets"].append({"name": folder, "by": by, "license": licence, "base": f"https://raw.githubusercontent.com/{repo}/{commit}/", "items": out})
with open(OUT, "w", encoding="utf-8") as f:
    json.dump(book, f, ensure_ascii=False, indent=0, separators=(",", ":"))
    f.write("\n")
new = [i for s in book["sets"] if s["name"] in mine for i in s["items"]]
print(len(new), "nuevos,", sum(len(s["items"]) for s in book["sets"]), "en total;", bad, "mal;", round(sum(i["bytes"] for i in new) / 2**20), "MB")
sys.exit(bad > 0)
