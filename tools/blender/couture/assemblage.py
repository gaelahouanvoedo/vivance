"""Assemblage : pièces de patron maillées, posées autour du corps, coutures.

  - Maillage : contour rééchantillonné (pas ~1,5 cm), points intérieurs en quinconce, triangulation contrainte.
    Les bords d'une même couture reçoivent le même nombre de points (répartis sur chaque bord au prorata de sa longueur)
    : la couture relie les points de même rang.
  - Deux formes : « Basis » = pièces posées autour du corps (départ de la simulation), « repos » = patron à plat
    (longueurs naturelles du tissu : Cloth > Forme > clé de repos). Coordonnées de texture = patron (droit fil).
  - Pose : tronc enroulé sur une ellipse (tour = tour du patron), au plus près du corps au-dessus des aisselles ;
    manches enroulées autour du bras (axe épaule -> poignet), dessous de bras en bas.
  - Coutures : arêtes isolées entre points appariés = ressorts de couture de Blender (ils se resserrent jusqu'à joindre
    les bords).
"""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Vector, geometry
from mathutils.bvhtree import BVHTree

from . import patrons

STEP = 0.015   # pas du maillage (m)


def resample(poly, count):
    """count segments égaux le long de la polyligne (count + 1 points)."""
    cum = [0.0]
    for a, b in zip(poly, poly[1:]):
        cum.append(cum[-1] + math.dist(a, b))
    total = cum[-1]
    out = []
    j = 0
    for k in range(count + 1):
        t = total * k / count
        while j < len(poly) - 2 and cum[j + 1] < t:
            j += 1
        seg = cum[j + 1] - cum[j]
        f = 0.0 if seg <= 0 else (t - cum[j]) / seg
        a, b = poly[j], poly[j + 1]
        out.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f))
    return out


def edge_counts(pieces, seams):
    """Nombre de segments de chaque bord : les deux côtés d'une couture en ont autant au total."""
    counts = {}
    for chain_a, chain_b in seams:
        lens = lambda chain: [patrons.length(_piece(pieces, p).edge(e)) for p, e, _i in chain]
        la, lb = lens(chain_a), lens(chain_b)
        total = max(2, round(max(sum(la), sum(lb)) / STEP))
        for chain, ls in ((chain_a, la), (chain_b, lb)):
            alloc = [max(1, round(total * l / sum(ls))) for l in ls]
            alloc[-1] = total - sum(alloc[:-1])
            for (p, e, _i), n in zip(chain, alloc):
                counts[(p, e)] = n
    for piece in pieces:
        for name, poly in piece.edges:
            counts.setdefault((piece.name, name), max(1, round(patrons.length(poly) / STEP)))
    return counts


def _piece(pieces, name):
    return next(p for p in pieces if p.name == name)


def inside(poly, x, y):
    c = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / ((y2 - y1) or 1e-12) + x1:
            c = not c
    return c


def mesh_piece(piece, counts):
    """Maillage 2D d'une pièce : points du contour (rangs gardés par bord), points intérieurs, triangles."""
    boundary, edge_index = [], {}
    for name, poly in piece.edges:
        pts = resample(poly, counts[(piece.name, name)])
        start = len(boundary)
        boundary += pts[:-1]
        edge_index[name] = [start + k for k in range(len(pts))]
    n = len(boundary)
    for name in edge_index:   # le dernier point d'un bord est le premier du suivant
        edge_index[name] = [i % n for i in edge_index[name]]
    xs = [p[0] for p in boundary]
    ys = [p[1] for p in boundary]
    interior = []
    row = 0
    y = min(ys) + STEP * 0.5
    while y < max(ys):
        x = min(xs) + (STEP * 0.5 if row % 2 else 0.0)
        while x < max(xs):
            if inside(boundary, x, y) and min(math.dist((x, y), b) for b in boundary) > STEP * 0.55:
                interior.append((x, y))
            x += STEP
        y += STEP * 0.866
        row += 1
    coords = [Vector(p) for p in boundary + interior]
    verts, _e, faces, orig, _oe, _of = geometry.delaunay_2d_cdt(coords, [], [list(range(n))], 1, 1e-9, True)
    # Indices de sortie -> indices d'entrée (les points du contour restent les mêmes).
    remap = {}
    for out_index, sources in enumerate(orig):
        for s in sources:
            remap[s] = out_index
    edge_index = {k: [remap[i] for i in v] for k, v in edge_index.items()}
    return [(v.x, v.y) for v in verts], faces, edge_index


