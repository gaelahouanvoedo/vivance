"""Végétation de Life Afri : arbres ramifiés, palmiers, buissons, haies, herbes et fleurs, pour la ville, les lieux et
les maisons (une seule bibliothèque : tout le jeu a la même végétation).

Principe (celui des feuillages de jeu) :
  * bois en volume : tronc évasé au pied avec ses racines, branches qui se divisent (2 à 3 niveaux), écorce texturée ;
  * feuillage en « cartes » : petits plans portant une grappe de feuilles peinte (tools/art/paint_foliage.py ->
    assets/source/plantes/), découpés par la transparence de la texture. Leurs normales sont celles de la couronne
    entière (une sphère douce) : le moteur éclaire l'arbre comme un volume peint et non comme des plans en vrac ;
  * deux niveaux de détail : lod=1 (rues, jardins, lieux) et lod<1 (forêt lointaine : moins de branches, cartes
    plus grandes).

Repère : celui de Blender (X, Y au sol, Z en haut), en mètres ; `pos` = pied de la plante. Les constructeurs de
maillages (city/common.MeshBuilder, maisons/commun.Builder) reçoivent la géométrie par
`sink.surface(verts, faces, clé, uvs, normales, lisse)` ; la clé « plante:<nom> » désigne un matériau d'ici.
Les matériaux des feuillages sont nommés « PLANTE_… » : le moteur les reconnaît (pas d'inversion des normales sur
la face arrière, transparence préservée dans les mipmaps).
"""
import math
import os

import bpy
from mathutils import Matrix, Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TEX_DIR = os.path.join(ROOT, "assets", "source", "plantes")
UP = Vector((0.0, 0.0, 1.0))

# ------------------------------------------------------------------------------------------------ matériaux
TEXTURES = {"feuillage": (4, 2), "herbes": (4, 1), "palme": (1, 1), "ecorce": (1, 1), "stipe": (1, 1)}
# clé : (texture, case (colonne, ligne depuis le haut), teinte multipliée, ancrage de la carte)
# ancrage : "bottom" = la grappe part du bas de la carte (rameau), "center" = masse centrée (haie, filao)
MATERIALS = {
    "manguier": ("feuillage", (0, 0), "#FFFFFF", "bottom"),
    "manguier_b": ("feuillage", (0, 0), "#E2ECD6", "bottom"),
    "neem": ("feuillage", (1, 0), "#FFFFFF", "bottom"),
    "neem_b": ("feuillage", (1, 0), "#F2EED2", "bottom"),
    "filao": ("feuillage", (2, 0), "#FFFFFF", "center"),
    "flamboyant": ("feuillage", (3, 0), "#FFFFFF", "bottom"),
    "jacaranda": ("feuillage", (0, 1), "#FFFFFF", "bottom"),
    "haie": ("feuillage", (1, 1), "#FFFFFF", "center"),
    "haie_b": ("feuillage", (1, 1), "#E4EEDA", "center"),
    "thuya": ("feuillage", (1, 1), "#C8D8C4", "center"),
    "bougainvillier": ("feuillage", (2, 1), "#FFFFFF", "center"),
    "tropical": ("feuillage", (3, 1), "#FFFFFF", "bottom"),
    "tropical_b": ("feuillage", (3, 1), "#D8E8C8", "bottom"),
    "herbe": ("herbes", (0, 0), "#FFFFFF", "bottom"),
    "herbe_b": ("herbes", (0, 0), "#EEF2D8", "bottom"),
    "oyat": ("herbes", (1, 0), "#FFFFFF", "bottom"),
    "fleurs": ("herbes", (2, 0), "#FFFFFF", "bottom"),
    "gazon": ("herbes", (3, 0), "#FFFFFF", "bottom"),
    "palme": ("palme", (0, 0), "#FFFFFF", "bottom"),
    "palme_royale": ("palme", (0, 0), "#DCEFD0", "bottom"),
    "feuilles_mortes": ("feuillage", (0, 0), "#C9955A", "bottom"),   # manguier séché, au sol
    "feuilles_jaunies": ("feuillage", (1, 0), "#D9B566", "bottom"),  # neem jauni, au sol
    "ecorce": ("ecorce", (0, 0), "#FFFFFF", None),
    "ecorce_sombre": ("ecorce", (0, 0), "#B4A494", None),
    "ecorce_claire": ("ecorce", (0, 0), "#FFF2E6", None),
    "stipe": ("stipe", (0, 0), "#FFFFFF", None),
    "stipe_gris": ("stipe", (0, 0), "#D2D2D6", None),
}
PLAIN = {"coco": "#93703F", "coco_vert": "#8DAF5A", "manchon": "#86A85E", "haie_coeur": "#3F6B37",
         "bourgeon": "#B8C27A"}
_IMAGES = {}


