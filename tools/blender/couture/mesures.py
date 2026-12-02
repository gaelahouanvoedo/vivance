"""Mensurations d'un corps (au repos, pose en A, mètres), prises comme un tailleur.

Un tour (poitrine, taille, hanches, cou, bras, poignet) = coupe du corps par un plan, puis périmètre de l'enveloppe
convexe de la coupe : c'est ce que mesure un mètre ruban tendu (il passe par-dessus les creux). Les longueurs suivent
les os (épaule -> coude -> poignet). Les hauteurs de référence viennent des os du squelette commun.
"""
import math

import numpy as np
from mathutils import Vector


# ------------------------------------------------------------------------------------------- outils

def _bone(rig, *keys):
    for b in rig.data.bones:
        n = b.name.lower()
        if all(k in n for k in keys):
            return rig.matrix_world @ b.head_local
    raise KeyError(f"os introuvable : {keys}")


def _hull(points):
    """Enveloppe convexe 2D (chaîne monotone), sens trigonométrique."""
    pts = sorted(set(map(tuple, np.round(points, 6))))
    if len(pts) < 3:
        return np.array(pts)

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return np.array(lower[:-1] + upper[:-1])


def _perimeter(poly):
    return float(np.sum(np.linalg.norm(np.roll(poly, -1, axis=0) - poly, axis=1)))