# ------------------------------------------------------------------------------------------- pose autour du corps

class Wrapper:
    """Enroulement du tronc : ellipse (centre et rapport largeur / profondeur de la poitrine) dont le tour vaut celui du
    patron ; au-dessus des aisselles, la pièce se rapproche du corps (rayon pris au corps + jeu)."""

    def __init__(self, marks, m, girth, body_bvh):
        chest = marks["chest"]
        self.cx, self.cy = float(chest["center"][0]), float(chest["center"][1])
        ratio = chest["depth"] / chest["width"]
        a = girth / (math.pi * (1 + ratio) * 1.02)   # demi-largeur dont le tour d'ellipse ~ girth (Ramanujan approché)
        for _ in range(30):
            b = a * ratio
            h = ((a - b) / (a + b)) ** 2
            per = math.pi * (a + b) * (1 + 3 * h / (10 + math.sqrt(4 - 3 * h)))
            a *= girth / per
        self.a, self.b = a, a * ratio
        thetas = np.linspace(-math.pi, math.pi, 2001)
        px, py = self.a * np.sin(thetas), -self.b * np.cos(thetas)
        seg = np.hypot(np.diff(px), np.diff(py))
        self.arc = np.concatenate([[0.0], np.cumsum(seg)]) - np.sum(seg) / 2   # 0 devant (theta = 0)
        self.thetas = thetas
        self.per = float(np.sum(seg))
        self.armpit, self.neck_z = m["armpit_z"], m["neck_z"]
        self.bvh = body_bvh
        self.gap = 0.012 * m["scale"]

    def point(self, s, z):
        s = (s + self.per / 2) % self.per - self.per / 2
        th = float(np.interp(s, self.arc, self.thetas))
        d = Vector((math.sin(th), -math.cos(th), 0.0))
        p = Vector((self.cx + self.a * math.sin(th), self.cy - self.b * math.cos(th), z))
        if z > self.armpit:   # épaules : au plus près du corps (rayon pris au corps, jamais plus loin que l'ellipse)
            origin = Vector((self.cx, self.cy, z))
            hit = self.bvh.ray_cast(origin + d * 0.6, -d, 0.6)[0]
            if hit is not None:
                r_body = (hit - origin).length + self.gap
                r_ell = (p - origin).length
                t = min(1.0, (z - self.armpit) / max(1e-3, self.neck_z - self.armpit))
                p = origin + d * (r_ell + (min(r_body, r_ell) - r_ell) * t)
        return p


