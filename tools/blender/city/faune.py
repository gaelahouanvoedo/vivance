"""Faune : mouette, moineau, papillon. Chaque animal est un modèle animé à part (squelette + animation « Vol »),
exporté dans assets/city/faune/<nom>.glb. Le moteur les fait voler (vols de mouettes au-dessus de la mer,
moineaux entre les arbres, papillons autour des massifs fleuris).
Orientation : l'animal regarde vers -Z du jeu (le nord), ailes le long de X ; origine au centre du corps."""
import math

import bpy

from .common import MeshBuilder

FPS = 24


def _armature(collection, name, wing_root, wing_tip, body_length):
    data = bpy.data.armatures.new(name + "_Squelette")
    arm = bpy.data.objects.new(name, data)
    collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    body = data.edit_bones.new("Corps")
    body.head, body.tail = (0.0, -body_length / 2, 0.0), (0.0, body_length / 2, 0.0)
    for side, sign in (("L", -1.0), ("R", 1.0)):
        wing = data.edit_bones.new("Aile." + side)
        wing.head, wing.tail = (sign * wing_root, 0.0, 0.0), (sign * wing_tip, 0.0, 0.0)
        wing.roll = 0.0
        wing.parent = body
    bpy.ops.object.mode_set(mode="OBJECT")
    return arm


def _flap(arm, up, down, frames):
    """Battement d'ailes en boucle : haut, bas, haut (le sens de rotation est déduit des axes des os)."""
    # L'action est créée par la première clé (compatible avec les actions « en couches » de Blender 4.4+).
    for side in ("L", "R"):
        bone = arm.data.bones["Aile." + side]
        sign = 1.0 if bone.matrix_local.col[2].z > 0 else -1.0  # une rotation + autour de X lève l'aile vers Z local
        pb = arm.pose.bones["Aile." + side]
        pb.rotation_mode = "XYZ"
        for frame, angle in ((0, up), (frames // 2, down), (frames, up)):
            pb.rotation_euler = (sign * math.radians(angle), 0.0, 0.0)
            pb.keyframe_insert("rotation_euler", frame=frame)
    arm.animation_data.action.name = arm.name + "_Vol"
    arm.animation_data.action.use_fake_user = True


def _rig(collection, b, name, wing_root, wing_tip, body_length, flap):
    mesh = b.finish(collection)
    arm = _armature(collection, name, wing_root, wing_tip, body_length)
    mesh.parent = arm
    mod = mesh.modifiers.new("Squelette", "ARMATURE")
    mod.object = arm
    _flap(arm, *flap)
    return [arm, mesh]


def mouette(collection):
    b = MeshBuilder("Mouette_Corps")
    b.set_group("Corps")
    b.blob((0.0, 0.0, 0.0), 0.16, "gull", (0.85, 1.9, 0.85))
    b.blob((0.0, -0.3, 0.06), 0.11, "gull")
    b.blob((0.0, -0.43, 0.05), 0.045, "beak", (0.6, 1.8, 0.5))
    for x in (-0.06, 0.06):
        b.blob((x, -0.34, 0.11), 0.018, "eye")
    b.box((0.0, 0.33, -0.02), (0.16, 0.16, 0.03), "gull_wing", math.pi / 4)  # queue
    for side, sign in (("L", -1.0), ("R", 1.0)):
        b.set_group("Aile." + side)
        b.box((sign * 0.38, 0.0, -0.015), (0.6, 0.24, 0.03), "gull_wing")
        b.box((sign * 0.72, 0.03, -0.015), (0.16, 0.16, 0.03), "eye", math.pi / 4)  # pointe sombre
    return _rig(collection, b, "Mouette", 0.08, 0.8, 0.6, (35.0, -25.0, 14))


def moineau(collection):
    b = MeshBuilder("Moineau_Corps")
    b.set_group("Corps")
    b.blob((0.0, 0.0, 0.0), 0.06, "bird", (0.9, 1.5, 0.9))
    b.blob((0.0, -0.02, -0.015), 0.045, "bird_breast", (0.9, 1.2, 0.8))
    b.blob((0.0, -0.08, 0.035), 0.042, "bird")
    b.blob((0.0, -0.12, 0.03), 0.014, "beak", (0.7, 1.6, 0.6))
    for x in (-0.025, 0.025):
        b.blob((x, -0.1, 0.05), 0.008, "eye")
    b.box((0.0, 0.1, 0.0), (0.05, 0.08, 0.012), "bird")
    for side, sign in (("L", -1.0), ("R", 1.0)):
        b.set_group("Aile." + side)
        b.box((sign * 0.1, 0.0, 0.005), (0.14, 0.08, 0.012), "bird")
    return _rig(collection, b, "Moineau", 0.03, 0.18, 0.2, (55.0, -45.0, 6))


def papillon(collection, color="butterfly_a", name="Papillon"):
    b = MeshBuilder(name + "_Corps")
    b.set_group("Corps")
    b.blob((0.0, 0.0, 0.0), 0.008, "eye", (1.0, 4.0, 1.0))
    for side, sign in (("L", -1.0), ("R", 1.0)):
        b.set_group("Aile." + side)
        b.box((sign * 0.03, -0.012, 0.0), (0.05, 0.04, 0.003), color, sign * 0.3)
        b.box((sign * 0.024, 0.02, 0.0), (0.035, 0.03, 0.003), color, -sign * 0.4)
    return _rig(collection, b, name, 0.004, 0.06, 0.04, (70.0, -40.0, 4))


SPECIES = {
    "mouette": mouette,
    "moineau": moineau,
    "papillon_rose": lambda c: papillon(c, "butterfly_a", "Papillon_rose"),
    "papillon_bleu": lambda c: papillon(c, "butterfly_b", "Papillon_bleu"),
    "papillon_jaune": lambda c: papillon(c, "butterfly_c", "Papillon_jaune"),
}
