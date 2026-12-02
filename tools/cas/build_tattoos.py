"""Tatouages du créateur de personnage : zones du corps, motifs et catalogue.

    python tools/cas/build_tattoos.py

Principe (même méthode que les jeux de simulation de vie) : un tatouage est un calque fusionné dans la texture de peau.
Tous nos corps viennent du même maillage MakeHuman : la peau dépliée (UV) est identique pour tous les âges et toutes
les morphologies, et un tatouage placé une fois tombe au bon endroit sur tout le monde.

Pour éviter les coupures aux coutures de la texture, on ne colle pas d'image directement dans l'espace UV. Pour chaque
zone (bras, dos...), on calcule une fois, case par case de la texture de peau, la position du point de peau
correspondant sur une surface simple qui épouse la zone, en centimètres :
  - « plane » (torse, dos, nuque) : projection droite face à la zone ;
  - « cylinder » (bras, avant-bras, cuisses, mollets) : tour du membre (angle x rayon) et position le long de l'os.
Le jeu (cas/Tattoos.cpp) n'a plus qu'à lire ces cartes, placer le motif (position, taille, rotation en cm et degrés)
et mélanger l'encre à la peau. Une couture de texture n'interrompt pas le dessin : les deux bords portent les mêmes
coordonnées de surface.

Sorties :
  assets/cas/tattoos/zones/<F|M>/<zone>.atz   cartes des zones (format ci-dessous)
  assets/cas/tattoos/designs/<motif>.png      couverture de l'encre (niveaux de gris, 512 px)
  assets/cas/tattoos/thumbs/<motif>.png       vignettes du créateur
  data/tuning/tattoos.xml                     catalogue (encres, zones, motifs)
  CREDITS.md                                  section « Motifs de tatouage » (game-icons.net, CC BY 3.0)

Format .atz (petit-boutiste) :
  'ATZ1' | u16 largeur, hauteur de la peau | u16 x0, y0, w, h (rectangle couvert) | u8 genre (0 plan, 1 cylindre)
  | 3 x u8 réservé | f32 circonférence (cm, cylindre) | f32 smin, smax, tmin, tmax (cm)
  | zlib( w*h x [i16 s, i16 t (quarts de millimètre), u8 poids (0 = hors zone), u8 réservé] )

Motifs : icônes de game-icons.net (CC BY 3.0, auteurs cités dans CREDITS.md), téléchargées une fois dans
assets/source/tattoos/game-icons, plus des motifs géométriques dessinés ici (bracelets, mandala, constellation).
"""
from __future__ import annotations

import json
import math
import re
import struct
import sys
import urllib.request
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "assets"
OUT = ASSETS / "cas" / "tattoos"
SOURCE = ASSETS / "source" / "tattoos" / "game-icons"
TUNING = ROOT / "data" / "tuning" / "tattoos.xml"
CREDITS = ROOT / "CREDITS.md"

SKIN_SIZE = 2048  # textures de peau (assets/cas/skins)
REFERENCE = {"F": "f_young_adult", "M": "m_young_adult"}  # corps qui servent à mesurer les zones
QUARTER_MM = 40.0  # unités des cartes par centimètre (1/4 mm)

# ------------------------------------------------------------------------------------------------ zones
# bones : os dont les sommets forment la zone (os dominant du sommet) ; axis : os de début et de fin (cylindre) ;
# facing : direction de la face « avant » de la zone (motif centré là par défaut) ; view : rotation du personnage
# (degrés) qui montre la zone à la caméra du créateur ; side : côté du corps (l = gauche du personnage).
ZONES = [
    dict(id="chest", kind="plane", bones=["spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r", "pelvis"],
         dir=(0, 0, 1), min_y_bone="pelvis", view=0, size=10.0),
    dict(id="back", kind="plane", bones=["spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r", "pelvis"],
         dir=(0, 0, -1), min_y_bone="pelvis", view=180, size=14.0),
    dict(id="nape", kind="plane", bones=["neck_01"], dir=(0, 0, -1), view=180, size=5.0),
    dict(id="upperarm_l", kind="cylinder", bones=["upperarm_l"], axis=("upperarm_l", "lowerarm_l"), facing=(1, 0, 0),
         view=-90, size=8.0),
    dict(id="upperarm_r", kind="cylinder", bones=["upperarm_r"], axis=("upperarm_r", "lowerarm_r"), facing=(-1, 0, 0),
         view=90, size=8.0),
    dict(id="forearm_l", kind="cylinder", bones=["lowerarm_l"], axis=("lowerarm_l", "hand_l"), facing=(1, 0, 0),
         view=-90, size=7.0),
    dict(id="forearm_r", kind="cylinder", bones=["lowerarm_r"], axis=("lowerarm_r", "hand_r"), facing=(-1, 0, 0),
         view=90, size=7.0),
    dict(id="thigh_l", kind="cylinder", bones=["thigh_l"], axis=("thigh_l", "calf_l"), facing=(0.6, 0, 1),
         view=-35, size=11.0),
    dict(id="thigh_r", kind="cylinder", bones=["thigh_r"], axis=("thigh_r", "calf_r"), facing=(-0.6, 0, 1),
         view=35, size=11.0),
    dict(id="calf_l", kind="cylinder", bones=["calf_l"], axis=("calf_l", "foot_l"), facing=(1, 0, 0),
         view=-90, size=8.0),
    dict(id="calf_r", kind="cylinder", bones=["calf_r"], axis=("calf_r", "foot_r"), facing=(-1, 0, 0),
         view=90, size=8.0),
]

