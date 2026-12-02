"""Animations de vie de Life Afri : marcher, s'asseoir, dormir, utiliser un objet. Une seule bibliothèque pour tous
les personnages (assets/anims/life.glb), plus manger à table : le moteur transpose les rotations os par os sur chaque squelette (bébé,
enfant, adulte...), sans régénérer les personnages.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Le squelette est repris d'un corps déjà généré (assets/cas/f_adult/body.glb). Les poses sont décrites par des
directions dans le repère du personnage (vers l'avant, vers le bas...), pas par des angles propres à chaque os :
elles ne dépendent pas de l'orientation interne des os.

Repère du personnage dans Blender (après import glTF) : il regarde vers -Y, sa gauche est +X, le haut est +Z.
"""
import math
import os

import bpy
from mathutils import Matrix, Vector

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
SOURCE = os.path.join(PROJECT, "assets", "cas", "f_adult", "body.glb")
OUT = os.path.join(PROJECT, "assets", "anims", "life.glb")
FPS = 30


def direction(angle_forward, side=0.0, angle_side=0.0):
    """Direction d'un os : part du bas (-Z), penchée vers l'avant (-Y) de angle_forward degrés et vers le côté
    (+X = gauche du personnage) de angle_side degrés ; side ajoute un léger écart latéral."""
    a = math.radians(angle_forward)
    s = math.radians(angle_side)
    v = Vector((math.sin(s) + side, -math.sin(a) * math.cos(s), -math.cos(a) * math.cos(s)))
    return v.normalized()


def aim(rig, name, target):
    """Tourne l'os pour que sa direction (tête -> queue) suive target (repère de l'armature)."""
    pb = rig.pose.bones.get(name)
    if pb is None:
        return
    bpy.context.view_layer.update()
    current = (pb.tail - pb.head).normalized()
    rotation = current.rotation_difference(target)
    head = pb.head.copy()
    pb.matrix = Matrix.Translation(head) @ rotation.to_matrix().to_4x4() @ pb.matrix.to_3x3().to_4x4()
    bpy.context.view_layer.update()


def reset(rig):
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()


def key(rig, frame):
    for pb in rig.pose.bones:
        pb.keyframe_insert("rotation_quaternion", frame=frame)


def pose(rig, legs, arms, spine=None, head=None):
    """legs / arms : {« l » / « r » : liste de (os, direction)} appliquée du parent vers l'enfant."""
    reset(rig)
    for name, target in (spine or []):
        aim(rig, name, target)
    for side in ("l", "r"):
        for bone, target in legs[side]:
            aim(rig, f"{bone}_{side}", target)
        for bone, target in arms[side]:
            aim(rig, f"{bone}_{side}", target)
    for name, target in (head or []):
        aim(rig, name, target)


def arm_chain(side, upper, lower, out=0.16):
    """Bras le long du corps, penché vers l'avant (upper, lower : angles vers l'avant en degrés)."""
    x = out if side == "l" else -out
    return [("upperarm", direction(upper, x)), ("lowerarm", direction(lower, x * 0.6)), ("hand", direction(lower + 5, x * 0.5))]


def leg_chain(side, thigh, calf, out=0.05, foot=78.0):
    x = out if side == "l" else -out
    return [("thigh", direction(thigh, x)), ("calf", direction(calf, x * 0.4)), ("foot", direction(foot, 0.0))]


def new_action(rig, name):
    rig.animation_data_create()
    rig.animation_data.action = None
    reset(rig)
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    rig.animation_data.action = action
    return action


