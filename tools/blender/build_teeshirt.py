"""Tee-shirt blanc : première tenue de l'atelier de Vivance (décision du joueur, 1er décembre 2026 : les vêtements de la
communauté MakeHuman ne sont pas au niveau ; on refait nous-mêmes, en commençant par un tee-shirt test).

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_teeshirt.py -- [set=m_adult ...]
[apercu=<dossier>]   (sans set= : tous les corps de SETS)

Méthode (pour chaque corps assets/cas/<set>/body.glb) :
  1. Coupe dans le corps lui-même : le tee-shirt garde le squelette, les poids et toutes les formes du créateur
     (corpulence, poitrine, musculation...), il suit chaque morphologie et chaque animation.
  2. Bords nets par lignes de niveau (`level_cut`) : encolure ronde (cylindre elliptique autour du cou, plus creusée
     devant), manches (plan perpendiculaire au bras, limité au bras), ourlet du bas : les bords suivent une courbe
     lisse, jamais les triangles du corps (pas d'escalier).
  3. Tissu tendu comme un jersey (`relax`) : décollé de la peau, lissé en membrane (il enjambe les creux : colonne,
     nombril, dessous de la poitrine), aisance qui grandit vers l'ourlet (le bas tombe droit), même déplacement pour
     chaque forme du corps.
  4. Épaisseur aux bords (`lips`) : un retour de 2 mm vers la peau, on ne voit jamais un tissu en papier.
  5. Matière cuite dans des textures (Cycles) : bord-côte de l'encolure, piqûres doubles des ourlets, coutures
     d'épaule, d'emmanchure et de côté, ombre ambiante (aisselles, sous la poitrine) ; relief en carte normale.
  -> assets/cas/<set>/top_atelier_tee_shirt.glb ; peau cachée : assets/cas/hide/top_atelier_tee_shirt.json ;
     catalogue : data/tuning/cas_catalog.xml (catégorie top).
"""
import heapq
import json
import math
import os
import sys
import xml.etree.ElementTree as ET

import bmesh
import bpy
import numpy as np
from mathutils import Vector

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
ITEM, LABEL = "atelier_tee_shirt", "Tee-shirt blanc"
SETS = [f"{s}_{a}" for s in ("m", "f") for a in ("child", "teen", "young_adult", "adult", "elder")]
WHITE = (0.93, 0.925, 0.91)
TEX = 2048

# Bords : identifiants des coupes (attribut « bord » des sommets créés par la coupe).
COLLAR, SLEEVE, HEM = 1, 2, 3


# ------------------------------------------------------------------------------------------- corps

def load(set_id):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, set_id, "body.glb"))
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    for o in list(bpy.context.scene.objects):
        if o.type == "MESH" and o is not body:
            bpy.data.objects.remove(o)
    rig.animation_data_clear()
    for pb in rig.pose.bones:
        pb.matrix_basis.identity()
    bpy.context.view_layer.update()
    return rig, body


def bone(rig, name):
    b = rig.data.bones[name]
    return rig.matrix_world @ b.head_local, rig.matrix_world @ b.tail_local


class Frame:
    """Repères du corps (monde, Z vers le haut, devant = -Y) et échelle (1 = adulte de 1,75 m)."""

    def __init__(self, rig, body):
        zs = [v.co.z for v in body.data.vertices]
        self.s = (max(zs) - min(zs)) / 1.75
        self.neck, _ = bone(rig, "neck_01")
        self.head, _ = bone(rig, "head")
        self.chest_z = bone(rig, "spine_03")[0].z + 0.12 * self.s
        self.hip_z = bone(rig, "thigh_l")[0].z
        self.pelvis_z = bone(rig, "pelvis")[0].z
        self.arms = {side: bone(rig, f"upperarm_{side}") for side in ("l", "r")}
        self.arm_radius = 0.055 * self.s
        # Centre du cou à sa base (moyenne des sommets animés surtout par le cou, à cette hauteur).
        groups = {g.index: g.name for g in body.vertex_groups}
        pts = []
        for v in body.data.vertices:
            best = max(v.groups, key=lambda g: g.weight, default=None)
            if best and groups.get(best.group) == "neck_01" and abs(v.co.z - self.neck.z) < 0.03 * self.s:
                pts.append(v.co)
        c = sum(pts, Vector()) / len(pts) if pts else self.neck
        self.neck_c = Vector((0.0, c.y, self.neck.z))
        xs = [abs(p.x) for p in pts] or [0.06 * self.s]
        ys = [p.y - c.y for p in pts] or [0.05 * self.s]
        self.neck_a = max(xs)                       # demi-largeur du cou
        self.neck_front = -min(ys)                  # du centre au devant du cou
        self.neck_back = max(ys)