def place(pieces, meshes, m, marks, body_bvh):
    """Position 3D de chaque point de chaque pièce (dict nom -> liste de Vector)."""
    chest_girth = 4 * max(x for x, _y in _piece(pieces, "devant").outline())
    wrap = Wrapper(marks, m, chest_girth, body_bvh)
    y_top = max(y for x, y in _piece(pieces, "devant").outline())
    z_top = m["neck_z"] + 0.012 * m["scale"]
    out = {}
    for piece in pieces:
        pts2d = meshes[piece.name][0]
        if piece.name in ("devant", "dos"):
            offset = 0.0 if piece.name == "devant" else wrap.per / 2
            out[piece.name] = [wrap.point(offset + x, z_top - (y_top - y)) for x, y in pts2d]
            continue
        # Manche : autour du bras du côté du monde +x (manche_d) ou -x (manche_g).
        # Manche gauche : patron retourné, posée en miroir exact de la droite (calcul côté +x, puis x -> -x).
        side = 1.0 if piece.name.endswith("_d") else -1.0
        shoulder = marks["shoulder_l"].copy()
        wrist = marks["wrist_l"].copy()
        axis = (shoulder - wrist).normalized()
        # Tube centré sur la ligne épaule -> poignet (le bras est dedans) ; tête de manche un peu au-dessus de
        # l'articulation de l'épaule.
        top = shoulder + axis * 0.035 * m["scale"]
        up = Vector((0.0, 0.0, 1.0))
        up = (up - axis * up.dot(axis)).normalized()
        front = Vector((0.0, -1.0, 0.0))
        front = (front - axis * front.dot(axis) - up * front.dot(up)).normalized()
        ys = [y for _x, y in pts2d]
        y_max = max(ys)
        under = min(piece.edge("tete_av"), key=lambda q: q[1])   # dessous de bras, côté avant
        y_under, w_under = under[1], 2 * abs(under[0])
        widths = {}
        pts = []
        outline = piece.outline()
        for x, y in pts2d:
            xr = x * side   # coordonnée sur le patron de la manche droite
            # Largeur de la manche à cette hauteur (pour l'angle) : tour du patron à y.
            key = round(y, 3)
            if key not in widths:
                xs = []
                for (x1, y1), (x2, y2) in zip(outline, outline[1:] + outline[:1]):
                    if (y1 - y) * (y2 - y) <= 0 and y1 != y2:
                        xs.append(x1 + (x2 - x1) * (y - y1) / (y2 - y1))
                widths[key] = max(xs) - min(xs) if len(xs) >= 2 else 0.1
            w = max(widths[key], 0.05)
            # Tête de manche (au-dessus du dessous de bras) : prolongement du tube du biceps (même rayon) ; son bord
            # fait une boucle inclinée autour de la racine du bras (sinon le haut s'écraserait sur l'axe du bras).
            if y > y_under:
                w = w_under
            phi = xr / w * 2 * math.pi
            r = w / (2 * math.pi) + 0.004 * m["scale"]
            # Longueur vraie : la tête de manche au haut de l'épaule, la manche descend le long du bras de toute sa
            # longueur de patron (une manche posée plus courte que son patron serait comprimée et froisserait).
            along = top - axis * (y_max - y)
            p = along + (up * math.cos(phi) + front * math.sin(phi)) * r
            pts.append(Vector((p.x * side, p.y, p.z)))
        out[piece.name] = pts
    return out


def seam_pairs(seams, meshes):
    """Pour chaque couture : liste de ((pièce, indice), (pièce, indice)) des points cousus ensemble (même rang)."""
    out = []
    for chain_a, chain_b in seams:
        def ids(chain):
            seq = []
            for p, e, inverse in chain:
                idx = meshes[p][2][e]
                idx = idx[::-1] if inverse else idx
                seq += [(p, i) for i in (idx if not seq else idx[1:])]
            return seq
        out.append((chain_a, list(zip(ids(chain_a), ids(chain_b)))))
    return out


