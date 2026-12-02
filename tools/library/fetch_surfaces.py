"""Bibliothèque de matières du décor : textures scannées CC0 de Poly Haven (couleur + relief) pour les murs, sols,
chaussées et pelouses, échantillonnées par le moteur selon la position dans le monde (projection sur les trois axes).

  python tools/library/fetch_surfaces.py

Pour chaque couche de LAYERS :
  1. télécharge la couleur (Diffuse) et le relief (nor_gl, format OpenGL) en 1k dans
     assets/source/library/polyhaven/surfaces/ ;
  2. écrit assets/surfaces/<nn>_<nom>_albedo.png : la couleur ramenée à une moyenne de 0,5 (gris moyen) : la texture
     ne donne que le DÉTAIL de la matière (grain, nuances, fibres), la couleur reste celle du matériau (peinture des
     murs choisie dans Blender ou par le joueur) ; le shader multiplie par 2 × texture ;
  3. écrit assets/surfaces/<nn>_<nom>_normal.png (relief, même taille) ;
  4. écrit shaders/surface_library.glsl : numéro de couche et taille réelle (m) de chaque matière, lue dans les
     informations de Poly Haven (« dimensions », en mm).

Le moteur (SceneRenderer::loadSurfaceLibrary) charge toutes les couches de assets/surfaces dans l'ordre des numéros :
un tableau de textures pour la couleur, un pour le relief. Ajouter une matière : une ligne dans LAYERS, relancer,
puis l'utiliser dans shaders/surface.glsl (surfaceLayerOf). Licence CC0 : citée dans CREDITS.md.
"""
import json
import os
import urllib.request

import numpy as np
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SOURCE = os.path.join(ROOT, "assets", "source", "library", "polyhaven", "surfaces")
OUT = os.path.join(ROOT, "assets", "surfaces")
GLSL = os.path.join(ROOT, "shaders", "surface_library.glsl")
AGENT = {"User-Agent": "game-asset-fetch"}
SIZE = 1024  # côté des couches (toutes identiques : tableau de textures)

# (nom dans le shader, matière Poly Haven, quart de tour : 1 = fil du bois tourné vers l'axe X du monde)
LAYERS = [
    ("plaster_interior", "white_stucco", 0),        # enduit peint des murs intérieurs (genre 34)
    ("plaster_exterior", "white_plaster_02", 0),    # enduit des façades (genre 20)
    ("concrete", "concrete_floor_01", 0),           # béton ciré, trottoirs, bordures (genres 28, 17, 18)
    ("asphalt", "clean_asphalt", 0),                # enrobé des routes (genre 16) ; sans fissure répétée
    ("grass", "leafy_grass", 0),                    # pelouses (genre 15)
    ("wood", "white_oak_veneer", 1),                # fil du bois des parquets (genre 25), le long des lames (X)
    ("carpet", "caban", 0),                         # moquette (genre 27) : laine sans motif
]
# Le carrelage (genre 26) prend l'enduit intérieur très atténué (émail légèrement ondulé) : une texture de dalles
# dessinerait une deuxième grille par-dessus les joints du moteur.


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r:
        return r.read()


def download(asset):
    os.makedirs(SOURCE, exist_ok=True)
    diff = os.path.join(SOURCE, asset + "_diff.jpg")
    nor = os.path.join(SOURCE, asset + "_nor_gl.png")
    info_path = os.path.join(SOURCE, asset + ".json")
    if not (os.path.exists(diff) and os.path.exists(nor) and os.path.exists(info_path)):
        files = json.loads(get("https://api.polyhaven.com/files/" + asset))
        key = next(k for k in sorted(files) if k.lower() in ("diffuse", "diff", "color") or k.lower().startswith("col"))
        open(diff, "wb").write(get(files[key]["1k"]["jpg"]["url"]))
        open(nor, "wb").write(get(files["nor_gl"]["1k"]["png"]["url"]))
        info = json.loads(get("https://api.polyhaven.com/info/" + asset))
        json.dump({"dimensions": info.get("dimensions")}, open(info_path, "w"))
    dims = json.load(open(info_path)).get("dimensions") or [1000.0, 1000.0]
    return diff, nor, max(dims) / 1000.0