def _linear(value):
    value = value.lstrip("#")
    srgb = [int(value[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def _image(name):
    if name not in _IMAGES:
        path = os.path.join(TEX_DIR, name + ".png")
        if not os.path.exists(path):
            raise FileNotFoundError(f"{path} : lancer d'abord python tools/art/paint_foliage.py")
        _IMAGES[name] = bpy.data.images.load(path, check_existing=True)
    return _IMAGES[name]


def material(key):
    """Matériau « PLANTE_<clé> » : texture (teintée par un nœud Multiplier, exporté en baseColorFactor) ou couleur
    unie (PLAIN). Les feuillages relient l'alpha de la texture : le moteur les découpe."""
    name = "PLANTE_" + key
    mat = bpy.data.materials.get(name)
    if mat is not None:
        return mat
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Roughness"].default_value = 0.92
    if key in PLAIN:
        bsdf.inputs["Base Color"].default_value = _linear(PLAIN[key])
        mat.diffuse_color = _linear(PLAIN[key])
        return mat
    texture, _cell, tint, anchor = MATERIALS[key]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = _image(texture)
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs["Factor"].default_value = 1.0
    nt.links.new(tex.outputs["Color"], mix.inputs[6])
    mix.inputs[7].default_value = _linear(tint)
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    mat.diffuse_color = _linear(tint)
    if anchor is not None:  # feuillage : transparence découpée
        nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
        for attr, value in (("surface_render_method", "DITHERED"), ("blend_method", "CLIP")):
            try:
                setattr(mat, attr, value)
            except (AttributeError, TypeError):
                pass
    return mat


def cell_uv(key):
    texture, (col, row), _tint, _anchor = MATERIALS[key]
    cols, rows = TEXTURES[texture]
    return col / cols, 1.0 - (row + 1) / rows, (col + 1) / cols, 1.0 - row / rows


# ------------------------------------------------------------------------------------------------ outils
def _perpendicular(v):
    other = Vector((1.0, 0.0, 0.0)) if abs(v.x) < 0.9 else Vector((0.0, 1.0, 0.0))
    return v.cross(other).normalized()


def _random_unit(rng):
    z = rng.uniform(-1.0, 1.0)
    a = rng.uniform(0.0, math.tau)
    r = math.sqrt(1.0 - z * z)
    return Vector((r * math.cos(a), r * math.sin(a), z))


def _rotate(v, axis, angle):
    return Matrix.Rotation(angle, 3, axis) @ v


class Crown:
    """Volume de la couronne (ellipsoïde) : donne aux cartes de feuillage une normale de volume arrondi."""

    def __init__(self, center, radii, lift=0.35):
        self.center, self.radii, self.lift = center, radii, lift

    def normal(self, p):
        d = p - self.center
        n = Vector((d.x / max(self.radii.x, 1e-3), d.y / max(self.radii.y, 1e-3), d.z / max(self.radii.z, 1e-3)))
        if n.length < 1e-4:
            n = UP.copy()
        n.normalize()
        n.z += self.lift  # un peu plus de lumière du ciel sur le dessus (feuillage moins sombre)
        return n.normalized()


def tube(sink, points, radii, sides, key, uv_length=1.0, uv_around=1.0):
    """Branche, tronc ou stipe : tube lisse le long de `points`, rayons `radii`, repère transporté (pas de torsion)."""
    n = len(points)
    if n < 2:
        return
    tangents = []
    for i in range(n):
        a = points[max(i - 1, 0)]
        b = points[min(i + 1, n - 1)]
        tangents.append((b - a).normalized())
    normal = _perpendicular(tangents[0])
    verts, normals, uvs, faces = [], [], [], []
    length = 0.0
    for i in range(n):
        if i:
            length += (points[i] - points[i - 1]).length
            rot = tangents[i - 1].rotation_difference(tangents[i])
            normal = (rot @ normal).normalized()
        binormal = tangents[i].cross(normal)
        for k in range(sides + 1):  # sommet de couture doublé : l'écorce se raccorde
            a = k / sides * math.tau
            radial = normal * math.cos(a) + binormal * math.sin(a)
            verts.append(points[i] + radial * radii[i])
            normals.append(radial)
            uvs.append((k / sides * uv_around, length / uv_length))
    ring = sides + 1
    face_uvs = []
    for i in range(n - 1):
        for k in range(sides):
            a, b = i * ring + k, i * ring + k + 1
            c, d = b + ring, a + ring
            faces.append((a, b, c, d))
            face_uvs.append((uvs[a], uvs[b], uvs[c], uvs[d]))
    sink.surface(verts, faces, "plante:" + key, face_uvs, normals, True)


def card(sink, base, up_axis, right_axis, width, height, key, crown, segments=1, bend=0.0):
    """Carte de feuillage : rectangle texturé (case `key` de l'atlas), ancré par le bas (grappe sur son rameau) ou par
    le centre selon le matériau ; bend courbe la carte vers l'arrière (grandes feuilles, palmes)."""
    u0, v0, u1, v1 = cell_uv(key)
    anchor = MATERIALS[key][3]
    facing = right_axis.cross(up_axis).normalized()
    verts, faces, face_uvs, normals = [], [], [], []
    rows = []
    for i in range(segments + 1):
        t = i / segments
        along = up_axis * height * (t if anchor == "bottom" else t - 0.5)
        center = base + along + facing * (bend * t * t * height)
        left, right = center - right_axis * width / 2, center + right_axis * width / 2
        verts += [left, right]
        rows.append(((u0, v0 + (v1 - v0) * t), (u1, v0 + (v1 - v0) * t)))
    for i in range(segments):
        a = 2 * i
        faces.append((a, a + 1, a + 3, a + 2))
        face_uvs.append((rows[i][0], rows[i][1], rows[i + 1][1], rows[i + 1][0]))
    normals = [crown.normal(v) for v in verts]
    sink.surface(verts, faces, "plante:" + key, face_uvs, normals, True)


def sphere(sink, center, radius, key, rings=5, segments=8, squash=1.0):
    """Petite sphère lisse de couleur unie (noix de coco, bourgeons)."""
    verts, normals, faces = [], [], []
    for i in range(rings + 1):
        phi = math.pi * i / rings
        for k in range(segments):
            a = math.tau * k / segments
            n = Vector((math.sin(phi) * math.cos(a), math.sin(phi) * math.sin(a), math.cos(phi)))
            verts.append(center + Vector((n.x * radius, n.y * radius, n.z * radius * squash)))
            normals.append(n)
    for i in range(rings):
        for k in range(segments):
            a, b = i * segments + k, i * segments + (k + 1) % segments
            if i == 0:                      # calotte du haut : triangles
                faces.append((a, a + segments, b + segments))
            elif i == rings - 1:            # calotte du bas
                faces.append((a, a + segments, b))
            else:
                faces.append((a, a + segments, b + segments, b))
    sink.surface(verts, faces, "plante:" + key, None, normals, True)


# ------------------------------------------------------------------------------------------------ arbres
# Espèces (dimensions en mètres) : hauteur, part du fût, rayon du tronc (fraction de la hauteur), branches
# maîtresses, angle d'ouverture, tendance vers le haut, niveaux de ramification, feuillage, taille des cartes.
SPECIES = {
    "manguier": dict(height=(6.5, 8.5), trunk=0.34, girth=0.032, main=5, spread=0.85, up=0.25, depth=2, children=(3, 3),
                     leaves=("manguier", "manguier_b"), card=1.25, cards=4, bark="ecorce_sombre", crown=(1.0, 0.8)),
    "neem": dict(height=(6.0, 8.0), trunk=0.4, girth=0.026, main=4, spread=0.7, up=0.35, depth=2, children=(3, 3),
                 leaves=("neem", "neem_b"), card=1.15, cards=4, bark="ecorce", crown=(0.85, 0.8)),
    "flamboyant": dict(height=(5.5, 7.0), trunk=0.42, girth=0.034, main=5, spread=1.15, up=-0.05, depth=2,
                       children=(3, 3), leaves=("flamboyant",), card=1.3, cards=4, bark="ecorce_claire", crown=(1.35, 0.5)),
    "jacaranda": dict(height=(5.5, 7.5), trunk=0.38, girth=0.028, main=4, spread=0.8, up=0.3, depth=2, children=(3, 3),
                      leaves=("jacaranda",), card=1.2, cards=4, bark="ecorce", crown=(1.0, 0.8)),
    "filao": dict(height=(9.0, 12.0), trunk=0.25, girth=0.02, main=9, spread=1.2, up=0.15, depth=1, children=(3,),
                  leaves=("filao",), card=1.15, cards=2, bark="ecorce_sombre", crown=(0.45, 1.0), tiers=True),
    "jeune": dict(height=(3.0, 3.6), trunk=0.45, girth=0.016, main=4, spread=0.6, up=0.45, depth=1, children=(3,),
                  leaves=("neem",), card=0.75, cards=3, bark="ecorce_claire", crown=(0.7, 0.8)),
    "rue": dict(height=(4.6, 5.6), trunk=0.42, girth=0.028, main=4, spread=0.75, up=0.3, depth=2, children=(3, 2),
                leaves=("neem", "manguier"), card=1.05, cards=4, bark="ecorce", crown=(0.85, 0.75)),
}


def tree(sink, pos, rng, species="manguier", height=None, lod=1.0):
    """Arbre ramifié : fût évasé et racines, branches maîtresses, rameaux, grappes de feuilles au bout des rameaux."""
    sp = SPECIES[species]
    H = height if height is not None else rng.uniform(*sp["height"])
    near = lod >= 0.75
    sides = 10 if near else 5
    r0 = H * sp["girth"]
    lean = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0.0)) * 0.06
    trunk_h = H * sp["trunk"]
    # Fût : légère sinuosité, évasement au pied.
    pts, radii = [], []
    steps = 5 if near else 3
    for i in range(steps + 1):
        t = i / steps
        wobble = Vector((math.sin(t * 5 + rng.random()), math.cos(t * 4 + rng.random()), 0.0)) * 0.04 * H * t
        pts.append(pos + UP * (trunk_h * t) + lean * H * t + wobble * 0.3)
        radii.append(r0 * (1.0 + 0.55 * max(0.0, 1 - t * 4) ** 2) * (1 - 0.25 * t))
    tube(sink, pts, radii, sides, sp["bark"], uv_length=1.2)
    if near:  # racines apparentes
        for k in range(4):
            a = k * math.tau / 4 + rng.uniform(-0.4, 0.4)
            d = Vector((math.cos(a), math.sin(a), 0.0))
            root = [pos + UP * r0 * 1.2, pos + d * r0 * 2.0 + UP * r0 * 0.3, pos + d * r0 * 3.4 - UP * 0.05]
            tube(sink, root, [r0 * 0.55, r0 * 0.35, r0 * 0.08], 5, sp["bark"], uv_length=1.2)

    anchors = []   # (point, direction) où poussent les grappes de feuilles
    top = pts[-1]
    crown_len = H - trunk_h
    depth = sp["depth"] if near else 1

    def grow(start, direction, length, radius, level):
        segs = 3 if near else 2
        start = start - direction * radius * 1.5  # départ noyé dans la branche mère : jonction sans marche
        path, rads = [start], [radius]
        d = direction.copy()
        for i in range(segs):
            d = (d + UP * sp["up"] * 0.35 + _random_unit(rng) * 0.22).normalized()
            if sp["up"] < 0:  # couronne en parasol : les branches s'étalent à l'horizontale
                d.z = min(d.z, 0.35)
                d.normalize()
            path.append(path[-1] + d * (length / segs))
            rads.append(radius * (1 - 0.7 * (i + 1) / segs))
        tube(sink, path, rads, max(4, sides - 2 * (level + 1)), sp["bark"], uv_length=1.2)
        if level < depth - 1:
            count = sp["children"][level]
            for c in range(count):
                t = 0.45 + 0.55 * (c + 1) / count
                i = min(segs - 1, int(t * segs))
                p = path[i].lerp(path[i + 1], t * segs - i)
                axis = _perpendicular(d)
                axis = _rotate(axis, d, rng.uniform(0, math.tau))
                cd = _rotate(d, axis, rng.uniform(0.45, 0.85)).normalized()
                grow(p, cd, length * rng.uniform(0.5, 0.65), rads[i] * 0.6, level + 1)
        else:
            for i in range(1, segs + 1):
                anchors.append((path[i], d))
            if near:
                anchors.append((path[-1].lerp(path[-2], 0.5), d))
                anchors.append((path[-2].lerp(path[-3], 0.5), d))
        if level == 0 and near:  # feuilles aussi sur la moitié extérieure des branches maîtresses
            anchors.append((path[-1], d))

    if sp.get("tiers"):  # filao : branches courtes étagées tout le long d'un tronc élancé
        tube(sink, [top, top + UP * crown_len * 0.95], [radii[-1], r0 * 0.15], sides, sp["bark"], uv_length=1.2)
        count = sp["main"] if near else 6
        for k in range(count):
            t = 0.1 + 0.85 * k / count
            p = top + UP * crown_len * t
            a = k * 2.39996 + rng.uniform(-0.3, 0.3)
            d = Vector((math.cos(a), math.sin(a), 0.25)).normalized()
            grow(p, d, H * 0.3 * (1.0 - 0.75 * t) + 0.4, r0 * 0.4 * (1 - t * 0.6), 0)
        anchors.append((top + UP * crown_len, UP))
    else:
        count = sp["main"] if near else max(3, sp["main"] - 1)
        for k in range(count):
            a = k * math.tau / count + rng.uniform(-0.35, 0.35)
            spread = sp["spread"] * rng.uniform(0.75, 1.1)
            d = Vector((math.sin(spread) * math.cos(a), math.sin(spread) * math.sin(a), math.cos(spread)))
            grow(top + UP * rng.uniform(0.0, 0.12) * crown_len, d, crown_len * rng.uniform(0.62, 0.8),
                 radii[-1] * 0.72, 0)
        grow(top, UP, crown_len * 0.55, radii[-1] * 0.6, 0)  # flèche centrale (couronne pleine)

    _foliage(sink, rng, anchors, sp, H, lod)
    if near:
        litter(sink, pos, rng, H * sp["crown"][0] * 0.45 + 0.8)


def litter(sink, pos, rng, radius, count=None):
    """Feuilles mortes au pied d'un arbre : petites grappes sèches posées à plat sur le sol, plus denses près du tronc."""
    count = count or int(6 + radius * 3)
    for _ in range(count):
        a = rng.uniform(0, math.tau)
        r = radius * math.sqrt(rng.random()) * 0.9
        p = pos + Vector((math.cos(a) * r, math.sin(a) * r, 0.012 + rng.random() * 0.004))
        heading = rng.uniform(0, math.tau)
        along = Vector((math.cos(heading), math.sin(heading), 0.0))
        across = Vector((-along.y, along.x, 0.0))
        s = rng.uniform(0.35, 0.6)
        card(sink, p, along, across, s, s, rng.choice(("feuilles_mortes", "feuilles_jaunies")), _SKY)


def _foliage(sink, rng, anchors, sp, H, lod):
    """Grappes de feuilles : cartes au bout des rameaux, orientées vers l'extérieur, normales de la couronne."""
    if not anchors:
        return
    lo = Vector((min(p.x for p, _ in anchors), min(p.y for p, _ in anchors), min(p.z for p, _ in anchors)))
    hi = Vector((max(p.x for p, _ in anchors), max(p.y for p, _ in anchors), max(p.z for p, _ in anchors)))
    center = (lo + hi) / 2
    radii = (hi - lo) / 2 + Vector((0.6, 0.6, 0.5))
    crown = Crown(center - UP * radii.z * 0.15, radii)
    size = sp["card"] * (H / 7.0) ** 0.6
    per = sp["cards"] if lod >= 0.75 else 2
    scale = 1.25 if lod >= 0.75 else 1.9
    for p, d in anchors:
        out = p - center
        out = out.normalized() if out.length > 1e-3 else UP.copy()
        for _ in range(per):
            key = rng.choice(sp["leaves"])
            s = size * scale * rng.uniform(0.8, 1.2)
            if MATERIALS[key][3] == "center":  # filao : rameaux qui pendent sous la branche
                up_axis = (UP * 0.9 + _random_unit(rng) * 0.25).normalized()
                base = p + _random_unit(rng) * s * 0.2 - UP * s * 0.3
            else:
                up_axis = (d * 0.5 + out * 0.7 + UP * 0.3 + _random_unit(rng) * 0.45).normalized()
                base = p + _random_unit(rng) * s * 0.15 - up_axis * s * 0.15
            right = up_axis.cross(_random_unit(rng))
            if right.length < 1e-3:
                right = _perpendicular(up_axis)
            card(sink, base, up_axis, right.normalized(), s, s, key, crown)
    # cartes intérieures : la couronne ne paraît pas creuse vue au travers
    inner = max(3, len(anchors) // 3) if lod >= 0.75 else 3
    for _ in range(inner):
        q = crown.center + Vector((rng.uniform(-0.6, 0.6) * radii.x, rng.uniform(-0.6, 0.6) * radii.y,
                                   rng.uniform(-0.2, 0.5) * radii.z))
        up_axis = (UP + _random_unit(rng) * 0.6).normalized()
        right = _perpendicular(up_axis)
        card(sink, q - up_axis * size * 0.7, up_axis, _rotate(right, up_axis, rng.uniform(0, math.tau)), size * 1.7,
             size * 1.7, rng.choice(sp["leaves"]), crown)


# ------------------------------------------------------------------------------------------------ palmiers
def palm(sink, pos, rng, height=6.0, lean=None, kind="cocotier", lod=1.0):
    """Palmier : stipe annelé (courbé pour le cocotier, droit et lisse pour le palmier royal) et couronne de palmes
    arquées en V ; noix de coco sous la couronne du cocotier. lean : inclinaison horizontale (Vector) en fraction
    de la hauteur."""
    royal = kind == "royal"
    near = lod >= 0.75
    if lean is None:
        a = rng.uniform(0, math.tau)
        lean = Vector((math.cos(a), math.sin(a), 0.0)) * (0.0 if royal else rng.uniform(0.04, 0.16))
    steps = 9 if near else 5
    pts, radii = [], []
    r = 0.022 * height + (0.08 if royal else 0.06)
    for i in range(steps + 1):
        t = i / steps
        pts.append(pos + UP * height * t + lean * height * t * t)
        if royal:  # fût lisse, renflé vers le milieu
            radii.append(r * (1.25 - 0.25 * t + 0.12 * math.sin(math.pi * t)) * (1.3 if i == 0 else 1.0))
        else:
            radii.append(r * (1.35 - 0.35 * t if t < 0.15 else 1.05 - 0.25 * t))
    tube(sink, pts, radii, 9 if near else 6, "stipe_gris" if royal else "stipe", uv_length=0.55)
    top = pts[-1]
    axis = (pts[-1] - pts[-2]).normalized()
    if royal:  # manchon vert lisse au-dessus du stipe
        shaft = [top, top + axis * height * 0.16]
        _plain_tube(sink, shaft, [radii[-1] * 0.98, radii[-1] * 0.82], "manchon")
        top = shaft[-1]
    count = (16 if royal else 14) if near else 8
    length = height * (0.5 if royal else 0.55) + (0.6 if royal else 0.4)
    crown = Crown(top - UP * length * 0.15, Vector((length * 0.9, length * 0.9, length * 0.55)), lift=0.5)
    for k in range(count):
        a = k * 2.39996 + rng.uniform(-0.15, 0.15)
        age = k / count  # premières palmes : jeunes, dressées ; dernières : vieilles, tombantes
        rise = (0.95 - 1.35 * age) + rng.uniform(-0.12, 0.12)
        if royal:
            rise += 0.25
        _frond(sink, rng, top, a, rise, length * rng.uniform(0.85, 1.05), "palme_royale" if royal else "palme",
               crown, 6 if near else 4)
    if not royal and near:  # régime de noix de coco
        for k in range(rng.randint(4, 7)):
            a = rng.uniform(0, math.tau)
            c = top - UP * 0.25 + Vector((math.cos(a), math.sin(a), 0.0)) * 0.22 + _random_unit(rng) * 0.05
            sphere(sink, c, 0.13 * height / 6.5, rng.choice(("coco", "coco", "coco_vert")), 4, 7)


def _plain_tube(sink, points, radii, key, sides=9):
    verts, normals, faces = [], [], []
    for i, p in enumerate(points):
        t = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        n0 = _perpendicular(t)
        b0 = t.cross(n0)
        for k in range(sides):
            a = k / sides * math.tau
            radial = n0 * math.cos(a) + b0 * math.sin(a)
            verts.append(p + radial * radii[i])
            normals.append(radial)
    for i in range(len(points) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    sink.surface(verts, faces, "plante:" + key, None, normals, True)


def _frond(sink, rng, top, azimuth, rise, length, key, crown, segments=6):
    """Palme : rachis arqué (part vers le haut puis retombe), folioles en V de part et d'autre (texture palme)."""
    u0, v0, u1, v1 = cell_uv(key)
    h = Vector((math.cos(azimuth), math.sin(azimuth), 0.0))
    side = Vector((-h.y, h.x, 0.0))
    d = (h * math.cos(rise) + UP * math.sin(rise)).normalized()
    droop = 0.32 + 0.08 * rng.random()
    p = top.copy()
    rows, centers = [], []
    seg = length / segments
    for i in range(segments + 1):
        t = i / segments
        width = length * 0.36 * (math.sin(math.pi * min(1.0, 0.08 + t)) ** 0.6) * (0.25 if i == 0 else 1.0)
        fold = width * 0.32  # les folioles retombent de chaque côté du rachis
        twist = _rotate(side, d, 0.15 * math.sin(t * 3.0))
        left = p + twist * width / 2 - UP * fold
        right = p - twist * width / 2 - UP * fold
        rows.append((left, p.copy(), right))
        centers.append(t)
        # le rachis s'incline vers le bas à chaque segment
        d = _rotate(d, side, droop * (0.5 + t))
        p = p + d * seg
    verts, faces, face_uvs = [], [], []
    for i, (l, c, r) in enumerate(rows):
        verts += [l, c, r]
    for i in range(segments):
        a = 3 * i
        ua, ub = u0 + (u1 - u0) * centers[i], u0 + (u1 - u0) * centers[i + 1]
        # moitié gauche (v haut de la texture) et moitié droite
        faces.append((a, a + 1, a + 4, a + 3))
        face_uvs.append(((ua, v1), (ua, (v0 + v1) / 2), (ub, (v0 + v1) / 2), (ub, v1)))
        faces.append((a + 1, a + 2, a + 5, a + 4))
        face_uvs.append(((ua, (v0 + v1) / 2), (ua, v0), (ub, v0), (ub, (v0 + v1) / 2)))
    normals = [crown.normal(v) for v in verts]
    sink.surface(verts, faces, "plante:" + key, face_uvs, normals, True)


def fan_palm(sink, pos, rng, height=3.2, facing=0.0):
    """Arbre du voyageur : court stipe, grandes feuilles en éventail dans un seul plan (facing : angle du plan)."""
    trunk = height * 0.35
    r = 0.12
    tube(sink, [pos, pos + UP * trunk * 0.5, pos + UP * trunk], [r * 1.3, r, r * 0.9], 8, "stipe", uv_length=0.55)
    top = pos + UP * trunk
    plane = Vector((math.cos(facing), math.sin(facing), 0.0))
    normal = Vector((-plane.y, plane.x, 0.0))
    crown = Crown(top + UP * height * 0.4, Vector((height * 0.6, height * 0.3, height * 0.5)), lift=0.3)
    count = 11
    for k in range(count):
        a = math.pi * (0.12 + 0.76 * k / (count - 1))  # de gauche à droite, en éventail
        d = (plane * math.cos(a) + UP * math.sin(a)).normalized()
        d = (d + normal * rng.uniform(-0.08, 0.08)).normalized()
        stem = height * (0.38 + 0.12 * math.sin(a))
        end = top + d * stem
        _plain_tube(sink, [top, top.lerp(end, 0.5) + UP * 0.05, end], [0.045, 0.035, 0.025], "manchon", 6)
        right = d.cross(normal).normalized()
        card(sink, end - d * 0.05, d, right, height * 0.22, height * 0.45, rng.choice(("tropical", "tropical_b")), crown,
             segments=2, bend=0.08)


# ------------------------------------------------------------------------------------------------ arbustes
def bush(sink, pos, rng, radius=0.6, leaves=("haie", "haie_b"), squash=0.8, density=1.0, lod=1.0):
    """Buisson arrondi : coquille de cartes de feuillage serré tournées vers l'extérieur, quelques tiges au pied."""
    center = pos + UP * radius * squash * 0.85
    radii = Vector((radius, radius, radius * squash))
    crown = Crown(center - UP * radius * 0.2, radii, lift=0.3)
    count = max(5, int(round((7 + 16 * radius * radius) * density * (1.0 if lod >= 0.75 else 0.5))))
    golden = 2.39996
    for k in range(count):
        z = 1.0 - 1.6 * (k + 0.5) / count  # du sommet vers le bas (pas sous le buisson)
        rr = math.sqrt(max(0.0, 1.0 - z * z))
        a = k * golden + rng.uniform(-0.3, 0.3)
        out = Vector((rr * math.cos(a), rr * math.sin(a), z))
        p = center + Vector((out.x * radii.x, out.y * radii.y, out.z * radii.z)) * rng.uniform(0.45, 0.7)
        up_axis = (UP * 0.6 + _random_unit(rng) * 0.5 + out * 0.2).normalized()
        right = up_axis.cross(out)
        if right.length < 1e-3:
            right = _perpendicular(up_axis)
        s = radius * rng.uniform(1.0, 1.3)
        card(sink, p, up_axis, right.normalized(), s, s, rng.choice(leaves), crown)
    if lod >= 0.75 and radius > 0.3:
        for k in range(3):
            a = k * math.tau / 3 + rng.uniform(-0.4, 0.4)
            tip = center + Vector((math.cos(a), math.sin(a), 0.0)) * radius * 0.4
            tube(sink, [pos, tip], [0.025, 0.01], 4, "ecorce", uv_length=1.0)


def hedge(sink, p0, p1, height=0.9, width=0.7, rng=None, leaves=("haie", "haie_b"), base=0.0):
    """Haie taillée de p0 à p1 (points au sol, Vector) : cœur plein sombre (on ne voit pas au travers) recouvert de
    cartes de feuillage sur le dessus et les deux faces, normales d'un volume arrondi."""
    import random
    rng = rng or random.Random(int(p0.x * 13 + p0.y * 7))
    d = p1 - p0
    d.z = 0.0
    length = d.length
    if length < 1e-3:
        return
    d.normalize()
    n = Vector((-d.y, d.x, 0.0))
    mid = (p0 + p1) / 2 + UP * base
    # cœur : pavé un peu plus petit que la haie (ne dépasse pas des cartes)
    core_w, core_h = width * 0.72, height * 0.85
    corners = []
    for s_len, s_w, z in ((-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)):
        corners.append(mid + d * (length / 2 * s_len) + n * (core_w / 2 * s_w) + UP * (core_h * z))
    faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    sink.surface(corners, faces, "plante:haie_coeur", None, None, False)
    center = mid + UP * height * 0.45
    crown = Crown(center, Vector((length / 2 + width * 0.3, width * 0.6, height * 0.6)), lift=0.25)
    crown.normal = lambda p: _hedge_normal(p, mid, d, n, height, width)
    step = 0.32
    count = max(2, int(length / step))
    for i in range(count + 1):
        u = -length / 2 + length * i / count
        for side in (-1, 1):  # deux faces
            for z in (0.25, 0.62):
                p = mid + d * (u + rng.uniform(-0.08, 0.08)) + n * side * width * 0.42 + UP * height * z
                up_axis = (UP + n * side * 0.25 + _random_unit(rng) * 0.25).normalized()
                card(sink, p, up_axis, (d + _random_unit(rng) * 0.2).normalized(), 0.55, 0.55 * height / 0.9 + 0.1,
                     rng.choice(leaves), crown)
        p = mid + d * (u + rng.uniform(-0.08, 0.08)) + UP * height * 0.92  # dessus : cartes couchées en travers
        across = (n + d * rng.uniform(-0.4, 0.4) + UP * 0.15).normalized()
        card(sink, p, across, d, 0.6, width * 0.95, rng.choice(leaves), crown)


def _hedge_normal(p, mid, d, n, height, width):
    rel = p - mid
    across = rel.dot(n) / (width / 2)
    up = (rel.z - height * 0.4) / (height * 0.6)
    v = n * across + UP * max(up, 0.0) * 1.2 + UP * 0.35
    return v.normalized() if v.length > 1e-4 else UP.copy()


def cypress(sink, pos, rng, height=1.8, radius=0.45):
    """Thuya / cyprès taillé : fuseau dense de feuillage sombre."""
    center = pos + UP * height * 0.5
    crown = Crown(center, Vector((radius, radius, height * 0.5)), lift=0.2)
    tube(sink, [pos, pos + UP * height * 0.3], [0.05, 0.04], 5, "ecorce", uv_length=1.0)
    rings = max(3, int(height / 0.35))
    for i in range(rings):
        t = (i + 0.5) / rings
        r = radius * math.sin(math.pi * (0.15 + 0.85 * t)) ** 0.7 * (1.0 - 0.45 * t)
        for k in range(5):
            a = k * math.tau / 5 + i * 0.7 + rng.uniform(-0.2, 0.2)
            out = Vector((math.cos(a), math.sin(a), 0.0))
            p = pos + UP * (height * (0.12 + 0.82 * t)) + out * r * 0.55
            up_axis = (UP + out * 0.35).normalized()
            s = max(0.3, r * 1.4)
            card(sink, p - up_axis * s * 0.1, up_axis, out.cross(up_axis).normalized(), s, s * 1.1, "thuya", crown)


def tropical_clump(sink, pos, rng, size=1.0, count=7):
    """Massif tropical (bananier nain, philodendron) : grandes feuilles arquées sur leurs pétioles."""
    crown = Crown(pos + UP * size * 0.5, Vector((size, size, size * 0.7)), lift=0.3)
    for k in range(count):
        a = k * 2.39996 + rng.uniform(-0.2, 0.2)
        out = Vector((math.cos(a), math.sin(a), 0.0))
        rise = rng.uniform(0.6, 1.1)
        d = (out * math.cos(rise) + UP * math.sin(rise)).normalized()
        stem = size * rng.uniform(0.25, 0.45)
        end = pos + d * stem
        _plain_tube(sink, [pos, end], [0.018 * size + 0.008, 0.01 * size + 0.005], "manchon", 5)
        leaf_dir = (d + out * 0.4).normalized()
        card(sink, end, leaf_dir, leaf_dir.cross(UP).normalized() if abs(leaf_dir.z) < 0.99 else _perpendicular(leaf_dir),
             size * 0.42, size * 0.8, rng.choice(("tropical", "tropical_b")), crown, segments=3, bend=-0.25)


# ------------------------------------------------------------------------------------------------ herbes, fleurs
def tuft(sink, pos, rng, height=0.45, key="herbe", cards=3):
    """Touffe d'herbe (ou d'oyats, de fleurs des champs) : cartes croisées, normales tournées vers le ciel (l'herbe
    prend la lumière comme le sol)."""
    crown = Crown(pos - UP * height * 2.0, Vector((height, height, height * 3.0)), lift=1.2)
    a0 = rng.uniform(0, math.pi)
    for k in range(cards):
        a = a0 + k * math.pi / cards
        right = Vector((math.cos(a), math.sin(a), 0.0))
        up_axis = (UP + _random_unit(rng) * 0.15).normalized()
        h = height * rng.uniform(0.8, 1.15)
        card(sink, pos, up_axis, right, h * 1.1, h, key, crown)


_SKY = Crown(Vector((0.0, 0.0, -1e3)), Vector((1.0, 1.0, 1.0)), lift=0.0)
_SKY.normal = lambda p: UP.copy()


def blades(sink, pos, rng, key="gazon"):
    """Brins de gazon : deux petites cartes croisées au ras de la pelouse, éclairées comme le sol."""
    a = rng.uniform(0, math.pi)
    right = Vector((math.cos(a), math.sin(a), 0.0))
    h = rng.uniform(0.07, 0.13)
    card(sink, pos, (UP + _random_unit(rng) * 0.2).normalized(), right, h * 3.0, h, key, _SKY)
    card(sink, pos, (UP + _random_unit(rng) * 0.2).normalized(), Vector((-right.y, right.x, 0.0)), h * 3.0, h, key, _SKY)


def lawn_grass(sink, x0, y0, x1, y1, z, rng, density=1.4, key="gazon"):
    """Brins du gazon sur une pelouse (rectangle Blender x0..x1, y0..y1, hauteur z)."""
    for _ in range(int((x1 - x0) * (y1 - y0) * density)):
        blades(sink, Vector((rng.uniform(x0 + 0.1, x1 - 0.1), rng.uniform(y0 + 0.1, y1 - 0.1), z)), rng, key)


def flower_bed(sink, pos, rng, radius=0.8):
    """Massif fleuri : bougainvillier ou buisson fleuri au centre, fleurs des champs autour."""
    bush(sink, pos, rng, radius * 0.75, ("bougainvillier",), 0.6)
    for k in range(5):
        a = k * math.tau / 5 + rng.uniform(-0.3, 0.3)
        p = pos + Vector((math.cos(a), math.sin(a), 0.0)) * radius * rng.uniform(0.6, 0.9)
        tuft(sink, p, rng, rng.uniform(0.3, 0.42), "fleurs", 2)
