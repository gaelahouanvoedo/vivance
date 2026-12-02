"""Cheveux réalistes du créateur (choix du joueur du 25 novembre 2026) : coiffures générées, mèche par mèche.

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_hair.py [-- <dossier du journal> [<id> ...]]

Pour chaque jeu de corps (assets/cas/<set>/body.glb) et chaque coiffure de STYLES :
  1. le crâne : sommets animés par l'os de la tête, au-dessus d'une ligne de racine des cheveux (front, tempes, nuque)
     décrite dans le repère de la tête (centre et demi-tailles de la tête : la même coiffure va à tous les âges), avec
     un peu d'irrégularité ;
  2. des racines semées sur ses triangles (au prorata de leur aire) ; de chacune part une carte de mèches : une fine
     bande en quelques segments, orientée selon la coiffure (court et crépu, afro…), jamais dans la tête (repoussée
     hors de la peau point par point), texturée par une case de la planche tools/art/paint_hair_strands.py ;
  3. une base dense collée au crâne sous les cartes (on ne voit pas la peau entre les mèches) ;
  4. chaque carte reprend les poids des os et les formes du corps (créateur, expressions) au point de sa racine : elle
     suit la tête, les curseurs et les animations ; les normales des cartes sont celles du crâne (lumière douce,
     comme une chevelure et non comme des rubans).
Sorties : assets/cas/<set>/hair_<id>.glb (couleur de la coiffure dans baseColorFactor du matériau), entrée du
catalogue data/tuning/cas_catalog.xml.
Contrôle sur un vrai personnage, avec le rendu du jeu : AfriLife.exe --essayage <fichier.xml> (-> build/essayage).
"""
import json
import math
import os
import struct
import sys
import xml.etree.ElementTree as ET

import bmesh
import bpy
import numpy as np
from mathutils import Quaternion, Vector
from mathutils.bvhtree import BVHTree

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
ATLAS = os.path.join(OUT, "hair", "strands.png")
AGES = ["baby", "child", "teen", "young_adult", "adult", "elder"]

# Planche des mèches (tools/art/paint_hair_strands.py), en coordonnées d'image (origine en haut à gauche).
ATLAS_SIZE = 2048
ROWS = {"straight": (0, 1024), "coily": (1024, 1792)}   # y0, y1 des cases de cartes ; 8 cases de 256 px
CAP_ROWS = (1792, 2048)                                    # base dense (moitié gauche opaque)

# Coiffures. hairline : hauteur de la racine des cheveux (repère de la tête normalisé : 0 au centre, 1 au sommet)
# devant, sur les côtés, derrière. cards : nombre de cartes ; length / width : m ; tilt : angle (degrés) entre la
# mèche et la normale du crâne ; lift : décollement de la racine (m) ; segments : par carte ; row : cases de la planche.
STYLES = {
    "court_naturel": {
        "label": "Court naturel", "sexes": "FM", "color": (0.016, 0.012, 0.010),
        "hairline": (0.55, 0.22, -0.38), "cards": 3200, "length": (0.007, 0.013), "width": (0.007, 0.011),
        "tilt": (35.0, 80.0), "comb": (0.0, 0.35, 0.25), "lift": (0.0008, 0.0025), "segments": 2, "row": "coily",
        "cap": 0.0012, "volume": 0.0,
    },
    "afro_naturel": {
        "label": "Afro naturel", "sexes": "FM", "color": (0.014, 0.010, 0.008),
        "hairline": (0.55, 0.22, -0.38), "cards": 7000, "length": (0.03, 0.05), "width": (0.022, 0.034),
        "tilt": (0.0, 35.0), "comb": (0.0, 0.0, 0.0), "lift": (0.001, 0.004), "segments": 3, "row": "coily",
        "cap": 0.0015, "volume": 0.065,
    },
}


def log(msg, report):
    print(msg)
    report(msg)


# ------------------------------------------------------------------------------------------- tête

