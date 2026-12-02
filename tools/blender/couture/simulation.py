"""Simulation du tissu (moteur Cloth de Blender) : coutures refermées, tombé sous la gravité, collision avec le corps.

  - Corps : modificateur Collision (épaisseur extérieure de quelques millimètres, frottement : le tissu accroche
    comme sur la peau, il ne glisse pas sans fin).
  - Tissu : longueurs de repos = patron à plat (clé « repos »), ressorts de couture (arêtes isolées) qui tirent les bords
    l'un vers l'autre ; matières dans FABRICS (masse, raideurs, flexion).
  - Deux temps : d'abord la couture sans gravité (les pièces se joignent sans tomber), puis la gravité (le tombé).
  - Fin : maillage figé à la dernière image, points cousus fusionnés (la couture devient une vraie jonction), arêtes de
    couture retirées.
"""
import bmesh
import bpy

# Matières : masse par sommet (kg), raideurs (tension, compression, cisaillement), flexion, amortissement de l'air.
FABRICS = {
    "coton": {"mass": 0.15, "tension": 15.0, "compression": 15.0, "shear": 5.0, "bending": 0.5, "air": 1.0},
    "lin": {"mass": 0.18, "tension": 20.0, "compression": 20.0, "shear": 6.0, "bending": 1.2, "air": 1.0},
    "laine": {"mass": 0.25, "tension": 25.0, "compression": 25.0, "shear": 8.0, "bending": 2.0, "air": 1.0},
}


def run(obj, body, fabric="coton", sew_frames=20, drape_frames=60, report=print):
    scene = bpy.context.scene
    coll = body.modifiers.new("Collision", "COLLISION")
    body.collision.thickness_outer = 0.005
    body.collision.cloth_friction = 8.0
    body.collision.damping = 0.6
    cloth = obj.modifiers.new("Cloth", "CLOTH")
    s = cloth.settings
    f = FABRICS[fabric]
    s.quality = 12
    s.mass = f["mass"]
    s.tension_stiffness, s.compression_stiffness = f["tension"], f["compression"]
    s.shear_stiffness, s.bending_stiffness = f["shear"], f["bending"]
    s.air_damping = f["air"]
    s.rest_shape_key = obj.data.shape_keys.key_blocks["repos"]
    s.use_sewing_springs = True
    s.sewing_force_max = 0.0   # sans limite : le vêtement part monté (assemblage.join_seams), la couture tient
    c = cloth.collision_settings
    c.collision_quality = 6
    c.distance_min = 0.005
    c.use_self_collision = False
    total = sew_frames + drape_frames
    cloth.point_cache.frame_start = 1
    cloth.point_cache.frame_end = total
    scene.frame_start, scene.frame_end = 1, total
    # Couture sans gravité, puis tombé : influence de la gravité animée (changer un réglage en cours de route
    # remettrait la simulation à zéro).
    weights = s.effector_weights
    weights.gravity = 0.0
    weights.keyframe_insert("gravity", frame=1)
    weights.keyframe_insert("gravity", frame=sew_frames)
    weights.gravity = 1.0
    weights.keyframe_insert("gravity", frame=sew_frames + 8)
    for frame in range(1, total + 1):
        scene.frame_set(frame)
    # Maillage figé à la dernière image.
    depsgraph = bpy.context.evaluated_depsgraph_get()
    frozen = bpy.data.meshes.new_from_object(obj.evaluated_get(depsgraph))
    obj.modifiers.clear()
    old = obj.data
    obj.data = frozen
    bpy.data.meshes.remove(old)
    body.modifiers.remove(coll)
    # Coutures fermées : points cousus fusionnés, arêtes de couture (isolées) retirées.
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    sewing = [e for e in bm.edges if not e.link_faces]
    ends = list({v for e in sewing for v in e.verts})
    gaps = [e.calc_length() for e in sewing]
    layer = bm.edges.layers.int.get("couture")
    if layer is not None:   # écart restant par couture (repère les coutures qui ne se ferment pas)
        per = {}
        for e in sewing:
            per.setdefault(e[layer], []).append(e.calc_length())
        for sid, ls in sorted(per.items()):
            report(f"  couture {sid} : écart moyen {sum(ls) / len(ls) * 1000:.1f} mm, plus grand {max(ls) * 1000:.1f} mm")
    # Chaque paire cousue est soudée en son milieu, quel que soit l'écart restant : toute couture est fermée.
    targets = {}
    for e in sewing:
        a, b = e.verts
        a = targets.get(a, a)
        b = targets.get(b, b)
        if a is b:
            continue
        mid = (a.co + b.co) / 2
        a.co = mid
        targets[b] = a
    bmesh.ops.weld_verts(bm, targetmap={k: v for k, v in targets.items() if k is not v})
    loose = [e for e in bm.edges if not e.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="EDGES")
    bm.to_mesh(obj.data)
    bm.free()
    if gaps:
        report(f"  coutures : {len(gaps)} points, écart moyen avant fusion {sum(gaps) / len(gaps) * 1000:.1f} mm, "
               f"plus grand {max(gaps) * 1000:.1f} mm")
    return obj