def join_seams(pieces, seams, meshes, placed, iterations=500):
    """Départ coutures jointes (comme un vêtement déjà monté) : les deux bords d'une couture partent au même endroit
    (la tête de manche, posée autour de la racine du bras, fixe l'emmanchure ; ailleurs, à mi-chemin) ; le reste de
    chaque pièce suit par interpolation harmonique du déplacement sur son maillage (les bords libres glissent)."""
    targets = {p.name: {} for p in pieces}
    for chain_a, pairs in seam_pairs(seams, meshes):
        sleeve_cap = any(e.startswith("tete_") for _p, e, _i in chain_a)
        for (pa, ia), (pb, ib) in pairs:
            a, b = placed[pa][ia], placed[pb][ib]
            t = a.copy() if sleeve_cap else (a + b) * 0.5
            targets[pa][ia] = t
            targets[pb][ib] = t
    for piece in pieces:
        fixed = targets[piece.name]
        if not fixed:
            continue
        pts = placed[piece.name]
        n = len(pts)
        _pts2d, faces, _edges = meshes[piece.name]
        edges = set()
        for f in faces:
            for k in range(len(f)):
                a, b = f[k], f[(k + 1) % len(f)]
                edges.add((min(a, b), max(a, b)))
        e = np.array(sorted(edges))
        disp = np.zeros((n, 3))
        mask = np.zeros(n, bool)
        for i, t in fixed.items():
            disp[i] = (t - pts[i])[:]
            mask[i] = True
        deg = np.zeros(n)
        np.add.at(deg, e[:, 0], 1)
        np.add.at(deg, e[:, 1], 1)
        for _ in range(iterations):
            acc = np.zeros((n, 3))
            np.add.at(acc, e[:, 0], disp[e[:, 1]])
            np.add.at(acc, e[:, 1], disp[e[:, 0]])
            new = acc / np.maximum(deg, 1)[:, None]
            disp = np.where(mask[:, None], disp, new)
        placed[piece.name] = [p + Vector(d) for p, d in zip(pts, disp)]


def build(pieces, seams, m, marks, body, name="vetement"):
    """Objet Blender : toutes les pièces (forme « Basis » posée, clé « repos » à plat), coutures en arêtes isolées."""
    counts = edge_counts(pieces, seams)
    meshes = {p.name: mesh_piece(p, counts) for p in pieces}
    body_bvh = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())
    placed = place(pieces, meshes, m, marks, body_bvh)
    join_seams(pieces, seams, meshes, placed)
    # Aucun point dans le corps au départ : repoussé au-dessus de la peau (la collision ne rattrape pas un départ dedans).
    gap = 0.006 * m["scale"]
    for pts in placed.values():
        for k, p in enumerate(pts):
            loc, normal, _i, _d = body_bvh.find_nearest(p)
            if loc is not None and (p - loc).dot(normal) < gap:
                pts[k] = loc + normal * gap
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    index = {}
    flat_offset = 0.0
    flat = {}
    for piece in pieces:
        pts2d, faces, edge_index = meshes[piece.name]
        verts = [bm.verts.new(p) for p in placed[piece.name]]
        index[piece.name] = (verts, edge_index)
        xs = [x for x, _y in pts2d]
        for v, (x, y) in zip(verts, pts2d):
            flat[v] = Vector((flat_offset + x - min(xs), 0.0, y))   # patrons côte à côte, à plat
        flat_offset += max(xs) - min(xs) + 0.1
        for f in faces:
            try:
                face = bm.faces.new([verts[i] for i in f])
            except ValueError:
                continue
            face.smooth = True
            for lp, i in zip(face.loops, f):
                lp[uv].uv = (pts2d[i][0] + 0.5, pts2d[i][1])   # UV = patron (m), droit fil vertical
        # Endroit du tissu vers l'extérieur du corps : on retourne la pièce si ses faces regardent vers l'intérieur.
        bm.normal_update()
    sewing = 0
    seam_layer = bm.edges.layers.int.new("couture")
    for seam_id, (chain_a, chain_b) in enumerate(seams):
        def points(chain):
            out = []
            for p, e, inverse in chain:
                verts, edge_index = index[p]
                ids = edge_index[e][::-1] if inverse else edge_index[e]
                seq = [verts[i] for i in ids]
                out += seq if not out else seq[1:]
            return out
        pa, pb = points(chain_a), points(chain_b)
        for va, vb in zip(pa, pb):
            if va is not vb:
                try:
                    e = bm.edges.new((va, vb))
                    e[seam_layer] = seam_id + 1
                    sewing += 1
                except ValueError:
                    pass
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    # Clé de repos : le patron à plat.
    obj.shape_key_add(name="Basis")
    rest = obj.shape_key_add(name="repos")
    rest.value = 0.0   # n'apparaît pas ; Cloth la lit comme longueurs de repos (rest_shape_key)
    order = list(flat.values())
    for k, co in enumerate(order):
        rest.data[k].co = co
    return obj, sewing