# ------------------------------------------------------------------------------------------------ encres
INKS = [  # couleur de l'encre une fois cicatrisée (multipliée par la peau dans le jeu)
    ("black", "#26232B"), ("charcoal", "#4A4650"), ("navy", "#22304F"), ("burgundy", "#6E1F2E"),
    ("forest", "#21493A"), ("ochre", "#9A6424"), ("teal", "#1F5F66"), ("plum", "#4D2A55"),
]

# ------------------------------------------------------------------------------------------------ motifs
# (identifiant, auteur/icône game-icons.net, taille par défaut en cm)
ICONS = [
    ("rose", "lorc/rose", 8), ("feather", "lorc/feather", 10), ("dove", "lorc/dove", 8),
    ("butterfly", "lorc/butterfly", 7), ("compass", "lorc/compass", 8), ("anchor", "lorc/anchor", 8),
    ("moon", "lorc/moon", 6), ("lotus", "lorc/lotus", 8), ("mountains", "lorc/mountains", 10),
    ("pine", "lorc/pine-tree", 8), ("dragonfly", "lorc/dragonfly", 7), ("lion", "lorc/lion", 10),
    ("wolf", "lorc/direwolf", 10), ("crown", "lorc/crown", 6), ("laurel", "lorc/laurel-crown", 9),
    ("wave", "lorc/big-wave", 9), ("flower_twirl", "lorc/flower-twirl", 8), ("leaf_swirl", "lorc/leaf-swirl", 8),
    ("dragon", "lorc/dragon-spiral", 11), ("jellyfish", "lorc/jellyfish", 8),
    ("hummingbird", "delapouite/hummingbird", 7), ("ginkgo", "delapouite/ginkgo-leaf", 6),
    ("dandelion", "delapouite/dandelion-flower", 9), ("falling_star", "delapouite/falling-star", 7),
    ("bonsai", "delapouite/bonsai-tree", 9), ("knot", "delapouite/bowen-knot", 6),
    ("heart_wings", "delapouite/heart-wings", 9), ("flower_emblem", "delapouite/flower-emblem", 7),
]
GEOMETRIC = [  # (identifiant, fonction de dessin, taille, bracelet qui fait le tour du membre)
    ("mandala", "draw_mandala", 9, False), ("constellation", "draw_constellation", 8, False),
    ("sun_line", "draw_sun", 7, False), ("band_lines", "band_lines", 4, True), ("band_dots", "band_dots", 4, True),
    ("band_zigzag", "band_zigzag", 4, True), ("band_waves", "band_waves", 4, True),
    ("band_triangles", "band_triangles", 4, True), ("band_diamonds", "band_diamonds", 4, True),
]
DESIGN_PX = 512
THUMB_PX = 160
THUMB_INK = (57, 44, 67)  # #392C43 (texte de l'interface)

# ================================================================================================ glTF


def load_glb(path: Path):
    data = path.read_bytes()
    json_len = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + json_len])
    binary = data[20 + json_len + 8:]

    def accessor(index):
        acc = doc["accessors"][index]
        view = doc["bufferViews"][acc["bufferView"]]
        comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[acc["type"]]
        dtype = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8}[acc["componentType"]]
        offset = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        size = np.dtype(dtype).itemsize
        stride = view.get("byteStride", 0)
        if stride and stride != comps * size:
            raw = np.frombuffer(binary, np.uint8, count=stride * acc["count"], offset=offset)
            return raw.reshape(acc["count"], stride)[:, :comps * size].copy().view(dtype).reshape(acc["count"], comps)
        return np.frombuffer(binary, dtype, count=acc["count"] * comps, offset=offset).reshape(acc["count"], comps)

    prim = doc["meshes"][0]["primitives"][0]
    attrs = prim["attributes"]
    mesh = {
        "pos": accessor(attrs["POSITION"]).astype(np.float64),
        "nrm": accessor(attrs["NORMAL"]).astype(np.float64),
        "uv": accessor(attrs["TEXCOORD_0"]).astype(np.float64),
        "joints": accessor(attrs["JOINTS_0"]).astype(np.int64),
        "weights": accessor(attrs["WEIGHTS_0"]).astype(np.float64),
        "tris": accessor(prim["indices"]).astype(np.int64).reshape(-1, 3),
    }
    skin = doc["skins"][0]
    names = [doc["nodes"][j]["name"] for j in skin["joints"]]
    ibm = accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    heads = {}
    for name, m in zip(names, ibm):
        world = np.linalg.inv(m.T.astype(np.float64))  # glTF : matrices en colonnes
        heads[name] = world[:3, 3]
    mesh["bone_names"] = names
    mesh["heads"] = heads
    dominant = mesh["joints"][np.arange(len(mesh["joints"])), np.argmax(mesh["weights"], axis=1)]
    mesh["dominant"] = np.array([names[j] for j in dominant])
    return mesh