class Head:
    """Repère de la tête (centre et demi-tailles d'après les sommets que l'os de la tête anime le plus)."""

    def __init__(self, body):
        names = {g.index: g.name.lower() for g in body.vertex_groups}
        pts = []
        for v in body.data.vertices:
            best, weight = "", 0.0
            for g in v.groups:
                if g.weight > weight:
                    best, weight = names.get(g.group, ""), g.weight
            if best == "head" and weight > 0.5:
                pts.append(v.co[:])
        pts = np.array(pts)
        lo, hi = pts.min(axis=0), pts.max(axis=0)
        self.center = Vector(((lo + hi) / 2).tolist())
        self.half = Vector(((hi - lo) / 2).tolist())

    def local(self, p):
        q = p - self.center
        return Vector((q.x / self.half.x, q.y / self.half.y, q.z / self.half.z))

    @staticmethod
    def azimuth(q):
        return math.atan2(q.x, -q.y)   # 0 devant (le personnage regarde vers -y), ±pi derrière

    def hairline(self, style, az):
        # h(az) = a0 + a1 cos az + a2 cos 2az, avec h(0) = front, h(pi/2) = side, h(pi) = back
        front, side, back = style["hairline"]
        a1 = (front - back) / 2
        a0 = (front + back + 2 * side) / 4
        a2 = (front + back - 2 * side) / 4
        return a0 + a1 * math.cos(az) + a2 * math.cos(2 * az)


def hairline_noise(az, seed):
    return 0.018 * math.sin(5 * az + seed) + 0.008 * math.sin(13 * az + 2 * seed)


# ------------------------------------------------------------------------------------------- liaison au corps

class Binding:
    """Nouveaux sommets liés à un triangle du corps : poids des os et formes (déplacement de la racine)."""

    def __init__(self, bm):
        self.deform = bm.verts.layers.deform.active
        self.shapes = list(bm.verts.layers.shape.values())

    def new_vert(self, bm, co, tri, bary, move=None):
        v = bm.verts.new(co)
        acc = {}
        for src, w in zip(tri, bary):
            for g, wt in src[self.deform].items():
                acc[g] = acc.get(g, 0.0) + w * wt
        best = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        total = sum(wt for _g, wt in best) or 1.0
        dv = v[self.deform]
        for g, wt in best:
            dv[g] = wt / total
        for sl in self.shapes:
            delta = Vector((0.0, 0.0, 0.0))
            for src, w in zip(tri, bary):
                delta += (Vector(src[sl]) - src.co) * w
            v[sl] = co + delta
        return v


def random_barycentric(rng):
    a, b = rng.random(), rng.random()
    if a + b > 1:
        a, b = 1 - a, 1 - b
    return (1 - a - b, a, b)


# ------------------------------------------------------------------------------------------- une coiffure

def atlas_uv(x, y):
    return (x / ATLAS_SIZE, 1.0 - y / ATLAS_SIZE)