def walk(rig):
    """Marche : cycle d'une seconde, jambes et bras opposés, genou plié pendant le pas."""
    new_action(rig, "Walk")
    for i in range(9):
        p = i / 8
        s = math.sin(2 * math.pi * p)
        c = math.cos(2 * math.pi * p)
        legs = {}
        arms = {}
        for side, sign in (("l", 1.0), ("r", -1.0)):
            thigh = 24.0 * s * sign
            bend = 6.0 + 42.0 * max(0.0, c * sign)      # le genou se plie quand la jambe revient vers l'avant
            legs[side] = leg_chain(side, thigh, thigh - bend, foot=78.0 + 10.0 * max(0.0, c * sign))
            swing = -18.0 * s * sign                     # bras opposé à la jambe
            arms[side] = arm_chain(side, swing, swing + 18.0)
        pose(rig, legs, arms, spine=[("spine_02", direction(180 - 4.0))])
        key(rig, 1 + i * FPS // 8)


def sit(rig):
    """Assis : cuisses à l'horizontale, jambes verticales, mains posées sur les cuisses ; respiration lente."""
    new_action(rig, "Sit")
    for i, breath in enumerate((0.0, 1.0, 0.0)):
        legs = {side: leg_chain(side, 88.0, 4.0, out=0.09, foot=82.0) for side in ("l", "r")}
        arms = {side: arm_chain(side, 22.0 + 2.0 * breath, 72.0, out=0.12) for side in ("l", "r")}
        pose(rig, legs, arms, spine=[("spine_03", direction(180 + 3.0 + 1.5 * breath))])
        key(rig, 1 + i * 60)


def sleep(rig):
    """Allongé (le moteur couche le personnage sur le lit) : bras le long du corps, genoux à peine pliés."""
    new_action(rig, "Sleep")
    for i, breath in enumerate((0.0, 1.0, 0.0)):
        legs = {side: leg_chain(side, 6.0, 0.0, out=0.04, foot=70.0) for side in ("l", "r")}
        arms = {side: arm_chain(side, 4.0 + 1.0 * breath, 10.0, out=0.14) for side in ("l", "r")}
        pose(rig, legs, arms, head=[("head", direction(180 - 6.0))])
        key(rig, 1 + i * 75)


def eat(rig):
    """Assis à table : la main gauche posée, la main droite va de l'assiette à la bouche."""
    new_action(rig, "Eat")
    for i, up in enumerate((0.0, 1.0, 1.0, 0.0, 0.0)):
        legs = {side: leg_chain(side, 88.0, 4.0, out=0.09, foot=82.0) for side in ("l", "r")}
        arms = {"l": arm_chain("l", 30.0, 78.0, out=0.12),
                "r": arm_chain("r", 34.0 + 6.0 * up, 82.0 + 72.0 * up, out=0.1)}
        pose(rig, legs, arms, spine=[("spine_03", direction(180 - 8.0 - 4.0 * up))])
        key(rig, 1 + i * 12)


def use(rig):
    """Debout, mains en avant (cuisiner, laver, ranger) : petits gestes des avant-bras."""
    new_action(rig, "Use")
    for i in range(5):
        wobble = math.sin(2 * math.pi * i / 4)
        legs = {side: leg_chain(side, 0.0, 0.0) for side in ("l", "r")}
        arms = {side: arm_chain(side, 32.0, 82.0 + 8.0 * wobble * (1 if side == "l" else -1), out=0.12) for side in ("l", "r")}
        pose(rig, legs, arms, spine=[("spine_03", direction(180 - 6.0))])
        key(rig, 1 + i * 15)


def main():
    # Scène propre : on importe le corps, on garde le squelette.
    for obj in list(bpy.data.objects):
        if obj.name.startswith("LifeAnim"):
            bpy.data.objects.remove(obj, do_unlink=True)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=SOURCE)
    imported = [o for o in bpy.data.objects if o not in before]
    rig = next(o for o in imported if o.type == "ARMATURE")
    for obj in imported:
        if obj is not rig:
            bpy.data.objects.remove(obj, do_unlink=True)
    rig.name = "LifeAnim_Squelette"
    for action in list(bpy.data.actions):  # l'animation « Idle » du corps reste propre à chaque modèle
        if action.name.startswith("Idle"):
            bpy.data.actions.remove(action)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="POSE")
    bpy.context.scene.render.fps = FPS
    actions = []
    for make in (walk, sit, sleep, use, eat):
        make(rig)
        actions.append(rig.animation_data.action)
    # Une piste NLA par animation : seules ces quatre-là sont exportées (pas les autres actions du fichier
    # Blender, comme les oiseaux de la ville).
    rig.animation_data.action = None
    for track in list(rig.animation_data.nla_tracks):
        rig.animation_data.nla_tracks.remove(track)
    for action in actions:
        track = rig.animation_data.nla_tracks.new()
        track.name = action.name
        track.strips.new(action.name, int(action.frame_range[0]), action)
    reset(rig)
    bpy.ops.object.mode_set(mode="OBJECT")
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", use_selection=True, export_yup=True,
                              export_animations=True, export_animation_mode="NLA_TRACKS", export_skins=True,
                              export_morph=False, export_apply=False)
    print("[Life Afri] animations exportées :", OUT, [a.name for a in bpy.data.actions if a.name in ("Walk", "Sit", "Sleep", "Use")])


if __name__ == "__main__":
    main()