# ================================================================================================ zones


def rasterize(mesh, tri_ids, size):
    """Cases de la texture couvertes par ces triangles : (lignes, colonnes, triangle, barycentriques)."""
    uv = mesh["uv"] * size - 0.5
    rows, cols, owners, bary = [], [], [], []
    for t in tri_ids:
        a, b, c = mesh["tris"][t]
        pa, pb, pc = uv[a], uv[b], uv[c]
        x0 = max(int(math.floor(min(pa[0], pb[0], pc[0]))), 0)
        x1 = min(int(math.ceil(max(pa[0], pb[0], pc[0]))), size - 1)
        y0 = max(int(math.floor(min(pa[1], pb[1], pc[1]))), 0)
        y1 = min(int(math.ceil(max(pa[1], pb[1], pc[1]))), size - 1)
        if x1 < x0 or y1 < y0:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        xs = xs.ravel().astype(np.float64)
        ys = ys.ravel().astype(np.float64)
        det = (pb[1] - pc[1]) * (pa[0] - pc[0]) + (pc[0] - pb[0]) * (pa[1] - pc[1])
        if abs(det) < 1e-12:
            continue
        l1 = ((pb[1] - pc[1]) * (xs - pc[0]) + (pc[0] - pb[0]) * (ys - pc[1])) / det
        l2 = ((pc[1] - pa[1]) * (xs - pc[0]) + (pa[0] - pc[0]) * (ys - pc[1])) / det
        l3 = 1.0 - l1 - l2
        inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
        if not inside.any():
            continue
        rows.append(ys[inside].astype(np.int64))
        cols.append(xs[inside].astype(np.int64))
        owners.append(np.full(int(inside.sum()), t, dtype=np.int64))
        bary.append(np.stack([l1[inside], l2[inside], l3[inside]], axis=1))
    if not rows:
        return np.zeros(0, np.int64), np.zeros(0, np.int64), np.zeros(0, np.int64), np.zeros((0, 3))
    return np.concatenate(rows), np.concatenate(cols), np.concatenate(owners), np.concatenate(bary)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def zone_coordinates(mesh, zone, points, normals):
    """Coordonnées de surface (s vers la droite du spectateur, t vers le haut, en cm) et poids d'encre."""
    if zone["kind"] == "plane":
        d = np.array(zone["dir"], dtype=np.float64)
        d /= np.linalg.norm(d)
        up = np.array([0.0, 1.0, 0.0])
        right = np.cross(-d, up)  # spectateur face à la zone (regarde vers -d), haut = +Y
        s = points @ right * 100.0
        t = points @ up * 100.0
        weight = smoothstep(0.12, 0.40, normals @ d)
        return s, t, weight, 0.0
    head, tail = (mesh["heads"][b] for b in zone["axis"])
    axis = tail - head
    length = np.linalg.norm(axis)
    axis /= length
    facing = np.array(zone["facing"], dtype=np.float64)
    facing = facing - (facing @ axis) * axis
    facing /= np.linalg.norm(facing)
    right = np.cross(facing, axis)  # spectateur face à « facing », haut = -axe (vers l'épaule / la hanche)
    rel = points - head
    along = rel @ axis
    radial = rel - np.outer(along, axis)
    angle = np.arctan2(radial @ right, radial @ facing)
    radius = float(np.median(np.linalg.norm(radial, axis=1)))
    s = angle * radius * 100.0
    t = -along * 100.0
    return s, t, np.ones(len(s)), 2.0 * math.pi * radius * 100.0


