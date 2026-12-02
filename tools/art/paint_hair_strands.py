"""Planche des mèches de cheveux (assets/cas/hair/strands.png), pour les coiffures générées par
tools/blender/build_hair.py (cheveux réalistes, choix du joueur du 25 novembre 2026).

Chaque carte de cheveux du jeu est une fine bande (racine en haut de sa case, pointe en bas) qui porte une poignée de
mèches peintes ici, en niveaux de gris presque blancs : la couleur vient du matériau (une coiffure, plusieurs teintes).
L'opacité (canal alpha) dessine les mèches une à une, plus légères vers la pointe ; le moteur dessine le cœur opaque
puis les bords en fondu (SkinnedModel::draw, cheveux en deux passes).

Disposition (coordonnées d'image, origine en haut à gauche ; 2048 × 2048) :
  - rangée A, y 0..1023 : 8 cartes de mèches lisses à ondulées (256 px de large chacune) ;
  - rangée B, y 1024..1791 : 8 cartes de mèches crépues (frisure serrée, en zigzag) ;
  - rangée C, y 1792..2047 : base dense du crâne (cheveux très courts et serrés), opaque à gauche (x < 1024) puis de
    plus en plus clairsemée vers la droite (racine des cheveux fondue sur la peau).
Les constantes de disposition sont reprises par build_hair.py (ATLAS).

  python tools/art/paint_hair_strands.py
"""
import os

import numpy as np
from PIL import Image, ImageDraw

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas", "hair", "strands.png")
W = H = 2048
SS = 2   # suréchantillonnage (bords doux des mèches)


def paint_tile(rng, width, height, strands, wave, coil, thickness, fade_from):
    """Une case : mèches de la racine (haut) à la pointe (bas). Retourne (gris, alpha) en flottants."""
    w, h = width * SS, height * SS
    acc_a = np.zeros((h, w), np.float32)
    acc_c = np.zeros((h, w), np.float32)
    t = np.linspace(0.0, 1.0, 64)
    ys = t * (h - 1)
    profile = np.ones(h, np.float32)    # opacité le long de la mèche : pleine, puis s'efface vers la pointe
    yy = np.arange(h) / (h - 1)
    profile = np.clip(1.0 - (yy - fade_from) / (1.0 - fade_from), 0.0, 1.0) ** 1.4
    for _ in range(strands):
        x0 = rng.uniform(0.08, 0.92) * w
        start = rng.uniform(0.0, 0.12) * h          # toutes les mèches ne partent pas du bord
        length = rng.uniform(0.75, 1.0)
        amp = rng.uniform(0.3, 1.0) * wave * w
        freq = rng.uniform(0.6, 1.6)
        phase = rng.uniform(0, 2 * np.pi)
        drift = rng.uniform(-0.12, 0.12) * w
        xs = x0 + amp * np.sin(2 * np.pi * freq * t + phase) + drift * t
        if coil > 0:   # frisure serrée : zigzag rapide, irrégulier
            cf = rng.uniform(10, 16)
            xs += coil * w * rng.uniform(0.6, 1.0) * np.sin(2 * np.pi * cf * t + rng.uniform(0, 6.28)) \
                * (0.6 + 0.4 * np.sin(2 * np.pi * rng.uniform(1, 3) * t))
        y_line = start + ys * length * (h - start) / h
        layer = Image.new("L", (w, h), 0)
        ImageDraw.Draw(layer).line(list(zip(xs.tolist(), y_line.tolist())), fill=255,
                                   width=max(1, int(round(rng.uniform(*thickness) * SS))), joint="curve")
        a = np.asarray(layer, np.float32) / 255.0 * profile[:, None] * rng.uniform(0.65, 1.0)
        shade = rng.uniform(0.72, 1.0)
        acc_c = acc_c * (1 - a) + shade * a
        acc_a = acc_a + a * (1 - acc_a)
    # Retour à la taille de la case (moyenne des blocs SS × SS, couleur pondérée par l'opacité).
    def down(x):
        return x.reshape(height, SS, width, SS).mean(axis=(1, 3))
    alpha = down(acc_a)
    color = down(acc_c * acc_a) / np.maximum(alpha, 1e-4)
    color = np.where(alpha > 1e-3, color, 0.85)   # couleur sous les pixels transparents (filtrage sans liseré)
    return color, alpha


def main():
    rng = np.random.default_rng(2511)
    gray = np.full((H, W), 0.85, np.float32)
    alpha = np.zeros((H, W), np.float32)
    # Rangée A : lisses (0, 1), légèrement ondulées (2..5), ondulées (6, 7).
    for k in range(8):
        wave = (0.0, 0.01, 0.03, 0.04, 0.05, 0.06, 0.10, 0.12)[k]
        c, a = paint_tile(rng, 256, 1024, strands=70, wave=wave, coil=0.0, thickness=(1.2, 2.4), fade_from=0.62)
        gray[0:1024, k * 256:(k + 1) * 256] = c
        alpha[0:1024, k * 256:(k + 1) * 256] = a
    # Rangée B : crépues.
    for k in range(8):
        c, a = paint_tile(rng, 256, 768, strands=110, wave=0.05, coil=0.035 + 0.006 * k, thickness=(1.0, 2.0),
                          fade_from=0.7)
        gray[1024:1792, k * 256:(k + 1) * 256] = c
        alpha[1024:1792, k * 256:(k + 1) * 256] = a
    # Rangée C : base du crâne, petites boucles serrées très denses ; opacité qui décroît vers la droite.
    cap_c = np.zeros((256, W), np.float32)
    cap_a = np.zeros((256, W), np.float32)
    for k in range(8):
        c, a = paint_tile(rng, 256, 256, strands=420, wave=0.08, coil=0.06, thickness=(1.0, 2.0), fade_from=0.9)
        cap_c[:, k * 256:(k + 1) * 256] = c
        cap_a[:, k * 256:(k + 1) * 256] = a
    ramp = np.clip(1.0 - (np.arange(W) - 1024) / 1024.0, 0.0, 1.0)[None, :]
    dense = np.clip(cap_a * 1.6, 0, 1)
    # Moitié gauche entièrement opaque : la base du crâne ne doit jamais laisser voir la peau, même de loin (mipmaps).
    cap_alpha = np.where(np.arange(W)[None, :] < 1024, 1.0, dense * ramp ** 1.3)
    gray[1792:2048, :] = np.where(cap_a > 0.05, cap_c, 0.62)
    alpha[1792:2048, :] = cap_alpha
    rgba = np.dstack([gray, gray, gray, alpha])
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    Image.fromarray((np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(OUT, optimize=True)
    print(OUT)


if __name__ == "__main__":
    main()
