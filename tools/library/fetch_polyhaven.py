"""Télécharge des modèles libres de droits (CC0) de Poly Haven pour les meubles du jeu.

  python tools/library/fetch_polyhaven.py                -> tous les modèles de MODELS
  python tools/library/fetch_polyhaven.py electric_stove -> un seul

Chaque modèle arrive au format glTF (textures 1k : la carte graphique intégrée du poste de développement doit suivre)
dans assets/source/library/polyhaven/<id>/ (fichier .gltf + .bin + textures). Licence CC0 : utilisation libre, y
compris commerciale ; on les cite quand même dans CREDITS.md. Les meubles du jeu en sont tirés par
tools/blender/build_real_furniture.py (taille de la case, orientation, sol, export .glb).
"""
import json
import os
import sys
import urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
DEST = os.path.join(ROOT, "assets", "source", "library", "polyhaven")
API = "https://api.polyhaven.com/files/{}"
RESOLUTION = "1k"
AGENT = {"User-Agent": "AfriLife-asset-fetch"}

# Modèles utilisés par le catalogue (voir tools/blender/build_real_furniture.py : FURNITURE).
MODELS = [
    "modern_arm_chair_01",
    "modern_coffee_table_01",
    "modern_wooden_cabinet",
    "electric_stove",
    "side_table_01",
    "vintage_wooden_drawer_01",
    "dining_chair_02",
]


# Matières scannées (couleur seulement : le moteur lit la texture de base) pour les meubles modélisés par
# tools/blender/build_modern_furniture.py -> assets/source/library/polyhaven/textures/<id>.jpg
TEXTURES = [
    "ash_veneer",              # bois clair (chêne / frêne)
    "american_walnut_veneer",  # bois foncé (noyer)
    "jersey_melange",          # tissu du canapé
    "cotton_jersey",           # draps
    "gingham_check",           # couverture à carreaux
    "leather_white",           # cuir blanc (fauteuil de bureau)
    "vivance_marbre",          # plan de travail, plateaux (peint par tools/art/paint_marble.py)
    "fabric_pattern_07",       # coussins
]


# Copies teintées (grain du tissu gardé, couleur de maison) : texture -> teintes RVB 0..1. Le nom du fichier produit
# (textures/teintes/<texture>_<rrggbb>.jpg) est celui qu'attend tools/blender/build_modern_furniture.py.
TINTS = {
    "jersey_melange": [(0.80, 0.75, 0.67)],
    "fabric_pattern_07": [(0.78, 0.45, 0.32)],
}


# Gammes de meubles (tools/blender/gammes.py) : leurs matières et leurs teintes s'ajoutent à celles du dessus.
sys.path.insert(0, os.path.join(ROOT, "tools", "blender"))
import gammes  # noqa: E402

TEXTURES += [t for t in gammes.textures() if t not in TEXTURES]
for _texture, _tints in gammes.tints().items():
    TINTS.setdefault(_texture, [])
    TINTS[_texture] += [c for c in _tints if c not in TINTS[_texture]]


def tint_textures():
    from PIL import Image  # Pillow : seulement pour cette étape
    folder = os.path.join(DEST, "textures")
    out_dir = os.path.join(folder, "teintes")
    os.makedirs(out_dir, exist_ok=True)
    for texture, tints in TINTS.items():
        src = Image.open(os.path.join(folder, texture + ".jpg")).convert("L")
        pixels = list(src.getdata())
        mean = sum(pixels) / len(pixels) / 255.0
        for tint in tints:
            name = "%s_%02x%02x%02x.jpg" % (texture, *(int(c * 255) for c in tint))
            path = os.path.join(out_dir, name)
            if os.path.exists(path):
                continue
            lut = [max(0.0, min(1.6, 1.0 + (v / 255.0 - mean) * 1.4)) for v in range(256)]
            bands = [src.point(lambda v, c=c: int(min(255, c * lut[v] * 255))) for c in tint]
            Image.merge("RGB", bands).save(path, quality=90)  # JPEG : embarqué dans chaque lieu, il doit rester léger
            print(texture, "->", os.path.relpath(path, ROOT))


GAME_SIZE = 512  # côté maximal des textures embarquées dans le jeu (meubles vus de haut ; carte graphique intégrée)


def shrink_textures():
    """Ramène toutes les images téléchargées à GAME_SIZE pixels au plus (JPEG qualité 88) : chaque lieu embarque ses
    propres textures, elles doivent rester légères."""
    from PIL import Image
    for folder, _, files in os.walk(DEST):
        # Sources de la bibliothèque des sols et murs (tools/library/fetch_surfaces.py) : gardées en pleine définition.
        if os.path.relpath(folder, DEST).split(os.sep)[0] == "surfaces":
            continue
        for f in files:
            if not f.lower().endswith((".jpg", ".jpeg", ".png")):
                continue
            path = os.path.join(folder, f)
            with Image.open(path) as im:
                if max(im.size) <= GAME_SIZE:
                    continue
                im.load()
                small = im.copy()
            small.thumbnail((GAME_SIZE, GAME_SIZE), Image.LANCZOS)
            if f.lower().endswith(".png"):
                small.save(path, optimize=True)
            else:
                small.convert("RGB").save(path, quality=88)
            print("réduite :", os.path.relpath(path, ROOT))


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r:
        return r.read()


def fetch(asset):
    files = json.loads(get(API.format(asset)))
    gltf = files["gltf"][RESOLUTION]["gltf"]
    folder = os.path.join(DEST, asset)
    os.makedirs(folder, exist_ok=True)
    main = os.path.join(folder, os.path.basename(gltf["url"]))
    if not os.path.exists(main):
        open(main, "wb").write(get(gltf["url"]))
    for rel, info in gltf.get("include", {}).items():
        path = os.path.normpath(os.path.join(folder, rel))
        if not path.startswith(folder):
            raise RuntimeError("chemin suspect dans " + asset + " : " + rel)
        if os.path.exists(path):
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(get(info["url"]))
    print(asset, "->", os.path.relpath(main, ROOT))


def fetch_texture(asset):
    if asset.startswith("vivance_"):   # peinte par nous (tools/art/paint_marble.py…), pas sur Poly Haven
        return
    files = json.loads(get(API.format(asset)))
    folder = os.path.join(DEST, "textures")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, asset + ".jpg")
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        # La couleur s'appelle « Diffuse » ou « diffuse » selon les matières.
        key = next(k for k in sorted(files) if k.lower() in ("diffuse", "diff", "color") or k.lower().startswith("col"))
        open(path, "wb").write(get(files[key][RESOLUTION]["jpg"]["url"]))
    print(asset, "->", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    for a in (sys.argv[1:] or MODELS):
        fetch(a)
    if not sys.argv[1:]:
        for t in TEXTURES:
            fetch_texture(t)
        tint_textures()
    shrink_textures()
