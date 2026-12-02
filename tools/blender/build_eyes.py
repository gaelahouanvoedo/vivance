"""Yeux réalistes (chantier « personnages réalistes », étape 2) : assets/cas/<set>/eyes.glb refaits.

Les yeux MakeHuman sont deux sphères de 48 sommets (facettes visibles en gros plan, iris peint à plat). Pour chaque âge :
  - deux globes lisses (48 x 32) sur la sphère de l'œil d'origine (moindres carrés), cornée bombée de 0,6 mm devant
    l'iris, son sommet 0,3 mm derrière celui de l'œil d'origine (jamais à travers les paupières) ;
  - coordonnées de texture en projection plane le long du regard (-Y) : centre = pupille, u = 0,5 + x / 2R
    (tools/art/paint_eyes.py peint l'iris avec les mêmes rayons ; mesh.frag lit l'iris à travers la cornée) ;
  - mêmes os (tête, poids 1) ; chaque forme du visage (écart des yeux, largeur de la tête…) reportée sur chaque globe
    comme le déplacement moyen qu'elle donne à l'œil d'origine (un globe ne change pas de taille).
Les modèles d'origine sont gardés une fois dans assets/source/eyes_makehuman/<set>_eyes.glb (refaire depuis eux).

  blender -b --factory-startup --python tools/blender/build_eyes.py -- [set …]
"""
import math
import os
import shutil
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SOURCE = os.path.join(PROJECT, "assets", "source", "eyes_makehuman")
SETS = ["f_baby", "m_baby", "f_child", "m_child", "f_teen", "m_teen", "f_young_adult", "m_young_adult", "f_adult",
        "m_adult", "f_elder", "m_elder"]
LOG = os.path.join(PROJECT, "build", "build_eyes.log")  # le lanceur de Blender ne transmet pas la sortie
SEGMENTS = 48
RINGS = 32
BULGE = 0.045        # hauteur de la cornée au centre, en rayons du globe (~0,6 mm)
CORNEA_ANGLE = 34.0  # demi-angle de la cornée (degrés depuis l'axe du regard)


def gaze_frame(gaze):
    """Repère (droite, regard, haut) d'un œil qui regarde vers gaze (Blender : Z haut, regard droit devant = -Y)."""
    g = gaze / np.linalg.norm(gaze)
    right = np.cross(g, np.array([0.0, 0.0, 1.0]))
    right /= np.linalg.norm(right)
    if right[0] < 0:
        right = -right
    up = np.cross(right, g)
    if up[2] < 0:
        up = -up
    return right, g, up


def globe(center, radius, front, gaze, inside=None):
    """Sommets, faces et UV d'un globe dont le pôle avant (pupille) regarde vers gaze. front : distance du centre au
    sommet de la cornée (celle de l'œil d'origine moins 0,3 mm). inside(direction) : distance du centre à la surface de
    l'œil d'origine dans cette direction ; le globe ne la dépasse jamais (moins 0,3 mm) : l'œil MakeHuman n'est pas une
    sphère parfaite, une sphère complète débordait sur les côtés et ressortait des paupières (œil « gonflé » de biais)."""
    shrink = front / radius - BULGE
    right, ahead, up = gaze_frame(gaze)
    verts, uvs = [], []
    for i in range(RINGS + 1):
        theta = math.pi * i / RINGS          # 0 : pôle avant (pupille), pi : arrière
        for j in range(SEGMENTS):
            phi = 2 * math.pi * j / SEGMENTS
            local = np.array([math.sin(theta) * math.cos(phi), math.cos(theta), math.sin(theta) * math.sin(phi)])
            d = right * local[0] + ahead * local[1] + up * local[2]
            deg = math.degrees(theta)
            bump = BULGE * max(0.0, 1.0 - (deg / CORNEA_ANGLE) ** 2) ** 1.5
            r = radius * (shrink + bump)
            if inside is not None:
                limit = inside(d)
                if limit is not None:
                    r = min(r, limit - 0.0003)
            verts.append(center + d * r)
            uvs.append((0.5 + 0.5 * local[0], 0.5 + 0.5 * local[2]))
            if i == 0 or i == RINGS:
                break  # un seul sommet aux pôles
    faces = []

    def idx(i, j):
        if i == 0:
            return 0
        if i == RINGS:
            return 1 + (RINGS - 1) * SEGMENTS
        return 1 + (i - 1) * SEGMENTS + (j % SEGMENTS)

    for j in range(SEGMENTS):
        faces.append((idx(0, 0), idx(1, j + 1), idx(1, j)))
    for i in range(1, RINGS - 1):
        for j in range(SEGMENTS):
            faces.append((idx(i, j), idx(i, j + 1), idx(i + 1, j + 1), idx(i + 1, j)))
    for j in range(SEGMENTS):
        faces.append((idx(RINGS - 1, j), idx(RINGS - 1, j + 1), idx(RINGS, 0)))
    return np.array(verts), faces, uvs


def log(text):
    print(text)
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(text + "\n")


# Centres des deux iris dans la texture MakeHuman d'origine (UV Blender, v vers le haut).
IRIS_UV = ((0.7007, 0.6982), (0.2849, 0.2861))  # centres des pupilles mesurés dans brown.png