# ------------------------------------------------------------------------------------------- coupes

def level_cut(bm, field, tag, layer):
    """Coupe le maillage le long de la ligne de niveau field = 0 et garde field >= 0. Les nouveaux sommets reprennent
    les poids, les formes et les coordonnées de texture interpolés (bmesh) ; ils sont marqués `tag` dans `layer`."""
    vals = {v: field(v.co) for v in bm.verts}
    fresh = []
    for e in list(bm.edges):
        a, b = e.verts
        va, vb = vals[a], vals[b]
        if (va < 0.0) == (vb < 0.0) or va == vb:
            continue
        t = va / (va - vb)
        if t <= 1e-4 or t >= 1 - 1e-4:   # sommet déjà sur la ligne
            vals[a if t <= 1e-4 else b] = 0.0
            continue
        _e, v = bmesh.utils.edge_split(e, a, t)
        vals[v] = 0.0
        fresh.append(v)
    for v, val in vals.items():
        if val == 0.0:
            v[layer] = tag
    if fresh:
        bmesh.ops.connect_verts(bm, verts=[v for v, val in vals.items() if val == 0.0], check_degenerate=True)
    drop = [f for f in bm.faces if any(vals.get(v, 0.0) < 0.0 for v in f.verts)]
    bmesh.ops.delete(bm, geom=drop, context="FACES_ONLY")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")


def region(body, fr):
    """Sommets du tronc, des épaules, du cou et du haut des bras (le reste n'entre jamais dans un tee-shirt)."""
    groups = {g.index: g.name for g in body.vertex_groups}
    keep = np.zeros(len(body.data.vertices), dtype=bool)
    for v in body.data.vertices:
        best = max(v.groups, key=lambda g: g.weight, default=None)
        name = groups.get(best.group, "") if best else ""
        if name.startswith(("spine", "clavicle", "breast", "upperarm", "neck")):
            keep[v.index] = True
        elif name == "pelvis":
            keep[v.index] = v.co.z > fr.hip_z - 0.04 * fr.s
    return keep


def cut_shirt(body, fr):
    bm = bmesh.new()
    bm.from_mesh(body.data)
    keep = region(body, fr)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not all(keep[v.index] for v in f.verts)], context="FACES_ONLY")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    layer = bm.verts.layers.int.new("bord")
    s = fr.s
    # Ourlet du bas : à hauteur du haut des cuisses (il recouvre la ceinture du pantalon).
    hem_z = fr.hip_z + 0.035 * s
    level_cut(bm, lambda p: p.z - hem_z, HEM, layer)
    # Manches : plan perpendiculaire au bras, à 62 % de l'humérus depuis l'épaule ; limité à un cylindre autour du bras
    # (le plan ne touche jamais le flanc).
    for side, (head, tail) in fr.arms.items():
        axis = (tail - head).normalized()
        cut = head + (tail - head) * 0.62
        radius = fr.arm_radius * 1.45

        def sleeve(p, axis=axis, cut=cut, head=head, radius=radius):
            along = (p - cut).dot(axis)
            off = p - head
            dist = (off - axis * off.dot(axis)).length
            return -min(along, radius - dist)
        level_cut(bm, sleeve, SLEEVE, layer)
    # Encolure ras du cou : cylindre elliptique vertical autour du cou, plus creusé devant.
    a = fr.neck_a + 0.001 * s
    front, back = fr.neck_front + 0.004 * s, fr.neck_back + 0.002 * s
    c = fr.neck_c
    low = fr.neck.z - 0.18 * s   # garde-fou bas : ne coupe jamais la poitrine (l'ellipse seule dessine l'encolure)

    def collar(p):
        dy = p.y - c.y
        b = front if dy < 0 else back
        e = math.sqrt((p.x / a) ** 2 + (dy / b) ** 2)
        return -min(1.0 - e, (p.z - low) / (0.05 * s))
    level_cut(bm, collar, COLLAR, layer)
    return bm


