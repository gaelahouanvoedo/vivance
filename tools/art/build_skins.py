"""Peaux du style illustré : assets/cas/skins/<id>.png (2048 px).

Part des peaux MakeHuman d'origine (2048 px, gardées dans assets/source/skins_makehuman/) et des mesures du corps
(tools/blender/bake_skin_maps.py -> build/skin_maps/<f|m>_adult.npz ; UV MakeHuman communes à tous les âges : les zones
mesurées sur l'adulte valent pour l'enfant et le senior). Pour chaque peau, la
couleur : cheveux peints sur le crâne retirés (peau prolongée depuis le front et la nuque, à peine assombrie, lisière
irrégulière et fondue : sans eux, la lisière peinte faisait une ligne dure sous toutes les coiffures), rougeurs douces
(nez, joues, oreilles, bout des doigts) comme un fard peint, légères marbrures.

  python tools/art/build_skins.py [id …]        (toutes les peaux du catalogue si aucun id)
  python tools/art/build_skins.py --masques      (planche de contrôle des zones -> build/skin_maps/masques.png)
"""
import os
import re
import shutil
import zlib
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SKINS = os.path.join(PROJECT, "assets", "cas", "skins")
SOURCE = os.path.join(PROJECT, "assets", "source", "skins_makehuman")
MAPS = os.path.join(PROJECT, "build", "skin_maps")
COLOR_SIZE = 2048
MASK_SIZE = 1024


# --- Zones du corps, en coordonnées de texture -------------------------------------------------------------------

def rasterize(tri_uv, values, size):
    """Valeurs par coin de triangle (n, 3, k) interpolées sur la texture (size x size, k canaux) + couverture."""
    k = values.shape[2]
    out = np.zeros((size, size, k), dtype=np.float32)
    cover = np.zeros((size, size), dtype=bool)
    px = tri_uv[:, :, 0] * size - 0.5
    py = (1.0 - tri_uv[:, :, 1]) * size - 0.5  # ligne 0 = haut de l'image (v = 1)
    for t in range(len(tri_uv)):
        x, y = px[t], py[t]
        x0, x1 = int(max(np.floor(x.min()), 0)), int(min(np.ceil(x.max()), size - 1))
        y0, y1 = int(max(np.floor(y.min()), 0)), int(min(np.ceil(y.max()), size - 1))
        if x1 < x0 or y1 < y0:
            continue
        gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1].astype(np.float32)
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-9:
            continue
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
        b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
        c = 1.0 - a - b
        inside = (a >= -0.02) & (b >= -0.02) & (c >= -0.02)
        if not inside.any():
            continue
        val = a[..., None] * values[t, 0] + b[..., None] * values[t, 1] + c[..., None] * values[t, 2]
        region = out[y0:y1 + 1, x0:x1 + 1]
        region[inside] = val[inside]
        cover[y0:y1 + 1, x0:x1 + 1] |= inside
    return out, cover