def iris_points(obj):
    """Points du maillage d'origine où tombe le centre de chaque iris de sa texture : la vraie direction du regard (pas
    exactement droit devant : elle suit l'ouverture des paupières)."""
    mesh = obj.data
    mesh.calc_loop_triangles()
    uv = mesh.uv_layers.active.data
    found = []
    for target in IRIS_UV:
        t = np.array(target)
        for tri in mesh.loop_triangles:
            a, b, c = (np.array(uv[li].uv[:]) for li in tri.loops)
            m = np.array([b - a, c - a]).T
            if abs(np.linalg.det(m)) < 1e-12:
                continue
            w1, w2 = np.linalg.solve(m, t - a)
            if w1 >= -1e-4 and w2 >= -1e-4 and w1 + w2 <= 1 + 1e-4:
                p = [np.array(mesh.vertices[v].co[:]) for v in tri.vertices]
                found.append(p[0] + w1 * (p[1] - p[0]) + w2 * (p[2] - p[0]))
    return found


def fit_sphere(points):
    """Sphère des moindres carrés (centre, rayon) : la moyenne des sommets est décalée vers l'avant, plus dense."""
    a = np.hstack([2 * points, np.ones((len(points), 1))])
    b = (points ** 2).sum(axis=1)
    sol = np.linalg.lstsq(a, b, rcond=None)[0]
    center = sol[:3]
    return center, float(np.sqrt(sol[3] + center @ center))


def build(set_id):
    os.makedirs(SOURCE, exist_ok=True)
    target = os.path.join(PROJECT, "assets", "cas", set_id, "eyes.glb")
    original = os.path.join(SOURCE, set_id + "_eyes.glb")
    if not os.path.exists(original):
        shutil.copy2(target, original)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=original)
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    old = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    keys = old.data.shape_keys.key_blocks
    basis = np.array([v.co for v in keys[0].data])
    sides = [basis[:, 0] > 0, basis[:, 0] <= 0]
    # Surface de l'œil d'origine (les deux globes) : lancer de rayon depuis le centre de chaque œil.
    irises = iris_points(old)
    tree = BVHTree.FromPolygons([Vector(p) for p in basis], [tuple(p.vertices) for p in old.data.polygons])

    # Regard de chaque œil : vers le centre de son iris d'origine ; puis rendu symétrique (moyenne en miroir des deux
    # yeux : la mesure sur la texture différait de quelques degrés d'un œil à l'autre, le personnage louchait).
    gazes = []
    for s, sel in enumerate(sides):
        c, _ = fit_sphere(basis[sel])
        mine = [p for p in irises if (p[0] > 0) == (s == 0)]
        g = (np.mean(mine, axis=0) - c) if mine else np.array([0.0, -1.0, 0.0])
        gazes.append(g / np.linalg.norm(g))
    outward = (gazes[0][0] - gazes[1][0]) * 0.5
    tilt = (gazes[0][2] + gazes[1][2]) * 0.5
    gazes = [np.array([outward, -1.0, tilt]), np.array([-outward, -1.0, tilt])]

    verts, faces, uvs, owner = [], [], [], []
    frames = []
    for s, sel in enumerate(sides):
        c, r = fit_sphere(basis[sel])
        log(f"[build_eyes] {set_id} œil {s} : centre {c}, rayon {r * 1000:.1f} mm (moyenne {basis[sel].mean(axis=0)})")
        front = float(c[1] - basis[sel][:, 1].min()) - 0.0003
        def inside(d, c=c):
            hit = tree.ray_cast(Vector(c), Vector(d), 0.05)
            return hit[3] if hit[0] is not None else None

        gaze = gazes[s]
        log(f"[build_eyes] {set_id} œil {s} : regard {gaze / np.linalg.norm(gaze)}")
        v, f, uv = globe(c, r, front, gaze, inside)
        offset = len(verts)
        verts.extend(v.tolist())
        faces.extend([tuple(i + offset for i in face) for face in f])
        uvs.extend(uv)
        owner.extend([s] * len(v))
        frames.append((c, r))
    owner = np.array(owner)
    verts = np.array(verts)

    mesh = bpy.data.meshes.new("eyes")
    mesh.from_pydata(verts.tolist(), [], faces)
    mesh.update()
    layer = mesh.uv_layers.new(name="UVMap")
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            layer.data[li].uv = uvs[mesh.loops[li].vertex_index]
    for poly in mesh.polygons:
        poly.use_smooth = True

    obj = bpy.data.objects.new("Human.eyes", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = rig
    group = obj.vertex_groups.new(name="head")
    group.add(list(range(len(verts))), 1.0, "REPLACE")
    mod = obj.modifiers.new("Armature", "ARMATURE")
    mod.object = rig

    # Matière : l'iris peint (le jeu remplace la texture par la couleur choisie).
    mat = bpy.data.materials.new("Human.eyes")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(PROJECT, "assets", "cas", "eyes", "brown.png"))
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    mesh.materials.append(mat)

    # Formes : déplacement et échelle de chaque globe.
    obj.shape_key_add(name="Basis", from_mix=False)
    for key in keys[1:]:
        k = np.array([v.co for v in key.data])
        new = verts.copy()
        for s, sel in enumerate(sides):
            # Déplacement moyen de l'œil d'origine, sans changer la taille du globe : la largeur de la tête étire l'œil
            # MakeHuman en largeur, ce qu'une sphère ajustée prenait pour un globe 20 % plus gros, sorti des paupières.
            mine = owner == s
            new[mine] = verts[mine] + (k[sel].mean(axis=0) - basis[sel].mean(axis=0))
        block = obj.shape_key_add(name=key.name, from_mix=False)
        for i, co in enumerate(new):
            block.data[i].co = co

    bpy.data.objects.remove(old, do_unlink=True)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(
        filepath=target, export_format="GLB", use_selection=True, export_apply=False,
        export_animations=False, export_skins=True, export_morph=True, export_morph_normal=False,
        export_yup=True, export_image_format="JPEG")
    log(f"[build_eyes] {set_id} : {len(verts)} sommets, {len(keys) - 1} formes")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for set_id in argv or SETS:
        build(set_id)


main()