def build_style(style_id, style, set_id, report):
    path = os.path.join(OUT, set_id, "body.glb")
    if not os.path.exists(path):
        return False
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    head = Head(body)
    rng = np.random.default_rng(abs(hash((style_id, set_id))) % (2 ** 32))
    seed = float(rng.uniform(0, 6.28))
    scale = head.half.z / 0.12   # tailles des mèches proportionnelles à la tête (bébé -> adulte)

    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.verts.ensure_lookup_table()
    bm.normal_update()
    binding = Binding(bm)
    uv_layer = bm.loops.layers.uv.active or bm.loops.layers.uv.new("UVMap")
    original = list(bm.verts)
    bvh = BVHTree.FromBMesh(bm)

    def in_scalp(co, margin=0.0):
        q = head.local(co)
        az = Head.azimuth(q)
        return q.z > head.hairline(style, az) + hairline_noise(az, seed) + margin

    def above_hairline(co):
        q = head.local(co)
        az = Head.azimuth(q)
        return q.z - (head.hairline(style, az) + hairline_noise(az, seed))

    tris = [t for t in bm.calc_loop_triangles() if all(in_scalp(l.vert.co) for l in t)]
    areas = np.array([t[0].face.calc_area() / max(1, len(t[0].face.verts) - 2) for t in tris])
    # Racine des cheveux naturelle : les cheveux s'éclaircissent sur le dernier centimètre (pas de contour net).
    edge = np.array([above_hairline(sum((l.vert.co for l in t), Vector()) / 3) for t in tris])
    areas = areas * np.clip(0.25 + 0.75 * edge / 0.08, 0.25, 1.0)
    if not tris:
        log(f"[cheveux] {set_id} : crâne introuvable", report)
        return False
    pick = rng.choice(len(tris), size=style["cards"], p=areas / areas.sum())

    faces = 0
    comb = Vector(style["comb"])
    seg = style["segments"]
    y0, y1 = ROWS[style["row"]]
    for k in pick:
        tri = [l.vert for l in tris[k]]
        bary = random_barycentric(rng)
        root = sum((v.co * w for v, w in zip(tri, bary)), Vector())
        n = sum((v.normal * w for v, w in zip(tri, bary)), Vector()).normalized()
        # Direction : inclinée de tilt depuis la normale, vers le peigné de la coiffure ou au hasard.
        tangent = (comb - n * comb.dot(n))
        if tangent.length < 1e-4:
            tangent = n.orthogonal()
        tangent.normalize()
        tangent.rotate(Quaternion(n, float(rng.uniform(-1.2, 1.2))))
        tilt = math.radians(float(rng.uniform(*style["tilt"])))
        direction = (n * math.cos(tilt) + tangent * math.sin(tilt)).normalized()
        length = float(rng.uniform(*style["length"])) * scale
        width = float(rng.uniform(*style["width"])) * scale
        if style["volume"] > 0:
            # Volume (afro) : cartes posées presque à plat dans l'épaisseur de la chevelure, de la base à l'enveloppe
            # (plus nombreuses dehors), arrondie : plus mince près de la racine des cheveux.
            depth = style["volume"] * scale * min(1.0, max(0.0, above_hairline(root) / 0.35)) ** 0.6
            layer = depth * float(rng.random()) ** 0.55
            tilt = math.radians(float(rng.uniform(55.0, 95.0)))
            direction = (n * math.cos(tilt) + tangent * math.sin(tilt)).normalized()
            root = root + n * layer - direction * (length * 0.5)
        side = direction.cross(n)
        if side.length < 1e-4:
            side = n.orthogonal()
        side.normalize()
        side.rotate(Quaternion(direction, float(rng.uniform(-0.5, 0.5))))
        lift = float(rng.uniform(*style["lift"]))
        pts = []
        for i in range(seg + 1):
            t = i / seg
            p = root + n * lift + direction * (length * t)
            if style["volume"] <= 0:   # cheveux courts : la mèche se couche un peu sur le crâne
                p -= n * (0.25 * length * t * t)
            # Jamais dans la tête : repoussée au-dessus de la peau (plus loin vers la pointe).
            loc, normal, _i, _d = bvh.find_nearest(p)
            gap = lift + 0.0006 + 0.002 * t
            if loc is not None and (p - loc).dot(normal) < gap:
                p = loc + normal * gap
            pts.append(p)
        column = int(rng.integers(0, 8))
        ux0, ux1 = column * 256 + 8, column * 256 + 248
        verts = []
        for i, p in enumerate(pts):
            t = i / seg
            w = width * (1.0 - 0.35 * t)
            left = binding.new_vert(bm, p - side * (w / 2), tri, bary)
            right = binding.new_vert(bm, p + side * (w / 2), tri, bary)
            verts.append((left, right, y0 + (y1 - y0) * t))
        for i in range(seg):
            (l0, r0, v0), (l1, r1, v1) = verts[i], verts[i + 1]
            try:
                f = bm.faces.new([l0, r0, r1, l1])
            except ValueError:
                continue
            f.smooth = True
            for lp, (x, y) in zip(f.loops, ((ux0, v0), (ux1, v0), (ux1, v1), (ux0, v1))):
                lp[uv_layer].uv = atlas_uv(x, y)
            f.normal_update()
            faces += 1
    # Base dense : copie du crâne (loin de la racine), décollée de cap, en cases opaques de la planche.
    cap_faces = 0
    original_set = set(original)
    cap_src = [f for f in list(bm.faces) if all(v in original_set and above_hairline(v.co) > 0.035 for v in f.verts)]
    copies = {}
    for f in cap_src:
        for v in f.verts:
            if v not in copies:
                copies[v] = binding.new_vert(bm, v.co + v.normal * style["cap"], [v, v, v], (1.0, 0.0, 0.0))
    for f in cap_src:
        try:
            nf = bm.faces.new([copies[v] for v in f.verts])
        except ValueError:
            continue
        nf.smooth = True
        for lp in nf.loops:
            q = head.local(lp.vert.co)
            az = Head.azimuth(q)
            # Tout le tour de la tête sur la moitié opaque, loin des bords de la rangée (les mipmaps y mélangeraient
            # l'opacité des cartes voisines).
            x = 48 + (az + math.pi) / (2 * math.pi) * 928
            y = CAP_ROWS[0] + 56 + min(1.0, max(0.0, (1.0 - q.z) / 1.6)) * (CAP_ROWS[1] - CAP_ROWS[0] - 112)
            lp[uv_layer].uv = atlas_uv(x, y)
        cap_faces += 1
    # On ne garde que les cheveux.
    bmesh.ops.delete(bm, geom=original, context="VERTS")
    bm.to_mesh(body.data)
    bm.free()
    mesh = body.data
    mesh.update()
    # Normales des cartes : celles du crâne sous la racine (lumière douce de chevelure).
    normals = []
    for v in mesh.vertices:
        loc, normal, _i, _d = bvh.find_nearest(v.co)
        normals.append(normal.normalized() if normal is not None else Vector((0, 0, 1)))
    try:
        mesh.normals_split_custom_set_from_vertices(normals)
    except Exception:
        pass
    # Matériau : planche des mèches (la couleur est posée dans le glTF après l'export).
    mat = bpy.data.materials.new(f"Human.hair_{style_id}")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(ATLAS)
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    mat.node_tree.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    try:
        mat.surface_render_method = "DITHERED"
    except (AttributeError, TypeError):
        pass
    mesh.materials.clear()
    mesh.materials.append(mat)
    for attr in [a.name for a in mesh.attributes if a.name.startswith("_")]:
        mesh.attributes.remove(mesh.attributes[attr])
    body.name = f"hair_{style_id}"
    out = os.path.join(OUT, set_id, f"hair_{style_id}.glb")
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_apply=False,
                              export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
                              export_attributes=False, export_yup=True, export_image_format="AUTO")
    set_color(out, style["color"])
    log(f"[cheveux] {set_id} : hair_{style_id} ({faces} faces de mèches, {cap_faces} de base, "
        f"{len(mesh.vertices)} sommets)", report)
    return True


