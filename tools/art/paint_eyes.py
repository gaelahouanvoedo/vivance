"""Iris et blanc de l'œil réalistes (chantier « personnages réalistes », étape 2) : assets/cas/eyes/<couleur>.png.

Texture des globes refaits par tools/blender/build_eyes.py : projection plane le long du regard, centre de l'image =
centre de la pupille, bord du cercle inscrit = équateur du globe (u = 0,5 + x / 2R). Le shader (mesh.frag, yeux) lit
l'iris à travers la cornée (réfraction) avec les mêmes rayons que ci-dessous : garder IRIS_R et PUPIL_R identiques.

Contenu : pupille, fibres de l'iris en rayons (bruit polaire), collerette plus claire ou plus chaude, cryptes sombres,
anneau limbique foncé et fondu, blanc de l'œil légèrement chaud, rosé et veiné vers les bords (sous les paupières).
Couleurs du catalogue (data/tuning/cas_catalog.xml, EyeColors) ; « brown » est enfin brun (l'ancien était rouge).

  python tools/art/paint_eyes.py
"""
import os
import shutil
import zlib

import numpy as np
from PIL import Image
from scipy import ndimage

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas", "eyes")
SOURCE = os.path.join(PROJECT, "assets", "source", "eyes_makehuman")
SIZE = 1024
IRIS_R = 0.21    # rayon de l'iris en coordonnées de texture (iris de 11,7 mm sur les globes MakeHuman, ~14 mm de rayon)
PUPIL_R = 0.075

# Couleur du bord de l'iris, de la collerette (près de la pupille), force des fibres (sRGB 0..1).
COLORS = {
    "brown": ((0.27, 0.15, 0.07), (0.42, 0.25, 0.11), 0.5),
    "black": ((0.10, 0.06, 0.035), (0.17, 0.10, 0.05), 0.35),
    "brownlight": ((0.42, 0.27, 0.13), (0.56, 0.38, 0.17), 0.5),
    "amber": ((0.52, 0.32, 0.09), (0.68, 0.47, 0.14), 0.45),
    "hazel": ((0.33, 0.33, 0.17), (0.50, 0.32, 0.12), 0.55),
    "green": ((0.24, 0.40, 0.24), (0.48, 0.43, 0.18), 0.55),
    "bluegreen": ((0.28, 0.45, 0.46), (0.48, 0.52, 0.36), 0.55),
    "blue": ((0.27, 0.42, 0.58), (0.50, 0.60, 0.66), 0.6),
    "deepblue": ((0.16, 0.23, 0.42), (0.30, 0.38, 0.52), 0.55),
    "lightblue": ((0.42, 0.57, 0.70), (0.64, 0.71, 0.75), 0.6),
    "grey": ((0.42, 0.45, 0.47), (0.57, 0.57, 0.54), 0.55),
    "ice": ((0.52, 0.62, 0.66), (0.70, 0.72, 0.69), 0.55),
}


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def polar_noise(rng, ang_freq, rad_sigma, r, a):
    """Bruit en coordonnées polaires : fibres qui partent de la pupille (fréquence en angle, lissé en rayon)."""
    w, h = 1024, 256
    base = ndimage.gaussian_filter(rng.standard_normal((h, w)).astype(np.float32), (rad_sigma, 1024 / ang_freq / 6),
                                   mode="wrap")
    base /= np.abs(base).max() + 1e-9
    ix = ((a / (2 * np.pi)) % 1.0) * (w - 1)
    iy = np.clip(r / (IRIS_R * 1.05), 0, 1) * (h - 1)
    return ndimage.map_coordinates(base, [iy, ix], order=1, mode="wrap")


def paint(name, outer, inner, fibres):
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    yy, xx = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    x = (xx + 0.5) / SIZE - 0.5
    y = (yy + 0.5) / SIZE - 0.5
    r = np.hypot(x, y)
    a = np.arctan2(y, x)
    t = np.clip((r - PUPIL_R) / (IRIS_R - PUPIL_R), 0, 1)  # 0 au bord de la pupille, 1 au limbe

    outer, inner = np.array(outer), np.array(inner)
    # Iris : de la collerette (chaude, claire) au bord ; fibres radiales fines et larges ; cryptes.
    collar = smoothstep(0.25, 0.45, t) * (1 - smoothstep(0.45, 0.62, t))
    base = inner[None, None] * (1 - smoothstep(0.15, 0.6, t))[..., None] + outer[None, None] * smoothstep(0.15, 0.6, t)[..., None]
    fine = polar_noise(rng, 260, 18, r, a)
    broad = polar_noise(rng, 70, 8, r, a)
    shade = 1 + fibres * (0.28 * fine + 0.22 * broad)
    shade *= 1 + 0.18 * collar * (0.5 + 0.5 * polar_noise(rng, 40, 3, r, a))
    crypt = np.clip(polar_noise(rng, 30, 2, r, a) * polar_noise(rng, 18, 4, r, a) * 3 - 0.35, 0, 1)
    shade *= 1 - 0.45 * crypt * smoothstep(0.2, 0.4, t) * (1 - smoothstep(0.75, 0.9, t))
    # Anneau limbique : bord sombre, fondu vers le blanc.
    shade *= 1 - 0.55 * smoothstep(0.78, 1.0, t)
    iris = base * shade[..., None]
    # Bord de la pupille : liseré un peu plus foncé (collerette pupillaire).
    iris *= (1 - 0.35 * (1 - smoothstep(0.0, 0.06, t)))[..., None]

    # Blanc de l'œil : légèrement chaud, gris rosé vers les bords (sous les paupières), quelques veines fines.
    edge = smoothstep(0.30, 0.5, r)
    sclera = np.array([0.80, 0.77, 0.73])[None, None] * (1 - 0.12 * edge)[..., None]
    sclera = sclera * (1 - edge[..., None] * np.array([0.0, 0.07, 0.06]))
    vein = np.zeros_like(r)
    for _ in range(14):
        ang = rng.uniform(0, 2 * np.pi)
        wig = polar_noise(rng, 50, 2, r, a) * 0.08
        d = np.abs(np.angle(np.exp(1j * (a - ang - wig))))
        width = 0.006 + 0.01 * smoothstep(0.32, 0.5, r)
        vein = np.maximum(vein, (1 - smoothstep(0.0, width, d)) * smoothstep(0.28, 0.45, r) * rng.uniform(0.4, 1.0))
    sclera = sclera * (1 - vein[..., None] * np.array([0.05, 0.35, 0.35]))

    pupil = np.array([0.012, 0.012, 0.016])
    img = np.where((t <= 0)[..., None], pupil[None, None], iris)
    # Bord de la pupille et du limbe adoucis (pas d'escalier).
    soft_p = smoothstep(PUPIL_R - 0.004, PUPIL_R + 0.004, r)[..., None]
    img = pupil * (1 - soft_p) + iris * soft_p
    soft_l = smoothstep(IRIS_R - 0.006, IRIS_R + 0.01, r)[..., None]
    img = img * (1 - soft_l) + sclera * soft_l
    out = Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB")
    out.save(os.path.join(OUT, name + ".png"), optimize=True)


def main():
    os.makedirs(SOURCE, exist_ok=True)
    for name, (outer, inner, fibres) in COLORS.items():
        old = os.path.join(OUT, name + ".png")
        keep = os.path.join(SOURCE, name + ".png")
        if os.path.exists(old) and not os.path.exists(keep):
            shutil.copy2(old, keep)
        paint(name, outer, inner, fibres)
        print(f"[paint_eyes] {name}")


if __name__ == "__main__":
    main()
