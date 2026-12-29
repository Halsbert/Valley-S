#!/usr/bin/env python3
"""Hace Resources/Chameleon/Library.json: los instrumentos libres que se pueden bajar desde Chameleon.

    python3 Tests/Chameleon/catalogo.py <lista.json> <tamaños.txt> Resources/Chameleon/Library.json

lista.json: por librería, su repositorio, la versión y los archivos de cada SFZ (salen de `Chameleon_motor_test --sfz` con LISTA=1).
tamaños.txt: «bytes dirección» de cada archivo. Solo entran las librerías de dominio público o CC0, y los SFZ a los que no les falta nada.
"""
import json, posixpath, re, sys, urllib.parse

ABOUT = {
    "VCSL": ("Versilian Studios", "CC0 1.0", "VCSL"),
    "VSCO 2 CE": ("Versilian Studios", "CC0 1.0", "VSCO 2 CE"),
    "Splendid": ("AKAI", "Public Domain", "Splendid Grand Piano"),
    "Virtuosity Drums": ("Versilian Studios", "CC0 1.0", "Virtuosity Drums"),
}
GROUPS = [
    ("Drums & Percussion", r"drum|snare|tom |toms|timpani|conga|bongo|darbuka|cajon|clap|clave|cowbell|cymbal|hi-hat|shaker|cabasa|tambourine|triangle|guiro|ratchet|slapstick|vibraslap|woodblock|flexatone|gong|anvil|brake|sleigh|slit|ocean|perc|kit|sirens?|whistle|agogo|mark tree|bell tree|quinto|tumba"),
    ("Mallets & Bells", r"marimba|vibraphone|xylophone|glock|tubular|chime|bell|balafon|kalimba|mbira|nyunga|wine glass|crotale"),
    ("Pianos & Keys", r"piano|upright|clavisynth|tx81z"),
    ("Harpsichords & Organs", r"harpsichord|organ"),
    ("Brass", r"horn|trumpet|trombone|tuba|didgeridoo"),
    ("Woodwinds", r"flute|clarinet|oboe|bassoon|piccolo|recorder|ocarina|sax|harmonica"),
    ("Plucked Strings", r"harp|strumstick|dan tranh|psaltery"),
    ("Bowed Strings", r"violin|viola|cello|contrabass|bass"),
]

def spaced(name):
    """«CelloEnsSusVib-Quiet» → «Cello Ens Sus Vib - Quiet»"""
    name = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", name)
    for a, b in (("SViolin", "Solo Violin"), ("VSUpright1", "Upright Piano No. 1"), (" KS", " Keyswitch"), ("-KS", " - Keyswitch"), ("-Quiet", " - Quiet"), ("Ens ", "Ensemble "), ("Susvib", "Sus Vib"), ("FHorn", "French Horn"), ("GM-Style", "GM Style "), ("NV", " NV"), ("VB", " Vib")):
        name = name.replace(a, b)
    return re.sub(r" +", " ", name).replace("- -", "-").strip()

lists, sizes = json.load(open(sys.argv[1])), {}
for line in open(sys.argv[2]):
    n, url = line.rstrip("\n").split(" ", 1)
    sizes[url] = int(n)

out, lost = {"sets": []}, 0
for s in lists:
    by, licence, folder = ABOUT[s["name"]]
    base = f"https://raw.githubusercontent.com/{s['repo']}/{s['commit']}/"
    items = []
    for i in s["items"]:
        if i["lost"] or not i["files"]:
            lost += 1
            continue
        size = [sizes.get(base + urllib.parse.quote(f), 0) for f in i["files"]]
        if not all(size):
            print("sin tamaño:", i["path"], size.count(0))
        name = posixpath.basename(i["path"])[:-4]
        if s["name"] == "VSCO 2 CE": name = spaced(name)
        if s["name"] == "Virtuosity Drums": name = "Virtuosity Drums - Basic Kit"
        group = next((g for g, r in GROUPS if re.search(r, name.lower())), "Other")
        if re.search(r"^(french )?.*harpsichord", name.lower()): group = "Harpsichords & Organs"
        if name.lower().startswith("train whistle"): group = "Drums & Percussion"
        items.append({"name": name, "group": group, "path": i["path"], "files": len(i["files"]), "bytes": sum(size)})
    items.sort(key=lambda x: x["name"].lower())
    out["sets"].append({"name": folder, "by": by, "license": licence, "base": base, "items": items})
    print(folder, len(items), "instrumentos,", round(sum(x["bytes"] for x in items) / 2**20), "MB contando repetidos")
print(lost, "fuera")
with open(sys.argv[3], "w") as f:
    json.dump(out, f, ensure_ascii=False, indent=0, separators=(",", ":"))
    f.write("\n")
