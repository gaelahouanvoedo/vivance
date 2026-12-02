"""Peint le marbre veiné des meubles de Vivance (texture à nous, raccordable sans couture).

  python tools/art/paint_marble.py

-> assets/source/library/polyhaven/textures/vivance_marbre.jpg (1024 px ; ramenée à 512 px par fetch_polyhaven).
Fond blanc légèrement nuagé, veines grises ramifiées de largeurs variées, quelques fils fins. Les teintes (marbre gris,
vert, beige) sont tirées de cette image par fetch_polyhaven.tint_textures (MATERIALS des gammes).
Le bruit est périodique (spectre filtré d'un champ aléatoire) et les veines suivent des sinus à fréquence entière :
l'image se raccorde sur ses quatre bords. Les textures « vivance_* » ne sont pas téléchargées.
"""
import os

import numpy as np
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "source", "library", "polyhaven", "textures", "vivance_marbre.jpg")
N = 1024


def periodic_noise(rng, scale, octaves=5):
    """Bruit fractal périodique : champ aléatoire filtré dans le domaine des fréquences (somme d'octaves)."""
    fy = np.fft.fftfreq(N)[:, None]
    fx = np.fft.fftfreq(N)[None, :]
    f = np.sqrt(fx * fx + fy * fy) * N
    out = np.zeros((N, N))
    amp = 1.0
    for o in range(octaves):
        band = np.exp(-((f - scale * 2 ** o) ** 2) / (2 * (scale * 2 ** o * 0.6) ** 2))
        field = np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * band).real
        out += amp * field / (field.std() + 1e-9)
        amp *= 0.5
    return out / out.std()


def veins(turb, a, b, amp, width):
    y, x = np.mgrid[0:N, 0:N] / N
    phase = 2 * np.pi * (a * x + b * y) + amp * turb
    return np.exp(-(np.sin(phase) ** 2) / width)


def main():
    rng = np.random.default_rng(7)
    t1 = periodic_noise(rng, 1.0, 3)
    t2 = periodic_noise(rng, 1.5, 3)
    t3 = periodic_noise(rng, 4.0, 4)
    clouds = periodic_noise(rng, 1.5, 3)
    fade = np.clip(0.5 + 0.6 * periodic_noise(rng, 1.0, 2), 0, 1)          # veines qui s'estompent par endroits
    major = veins(t1 + 0.15 * t3, 1, 1, 1.6, 0.003) * (0.45 + 0.55 * fade)
    minor = veins(t2 + 0.2 * t3, 2, -1, 1.8, 0.0008) * 0.55 * fade
    fine = veins(t2 + 0.3 * t3, 3, 1, 2.4, 0.00025) * 0.3 * (1 - fade)
    dark = np.clip(major + minor + fine, 0, 1)
    halo = veins(t1 + 0.15 * t3, 1, 1, 1.6, 0.04) * 0.07 * fade          # léger voile autour des grandes veines
    base = 0.93 + 0.025 * clouds - halo
    lum = np.clip(base - 0.42 * dark, 0, 1)
    rgb = np.stack([lum * 0.995, lum * 0.99, lum * 0.985], axis=-1)   # blanc à peine chaud
    Image.fromarray((rgb * 255).astype(np.uint8)).save(OUT, quality=92)
    print("marbre ->", os.path.relpath(OUT, ROOT))


if __name__ == "__main__":
    main()