class Body:
    """Triangles du corps (repère du monde) pour les coupes."""

    def __init__(self, body):
        mesh = body.data
        mesh.calc_loop_triangles()
        self.co = np.array([(body.matrix_world @ v.co)[:] for v in mesh.vertices])
        self.tris = np.array([t.vertices[:] for t in mesh.loop_triangles])
        self.top = float(self.co[:, 2].max())
        self.bottom = float(self.co[:, 2].min())

    def loops(self, origin, normal):
        """Coupe par le plan : boucles séparées (une par morceau du corps coupé : tronc, bras…). Deux segments de
        coupe se relient s'ils passent par la même arête du maillage."""
        n = np.array(normal, float)
        n /= np.linalg.norm(n)
        o = np.array(origin, float)
        d = (self.co - o) @ n
        dt = d[self.tris]
        crossing = (np.sign(dt[:, 0]) != np.sign(dt[:, 1])) | (np.sign(dt[:, 1]) != np.sign(dt[:, 2]))
        parent = {}

        def find(x):
            while parent.setdefault(x, x) != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x
        points = {}
        for tri in self.tris[crossing]:
            keys = []
            for i, j in ((tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0])):
                if np.sign(d[i]) != np.sign(d[j]):
                    key = (min(i, j), max(i, j))
                    if key not in points:
                        t = d[i] / (d[i] - d[j])
                        points[key] = self.co[i] + (self.co[j] - self.co[i]) * t
                    keys.append(key)
            for k in keys[1:]:
                parent[find(keys[0])] = find(k)
        groups = {}
        for key, p in points.items():
            groups.setdefault(find(key), []).append(p)
        return [np.array(g) for g in groups.values() if len(g) >= 6], o, n

    def section(self, origin, normal, near):
        """Tour de la boucle la plus proche de near : enveloppe convexe dans le plan (mètre ruban), repère (u, v)."""
        loops, o, n = self.loops(origin, normal)
        if not loops:
            return None
        near = np.array(near, float)
        pts = min(loops, key=lambda g: np.linalg.norm(g.mean(axis=0) - near))
        u = np.cross(n, [0.0, 0.0, 1.0]) if abs(n[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
        u /= np.linalg.norm(u)
        v = np.cross(n, u)
        rel = pts - o
        flat = np.stack([rel @ u, rel @ v], axis=1)
        hull = _hull(flat)
        return {"hull": hull, "girth": _perimeter(hull), "origin": o, "u": u, "v": v,
                "center": o + u * hull[:, 0].mean() + v * hull[:, 1].mean(),
                "width": float(np.ptp(hull[:, 0])), "depth": float(np.ptp(hull[:, 1]))}

    def torso(self, z, _half_width=None):
        """Tour du tronc à la hauteur z (la boucle du milieu : les bras sont des boucles à part)."""
        return self.section((0.0, 0.0, z), (0.0, 0.0, 1.0), (0.0, 0.0, z))


# ------------------------------------------------------------------------------------------- mensurations

def measure(body, rig):
    """Mensurations et repères du corps. Longueurs en mètres ; centres et coupes pour poser les pièces."""
    B = Body(body)
    neck = _bone(rig, "neck")
    pelvis = _bone(rig, "pelvis")
    spine2 = _bone(rig, "spine_02")
    shoulder = _bone(rig, "upperarm", "_l")
    elbow = _bone(rig, "lowerarm", "_l")
    wrist = _bone(rig, "hand", "_l")
    thigh = _bone(rig, "thigh", "_l")
    scale = (neck.z - pelvis.z) / 0.554   # 1 sur l'adulte de référence
    inner = shoulder.x * 1.8              # zone de la coupe ; le tronc est ensuite séparé des bras (split_arms)

    def scan(z0, z1, pick, steps=24, half=inner):
        best = None
        for k in range(steps + 1):
            z = z0 + (z1 - z0) * k / steps
            s = B.torso(z, half)
            if s and (best is None or pick(s["girth"], best["girth"])):
                best = dict(s, z=z)
        return best

    armpit = shoulder.z - 0.085 * scale
    chest = scan(spine2.z, armpit, lambda a, b: a > b)
    waist = scan(pelvis.z + 0.04 * scale, spine2.z, lambda a, b: a < b)
    crotch = thigh.z - 0.07 * scale
    hips = scan(crotch + 0.03 * scale, pelvis.z, lambda a, b: a > b)
    # Cou : médiane de trois coupes rapprochées (une coupe peut toucher la mâchoire ou la clavicule).
    neck_cuts = [c for c in (B.torso(neck.z + k * scale) for k in (0.0, 0.01, 0.02)) if c]
    neck_cut = sorted(neck_cuts, key=lambda c: c["girth"])[len(neck_cuts) // 2] if neck_cuts else None
    # Bras : coupes perpendiculaires à l'os (biceps au milieu du bras, poignet juste avant la main).
    arm_axis = (elbow - shoulder).normalized()
    fore_axis = (wrist - elbow).normalized()
    mid = shoulder.lerp(elbow, 0.45)
    bicep = B.section(mid[:], arm_axis[:], mid[:])
    wrist_pt = wrist - fore_axis * 0.025 * scale
    wrist_cut = B.section(wrist_pt[:], fore_axis[:], wrist_pt[:])
    shoulder_point = Vector((shoulder.x + 0.035 * scale, shoulder.y, shoulder.z + 0.045 * scale))
    m = {
        "scale": scale,
        "height": B.top - B.bottom,
        "neck": neck_cut["girth"] if neck_cut else 0.38 * scale,
        "chest": chest["girth"], "waist": waist["girth"], "hips": hips["girth"],
        "chest_z": chest["z"], "waist_z": waist["z"], "hips_z": hips["z"], "crotch_z": crotch,
        "armpit_z": armpit, "neck_z": neck.z, "shoulder_z": shoulder_point.z,
        "shoulder_width": 2 * shoulder_point.x,
        "arm_length": (shoulder_point - elbow).length + (elbow - wrist).length + 0.01 * scale,
        "bicep": bicep["girth"] if bicep else 0.30 * scale,
        "wrist": wrist_cut["girth"] if wrist_cut else 0.17 * scale,
        "back_length": neck.z - waist["z"],
    }
    landmarks = {
        "neck": neck, "pelvis": pelvis, "shoulder_l": shoulder, "elbow_l": elbow, "wrist_l": wrist,
        "shoulder_point_l": shoulder_point, "chest": chest, "waist": waist, "hips": hips,
    }
    return m, landmarks


def describe(m):
    cm = lambda x: f"{x * 100:.1f} cm"
    return (f"taille {cm(m['height'])}, cou {cm(m['neck'])}, poitrine {cm(m['chest'])}, taille (tour) {cm(m['waist'])}, "
            f"hanches {cm(m['hips'])}, carrure {cm(m['shoulder_width'])}, bras {cm(m['arm_length'])}, "
            f"biceps {cm(m['bicep'])}, poignet {cm(m['wrist'])}, dos (cou -> taille) {cm(m['back_length'])}")