def build_zone(mesh, zone, occupied):
    bones = set(zone["bones"])
    in_zone = np.isin(mesh["dominant"], list(bones))
    tris = mesh["tris"]
    keep = in_zone[tris].sum(axis=1) >= 2
    if zone.get("min_y_bone"):  # torse : rien sous le haut du bassin (aine)
        floor = mesh["heads"][zone["min_y_bone"]][1] - 0.02
        keep &= mesh["pos"][tris][:, :, 1].mean(axis=1) >= floor
    if zone["kind"] == "plane":  # faces tournées vers la zone seulement (pas les flancs)
        p = mesh["pos"][tris]
        face_n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        face_n /= np.maximum(np.linalg.norm(face_n, axis=1, keepdims=True), 1e-12)
        keep &= face_n @ np.array(zone["dir"], dtype=np.float64) > 0.05
    tri_ids = np.nonzero(keep)[0]
    rows, cols, owners, bary = rasterize(mesh, tri_ids, SKIN_SIZE)
    corners = tris[owners]
    points = np.einsum("ni,nij->nj", bary, mesh["pos"][corners])
    normals = np.einsum("ni,nij->nj", bary, mesh["nrm"][corners])
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
    s, t, weight, circumference = zone_coordinates(mesh, zone, points, normals)

    S = np.zeros((SKIN_SIZE, SKIN_SIZE), np.float64)
    T = np.zeros((SKIN_SIZE, SKIN_SIZE), np.float64)
    Wt = np.zeros((SKIN_SIZE, SKIN_SIZE), np.float64)
    S[rows, cols] = s
    T[rows, cols] = t
    Wt[rows, cols] = np.maximum(weight, 1e-3)
    # Marge de 2 cases dans le vide entre les îlots de la texture : pas de liseré de peau nue au bord des
    # coutures quand le moteur filtre la texture (mipmaps).
    for _ in range(2):
        empty = (Wt == 0) & ~occupied
        grown_s, grown_t, grown_w = S.copy(), T.copy(), Wt.copy()
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            src_w = np.roll(np.roll(Wt, dy, axis=0), dx, axis=1)
            take = empty & (src_w > 0) & (grown_w == 0)
            grown_s[take] = np.roll(np.roll(S, dy, axis=0), dx, axis=1)[take]
            grown_t[take] = np.roll(np.roll(T, dy, axis=0), dx, axis=1)[take]
            grown_w[take] = src_w[take]
        S, T, Wt = grown_s, grown_t, grown_w

    ys, xs = np.nonzero(Wt > 0)
    y0, y1, x0, x1 = ys.min(), ys.max(), xs.min(), xs.max()
    solid = weight > 0.5
    extents = (float(s[solid].min()), float(s[solid].max()), float(t[solid].min()), float(t[solid].max()))
    if zone["kind"] == "cylinder":
        extents = (-circumference / 2.0, circumference / 2.0, extents[2], extents[3])
    crop = (slice(y0, y1 + 1), slice(x0, x1 + 1))
    record = np.zeros((y1 - y0 + 1, x1 - x0 + 1), dtype=[("s", "<i2"), ("t", "<i2"), ("w", "u1"), ("pad", "u1")])
    record["s"] = np.clip(np.round(S[crop] * QUARTER_MM), -32767, 32767)
    record["t"] = np.clip(np.round(T[crop] * QUARTER_MM), -32767, 32767)
    record["w"] = np.round(Wt[crop] * 255.0).astype(np.uint8)
    record["w"][(Wt[crop] > 0) & (record["w"] == 0)] = 1
    header = b"ATZ1" + struct.pack("<HHHHHHB3xfffff", SKIN_SIZE, SKIN_SIZE, x0, y0, x1 - x0 + 1, y1 - y0 + 1,
                                   0 if zone["kind"] == "plane" else 1, circumference, *extents)
    blob = header + zlib.compress(record.tobytes(), 9)
    height = float(np.mean(points[:, 1]) / mesh["pos"][:, 1].max())
    return blob, extents, height, len(rows)


def build_zones():
    info = {}
    for sex, folder in REFERENCE.items():
        mesh = load_glb(ASSETS / "cas" / folder / "body.glb")
        # Même dépliage pour tous les corps : sinon les cartes ne seraient pas valables pour tout le monde.
        for other in sorted((ASSETS / "cas").glob(f"{sex.lower()}_*/body.glb")):
            uv = load_glb(other)["uv"]
            if uv.shape != mesh["uv"].shape or np.abs(uv - mesh["uv"]).max() > 1e-4:
                print(f"[tatouages] ATTENTION : dépliage différent pour {other.parent.name}")
        all_rows, all_cols, _, _ = rasterize(mesh, range(len(mesh["tris"])), SKIN_SIZE)
        occupied = np.zeros((SKIN_SIZE, SKIN_SIZE), bool)
        occupied[all_rows, all_cols] = True
        folder_out = OUT / "zones" / sex
        folder_out.mkdir(parents=True, exist_ok=True)
        for zone in ZONES:
            blob, extents, height, texels = build_zone(mesh, zone, occupied)
            (folder_out / f"{zone['id']}.atz").write_bytes(blob)
            entry = info.setdefault(zone["id"], {"height": [], "extents": {}})
            entry["height"].append(height)
            entry["extents"][sex] = extents
            print(f"[tatouages] {sex} {zone['id']:<11} {texels:>7} cases  s {extents[0]:6.1f}..{extents[1]:6.1f} cm"
                  f"  t {extents[2]:6.1f}..{extents[3]:6.1f} cm")
    return info