def set_color(path, color):
    """Couleur de la coiffure : baseColorFactor du matériau (multiplie la planche grise)."""
    data = open(path, "rb").read()
    json_len = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + json_len])
    rest = data[20 + json_len:]
    for m in doc.get("materials", []):
        m.setdefault("pbrMetallicRoughness", {})["baseColorFactor"] = [*color, 1.0]
        m["alphaMode"] = "MASK"
        m["alphaCutoff"] = 0.5
        m["doubleSided"] = True
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + len(rest)
    open(path, "wb").write(struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(js), 0x4E4F534A) + js + rest)


# ------------------------------------------------------------------------------------------- catalogue

def update_catalog(style_id, style, ages):
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    node = next(c for c in root.findall("Category") if c.get("id") == "hair")
    item = next((i for i in node.findall("Item") if i.get("id") == style_id), None)
    if item is None:
        item = ET.Element("Item", id=style_id)
        node.insert(0, item)
    item.set("label", style["label"])
    item.set("sex", style["sexes"])
    item.set("ages", " ".join(a for a in AGES if a in ages))
    item.set("thumb", f"cas/thumbs/hair_{style_id}.png")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    log_dir = args[0] if args else None
    only = {a for a in args[1:] if not a.startswith("set=")}
    sets = {a[4:] for a in args[1:] if a.startswith("set=")}
    log_file = open(os.path.join(log_dir, "journal_cheveux.txt"), "w", encoding="utf-8") if log_dir else None

    def report(msg):
        if log_file:
            log_file.write(msg + "\n")
            log_file.flush()

    for style_id, style in STYLES.items():
        if only and style_id not in only:
            continue
        ages = []
        for sex in style["sexes"]:
            for age in AGES:
                set_id = f"{sex.lower()}_{age}"
                if sets and set_id not in sets:
                    continue
                if build_style(style_id, style, set_id, report) and age not in ages:
                    ages.append(age)
        if ages and not sets:
            update_catalog(style_id, style, ages)


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        traceback.print_exc()
        if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1:
            with open(os.path.join(sys.argv[sys.argv.index("--") + 1], "journal_cheveux.txt"), "a", encoding="utf-8") as f:
                f.write(traceback.format_exc())
        raise