HIGH_PASS = SIZE / 10.0  # rayon (px) du flou retiré : seules les variations plus fines que ~1/10 de la tuile restent


def blur_periodic(a, sigma):
    """Flou gaussien qui raccorde les bords (la texture se répète) : produit dans l'espace des fréquences."""
    fy = np.fft.fftfreq(a.shape[0])[:, None]
    fx = np.fft.fftfreq(a.shape[1])[None, :]
    kernel = np.exp(-2.0 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * kernel))


def detail_albedo(path, turns):
    """Luminance ramenée à une moyenne de 0,5 : seul le détail FIN de la matière reste (grain, fibres, veinage).
    Jamais la teinte du scan (elle colorait les murs et les sols : béton rosé, herbe violacée), ni ses variations
    lentes (taches, nuages) : répétées à chaque tuile, elles dessinaient un damier ; le shader en ajoute de non
    répétées (bruit procédural)."""
    im = Image.open(path).convert("L").resize((SIZE, SIZE), Image.LANCZOS)
    if turns:
        im = im.rotate(-90 * turns)
    a = np.asarray(im, dtype=np.float64) + 1.0
    a = a / np.maximum(blur_periodic(a, HIGH_PASS), 1.0) * 127.5
    g = Image.fromarray(np.clip(np.round(a), 0, 255).astype(np.uint8))
    return Image.merge("RGB", (g, g, g))


def normal_map(path, turns):
    """Relief fin seulement : les pentes lentes du scan (ondulations d'un mur scanné) faisaient des stries répétées
    en lumière rasante ; on retire leur moyenne locale (filtre passe-haut qui raccorde les bords), puis on
    renormalise."""
    im = Image.open(path).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS)
    if turns:
        # Tourner l'image ne suffit pas : les pentes x / y tournent aussi (quart de tour horaire : x' = -y, y' = x).
        im = im.rotate(-90 * turns)
        r, g, b = im.split()
        for _ in range(turns % 4):
            r, g = g.point(lambda v: 255 - v), r
        im = Image.merge("RGB", (r, g, b))
    n = np.asarray(im, dtype=np.float64) / 127.5 - 1.0
    n = n / np.maximum(n[..., 2:3], 0.2)  # pentes (dx, dy) : additives, contrairement aux normales
    for c in (0, 1):
        n[..., c] -= blur_periodic(n[..., c], HIGH_PASS)
    n[..., 2] = 1.0
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return Image.fromarray(np.clip(np.round((n + 1.0) * 127.5), 0, 255).astype(np.uint8), "RGB")


def main():
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):  # couches retirées ou renumérotées
        if f.endswith((".png",)):
            os.remove(os.path.join(OUT, f))
    sizes = []
    for i, (name, asset, turns) in enumerate(LAYERS):
        diff, nor, meters = download(asset)
        detail_albedo(diff, turns).save(os.path.join(OUT, "%02d_%s_albedo.png" % (i, name)), optimize=True)
        normal_map(nor, turns).save(os.path.join(OUT, "%02d_%s_normal.png" % (i, name)), optimize=True)
        sizes.append(meters)
        print("%02d %-17s %-24s %.2f m" % (i, name, asset, meters))
    lines = ["// Généré par tools/library/fetch_surfaces.py : ne pas modifier à la main.",
             "// Couches de la bibliothèque de matières (tableaux surfaceAlbedo / surfaceNormal) et taille réelle (m).",
             "const int kSurfaceLayers = %d;" % len(LAYERS)]
    for i, (name, asset, _) in enumerate(LAYERS):
        lines.append("const int kSurface_%s = %d;  // %s" % (name, i, asset))
    lines.append("const float kSurfaceSize[%d] = float[](%s);" % (len(LAYERS), ", ".join("%.3f" % s for s in sizes)))
    open(GLSL, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
    print("->", os.path.relpath(GLSL, ROOT))


if __name__ == "__main__":
    main()
