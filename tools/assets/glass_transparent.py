"""Rend transparent le verre des modèles déjà exportés (maisons, lieux, portes et fenêtres), sans tout reconstruire
dans Blender : le matériau de verre passe en glTF « BLEND » avec son opacité, et prend le genre « vitre » du moteur
(VEHICULE_vitre_<nom> : reflet du ciel, Fresnel, éclat du soleil, voir shaders/mesh.frag).

Les sources (tools/blender/maisons/commun.py TRANSPARENT, tools/blender/city/common.py TRANSPARENT) font de même :
une maison ou un lieu reconstruit sort déjà transparent.

    python tools/assets/glass_transparent.py
"""
import json
import os
import struct
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
FOLDERS = ("assets/houses", "assets/city/lieux", "assets/openings")
# Matériau exporté -> (nouveau nom, opacité).
GLASS = {
    "VEHICULE_vitre_glass": ("VEHICULE_vitre_glass", None),   # opacité selon le dossier (maisons / lieux)
    "CITY_glass_light": ("VEHICULE_vitre_glass_light", 0.18),
    "CITY_glass_dark": ("VEHICULE_vitre_glass_dark", 0.32),
    "VEHICULE_vitre_glass_light": ("VEHICULE_vitre_glass_light", 0.18),
    "VEHICULE_vitre_glass_dark": ("VEHICULE_vitre_glass_dark", 0.32),
}
GLASS_ALPHA = {"assets/houses": 0.18, "assets/city/lieux": 0.2, "assets/openings": 0.18}


def header(path):
    with open(path, "rb") as f:
        head = f.read(20)
        if len(head) < 20 or head[:4] != b"glTF":
            return None, 0
        length = struct.unpack("<I", head[12:16])[0]
        return json.loads(f.read(length)), length


def patch(path, folder):
    doc, _ = header(path)
    if not doc:
        return False
    changed = False
    for m in doc.get("materials", []):
        target = GLASS.get(m.get("name", ""))
        if not target:
            continue
        name, alpha = target
        alpha = alpha if alpha is not None else GLASS_ALPHA[folder]
        pbr = m.setdefault("pbrMetallicRoughness", {})
        color = list(pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]))
        if m.get("alphaMode") == "BLEND" and abs(color[3] - alpha) < 1e-4 and m["name"] == name:
            continue
        color[3] = alpha
        pbr["baseColorFactor"] = color
        pbr["roughnessFactor"] = 0.05
        m["alphaMode"] = "BLEND"
        m["name"] = name
        changed = True
    if not changed:
        return False
    with open(path, "rb") as f:
        data = f.read()
    json_len = struct.unpack("<I", data[12:16])[0]
    rest = data[20 + json_len:]                                   # morceau binaire (inchangé)
    text = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    text += b" " * ((4 - len(text) % 4) % 4)
    out = struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + len(rest)) + struct.pack("<I4s", len(text), b"JSON") + text + rest
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(out)
    os.replace(tmp, path)
    return True


def main():
    count = 0
    for folder in FOLDERS:
        base = os.path.join(ROOT, folder)
        for dirpath, _, files in os.walk(base):
            for name in files:
                if name.endswith(".glb") and patch(os.path.join(dirpath, name), folder):
                    count += 1
                    print("verre transparent :", os.path.relpath(os.path.join(dirpath, name), ROOT))
    print(count, "fichier(s) modifié(s)")


if __name__ == "__main__":
    sys.exit(main())