# ------------------------------------------------------------------------------------------- tissu

def neighbours(mesh):
    n = [[] for _ in mesh.vertices]
    for e in mesh.edges:
        a, b = e.vertices
        n[a].append(b)
        n[b].append(a)
    return n


def border_distance(mesh, sources):
    """Distance le long de la surface (arêtes) depuis un ensemble de sommets."""
    dist = np.full(len(mesh.vertices), np.inf)
    nb = neighbours(mesh)
    co = [v.co.copy() for v in mesh.vertices]
    heap = []
    for i in sources:
        dist[i] = 0.0
        heap.append((0.0, i))
    heapq.heapify(heap)
    while heap:
        d, i = heapq.heappop(heap)
        if d > dist[i]:
            continue
        for j in nb[i]:
            nd = d + (co[i] - co[j]).length
            if nd < dist[j]:
                dist[j] = nd
                heapq.heappush(heap, (nd, j))
    return dist


def relax(piece, fr, border):
    """Tissu tendu : décollé de la peau, lissé en membrane (il enjambe les creux) ; renvoie le déplacement de chaque
    sommet (appliqué ensuite à la forme de base et à chacune des formes)."""
    mesh = piece.data
    s = fr.s
    base = np.array([v.co for v in mesh.vertices])
    normals = np.array([v.normal for v in mesh.vertices])
    # Voisins en tableaux (moyenne vectorisée).
    edges = np.array([e.vertices[:] for e in mesh.edges])
    src = np.concatenate([edges[:, 0], edges[:, 1]])
    dst = np.concatenate([edges[:, 1], edges[:, 0]])
    count = np.bincount(src, minlength=len(base)).astype(float)[:, None]
    count[count == 0] = 1.0

    def mean(p):
        avg = np.zeros_like(p)
        np.add.at(avg, src, p[dst])
        return avg / count
    # Surface de départ lissée sans rétrécir (Taubin) : les petits creux (nombril, tétons, colonne) disparaissent, les
    # grandes formes restent ; le tissu s'appuie dessus, jamais en dessous de la vraie peau (aisance ci-dessous).
    smooth = base.copy()
    for _ in range(40):
        smooth += 0.5 * (mean(smooth) - smooth)
        smooth -= 0.53 * (mean(smooth) - smooth)
    lift = np.maximum(0.0, np.einsum("ij,ij->i", smooth - base, normals))
    # Aisance minimale : collée au cou, 7 mm sur la poitrine, jusqu'à 2 cm à l'ourlet ; manches un peu évasées.
    ease = np.empty(len(base))
    for i, p in enumerate(base):
        drop = np.clip((fr.chest_z - p[2]) / max(1e-3, fr.chest_z - fr.hip_z), 0.0, 1.0)
        ease[i] = (0.009 + 0.013 * drop ** 1.5) * s
        arm = abs(p[0]) > 0.17 * s and p[2] > fr.chest_z - 0.12 * s
        if arm:
            ease[i] = 0.010 * s
    ease[border == COLLAR] = 0.003 * s
    ease = ease + lift
    pos = base + normals * ease[:, None]
    fixed_collar = border == COLLAR
    for _ in range(1500):
        avg = mean(pos)
        new = pos + 0.5 * (avg - pos)
        # Seule la part perpendiculaire à la peau compte : le tissu ne glisse pas sur le corps (sinon les manches et
        # l'ourlet remontent) ; dans un creux la moyenne des voisins le soulève, sur une bosse l'aisance le retient.
        h = np.maximum(ease, np.einsum("ij,ij->i", new - base, normals))
        h[fixed_collar] = ease[fixed_collar]
        pos = base + normals * h[:, None]
    return pos - base


