"""Statues et sculptures faites avec nos personnages (pièces du créateur : corps, tenue, coiffure). Les pièces sont
importées avec leur squelette, posées (chaque os tourné vers une direction voulue), figées (modificateur d'armature
appliqué), réunies en un seul bloc d'une seule matière (pierre, marbre, bronze), mises à l'échelle et posées.

  stone_figure(collection, x, z, base, height)   statue du parc : femme en pierre, bras levé tenant la sphère dorée
  sculpture_into(m, x, z, base, height, facing, folder, pieces, pose, color)
                                                 sculpture d'un musée, ajoutée à un MeshBuilder (élément fixe)
  (coordonnées du jeu : x, z au sol, base = hauteur du dessus du socle)
"""
import math
import os

import bpy
from mathutils import Matrix, Vector

from .common import material, to_blender

CAS_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cas"))
PIECES = ("body.glb", "outfit_elvs_halter_dress_long.glb", "hair_elvs_braid_bun.glb")
# Pose (repère de l'armature : x = gauche du personnage, -y = devant, z = haut) : direction voulue de chaque os.
POSE = (
    ("upperarm_r", (-0.28, -0.12, 1.0)),
    ("lowerarm_r", (-0.08, -0.18, 1.0)),
    ("hand_r", (0.0, -0.05, 1.0)),
    ("upperarm_l", (0.2, 0.02, -1.0)),
    ("lowerarm_l", (0.12, -0.3, -1.0)),
    ("hand_l", (0.05, -0.2, -1.0)),
    ("head", (0.0, -0.12, 1.0)),
)


def _aim(arm, name, direction):
    """Tourne l'os pour qu'il pointe dans la direction voulue (repère de l'armature), sans toucher à sa base."""
    pb = arm.pose.bones[name]
    bpy.context.view_layer.update()
    head = pb.head.copy()
    current = (pb.tail - pb.head).normalized()
    turn = current.rotation_difference(Vector(direction).normalized()).to_matrix().to_4x4()
    pb.matrix = Matrix.Translation(head) @ turn @ Matrix.Translation(-head) @ pb.matrix
    bpy.context.view_layer.update()


def _posed(folder, pieces, pose):
    """Importe les pièces, les pose et les fige en un seul objet ; renvoie (objet, point au bout de la main droite)."""
    before = set(bpy.data.objects)
    for piece in pieces:
        bpy.ops.import_scene.gltf(filepath=os.path.join(CAS_ROOT, folder, piece))
    new = [o for o in bpy.data.objects if o not in before]
    arms = [o for o in new if o.type == "ARMATURE"]
    meshes = [o for o in new if o.type == "MESH"]
    rig = arms[0]  # toutes les pièces sur le même squelette posé
    for name, direction in pose:
        _aim(rig, name, direction)
    hand = rig.pose.bones["hand_r"]
    hand_tip = rig.matrix_world @ (hand.tail + (hand.tail - hand.head).normalized() * 0.1)
    for m in meshes:
        if m.data.shape_keys:
            m.shape_key_clear()
        for mod in m.modifiers:
            if mod.type == "ARMATURE":
                mod.object = rig
        bpy.context.view_layer.objects.active = m
        for mod in list(m.modifiers):
            bpy.ops.object.modifier_apply(modifier=mod.name)
        m.parent = None
    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.join()
    figure = meshes[0]
    figure.matrix_world = Matrix.Identity(4)
    for name in [o.name for o in arms]:
        bpy.data.objects.remove(bpy.data.objects[name], do_unlink=True)
    for o in list(bpy.data.objects):
        if o.type == "EMPTY" and o not in before:
            bpy.data.objects.remove(o, do_unlink=True)
    return figure, hand_tip


def _placement(figure, x, z, base, height, facing, extra_top=0.0):
    low = min(v.co.z for v in figure.data.vertices)
    top = max(max(v.co.z for v in figure.data.vertices), extra_top)
    scale = height / (top - low)
    place = Matrix.Translation(to_blender(x, z, base)) @ Matrix.Rotation(math.pi + facing, 4, "Z") @ \
        Matrix.Scale(scale, 4) @ Matrix.Translation((0.0, 0.0, -low))
    return place, scale


def stone_figure(collection, x, z, base, height=6.6, facing=0.0):
    """Figure en pierre (matériau « statue ») et sa sphère dorée ; facing : rotation (radians) autour de la verticale,
    0 = tournée vers -z du jeu (le côté de la plaque)."""
    figure, sphere_at = _posed("f_adult", PIECES, POSE)
    figure.name = "Statue_Figure"
    figure.data.materials.clear()
    figure.data.materials.append(material("statue"))
    for p in figure.data.polygons:
        p.material_index = 0
        p.use_smooth = True
    place, scale = _placement(figure, x, z, base, height, facing, sphere_at.z + 0.12)
    figure.data.transform(place)
    for c in list(figure.users_collection):
        c.objects.unlink(figure)
    collection.objects.link(figure)
    # La lumière : sphère dorée dans la main levée.
    center = place @ Vector((sphere_at.x, sphere_at.y, sphere_at.z))
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.12 * scale, location=center, segments=24, ring_count=14)
    ball = bpy.context.active_object
    ball.name = "Statue_Lumiere"
    ball.data.materials.append(material("gold"))
    for p in ball.data.polygons:
        p.use_smooth = True
    for c in list(ball.users_collection):
        c.objects.unlink(ball)
    collection.objects.link(ball)
    return figure, ball


def sculpture_into(m, x, z, base, height, facing, folder, pieces, pose, color):
    """Sculpture d'un seul matériau (couleur de la palette) ajoutée au MeshBuilder m (modèle d'un élément fixe)."""
    figure, _ = _posed(folder, pieces, pose)
    place, _ = _placement(figure, x, z, base, height, facing)
    figure.data.transform(place)
    verts = [v.co.copy() for v in figure.data.vertices]
    faces = [tuple(p.vertices) for p in figure.data.polygons]
    m.add(verts, faces, color)
    mesh = figure.data
    bpy.data.objects.remove(figure, do_unlink=True)
    bpy.data.meshes.remove(mesh)