def dilate(img, cover, steps=24):
    """Prolonge les îlots UV au-delà de leurs bords (pas de liseré sombre aux coutures dans les mipmaps)."""
    img = img.copy()
    cover = cover.copy()
    for _ in range(steps):
        grown = ndimage.binary_dilation(cover)
        ring = grown & ~cover
        if not ring.any():
            break
        acc = np.zeros_like(img)
        cnt = np.zeros(cover.shape, dtype=np.float32)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, 1), (-1, 1), (1, -1)):
            sh = np.roll(np.roll(img * cover[..., None], dy, 0), dx, 1)
            sc = np.roll(np.roll(cover, dy, 0), dx, 1)
            acc += sh
            cnt += sc
        fill = acc / np.maximum(cnt, 1)[..., None]
        img[ring] = fill[ring]
        cover = grown
    return img


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def vertex_zones(d):
    """Zones par sommet (0..1), mesurées dans un repère du visage dont l'unité est l'écart entre les yeux."""
    p, n = d["pos"], d["nrm"]
    head, neck, finger = d["head"], d["neck"], d["finger"]
    eyes = d["eyes"]
    mid = eyes.mean(axis=0)
    io = float(abs(eyes[0, 0] - eyes[1, 0]))
    hv = np.where(head > 0.5)[0]
    nose = p[hv[np.argmin(p[hv, 1])]]
    dx = p[:, 0] / io
    dz = (p[:, 2] - mid[2]) / io
    front = smoothstep(-0.1, -0.5, n[:, 1])  # face tournée vers l'avant (-Y)
    on_head = np.clip(head + neck * 0.5, 0, 1)

    def blob(center, radius):
        return np.exp(-np.sum((p - center) ** 2, axis=1) / (2 * (radius * io) ** 2))

    def surface_point(x, z):
        """Point de la peau du visage le plus en avant à (x, z)."""
        sel = hv[np.abs(p[hv, 0] - x) < 0.12 * io]
        sel = sel[np.abs(p[sel, 2] - z) < 0.12 * io]
        if len(sel) == 0:
            sel = hv
        return p[sel[np.argmin(p[sel, 1])]]

    z = {}
    bridge = np.zeros(len(p), dtype=np.float32)
    for t in np.linspace(0.0, 1.0, 6):
        c = surface_point(0.0, nose[2] * (1 - t) + mid[2] * t)
        bridge = np.maximum(bridge, blob(c, 0.22))
    z["nose"] = np.maximum(blob(nose, 0.38), bridge) * on_head
    cheeks = np.maximum(blob(surface_point(0.78 * io, mid[2] - 0.55 * io), 0.42),
                        blob(surface_point(-0.78 * io, mid[2] - 0.55 * io), 0.42))
    z["cheeks"] = cheeks * on_head
    mouth_z = nose[2] - 0.55 * io
    lips = np.exp(-((dx / 0.46) ** 2 + ((p[:, 2] - mouth_z) / io / 0.2) ** 2)) * front * on_head
    z["lips"] = smoothstep(0.35, 0.8, lips)
    z["chin"] = blob(surface_point(0.0, mid[2] - 1.75 * io), 0.42) * on_head
    z["forehead"] = smoothstep(0.55, 0.85, dz) * (1 - smoothstep(1.6, 2.1, dz)) * (1 - smoothstep(0.8, 1.2, np.abs(dx))) \
        * front * on_head
    z["tzone"] = np.maximum(z["forehead"] * (1 - smoothstep(0.35, 0.7, np.abs(dx))), z["nose"])
    lids = np.maximum(blob(eyes[0], 0.48), blob(eyes[1], 0.48))
    z["lids"] = smoothstep(0.3, 0.7, lids) * on_head

    # Oreilles : sur les côtés de la tête, à hauteur des yeux et du nez, minces (épaisseur mesurée).
    width = np.abs(p[hv, 0]).max()
    side = smoothstep(0.78, 0.9, np.abs(p[:, 0]) / width)
    z["ears"] = side * smoothstep(-1.4, -1.0, dz) * (1 - smoothstep(0.5, 0.9, dz)) * (head > 0.5)

    # Crâne (cheveux peints à retirer) : au-dessus d'une lisière qui descend du front vers la nuque.
    skull = np.array([0.0, (p[hv, 1].min() + p[hv, 1].max()) * 0.5, mid[2] + 0.35 * io])
    rel = p - skull
    dist = np.linalg.norm(rel, axis=1) + 1e-9
    elev = np.degrees(np.arcsin(np.clip(rel[:, 2] / dist, -1, 1)))
    az = np.degrees(np.abs(np.arctan2(rel[:, 0], -rel[:, 1])))  # 0 : devant, 180 : derrière
    line = np.interp(az, [0, 30, 55, 80, 100, 125, 150, 180], [27, 23, 15, 8, 4, -16, -40, -60])  # jusqu'au bas de la nuque
    wobble = np.sin(p[:, 0] * 160.0) * 1.2 + np.sin(p[:, 1] * 210.0 + 1.3) * 1.0
    z["scalp"] = smoothstep(line - 3.0, line + 4.0, elev + wobble) * np.clip(head * 1.6, 0, 1)
    # Bande élargie (front, tempes, autour des oreilles, nuque) : cheveux peints cherchés par la couleur.
    # Plus large sur les côtés (favoris, tempes, nuque) que devant (les sourcils sont juste en dessous).
    widen = np.interp(az, [0, 25, 50, 180], [14, 16, 34, 34])
    z["scalp_wide"] = smoothstep(line - widen - 8.0, line - widen, elev) * np.clip(head * 1.6 + neck, 0, 1)
    # Dessous du menton et devant du cou : barbe et duvet peints sur certaines peaux (tache brune sous la mâchoire).
    throat = smoothstep(-1.6, -2.0, dz) * (1 - smoothstep(-3.6, -4.0, dz)) * (1 - smoothstep(1.4, 1.8, np.abs(dx)))
    z["scalp_wide"] = np.maximum(z["scalp_wide"], throat * np.clip(head + neck, 0, 1))

    z["fingertips"] = finger * smoothstep(0.004, 0.012, 0.02 - d["thick"].clip(0, 0.02)) * 0.0 + \
        finger * smoothstep(0.55, 0.95, finger)
    z["hands"] = np.clip(d["hand"] + finger, 0, 1)
    z["face"] = front * on_head * (1 - z["scalp"])
    z["thin"] = smoothstep(0.03, 0.006, d["thick"])  # lumière qui traverse
    z["occl"] = d["occl"]
    return z