def apply_offset(piece, offset):
    mesh = piece.data
    keys = mesh.shape_keys.key_blocks if mesh.shape_keys else []
    for k in keys:
        co = np.empty(len(k.data) * 3)
        k.data.foreach_get("co", co)
        k.data.foreach_set("co", (co.reshape(-1, 3) + offset).ravel())
    co = np.empty(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get("co", co)
    mesh.vertices.foreach_set("co", (co.reshape(-1, 3) + offset).ravel())
    mesh.update()


def lips(piece, depth):
    """Retour du tissu vers la peau à chaque bord : l'épaisseur se voit, le dessous ne laisse jamais de jour."""
    bm = bmesh.new()
    bm.from_mesh(piece.data)
    bm.normal_update()
    edges = [e for e in bm.edges if len(e.link_faces) == 1]
    normals = {v: v.normal.copy() for e in edges for v in e.verts}
    shapes = list(bm.verts.layers.shape.values())
    res = bmesh.ops.extrude_edge_only(bm, edges=edges)
    new = [g for g in res["geom"] if isinstance(g, bmesh.types.BMVert)]
    # Chaque nouveau sommet vient du sommet de bord le plus proche (même position avant déplacement).
    for v in new:
        src = min(normals, key=lambda u: (u.co - v.co).length_squared)
        d = -normals[src] * depth
        v.co += d
        for layer in shapes:
            v[layer] = v[layer] + d
    bm.to_mesh(piece.data)
    bm.free()
    piece.data.update()


# ------------------------------------------------------------------------------------------- matière

def add_attr(mesh, name, values):
    a = mesh.attributes.new(name, "FLOAT", "POINT")
    a.data.foreach_set("value", np.asarray(values, dtype=np.float32))


def fields(piece, fr, border):
    """Attributs lus par la matière à cuire : distance aux bords (bord-côte, piqûres), position autour de l'encolure
    (côtes), lignes de couture (épaules, emmanchures, côtés)."""
    mesh = piece.data
    co = np.array([v.co for v in mesh.vertices])
    s = fr.s
    d_collar = border_distance(mesh, np.where(border == COLLAR)[0])
    d_hem = border_distance(mesh, np.where((border == HEM) | (border == SLEEVE))[0])
    add_attr(mesh, "d_collar", np.minimum(d_collar, 1.0) / s)
    add_attr(mesh, "d_hem", np.minimum(d_hem, 1.0) / s)
    ang = np.arctan2(co[:, 0], -(co[:, 1] - fr.neck_c.y))
    add_attr(mesh, "rib_c", np.cos(ang))
    add_attr(mesh, "rib_s", np.sin(ang))
    # Couture d'épaule : plan vertical qui passe par le milieu du cou, de l'encolure au bout de l'épaule.
    add_attr(mesh, "seam_shoulder", (co[:, 1] - (fr.neck_c.y + 0.012 * s)) / s)
    # Emmanchures : plan perpendiculaire au bras à la tête de l'humérus (côté du bras seulement).
    arm = np.zeros(len(co))
    for side, (head, tail) in fr.arms.items():
        axis = np.array((tail - head).normalized())
        at = np.array(head) + axis * 0.035 * s
        d = (co - at) @ axis
        mask = (np.sign(co[:, 0]) == (1 if side == "l" else -1)) & (np.abs(co[:, 0]) > abs(head.x) - 0.03 * s)
        arm[mask] = d[mask]
    add_attr(mesh, "seam_arm", arm / s)
    # Coutures de côté : plan vertical sous l'aisselle, à mi-profondeur du tronc.
    add_attr(mesh, "seam_side", (co[:, 1] - 0.01 * s) / s)
    add_attr(mesh, "abs_x", np.abs(co[:, 0]) / s)
    add_attr(mesh, "height", (co[:, 2] - fr.hip_z) / s)


def node(nt, kind, loc, **inputs):
    n = nt.nodes.new(kind)
    n.location = loc
    for k, v in inputs.items():
        n.inputs[k].default_value = v
    return n


def math_node(nt, op, a, b=None, loc=(0, 0)):
    n = nt.nodes.new("ShaderNodeMath")
    n.operation = op
    n.location = loc
    for idx, val in enumerate((a, b)):
        if val is None:
            continue
        if isinstance(val, (int, float)):
            n.inputs[idx].default_value = val
        else:
            nt.links.new(val, n.inputs[idx])
    return n.outputs[0]


def attr(nt, name):
    n = nt.nodes.new("ShaderNodeAttribute")
    n.attribute_name = name
    n.attribute_type = "GEOMETRY"
    return n.outputs["Fac"]


def line(nt, value, center, width):
    """1 sur une bande |value - center| < width (bords adoucis), 0 ailleurs."""
    d = math_node(nt, "ABSOLUTE", math_node(nt, "SUBTRACT", value, center))
    return math_node(nt, "SUBTRACT", 1.0, math_node(nt, "MINIMUM", 1.0, math_node(nt, "DIVIDE", d, width)))


def bake_material(piece):
    """Matière procédurale (relief et teinte) à cuire : bord-côte, piqûres, coutures."""
    mat = bpy.data.materials.new("tee_cuisson")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    dc, dh = attr(nt, "d_collar"), attr(nt, "d_hem")
    # Bord-côte de l'encolure (1,7 cm) : côtes verticales tous les 3,5 mm (angle autour du cou).
    ang = math_node(nt, "ARCTAN2", attr(nt, "rib_s"), attr(nt, "rib_c"))
    ribs = math_node(nt, "SINE", math_node(nt, "MULTIPLY", ang, 120.0))
    in_rib = math_node(nt, "LESS_THAN", dc, 0.017)
    rib_h = math_node(nt, "MULTIPLY", math_node(nt, "MULTIPLY", ribs, 0.5), in_rib)
    # Piqûres : double piqûre à 2 et 2,6 cm des ourlets, simple sous le bord-côte (piqûre = petit creux).
    stitches = [line(nt, dh, 0.020, 0.0007), line(nt, dh, 0.026, 0.0007), line(nt, dc, 0.019, 0.0007)]
    st = stitches[0]
    for other in stitches[1:]:
        st = math_node(nt, "MAXIMUM", st, other)
    # Coutures : épaule (au-dessus de l'aisselle), emmanchures, côtés (sous l'aisselle) ; creux + léger bourrelet.
    shoulder_zone = math_node(nt, "GREATER_THAN", attr(nt, "height"), 0.42)
    side_zone = math_node(nt, "MULTIPLY", math_node(nt, "LESS_THAN", attr(nt, "height"), 0.40),
                          math_node(nt, "GREATER_THAN", attr(nt, "abs_x"), 0.10))
    seam = math_node(nt, "MAXIMUM",
                     math_node(nt, "MULTIPLY", line(nt, attr(nt, "seam_shoulder"), 0.0, 0.0012), shoulder_zone),
                     math_node(nt, "MAXIMUM", line(nt, attr(nt, "seam_arm"), 0.0, 0.0012),
                               math_node(nt, "MULTIPLY", line(nt, attr(nt, "seam_side"), 0.0, 0.0012), side_zone)))
    ridge = math_node(nt, "MAXIMUM",
                      math_node(nt, "MULTIPLY", line(nt, attr(nt, "seam_shoulder"), 0.0, 0.006), shoulder_zone),
                      math_node(nt, "MAXIMUM", line(nt, attr(nt, "seam_arm"), 0.0, 0.006),
                                math_node(nt, "MULTIPLY", line(nt, attr(nt, "seam_side"), 0.0, 0.006), side_zone)))
    # Ourlet replié : une bosse sur les 2,4 premiers cm.
    fold = math_node(nt, "MULTIPLY", math_node(nt, "LESS_THAN", dh, 0.024), 0.35)
    height = math_node(nt, "ADD", rib_h, fold)
    height = math_node(nt, "ADD", height, math_node(nt, "MULTIPLY", ridge, 0.25))
    height = math_node(nt, "SUBTRACT", height, math_node(nt, "MULTIPLY", st, 0.6))
    height = math_node(nt, "SUBTRACT", height, math_node(nt, "MULTIPLY", seam, 0.9))
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.6
    bump.inputs["Distance"].default_value = 0.002
    nt.links.new(height, bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    # Teinte : blanc, piqûres et coutures un rien plus sombres (fil et ombre du creux).
    shade = math_node(nt, "SUBTRACT", 1.0, math_node(nt, "MULTIPLY", math_node(nt, "MAXIMUM", st, seam), 0.10))
    rgb = nt.nodes.new("ShaderNodeCombineColor")
    for k, ch in enumerate(WHITE):
        nt.links.new(math_node(nt, "MULTIPLY", shade, ch), rgb.inputs[k])
    nt.links.new(rgb.outputs[0], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.9
    return mat, nt, bsdf, rgb


def bake(piece, body, set_id):
    """Cuisson (Cycles) dans les coordonnées de texture du tee-shirt : couleur × ombre ambiante, carte normale."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 32
    mat, nt, bsdf, rgb = bake_material(piece)
    piece.data.materials.clear()
    piece.data.materials.append(mat)
    images = {}
    for kind in ("color", "ao", "normal"):
        img = bpy.data.images.new(f"tee_{kind}", TEX, TEX, alpha=False, float_buffer=False)
        if kind == "normal":
            img.colorspace_settings.name = "Non-Color"
        images[kind] = img
    tex = nt.nodes.new("ShaderNodeTexImage")
    nt.nodes.active = tex
    bpy.ops.object.select_all(action="DESELECT")
    piece.select_set(True)
    bpy.context.view_layer.objects.active = piece
    body.hide_render = False   # le corps fait de l'ombre (aisselles, sous la poitrine)
    bake_set = scene.render.bake
    bake_set.margin = 8
    # Couleur : émission de la teinte (sans éclairage).
    emit = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(rgb.outputs[0], emit.inputs["Color"])
    out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    keep_link = out.inputs["Surface"].links[0].from_socket
    nt.links.new(emit.outputs[0], out.inputs["Surface"])
    tex.image = images["color"]
    scene.cycles.samples = 1
    bpy.ops.object.bake(type="EMIT")
    nt.links.new(keep_link, out.inputs["Surface"])
    tex.image = images["ao"]
    scene.world = scene.world or bpy.data.worlds.new("w")
    scene.cycles.samples = 128
    bpy.ops.object.bake(type="AO")
    scene.cycles.samples = 1
    tex.image = images["normal"]
    bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT")
    # Couleur finale = teinte × ombre ambiante adoucie (le moteur ajoute la sienne à l'écran).
    col = np.array(images["color"].pixels[:]).reshape(-1, 4)
    ao = np.array(images["ao"].pixels[:]).reshape(-1, 4)[:, :1]
    col[:, :3] *= 0.72 + 0.28 * ao
    final = bpy.data.images.new(f"{ITEM}_couleur", TEX, TEX, alpha=False)
    final.pixels = col.ravel()
    for img, name in ((final, "couleur"), (images["normal"], "relief")):
        img.filepath_raw = os.path.join(bpy.app.tempdir, f"{set_id}_{name}.png")
        img.file_format = "PNG"
        img.save()
    # Matière exportée : couleur + relief.
    out_mat = bpy.data.materials.new(f"{ITEM}_matiere")
    out_mat.use_nodes = True
    ont = out_mat.node_tree
    obsdf = next(n for n in ont.nodes if n.type == "BSDF_PRINCIPLED")
    ctex = ont.nodes.new("ShaderNodeTexImage")
    ctex.image = final
    ont.links.new(ctex.outputs["Color"], obsdf.inputs["Base Color"])
    ntex = ont.nodes.new("ShaderNodeTexImage")
    ntex.image = images["normal"]
    nmap = ont.nodes.new("ShaderNodeNormalMap")
    ont.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
    ont.links.new(nmap.outputs["Normal"], obsdf.inputs["Normal"])
    obsdf.inputs["Roughness"].default_value = 0.9
    out_mat.diffuse_color = (*WHITE, 1.0)
    piece.data.materials.clear()
    piece.data.materials.append(out_mat)


# ------------------------------------------------------------------------------------------- fabrication

def build(set_id, preview):
    if not os.path.exists(os.path.join(OUT, set_id, "body.glb")):
        return None
    rig, body = load(set_id)
    fr = Frame(rig, body)
    bm = cut_shirt(body, fr)
    piece = body.copy()
    piece.data = body.data.copy()
    piece.name = f"top_{ITEM}"
    bpy.context.scene.collection.objects.link(piece)
    bm.to_mesh(piece.data)
    bm.free()
    mesh = piece.data
    if "custom_normal" in mesh.attributes:
        mesh.attributes.remove(mesh.attributes["custom_normal"])
    mesh.update()
    border = np.zeros(len(mesh.vertices), dtype=np.int32)
    mesh.attributes["bord"].data.foreach_get("value", border)
    # Peau cachée : sommets du corps sous le tissu, à plus de deux rangs du bord.
    hidden = []
    tags = mesh.attributes.get("_BODYVERT")
    if tags:
        values = np.empty(len(mesh.vertices), dtype=np.float32)
        tags.data.foreach_get("value", values)
        near = border_distance(mesh, np.where(border > 0)[0])
        hidden = sorted({int(round(values[i])) for i in range(len(values))
                         if near[i] > 0.025 * fr.s and border[i] == 0})
        mesh.attributes.remove(tags)
    apply_offset(piece, relax(piece, fr, border))
    lips(piece, 0.004 * fr.s)
    border = np.zeros(len(mesh.vertices), dtype=np.int32)
    mesh.attributes["bord"].data.foreach_get("value", border)
    # Coordonnées de texture propres au tee-shirt (densité régulière), à la place de celles de la peau.
    bpy.ops.object.select_all(action="DESELECT")
    piece.select_set(True)
    bpy.context.view_layer.objects.active = piece
    for uv in list(mesh.uv_layers)[1:]:
        mesh.uv_layers.remove(uv)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(70), island_margin=0.004, scale_to_bounds=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    fields(piece, fr, border)
    bake(piece, body, set_id)
    for name in [a.name for a in mesh.attributes if a.name in ("bord", "d_collar", "d_hem", "rib_c", "rib_s",
                                                                  "seam_shoulder", "seam_arm", "seam_side", "abs_x",
                                                                  "height")]:
        mesh.attributes.remove(mesh.attributes[name])
    piece.modifiers.clear()
    for m in body.modifiers:
        if m.type == "ARMATURE":
            mod = piece.modifiers.new("Armature", "ARMATURE")
            mod.object = rig
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    piece.select_set(True)
    bpy.context.view_layer.objects.active = rig
    out = os.path.join(OUT, set_id, f"top_{ITEM}.glb")
    body.select_set(False)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_apply=False,
                              export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
                              export_attributes=False, export_yup=True, export_image_format="AUTO")
    print(f"[tee-shirt] {set_id} : {len(mesh.vertices)} sommets, {len(hidden)} sommets de peau cachés")
    if set_id == "m_adult":
        render_thumb(piece, body)
    if preview and set_id.endswith("_adult"):
        render(preview, set_id, fr)
    return hidden


def studio(scene):
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in
        bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE"
    world = scene.world or bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.8, 0.8, 0.82, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    if "sun" not in bpy.data.objects:
        sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sun.data.energy = 3.5
        sun.rotation_euler = (math.radians(50), math.radians(-20), math.radians(-30))
        scene.collection.objects.link(sun)
    cam = scene.camera or bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    if cam.name not in scene.collection.objects:
        scene.collection.objects.link(cam)
    scene.camera = cam
    return cam


def render_thumb(piece, body):
    """Vignette du créateur (256 px, fond transparent) : le tee-shirt seul, de face."""
    scene = bpy.context.scene
    cam = studio(scene)
    body.hide_render = True
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 256
    pts = np.array([piece.matrix_world @ v.co for v in piece.data.vertices])
    lo, hi = pts.min(axis=0), pts.max(axis=0)
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = float(max(hi[0] - lo[0], hi[2] - lo[2])) * 1.08
    mid = Vector(((lo + hi) / 2).tolist())
    cam.location = mid + Vector((0.0, -4.0, 0.0))
    cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = os.path.join(OUT, "thumbs", f"top_{ITEM}.png")
    bpy.ops.render.render(write_still=True)
    body.hide_render = False
    scene.render.film_transparent = False
    cam.data.type = "PERSP"


def render(folder, set_id, fr):
    scene = bpy.context.scene
    cam = studio(scene)
    scene.render.resolution_x, scene.render.resolution_y = 800, 1000
    cam.data.lens = 85
    target = Vector((0, 0, fr.chest_z - 0.12 * fr.s))
    for label, yaw in (("face", 0), ("34", 35), ("dos", 180)):
        a = math.radians(yaw)
        cam.location = target + Vector((math.sin(a) * 3.2, -math.cos(a) * 3.2, 0.15)) * fr.s
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(folder, f"tee_{set_id}_{label}.png")
        bpy.ops.render.render(write_still=True)


def update_catalog(done):
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    node = next(c for c in root.findall("Category") if c.get("id") == "top")
    item = next((i for i in node.findall("Item") if i.get("id") == ITEM), None)
    if item is None:
        item = ET.Element("Item", id=ITEM)
        node.insert(0, item)
    item.set("label", LABEL)
    item.set("sex", "".join(sorted({s[0].upper() for s in done})))
    order = ["child", "teen", "young_adult", "adult", "elder"]
    item.set("ages", " ".join(a for a in order if any(s.endswith(a) for s in done)))
    item.set("thumb", f"cas/thumbs/top_{ITEM}.png")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    sets = [a[4:] for a in args if a.startswith("set=")] or SETS
    preview = next((a[7:] for a in args if a.startswith("apercu=")), None)
    if preview:
        os.makedirs(preview, exist_ok=True)
    hidden_all, done = None, []
    for set_id in sets:
        hidden = build(set_id, preview)
        if hidden is None:
            continue
        done.append(set_id)
        hidden_all = set(hidden) if hidden_all is None else hidden_all & set(hidden)
    if set(done) == set(SETS):
        os.makedirs(os.path.join(OUT, "hide"), exist_ok=True)
        with open(os.path.join(OUT, "hide", f"top_{ITEM}.json"), "w", encoding="utf-8") as f:
            json.dump({"vertices": sorted(hidden_all or [])}, f)
        update_catalog(done)
    print("[tee-shirt] terminé :", ", ".join(done))


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        with open(os.path.join(PROJECT, "build", "teeshirt_erreur.txt"), "w", encoding="utf-8") as f:
            f.write(traceback.format_exc())
        raise
