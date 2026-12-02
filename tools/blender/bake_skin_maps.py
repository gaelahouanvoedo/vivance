"""Mesures du corps pour les peaux réalistes (chantier « personnages réalistes », étape 1 : la peau).

Lit le corps exporté d'un âge (assets/cas/<set>/body.glb), au repos, et écrit build/skin_maps/<set>.npz :
  - par sommet : position (m, Z haut, face vers -Y), normale, poids de l'os de la tête / du cou / des mains et des doigts,
    épaisseur (distance jusqu'à la face opposée, le long de la normale rentrante : oreilles, narines, doigts fins = lumière
    qui traverse), occlusion (part du ciel vue depuis le sommet, 48 rayons : creux des yeux, narines, oreilles, aisselles) ;
  - par triangle : indices des sommets et coordonnées de texture de ses trois coins (couture UV : un sommet peut avoir
    plusieurs UV).
tools/art/build_skins.py peint ensuite ces mesures dans l'espace de la texture (UV MakeHuman, communes à tous les âges).

  blender -b --factory-startup --python tools/blender/bake_skin_maps.py -- [f_adult m_adult …]
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "build", "skin_maps")
SETS = ["f_adult", "m_adult", "f_child", "m_child", "f_baby", "m_baby", "f_teen", "m_teen", "f_young_adult",
        "m_young_adult", "f_elder", "m_elder"]


def hemisphere(count):
    """Directions réparties sur l'hémisphère +Z (spirale de Fibonacci, pondérée en cosinus)."""
    dirs = []
    golden = math.pi * (3.0 - math.sqrt(5.0))
    for i in range(count):
        r = math.sqrt((i + 0.5) / count)
        a = i * golden
        dirs.append(Vector((r * math.cos(a), r * math.sin(a), math.sqrt(max(0.0, 1.0 - r * r)))))
    return dirs


def bake(set_id):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(PROJECT, "assets", "cas", set_id, "body.glb"))
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.data.materials
                and o.data.materials[0].name.endswith(".body"))
    mesh = body.data
    mesh.calc_loop_triangles()
    world = body.matrix_world
    nv = len(mesh.vertices)
    pos = np.array([world @ v.co for v in mesh.vertices], dtype=np.float32)
    rot = world.to_3x3()
    nrm = np.array([(rot @ v.normal).normalized() for v in mesh.vertices], dtype=np.float32)

    def weights(names):
        idx = {g.index for g in body.vertex_groups if g.name in names}
        w = np.zeros(nv, dtype=np.float32)
        for v in mesh.vertices:
            w[v.index] = sum(g.weight for g in v.groups if g.group in idx)
        return np.clip(w, 0.0, 1.0)

    fingers = [g.name for g in body.vertex_groups if any(g.name.startswith(f) for f in
                                                          ("index", "middle", "ring", "pinky", "thumb"))]
    head_w = weights({"head"})
    neck_w = weights({"neck_01"})
    hand_w = weights({"hand_l", "hand_r"})
    finger_w = weights(set(fingers))
    foot_w = weights({"foot_l", "foot_r", "ball_l", "ball_r"})

    tris = np.array([t.vertices[:] for t in mesh.loop_triangles], dtype=np.int32)
    uv_layer = mesh.uv_layers.active.data
    tri_uv = np.array([[uv_layer[li].uv[:] for li in t.loops] for t in mesh.loop_triangles], dtype=np.float32)

    verts = [Vector(p) for p in pos]
    bvh = BVHTree.FromPolygons(verts, [tuple(t) for t in tris], all_triangles=True)

    # Épaisseur : rayon rentrant depuis un point juste sous la surface, jusqu'à la face opposée (plafonné à 8 cm).
    thick = np.full(nv, 0.08, dtype=np.float32)
    for i in range(nv):
        n = Vector(nrm[i])
        hit = bvh.ray_cast(verts[i] - n * 0.0005, -n, 0.08)
        if hit[0] is not None:
            thick[i] = hit[3]

    # Occlusion : 48 rayons sur l'hémisphère de la normale, bloqués dans les 25 cm.
    dirs = hemisphere(48)
    occl = np.ones(nv, dtype=np.float32)
    for i in range(nv):
        n = Vector(nrm[i])
        t = n.orthogonal().normalized()
        b = n.cross(t)
        start = verts[i] + n * 0.0015
        open_sky = 0
        for d in dirs:
            ray = t * d.x + b * d.y + n * d.z
            if bvh.ray_cast(start, ray, 0.25)[0] is None:
                open_sky += 1
        occl[i] = open_sky / len(dirs)

    # Centres des globes oculaires (repères du visage) : modèle des yeux du même âge, un globe de chaque côté.
    eyes = np.zeros((2, 3), dtype=np.float32)
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(PROJECT, "assets", "cas", set_id, "eyes.glb"))
    for o in set(bpy.context.scene.objects) - before:
        if o.type != "MESH" or not o.vertex_groups:  # globes du squelette seulement (pas de maillage parasite)
            continue
        ev = np.array([o.matrix_world @ v.co for v in o.data.vertices], dtype=np.float32)
        for side, sel in enumerate((ev[:, 0] > 0, ev[:, 0] <= 0)):
            if sel.any():
                eyes[side] = ev[sel].mean(axis=0)

    attr = mesh.attributes.get("_BODYVERT")
    base_ids = np.array([d.value for d in attr.data], dtype=np.int32) if attr else np.arange(nv, dtype=np.int32)
    os.makedirs(OUT, exist_ok=True)
    np.savez_compressed(os.path.join(OUT, set_id + ".npz"), pos=pos, nrm=nrm, head=head_w, neck=neck_w, hand=hand_w,
                        finger=finger_w, foot=foot_w, thick=thick, occl=occl, tris=tris, tri_uv=tri_uv,
                        base_ids=base_ids, eyes=eyes)
    print(f"[bake_skin_maps] {set_id} : {nv} sommets, {len(tris)} triangles")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for set_id in argv or ["f_adult", "m_adult"]:
        bake(set_id)


main()