ZONE_ORDER = ["nose", "cheeks", "lips", "chin", "forehead", "tzone", "lids", "ears", "scalp", "scalp_wide", "fingertips", "hands",
              "face", "thin", "occl"]


def zone_maps(sex, size):
    """Zones rasterisées sur la texture (dict nom -> image size x size), prolongées hors des îlots."""
    cache = os.path.join(MAPS, f"zones_{sex}_{size}.npz")
    src = os.path.join(MAPS, f"{sex}_adult.npz")
    if os.path.exists(cache) and os.path.getmtime(cache) > os.path.getmtime(src) \
            and os.path.getmtime(cache) > os.path.getmtime(__file__):
        z = np.load(cache)
        return {k: z[k] for k in z.files}
    d = np.load(src)
    zones = vertex_zones(d)
    stack = np.stack([zones[k] for k in ZONE_ORDER], axis=1).astype(np.float32)
    corner = stack[d["tris"]]  # (n, 3, k)
    img, cover = rasterize(d["tri_uv"], corner, size)
    img = dilate(img, cover, steps=size // 64)
    img = ndimage.gaussian_filter(img, sigma=(size / 1024.0, size / 1024.0, 0))
    out = {k: img[..., i] for i, k in enumerate(ZONE_ORDER)}
    out["cover"] = cover.astype(np.float32)
    np.savez_compressed(cache, **out)
    return out


def upscale(mask, size):
    return np.asarray(Image.fromarray(mask.astype(np.float32)).resize((size, size), Image.BICUBIC))


# --- Couleur ---------------------------------------------------------------------------------------------------

def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def blur(img, sigma):
    """Flou gaussien ; les grands rayons sont calculés sur une image réduite puis agrandie (même résultat, bien plus vite)."""
    if sigma <= 6:
        return ndimage.gaussian_filter(img, sigma)
    f = int(sigma // 3)
    n = img.shape[0]
    small = np.asarray(Image.fromarray(img.astype(np.float32)).resize((n // f, n // f), Image.BOX))
    return upscale(ndimage.gaussian_filter(small, sigma / f), n)


def periodic_noise(size, sigma, rng):
    """Bruit lissé (réduit puis agrandi pour les grands rayons) ; amplitude ramenée à ±1."""
    if sigma > 6:
        f = int(sigma // 3)
        small = ndimage.gaussian_filter(rng.standard_normal((size // f, size // f)).astype(np.float32), sigma / f,
                                        mode="wrap")
        n = upscale(small, size)
    else:
        n = ndimage.gaussian_filter(rng.standard_normal((size, size)).astype(np.float32), sigma, mode="wrap")
    return n / (np.abs(n).max() + 1e-9)


def normalized_blur(img, weight, sigma):
    """Flou qui ignore les pixels de poids nul : prolonge la peau voisine sous les cheveux peints."""
    w = blur(weight, sigma)
    out = np.stack([blur(img[..., c] * weight, sigma) for c in range(3)], axis=-1)
    return out / np.maximum(w, 1e-4)[..., None]


def build_color(skin_id, src, z):
    rng = np.random.default_rng(zlib.crc32(skin_id.encode()))  # même peau à chaque fois
    base = to_linear(np.asarray(src.convert("RGB"), dtype=np.float32) / 255.0)
    n = base.shape[0]
    scale = n / MASK_SIZE
    zs = {k: upscale(v, n) for k, v in z.items()}

    # 1. Cheveux peints : la peau voisine (front, tempes, nuque) prolongée sous le crâne, à peine assombrie (racines).
    # Le crâne (zone mesurée) plus, dans la bande élargie, tout ce qui est nettement plus sombre que la peau voisine.
    lum = base[..., 0] * 0.2126 + base[..., 1] * 0.7152 + base[..., 2] * 0.0722
    wide = np.clip(zs["scalp_wide"], 0, 1)
    face_w = (1.0 - smoothstep(0.02, 0.2, wide)) * zs["cover"]
    ref = blur(lum * face_w, 40 * scale) / np.maximum(blur(face_w, 40 * scale), 1e-4)
    ratio = ndimage.gaussian_filter(lum, 2.5 * scale) / np.maximum(ref, 1e-4)
    # Près des oreilles (un peu plus sombres que la joue), seul ce qui est très sombre est du cheveu peint.
    ears = smoothstep(0.15, 0.4, ndimage.grey_dilation(zs["ears"], size=int(9 * scale) | 1))
    dark = smoothstep(0.95, 0.75, ratio) * (1.0 - ears) + smoothstep(0.62, 0.45, ratio) * ears
    painted = ndimage.grey_dilation(dark * wide, size=int(5 * scale) | 1)
    scalp = np.clip(np.maximum(zs["scalp"], ndimage.gaussian_filter(painted, 2.0 * scale)), 0, 1)
    keep = (1.0 - smoothstep(0.05, 0.4, scalp)) * zs["cover"]
    # Teinte de la peau juste sous la lisière (anneau autour de la zone retirée), puis prolongement local de la peau
    # voisine près du bord ; plus loin, cette teinte seule (un flou large mélangerait les îlots voisins de la texture).
    ring = (blur(scalp, 12 * scale) > 0.08) & (keep > 0.95)
    tone = np.median(base[ring], axis=0) if ring.any() else np.median(base[keep > 0.95], axis=0)
    near = normalized_blur(base, keep, 5 * scale)
    reach = smoothstep(0.02, 0.25, ndimage.gaussian_filter(keep, 5 * scale))[..., None]
    low = periodic_noise(n, 30 * scale, rng)[..., None]
    filled = near * reach + tone * (1 + 0.04 * low) * (1 - reach)
    fine = periodic_noise(n, 1.2, rng)[..., None]
    filled = filled * (0.92 + 0.03 * fine)
    col = base * (1 - scalp[..., None]) + filled * scalp[..., None]

    # Teinte moyenne du visage : la clarté de la peau règle la force des rougeurs (bien visibles sur peau claire).
    face = zs["face"] > 0.5
    lum = float(np.median((col[..., 0] * 0.2126 + col[..., 1] * 0.7152 + col[..., 2] * 0.0722)[face])) if face.any() \
        else 0.2
    fair = float(smoothstep(0.04, 0.35, lum))

    # 2. Rougeurs : nez, joues, oreilles, bout des doigts (sang sous la peau) ; lèvres déjà peintes.
    red = (zs["nose"] * 0.75 + zs["cheeks"] * 0.65 + zs["ears"] * 0.8 + zs["fingertips"] * 0.6 + zs["chin"] * 0.25)
    red = np.clip(red, 0, 1) * (0.25 + 0.55 * fair)
    blotch = 0.75 + 0.25 * periodic_noise(n, 10 * scale, rng)
    red = red * blotch
    tint = np.array([1.0, 0.8, 0.78], dtype=np.float32)
    col = col * (1 + red[..., None] * (tint - 1))

    # 3. Légères marbrures (style peint : pas de grain ni de taches).
    mott = periodic_noise(n, 22 * scale, rng) * 0.03
    col = col * (1 + mott[..., None] * np.array([1.0, 0.95, 0.9]))

    out = Image.fromarray((to_srgb(col) * 255 + 0.5).astype(np.uint8), "RGB")
    return out.resize((COLOR_SIZE, COLOR_SIZE), Image.LANCZOS)


# --- Commandes -------------------------------------------------------------------------------------------------

def catalog_skins():
    xml = open(os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml"), encoding="utf-8").read()
    return re.findall(r'<Skin id="([^"]+)" sex="([FM])"', xml)


def source_of(skin_id):
    """Peau MakeHuman d'origine (copiée une fois dans assets/source/skins_makehuman avant d'être remplacée)."""
    os.makedirs(SOURCE, exist_ok=True)
    keep = os.path.join(SOURCE, skin_id + ".png")
    if not os.path.exists(keep):
        shutil.copy2(os.path.join(SKINS, skin_id + ".png"), keep)
    return Image.open(keep)


def build(skin_id, sex):
    z = zone_maps("f" if sex == "F" else "m", MASK_SIZE)
    src = source_of(skin_id)
    build_color(skin_id, src, z).save(os.path.join(SKINS, skin_id + ".png"), optimize=True)
    print(f"[build_skins] {skin_id}")


def contact_sheet():
    z = zone_maps("f", MASK_SIZE)
    names = ["scalp", "nose", "cheeks", "lips", "tzone", "lids", "ears", "thin", "occl", "fingertips"]
    tiles = [Image.fromarray((np.clip(z[k], 0, 1) * 255).astype(np.uint8)).resize((400, 400)) for k in names]
    sheet = Image.new("L", (400 * 5, 800))
    for i, t in enumerate(tiles):
        sheet.paste(t, ((i % 5) * 400, (i // 5) * 400))
    sheet.save(os.path.join(MAPS, "masques.png"))


def build_one(item):
    build(*item)


def main():
    args = sys.argv[1:]
    if args == ["--masques"]:
        contact_sheet()
        return
    todo = [(skin_id, sex) for skin_id, sex in catalog_skins() if not args or skin_id in args]
    for sex in {s for _, s in todo}:
        zone_maps("f" if sex == "F" else "m", MASK_SIZE)  # zones calculées une fois avant les processus
    from multiprocessing import Pool
    with Pool(min(4, len(todo))) as pool:
        pool.map(build_one, todo)


if __name__ == "__main__":
    main()