# ================================================================================================ SVG


TOKEN = re.compile(r"[MmLlHhVvCcSsQqTtAaZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def _arc_points(p0, rx, ry, phi, large, sweep, p1, steps=24):
    """Arc elliptique SVG (paramètres de fin) -> points."""
    if rx == 0 or ry == 0:
        return [p1]
    cphi, sphi = math.cos(math.radians(phi)), math.sin(math.radians(phi))
    dx, dy = (p0[0] - p1[0]) / 2, (p0[1] - p1[1]) / 2
    x1p, y1p = cphi * dx + sphi * dy, -sphi * dx + cphi * dy
    rx, ry = abs(rx), abs(ry)
    lam = (x1p ** 2) / (rx ** 2) + (y1p ** 2) / (ry ** 2)
    if lam > 1:
        rx, ry = rx * math.sqrt(lam), ry * math.sqrt(lam)
    num = rx ** 2 * ry ** 2 - rx ** 2 * y1p ** 2 - ry ** 2 * x1p ** 2
    den = rx ** 2 * y1p ** 2 + ry ** 2 * x1p ** 2
    coef = math.sqrt(max(num / den, 0)) if den else 0
    if large == sweep:
        coef = -coef
    cxp, cyp = coef * rx * y1p / ry, -coef * ry * x1p / rx
    cx = cphi * cxp - sphi * cyp + (p0[0] + p1[0]) / 2
    cy = sphi * cxp + cphi * cyp + (p0[1] + p1[1]) / 2

    def ang(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)
        return a

    t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dt > 0:
        dt -= 2 * math.pi
    elif sweep and dt < 0:
        dt += 2 * math.pi
    out = []
    for i in range(1, steps + 1):
        a = t1 + dt * i / steps
        out.append((cx + rx * math.cos(a) * cphi - ry * math.sin(a) * sphi,
                    cy + rx * math.cos(a) * sphi + ry * math.sin(a) * cphi))
    return out


def parse_path(d):
    """Chemin SVG -> liste de polygones (sous-chemins aplatis)."""
    tokens = TOKEN.findall(d)
    polys, current = [], []
    pos = start = (0.0, 0.0)
    last_ctrl = None
    cmd = None
    i = 0

    def num():
        nonlocal i
        v = float(tokens[i])
        i += 1
        return v

    def cubic(p0, c1, c2, p3, steps=16):
        return [((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * c1[0] + 3 * (1 - t) * t * t * c2[0] + t ** 3 * p3[0],
                 (1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * c1[1] + 3 * (1 - t) * t * t * c2[1] + t ** 3 * p3[1])
                for t in (k / steps for k in range(1, steps + 1))]

    while i < len(tokens):
        if re.match(r"[A-Za-z]", tokens[i]):
            cmd = tokens[i]
            i += 1
            if cmd in "Zz":
                if current:
                    polys.append(current)
                current = []
                pos = start
                last_ctrl = None
                continue
        rel = cmd.islower()
        c = cmd.upper()
        ox, oy = pos if rel else (0.0, 0.0)
        if c == "M":
            if current:
                polys.append(current)
            pos = (ox + num(), oy + num())
            start = pos
            current = [pos]
            cmd = "l" if rel else "L"  # coordonnées suivantes : lignes
            last_ctrl = None
        elif c == "L":
            pos = (ox + num(), oy + num())
            current.append(pos)
            last_ctrl = None
        elif c == "H":
            pos = ((pos[0] if rel else 0.0) + num(), pos[1])
            current.append(pos)
            last_ctrl = None
        elif c == "V":
            pos = (pos[0], (pos[1] if rel else 0.0) + num())
            current.append(pos)
            last_ctrl = None
        elif c in "CS":
            if c == "C":
                c1 = (ox + num(), oy + num())
            else:
                c1 = (2 * pos[0] - last_ctrl[0], 2 * pos[1] - last_ctrl[1]) if last_ctrl else pos
            c2 = (ox + num(), oy + num())
            p3 = (ox + num(), oy + num())
            current.extend(cubic(pos, c1, c2, p3))
            last_ctrl = c2
            pos = p3
        elif c in "QT":
            if c == "Q":
                q = (ox + num(), oy + num())
            else:
                q = (2 * pos[0] - last_ctrl[0], 2 * pos[1] - last_ctrl[1]) if last_ctrl else pos
            p3 = (ox + num(), oy + num())
            c1 = (pos[0] + 2 / 3 * (q[0] - pos[0]), pos[1] + 2 / 3 * (q[1] - pos[1]))
            c2 = (p3[0] + 2 / 3 * (q[0] - p3[0]), p3[1] + 2 / 3 * (q[1] - p3[1]))
            current.extend(cubic(pos, c1, c2, p3))
            last_ctrl = q
            pos = p3
        elif c == "A":
            rx, ry, phi, large, sweep = num(), num(), num(), num(), num()
            p1 = (ox + num(), oy + num())
            current.extend(_arc_points(pos, rx, ry, phi, int(large), int(sweep), p1))
            pos = p1
            last_ctrl = None
        else:
            raise ValueError(f"commande SVG non gérée : {cmd}")
    if current:
        polys.append(current)
    return polys


def fetch_icon(source):
    target = SOURCE / f"{source}.svg"
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        url = f"https://raw.githubusercontent.com/game-icons/icons/master/{source}.svg"
        with urllib.request.urlopen(url, timeout=30) as response:
            target.write_bytes(response.read())
    return target.read_text(encoding="utf-8")


def render_icon(svg, scale=4):
    """Encre d'une icône game-icons (chemins blancs sur fond noir), règle pair-impair, anticrénelée."""
    if "transform" in svg:
        raise ValueError("transformations SVG non gérées")
    size = 512 * scale
    ink = np.zeros((size, size), bool)
    for match in re.finditer(r"<path([^>]*)/?>", svg):
        attrs = match.group(1)
        d = re.search(r'\sd="([^"]+)"', attrs)
        fill = re.search(r'fill="([^"]+)"', attrs)
        if not d or not fill or fill.group(1).lower() in ("#000", "#000000", "none"):
            continue  # fond noir de l'icône
        for poly in parse_path(d.group(1)):
            if len(poly) < 3:
                continue
            layer = Image.new("1", (size, size), 0)
            ImageDraw.Draw(layer).polygon([(x * scale, y * scale) for x, y in poly], fill=1)
            ink ^= np.array(layer, bool)
    return Image.fromarray((ink * 255).astype(np.uint8), "L")


# ================================================================================================ motifs géométriques
S4 = DESIGN_PX * 4  # dessinés 4 fois plus grands, puis réduits (bords nets mais doux)


def _canvas(h=S4):
    img = Image.new("L", (S4, h), 0)
    return img, ImageDraw.Draw(img)


def draw_mandala():
    img, d = _canvas()
    c = S4 / 2
    line = S4 * 0.012
    for r in (0.47, 0.44, 0.20, 0.08):
        d.ellipse([c - r * S4, c - r * S4, c + r * S4, c + r * S4], outline=255, width=int(line))
    for k in range(16):  # pétales
        a = 2 * math.pi * k / 16
        pts = []
        for j in range(41):
            u = j / 40
            r = (0.20 + 0.24 * u) * S4
            w = math.sin(math.pi * u) * 0.11
            pts.append((c + r * math.cos(a + w), c + r * math.sin(a + w)))
        for j in range(40, -1, -1):
            u = j / 40
            r = (0.20 + 0.24 * u) * S4
            w = math.sin(math.pi * u) * 0.11
            pts.append((c + r * math.cos(a - w), c + r * math.sin(a - w)))
        d.line(pts + [pts[0]], fill=255, width=int(line), joint="curve")
    for k in range(32):  # perles
        a = 2 * math.pi * (k + 0.5) / 32
        r = 0.455 * S4
        rr = S4 * 0.008
        d.ellipse([c + r * math.cos(a) - rr, c + r * math.sin(a) - rr, c + r * math.cos(a) + rr, c + r * math.sin(a) + rr], fill=255)
    for k in range(8):
        a = 2 * math.pi * k / 8
        r = 0.14 * S4
        rr = S4 * 0.03
        d.ellipse([c + r * math.cos(a) - rr, c + r * math.sin(a) - rr, c + r * math.cos(a) + rr, c + r * math.sin(a) + rr],
                  outline=255, width=int(line))
    return img


def draw_constellation():
    img, d = _canvas()
    stars = [(0.12, 0.70), (0.30, 0.55), (0.45, 0.62), (0.58, 0.40), (0.78, 0.30), (0.88, 0.12), (0.66, 0.70),
             (0.82, 0.86)]
    links = [(0, 1), (1, 2), (2, 3), (3, 4), (4, 5), (2, 6), (6, 7)]
    for a, b in links:
        d.line([(stars[a][0] * S4, stars[a][1] * S4), (stars[b][0] * S4, stars[b][1] * S4)], fill=255,
               width=int(S4 * 0.006))
    for k, (x, y) in enumerate(stars):
        r = S4 * (0.028 if k in (3, 5) else 0.018)
        d.ellipse([x * S4 - r, y * S4 - r, x * S4 + r, y * S4 + r], fill=255)
    return img


def draw_sun():
    img, d = _canvas()
    c = S4 / 2
    d.ellipse([c - 0.2 * S4, c - 0.2 * S4, c + 0.2 * S4, c + 0.2 * S4], outline=255, width=int(S4 * 0.016))
    d.ellipse([c - 0.07 * S4, c - 0.07 * S4, c + 0.07 * S4, c + 0.07 * S4], fill=255)
    for k in range(24):
        a = 2 * math.pi * k / 24
        r0, r1 = 0.25 * S4, (0.46 if k % 2 == 0 else 0.36) * S4
        d.line([(c + r0 * math.cos(a), c + r0 * math.sin(a)), (c + r1 * math.cos(a), c + r1 * math.sin(a))],
               fill=255, width=int(S4 * 0.012))
    return img


# Bracelets : image 4:1 qui se répète sans raccord autour du membre (largeur = un motif).
BAND_H = S4 // 4


def band_lines():
    img, d = _canvas(BAND_H)
    for y, w in ((0.18, 0.10), (0.42, 0.05), (0.58, 0.05), (0.82, 0.10)):
        d.rectangle([0, (y - w / 2) * BAND_H, S4, (y + w / 2) * BAND_H], fill=255)
    return img


def band_dots():
    img, d = _canvas(BAND_H)
    for y in (0.12, 0.88):
        d.rectangle([0, (y - 0.04) * BAND_H, S4, (y + 0.04) * BAND_H], fill=255)
    for k in range(8):
        x = (k + 0.5) * S4 / 8
        r = BAND_H * 0.13
        d.ellipse([x - r, BAND_H / 2 - r, x + r, BAND_H / 2 + r], fill=255)
    return img


def band_zigzag():
    img, d = _canvas(BAND_H)
    for y in (0.10, 0.90):
        d.rectangle([0, (y - 0.04) * BAND_H, S4, (y + 0.04) * BAND_H], fill=255)
    pts = [(k * S4 / 8, (0.25 if k % 2 == 0 else 0.75) * BAND_H) for k in range(9)]
    d.line(pts, fill=255, width=int(BAND_H * 0.08), joint="curve")
    return img


def band_waves():
    img, d = _canvas(BAND_H)
    for phase, y in ((0.0, 0.35), (math.pi, 0.65)):
        pts = [(x, (y + 0.13 * math.sin(2 * math.pi * 3 * x / S4 + phase)) * BAND_H) for x in range(0, S4 + 1, 8)]
        d.line(pts, fill=255, width=int(BAND_H * 0.07), joint="curve")
    return img


def band_triangles():
    img, d = _canvas(BAND_H)
    d.rectangle([0, 0.06 * BAND_H, S4, 0.16 * BAND_H], fill=255)
    for k in range(8):
        x0 = k * S4 / 8
        d.polygon([(x0 + S4 * 0.008, 0.24 * BAND_H), (x0 + S4 / 8 - S4 * 0.008, 0.24 * BAND_H),
                   (x0 + S4 / 16, 0.92 * BAND_H)], fill=255)
    return img


def band_diamonds():
    img, d = _canvas(BAND_H)
    for y in (0.08, 0.92):
        d.rectangle([0, (y - 0.035) * BAND_H, S4, (y + 0.035) * BAND_H], fill=255)
    for k in range(6):
        cx = (k + 0.5) * S4 / 6
        w = S4 / 12 * 0.8
        outer = [(cx, 0.2 * BAND_H), (cx + w, 0.5 * BAND_H), (cx, 0.8 * BAND_H), (cx - w, 0.5 * BAND_H)]
        d.polygon(outer, fill=255)
        inner = [(cx, 0.36 * BAND_H), (cx + w * 0.45, 0.5 * BAND_H), (cx, 0.64 * BAND_H), (cx - w * 0.45, 0.5 * BAND_H)]
        d.polygon(inner, fill=0)
    return img


# ================================================================================================ motifs


def finish_design(ink: Image.Image, wrap: bool) -> Image.Image:
    """Recadre, réduit et adoucit (encre cicatrisée)."""
    if wrap:
        out = ink.resize((DESIGN_PX, DESIGN_PX // 4), Image.LANCZOS)
    else:
        box = ink.getbbox()
        ink = ink.crop(box)
        side = int(max(ink.size) * 1.08)
        square = Image.new("L", (side, side), 0)
        square.paste(ink, ((side - ink.size[0]) // 2, (side - ink.size[1]) // 2))
        out = square.resize((DESIGN_PX, DESIGN_PX), Image.LANCZOS)
    return out.filter(ImageFilter.GaussianBlur(0.6))


def thumbnail(design: Image.Image, wrap: bool) -> Image.Image:
    if wrap:  # bracelet : deux motifs côte à côte, centrés
        tile = design.resize((THUMB_PX // 2, THUMB_PX // 8), Image.LANCZOS)
        alpha = Image.new("L", (THUMB_PX, THUMB_PX), 0)
        for k in range(2):
            alpha.paste(tile, (k * THUMB_PX // 2, THUMB_PX // 2 - THUMB_PX // 16))
    else:
        alpha = design.resize((int(THUMB_PX * 0.86),) * 2, Image.LANCZOS)
        pad = Image.new("L", (THUMB_PX, THUMB_PX), 0)
        pad.paste(alpha, ((THUMB_PX - alpha.size[0]) // 2,) * 2)
        alpha = pad
    rgba = Image.new("RGBA", (THUMB_PX, THUMB_PX), THUMB_INK + (0,))
    rgba.putalpha(alpha)
    return rgba


def build_designs():
    designs = []
    (OUT / "designs").mkdir(parents=True, exist_ok=True)
    (OUT / "thumbs").mkdir(parents=True, exist_ok=True)
    for design_id, source, size in ICONS:
        ink = render_icon(fetch_icon(source))
        designs.append((design_id, size, False, source))
        final = finish_design(ink, False)
        final.save(OUT / "designs" / f"{design_id}.png", optimize=True)
        thumbnail(final, False).save(OUT / "thumbs" / f"{design_id}.png", optimize=True)
    for design_id, func, size, wrap in GEOMETRIC:
        final = finish_design(globals()[func](), wrap)
        designs.append((design_id, size, wrap, None))
        final.save(OUT / "designs" / f"{design_id}.png", optimize=True)
        thumbnail(final, wrap).save(OUT / "thumbs" / f"{design_id}.png", optimize=True)
    print(f"[tatouages] {len(designs)} motifs")
    return designs


# ================================================================================================ catalogue


def write_catalog(zone_info, designs):
    lines = [
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Tatouages du créateur de personnage. Généré par tools/cas/build_tattoos.py : relancer l'outil plutôt",
        "     que de modifier ce fichier (les cartes des zones en dépendent).",
        "     ages : tranches d'âge qui peuvent en porter ; max_per_sim : nombre maximum par personnage ;",
        "     random_chance : part des personnages tirés au hasard (habitants) qui en portent un. -->",
        '<Tattoos ages="teen young_adult adult elder" max_per_sim="12" random_chance="0.12">',
    ]
    for ink_id, color in INKS:
        lines.append(f'  <Ink id="{ink_id}" color="{color}" />')
    for zone in ZONES:
        entry = zone_info[zone["id"]]
        height = sum(entry["height"]) / len(entry["height"])
        lines.append(f'  <Zone id="{zone["id"]}" kind="{zone["kind"]}" map="cas/tattoos/zones/{{sex}}/{zone["id"]}.atz"'
                     f' view="{zone["view"]}" height="{height:.3f}" size="{zone["size"]:.1f}" />')
    for design_id, size, wrap, source in designs:
        attrs = f' wrap="1"' if wrap else ""
        lines.append(f'  <Design id="{design_id}" image="cas/tattoos/designs/{design_id}.png"'
                     f' thumb="cas/tattoos/thumbs/{design_id}.png" size="{size:.1f}"{attrs} />')
    lines.append("</Tattoos>")
    TUNING.write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_credits(designs):
    begin, end = "<!-- tatouages:début -->", "<!-- tatouages:fin -->"
    rows = [begin, "## Motifs de tatouage — game-icons.net", "",
            "Source : https://game-icons.net (dépôt https://github.com/game-icons/icons).",
            "Licence : CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/). Icônes redimensionnées et adoucies",
            "pour servir de motifs de tatouage. Les motifs géométriques (bracelets, mandala, constellation, soleil) sont",
            "dessinés par AfriLife (`tools/cas/build_tattoos.py`).", "",
            "| Motif | Icône | Auteur |", "|---|---|---|"]
    authors = {"lorc": "Lorc (https://lorcblog.blogspot.com)", "delapouite": "Delapouite (https://delapouite.com)"}
    for design_id, _size, _wrap, source in designs:
        if source:
            author, name = source.split("/")
            rows.append(f"| {design_id} | {name} | {authors.get(author, author)} |")
    rows.append(end)
    block = "\n".join(rows)
    text = CREDITS.read_text(encoding="utf-8")
    if begin in text:
        text = text[:text.index(begin)] + block + text[text.index(end) + len(end):]
    else:
        text = text.rstrip() + "\n\n" + block + "\n"
    CREDITS.write_text(text, encoding="utf-8")


def main():
    designs = build_designs()
    zone_info = build_zones()
    write_catalog(zone_info, designs)
    write_credits(designs)
    print("[tatouages] terminé :", TUNING.relative_to(ROOT))


if __name__ == "__main__":
    sys.exit(main())
