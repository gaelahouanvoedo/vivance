"""Animations en capture de mouvement (Mixamo) adaptées au squelette des personnages de Life Afri.

1. Télécharger les animations depuis mixamo.com (liste et réglages : docs/animations-mixamo.md) dans le dossier
   %USERPROFILE%\\Downloads\\Mixamo animations, en renommant chaque fichier avec son identifiant (Walk.fbx, SitDown.fbx...).
2. Dans Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
3. Le script écrit assets/anims/mocap.glb ; le jeu le charge après les animations de base (life.glb) : une animation
   de capture remplace celle du même nom.

Adaptation (« retargeting ») : pour chaque image, l'orientation de chaque os Mixamo dans le monde est comparée à sa
pose de repos, et la même rotation est appliquée à l'os correspondant de notre squelette depuis SA pose de repos.
Le bassin suit aussi le déplacement vertical et horizontal (s'asseoir, se coucher), mis à l'échelle de notre corps.
"""
import glob
import math
import json
import os
import re

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
SKELETON = os.path.join(PROJECT, "assets", "cas", "f_adult", "body.glb")
SOURCE = os.path.join(os.path.expanduser("~"), "Downloads", "Mixamo animations")
# Bibliothèque de capture de mouvement de l'université Carnegie Mellon (mocap.cs.cmu.edu, utilisation libre), en BVH
# (conversion de B. Hahne : première image en pose en T, noms d'os à la MotionBuilder). Gestes du quotidien absents de
# Mixamo (se brosser les dents, manger à table, découper...). Voir docs/animations-mixamo.md et CREDITS.md.
CMU_SOURCE = os.path.join(os.path.expanduser("~"), "Downloads", "CMU mocap")
CMU_SCALE = 0.056444  # unité des fichiers CMU -> mètres
# Fichier CMU -> identifiant de l'animation dans le jeu.
CMU_CLIPS = {
    "79_81": "BrushTeeth", "02_10": "Shower", "79_90": "WashHands", "79_12": "Eat", "79_15": "EatSnack",
    "79_38": "Drink", "79_13": "Cook", "79_10": "Chop", "79_85": "Type", "79_36": "PhoneCall", "79_80": "Texting",
    "79_89": "HoldBaby", "80_27": "PutDown", "79_21": "Dress",
}
# Les captures CMU de la vie quotidienne sont jouées par un acteur aux jambes très écartées, qui mime parfois assis
# des gestes faits debout (manger, taper) : on n'en garde que le haut du corps. Bassin et jambes viennent d'une
# animation propre (debout : Idle ; assis : Sit), en boucle sur la durée du geste.
LOWER_BONES = ("pelvis", "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r")
CMU_LOWER = {"Eat": "Sit", "Type": "Sit"}  # autres : Idle
OUT = os.path.join(PROJECT, "assets", "anims", "mocap.glb")

# Os Mixamo (sans le préfixe « mixamorig: ») -> os de nos personnages (squelette « game engine » de MPFB).
BONES = {"Hips": "pelvis", "Spine": "spine_01", "Spine1": "spine_02", "Spine2": "spine_03", "Neck": "neck_01",
         "Head": "head"}
for side, s in (("Left", "l"), ("Right", "r")):
    BONES.update({f"{side}Shoulder": f"clavicle_{s}", f"{side}Arm": f"upperarm_{s}", f"{side}ForeArm": f"lowerarm_{s}",
                  f"{side}Hand": f"hand_{s}", f"{side}UpLeg": f"thigh_{s}", f"{side}Leg": f"calf_{s}",
                  f"{side}Foot": f"foot_{s}", f"{side}ToeBase": f"ball_{s}"})
    for finger, ours in (("Thumb", "thumb"), ("Index", "index"), ("Middle", "middle"), ("Ring", "ring"), ("Pinky", "pinky")):
        for k in (1, 2, 3):
            BONES[f"{side}Hand{finger}{k}"] = f"{ours}_0{k}_{s}"


# Os CMU (BVH) -> os de nos personnages : trois os pour le dos (LowerBack, Spine, Spine1), pas de doigts.
CMU_BONES = {"Hips": "pelvis", "LowerBack": "spine_01", "Spine": "spine_02", "Spine1": "spine_03", "Neck": "neck_01",
             "Head": "head"}
for side, s in (("Left", "l"), ("Right", "r")):
    CMU_BONES.update({f"{side}Shoulder": f"clavicle_{s}", f"{side}Arm": f"upperarm_{s}", f"{side}ForeArm": f"lowerarm_{s}",
                      f"{side}Hand": f"hand_{s}", f"{side}UpLeg": f"thigh_{s}", f"{side}Leg": f"calf_{s}",
                      f"{side}Foot": f"foot_{s}", f"{side}ToeBase": f"ball_{s}"})


LIMBS = {"clavicle", "upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky", "thigh", "calf"}


def short(name):
    return name.split(":")[-1]


def world_rotation(rig, matrix):
    return (rig.matrix_world @ matrix).to_3x3().normalized().to_quaternion()


def import_skeleton():
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=SKELETON)
    imported = [o for o in bpy.data.objects if o not in before]
    rig = next(o for o in imported if o.type == "ARMATURE")
    skin = []
    for obj in imported:
        if obj.type == "MESH" and any(m.type == "ARMATURE" and m.object is rig for m in obj.modifiers):
            obj.name = "LifeMocap_Corps"
            skin.append(obj)  # sert au contact avec le sol ; n'est pas exporté
        elif obj is not rig:
            bpy.data.objects.remove(obj, do_unlink=True)
    rig.name = "LifeMocap_Squelette"
    rig.animation_data_create()
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return rig, skin


# Nom du fichier tel que Mixamo le télécharge -> identifiant de l'animation dans le jeu (le joueur n'a rien à renommer).
ALIASES = {
    # Suffixe _M / _F : variante réservée aux hommes / aux femmes (le jeu choisit parmi celles du sexe du personnage).
    "Walking": "Walk", "Swagger Walk": "Walk_M", "Running": "Run", "Talking": "Talk", "Breathing Idle": "Idle", "Stand To Sit": "SitDown", "Sitting Idle": "Sit",
    "Sit To Stand": "StandUp", "Lying Down": "LieDown", "Laying Down": "LieDown", "Sleeping Idle": "Sleep",
    "Laying Sleeping": "Sleep",
    "Laying Idle": "LieAwake", "Laying Pose": "LieAwake_2",  # allongé éveillé (se détendre)
    "Getting Up": "GetUp", "Eating": "Eat", "Cooking": "Cook", "Stirring": "Cook",
    "Sitting Talking": "SitTalk", "Sitting Laughing": "WatchTV", "Sitting Clap": "WatchTV", "Typing": "Type",
    "Waving": "Wave", "Samba Dancing": "Dance", "Singing": "Sing", "Swimming": "Swim", "Treading Water": "SwimIdle",
    "Goalkeeper Diving Save": "KeeperDive", "Goalkeeper Idle": "KeeperIdle", "Soccer Penalty Kick": "Kick",
    "Strike Foward Jog": "Kick", "Strike Forward Jog": "Kick",  # (sic) : nom du fichier chez Mixamo
    "Goalkeeper Catch": "KeeperCatch",
    # Gestes sociaux, joués pendant une conversation selon l'humeur et la relation.
    "Blow A Kiss": "BlowKiss", "Disappointed": "Disappointed", "Shrugging": "Shrug", "Pointing": "Point",
    "Female Walking": "Walk_F", "Female Walk": "Walk_F", "Female Idle": "Idle_F",
    # Assis : SitRelax = détente (canapé, fauteuil : jambes croisées possibles) ; Sit = posture droite (table,
    # toilettes, bureau) : on ne mange pas les jambes croisées.
    "Female Sitting": "SitRelax_F", "Male Sitting": "SitRelax_M", "Sitting Man": "SitRelax_M", "Sitting": "Sit",
    "Male Walking": "Walk_M", "Male Idle": "Idle_M",
    # Salle de sport.
    "Push Up": "PushUp", "Idle To Push Up": "PushUpStart", "Pike Walk": "PikeWalk", "Praying": "Pray",
    "Playing Piano": "PlayPiano", "Piano Playing": "PlayPiano", "Dribble Basket": "Dribble", "Dribble": "Dribble", "Dribbling": "Dribble", "Basketball Dribble": "Dribble",
    "Jump Shot": "Shoot", "Shooting": "Shoot", "Basketball Shot": "Shoot", "Free Throw": "Shoot", "Ascending Stairs": "StairsUp", "Descending Stairs": "StairsDown", "Run To Dive": "DiveIn",
    "Overhead Squat": "Squat", "Air Squat": "Squat", "Bicep Curl": "LiftWeights", "Dumbbell Curl": "LiftWeights",
    # Saluer (deux personnes qui se rencontrent), prendre un objet (nourriture, boisson, au frigo ou sur la table).
    "Shaking Hands": "ShakeHands", "Shaking Hands 2": "ShakeHands", "Picking Up Object": "PickUp", "Picking Up": "PickUp",
    # Phase 3 du plan (docs/plan-beau-jeu.md) : émotions, affection, attente vivante, s'endormir assis.
    "Laughing": "Laugh", "Crying": "Cry", "Sad Idle": "Idle_Sad", "Happy Idle": "Idle_Happy", "Angry": "Angry",
    "Yawn": "Yawn", "Yawning": "Yawn", "Thinking": "Think", "Looking Around": "LookAround", "Bored": "Idle_Bored",
    "Cheering": "Cheer", "Hugging": "Hug", "Hug": "Hug", "Kiss": "Kiss", "Kissing": "Kiss", "Clapping": "Clap",
    "Drinking": "Drink", "Sitting Asleep": "SitSleep", "Sleeping Sitting": "SitSleep", "Sitting Sad": "SitSad",
}


def clip_name(path):
    """« Samba Dancing.fbx » -> Dance ; « Samba Dancing 2.fbx » ou « Samba Dancing (2).fbx » -> Dance_2 : une autre
    façon de faire le même geste (le jeu donne à chaque personnage sa variante). « (1) » = simple doublon."""
    stem = os.path.splitext(os.path.basename(path))[0].strip()
    if stem in ALIASES:  # nom complet connu (« Shaking Hands 2 » est le seul de Mixamo, pas une variante)
        return ALIASES[stem]
    variant = 1
    match = re.fullmatch(r"(.*?)\s*(?:\((\d+)\)|\s(\d+))", stem)
    if match:
        stem, variant = match.group(1).strip(), int(match.group(2) or match.group(3))
    base = ALIASES.get(stem, stem.replace(" ", ""))
    return base if variant <= 1 else f"{base}_{variant}"


CYCLES = {"Walk", "Run", "Swim", "StairsUp", "StairsDown"}  # boucles de déplacement : jouées sur place, à la vitesse mesurée
# Escaliers : la montée (ou la descente) est retirée comme l'avance et mesurée (rise, m/s) ; le jeu élève le
# personnage marche après marche. Pas de contact avec un sol plat : les pieds sont sur des marches différentes.
STAIRS = ("StairsUp", "StairsDown")
AFLOAT = ("Swim",)  # animations sans contact avec le sol (Swim.fbx, SwimIdle.fbx...)
# Points du corps que les mains viennent toucher, par priorité, avec la distance poignet -> articulation en dessous
# de laquelle la main est au contact (correction complète) et au-delà de laquelle elle est libre (aucune correction).
# Tête : le poignet est à ~20 cm des lèvres quand les doigts les touchent, l'articulation de la tête à la base du crâne.
HAND_ANCHORS = (("head", 0.32, 0.45), ("spine_03", 0.22, 0.35))
FOOT_LIFT = 0.02  # m : en dessous, le pied est considéré posé (imprécision de la capture)
CONTACT = 0.2  # m : sous cette hauteur, l'articulation la plus basse de la source touche le sol (debout, assis par terre, couché)


def lowest_skin_point(skin):
    """Hauteur (monde) du point le plus bas de la peau, pose courante évaluée."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    low = float("inf")
    for obj in skin:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
        mesh.vertices.foreach_get("co", coords)
        evaluated.to_mesh_clear()
        world = np.array(obj.matrix_world, dtype=np.float32)
        z = coords.reshape(-1, 3) @ world[2, :3] + world[2, 3]
        low = min(low, float(z.min()))
    return low


SEATED = {"Sit", "SitRelax", "SitTalk", "WatchTV", "Eat", "Type", "PlayPiano"}  # animations jouées assis sur un meuble


def measure_seat(target, skin, action, samples=9, frames=None):
    """Animation assise : hauteur du dessous des fesses et distance du dos derrière l'origine du personnage (m, corps
    de référence, médiane sur le clip). Le jeu pose ainsi les fesses sur l'assise et le dos contre le dossier, quelle
    que soit la profondeur du siège (chaise, fauteuil, canapé). Nos personnages regardent vers -Y : l'arrière est +Y."""
    scene = bpy.context.scene
    target.animation_data.action = action
    first, last = (int(v) for v in action.frame_range)
    heights, backs = [], []
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for frame in frames or [first + (last - first) * k // max(1, samples - 1) for k in range(samples)]:
        scene.frame_set(frame)
        pelvis = target.matrix_world @ target.pose.bones["pelvis"].head
        points = []
        for obj in skin:
            evaluated = obj.evaluated_get(depsgraph)
            mesh = evaluated.to_mesh()
            coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
            mesh.vertices.foreach_get("co", coords)
            evaluated.to_mesh_clear()
            world = np.array(obj.matrix_world, dtype=np.float32)
            points.append(coords.reshape(-1, 3) @ world[:3, :3].T + world[:3, 3])
        p = np.concatenate(points)
        side = np.abs(p[:, 0] - pelvis.x) < 0.2
        under = side & (p[:, 1] > pelvis.y - 0.15) & (p[:, 1] < pelvis.y + 0.25) & (p[:, 2] < pelvis.z)
        if not under.any():
            continue
        bottom = float(p[under, 2].min())
        band = side & (p[:, 2] > bottom + 0.15) & (p[:, 2] < bottom + 0.55)
        # Par rapport au bassin : le jeu les reporte sur le bassin de CHAQUE personnage (squelettes différents).
        heights.append(pelvis.z - bottom)
        backs.append(float(p[band, 1].max()) - pelvis.y)
    if not heights:
        return None
    return {"below": round(float(np.median(heights)), 3), "back": round(float(np.median(backs)), 3)}


LYING = {"Sleep", "LieAwake"}  # animations jouées couché sur un lit (pose stable)
# Transitions entre assis au bord du lit et couché : mesures d'assise sur la première image, de couchage sur la
# dernière (LieDown) ou l'inverse (GetUp). Le jeu cale ainsi le début et la fin du geste sur le lit.
TRANSITIONS = {"LieDown": ("seat", "lie"), "GetUp": ("lie", "seat")}


def skin_points(skin):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    points = []
    for obj in skin:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
        mesh.vertices.foreach_get("co", coords)
        evaluated.to_mesh_clear()
        world = np.array(obj.matrix_world, dtype=np.float32)
        points.append(coords.reshape(-1, 3) @ world[:3, :3].T + world[:3, 3])
    return np.concatenate(points)


def measure_lie(target, skin, action, samples=5, frames=None):
    """Animation couchée : dessous du corps (bottom), bout de la tête (head : distance depuis l'origine vers la tête),
    centre en largeur (x), et sens (toward : +1 si la tête est vers +Y dans Blender, c'est-à-dire vers -Z dans le jeu,
    la tête de lit). Médianes sur le clip, corps de référence. Le jeu pose le corps sur le matelas, la tête à l'oreiller,
    sans basculer le modèle (l'animation est déjà couchée)."""
    scene = bpy.context.scene
    target.animation_data.action = action
    first, last = (int(v) for v in action.frame_range)
    rows = []
    for frame in frames or [first + (last - first) * k // max(1, samples - 1) for k in range(samples)]:
        scene.frame_set(frame)
        p = skin_points(skin)
        head = target.matrix_world @ target.pose.bones["head"].head
        pelvis = target.matrix_world @ target.pose.bones["pelvis"].head
        toward = 1.0 if head.y >= pelvis.y else -1.0
        crown = float(p[:, 1].max()) - head.y if toward > 0 else head.y - float(p[:, 1].min())
        # Par rapport au bassin (dessous du corps) et à l'os de la tête (sommet du crâne au-delà) : le jeu les
        # reporte sur le squelette de chaque personnage.
        rows.append((pelvis.z - float(p[:, 2].min()), crown, toward))
    a = np.median(np.array(rows), axis=0)
    return {"below": round(float(a[0]), 3), "crown": round(float(a[1]), 3), "toward": 1 if a[2] >= 0 else -1}


def smoothstep(edge0, edge1, x):
    t = min(1.0, max(0.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def reach_hands(source, target, source_of, pose, basis, rest_link):
    """Mains au contact du corps (baiser, manger, main sur le cœur) : nos bras n'ont pas la longueur de ceux du
    mannequin Mixamo, la main n'arriverait pas au même endroit. Quand la main source s'approche d'un point d'ancrage
    (tête, poitrine), la main cible est amenée à la même position par rapport à ce point (les orientations des deux
    squelettes étant identiques dans le monde, le décalage s'applique tel quel), par IK épaule-coude-poignet qui garde
    le plan du coude. Loin du corps, le geste reste inchangé ; entre les deux, mélange progressif.
    pose / basis sont modifiés sur place ; renvoie True si un bras a bougé."""
    to_arm = target.matrix_world.inverted().to_3x3()
    moved = False
    for side in ("l", "r"):
        upper, lower, hand = f"upperarm_{side}", f"lowerarm_{side}", f"hand_{side}"
        src_hand = source_of.get(hand)
        if src_hand is None or upper not in pose or lower not in pose:
            continue
        hand_world = source.matrix_world @ src_hand.head
        best = None
        for anchor, full, none in HAND_ANCHORS:  # le premier ancrage atteint l'emporte (le visage avant la poitrine)
            src_anchor = source_of.get(anchor)
            if src_anchor is None or anchor not in pose:
                continue
            offset = hand_world - source.matrix_world @ src_anchor.head
            weight = 1.0 - smoothstep(full, none, offset.length)
            if weight > 0.0:
                best = (offset, anchor, weight)
                break
        if best is None:
            continue
        weight = best[2]
        S = pose[upper].translation.copy()
        E = pose[lower].translation.copy()
        W = pose[hand].translation.copy()
        goal = pose[best[1]].translation + to_arm @ best[0]
        T = W.lerp(goal, weight)
        l1, l2 = (E - S).length, (W - E).length
        d = min(max((T - S).length, 1e-4), (l1 + l2) * 0.999)
        axis = (T - S).normalized()
        T = S + axis * d
        pole = (E - S) - axis * (E - S).dot(axis)  # le coude reste du même côté
        if pole.length < 1e-5:
            continue
        pole.normalize()
        cos_a = max(-1.0, min(1.0, (l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d)))
        E2 = S + axis * (l1 * cos_a) + pole * (l1 * (1.0 - cos_a * cos_a) ** 0.5)
        up_rot = (E - S).rotation_difference(E2 - S) @ pose[upper].to_quaternion()
        low_rot = (W - E).rotation_difference(T - E2) @ pose[lower].to_quaternion()
        pose[upper] = Matrix.Translation(S) @ up_rot.to_matrix().to_4x4()
        pose[lower] = Matrix.Translation(E2) @ low_rot.to_matrix().to_4x4()
        pose[hand] = Matrix.Translation(T) @ pose[hand].to_quaternion().to_matrix().to_4x4()  # même orientation
        for name, parent in ((upper, target.data.bones[upper].parent), (lower, target.data.bones[lower].parent),
                             (hand, target.data.bones[hand].parent)):
            chain = (pose[parent.name] @ rest_link[name]) if parent else rest_link[name]
            basis[name] = chain.inverted() @ pose[name]
        moved = True
    return moved


def retarget(source, target, name, skin=(), bones=None, reference=None, turn=None):
    """Transpose l'action de source (armature Mixamo ou CMU importée) sur target ; renvoie l'action créée.
    skin : maillages liés à target ; quand la source touche le sol, la peau est posée exactement dessus.
    bones : correspondance des os (BONES : Mixamo, CMU_BONES : CMU). reference : image de la pose en T (fichiers CMU :
    bassin à l'origine au repos ; la hauteur et l'appui des pieds se lisent sur cette image, retirée du clip).
    turn : rotation (autour de la verticale) appliquée à tout le mouvement : l'acteur CMU ne regarde pas toujours
    devant lui pendant la capture ; le geste est remis face à l'avant (voir mean_heading)."""
    bones = bones or BONES
    src_action = source.animation_data.action
    start, end = (int(v) for v in src_action.frame_range)
    if reference is not None:
        start = max(start, reference + 1)
    pairs = []  # (os source, os cible) dans l'ordre parent -> enfant de la cible
    for pb in target.pose.bones:
        for sb in source.pose.bones:
            if bones.get(short(sb.name)) == pb.name:
                pairs.append((sb, pb))
    bpy.context.view_layer.update()
    src_rest = {sb.name: world_rotation(source, sb.bone.matrix_local) for sb, _ in pairs}
    tgt_rest = {pb.name: world_rotation(target, pb.bone.matrix_local) for _, pb in pairs}
    # Poses de repos différentes (Mixamo en T, bras à l'horizontale ; nos personnages en A) : les os des membres
    # sont d'abord orientés comme ceux de la source au repos, sinon l'écart (~50° aux bras) se retrouve dans tout
    # le mouvement. Bassin, colonne, tête et pieds gardent leur repos : leurs axes diffèrent par convention, pas par pose.
    for sb, pb in pairs:
        if pb.name.split("_")[0] not in LIMBS:
            continue
        along = sb.bone.tail_local - sb.bone.head_local
        if along.length < 0.01 and sb.bone.parent:  # os de longueur nulle (main des fichiers CMU) : prolonge son parent
            along = sb.bone.parent.tail_local - sb.bone.parent.head_local
        ds = (source.matrix_world.to_3x3() @ along).normalized()
        dt = (target.matrix_world.to_3x3() @ (pb.bone.tail_local - pb.bone.head_local)).normalized()
        tgt_rest[pb.name] = dt.rotation_difference(ds) @ tgt_rest[pb.name]
    hips = next((sb for sb, pb in pairs if pb.name == "pelvis"), None)
    pelvis = target.pose.bones.get("pelvis")
    hips_rest = (source.matrix_world @ hips.bone.matrix_local).translation.copy() if hips else None
    pelvis_rest = (target.matrix_world @ pelvis.bone.matrix_local).translation.copy() if pelvis else None
    # Hauteur des articulations du pied quand il est posé à plat (repos) : au-dessus, le pied est en l'air.
    feet = [sb for sb, _ in pairs if short(sb.name).endswith(("Foot", "ToeBase"))]
    foot_rest = {sb.name: (source.matrix_world @ sb.bone.head_local).z for sb in feet}
    if reference is not None and hips:
        # CMU : debout en pose en T sur la première image (hauteur du bassin, pieds à plat) ; position au sol prise
        # au début du geste (l'acteur n'est pas forcément au même endroit que pour la pose en T).
        scene = bpy.context.scene
        scene.frame_set(reference)
        standing = (source.matrix_world @ hips.matrix).translation.copy()
        foot_rest = {sb.name: (source.matrix_world @ sb.head).z for sb in feet}
        scene.frame_set(start)
        first = (source.matrix_world @ hips.matrix).translation.copy()
        hips_rest = Vector((first.x, first.y, standing.z))
    ratio = pelvis_rest.z / hips_rest.z if hips and pelvis and abs(hips_rest.z) > 1e-4 else 1.0
    # Boucles de déplacement : l'avance du clip est retirée (le jeu déplace le personnage) et sa vitesse mesurée,
    # pour que le jeu avance exactement à la vitesse des pas (pas de pieds qui glissent).
    travel = Vector((0.0, 0.0, 0.0))
    cycle = name.split("_")[0] in CYCLES  # variantes comprises (Walk_2, Walk_M...)
    if hips and cycle:
        scene = bpy.context.scene
        scene.frame_set(start)
        first = (source.matrix_world @ hips.matrix).translation.copy()
        scene.frame_set(end)
        travel = (source.matrix_world @ hips.matrix).translation - first
        if name.split("_")[0] not in STAIRS:
            travel.z = 0.0
    span = max(1, end - start)
    # Gestes qui déplacent le personnage (plongeon du gardien, chute) : décalage final du bassin, dans le repère du
    # personnage (side : vers sa gauche, forward : devant lui ; nos personnages regardent vers -Y dans Blender).
    # Le jeu l'applique à la fin du geste pour que le personnage reste là où il a atterri.
    offset = (0.0, 0.0)
    if hips and not cycle:
        scene = bpy.context.scene
        scene.frame_set(start)
        first = (source.matrix_world @ hips.matrix).translation.copy()
        scene.frame_set(end)
        last = (source.matrix_world @ hips.matrix).translation
        shift = last - first
        if turn is not None:
            shift = turn @ shift
        offset = (round(shift.x * ratio, 3), round(-shift.y * ratio, 3))

    target.animation_data.action = None
    for pb in target.pose.bones:
        pb.matrix_basis = Matrix.Identity(4)
    if name in bpy.data.actions:  # exécution précédente du script dans la même session Blender
        bpy.data.actions.remove(bpy.data.actions[name])
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    seconds = span / bpy.context.scene.render.fps
    action["speed"] = travel.xy.length * ratio / seconds  # m/s (0 : sur place)
    action["rise"] = travel.z * ratio / seconds           # m/s : montée (escalier), négatif en descente
    action["offset"] = offset
    target.animation_data.action = action
    target_inv = target.matrix_world.to_quaternion().inverted()
    world_inv = target.matrix_world.inverted()
    source_of = {pb.name: sb for sb, pb in pairs}
    order = []  # tous les os de la cible, parents d'abord

    def visit(bone):
        order.append(bone)
        for child in bone.children:
            visit(child)

    for bone in target.data.bones:
        if bone.parent is None:
            visit(bone)
    # Pose de chaque os (espace armature) calculée directement, sans réévaluer la scène à chaque os.
    rest_link = {b.name: (b.parent.matrix_local.inverted() @ b.matrix_local) if b.parent else b.matrix_local.copy()
                 for b in order}
    scene = bpy.context.scene
    for frame in range(start, end + 1):
        scene.frame_set(frame)
        pose, basis = {}, {}
        for bone in order:
            chain = (pose[bone.parent.name] @ rest_link[bone.name]) if bone.parent else rest_link[bone.name]
            sb = source_of.get(bone.name)
            if sb is None:
                pose[bone.name], basis[bone.name] = chain, Matrix.Identity(4)
                continue
            delta = world_rotation(source, sb.matrix) @ src_rest[sb.name].inverted()
            if turn is not None:
                delta = turn @ delta
            desired = delta @ tgt_rest[bone.name]
            head = chain.translation.copy()
            if bone.name == "pelvis":
                moved = (source.matrix_world @ sb.matrix).translation - hips_rest - travel * ((frame - start) / span)
                if turn is not None:
                    moved = turn @ moved
                head = world_inv @ (pelvis_rest + moved * ratio)
            pose[bone.name] = Matrix.Translation(head) @ (target_inv @ desired).to_matrix().to_4x4()
            basis[bone.name] = chain.inverted() @ pose[bone.name]
        if reach_hands(source, target, source_of, pose, basis, rest_link):
            for bone in order:  # poses du reste du corps (doigts...) recalculées après le déplacement des bras
                chain = (pose[bone.parent.name] @ rest_link[bone.name]) if bone.parent else rest_link[bone.name]
                pose[bone.name] = chain @ basis[bone.name]
        if pelvis and hips:
            # Contact au sol : le point le plus bas de notre squelette (pieds debout, dos couché) à la même hauteur
            # que celui du squelette source. La mise à l'échelle par la longueur des jambes ne vaut que debout.
            src_low = min((source.matrix_world @ sb.head).z for sb, _ in pairs) - travel.z * ((frame - start) / span)
            tgt_low = min((target.matrix_world @ pose[pb.name].translation).z for _, pb in pairs)
            lift = world_inv.to_3x3() @ Vector((0.0, 0.0, src_low - tgt_low))
            parent = pelvis.bone.parent
            chain = (pose[parent.name] @ rest_link["pelvis"]) if parent else rest_link["pelvis"]
            pose["pelvis"] = Matrix.Translation(lift) @ pose["pelvis"]
            basis["pelvis"] = chain.inverted() @ pose["pelvis"]
        for _, pb in pairs:
            pb.matrix_basis = basis[pb.name]
        if pelvis and hips and skin:
            # Nos corps n'ont pas l'épaisseur du mannequin Mixamo : c'est la peau (et non l'articulation) qui est
            # posée sur le sol. Sur les pieds, l'écart au sol de la source est conservé (phase de vol de la course,
            # saut) ; sur une autre partie du corps (genoux, dos), la peau est posée au sol dès qu'il y a contact.
            bpy.context.view_layer.update()
            low = lowest_skin_point(skin)
            lowest = min(pairs, key=lambda p: (source.matrix_world @ p[0].head).z)[0]
            if lowest.name in foot_rest:
                gap = max(0.0, min((source.matrix_world @ sb.head).z - foot_rest[sb.name] for sb in feet)) * ratio
                gap = gap if gap > FOOT_LIFT else 0.0  # pied à peine décollé dans la capture = posé
            else:
                gap = 0.0 if src_low <= CONTACT else max(0.0, low)
            if abs(gap - low) > 1e-5:
                pose["pelvis"] = Matrix.Translation(world_inv.to_3x3() @ Vector((0.0, 0.0, gap - low))) @ pose["pelvis"]
                pelvis.matrix_basis = chain.inverted() @ pose["pelvis"]
        for _, pb in pairs:
            pb.keyframe_insert("rotation_quaternion", frame=frame - start + 1)
        if pelvis:
            pelvis.keyframe_insert("location", frame=frame - start + 1)
    return action


def channelbag(action):
    """Courbes d'une action (Blender 4.4+ : actions en calques)."""
    return action.layers[0].strips[0].channelbag(action.slots[0])


def graft_lower_body(action, base):
    """Remplace le bassin et les jambes d'action par ceux de base (bouclée sur la durée d'action)."""
    dst, src = channelbag(action), channelbag(base)
    lower = tuple(f'pose.bones["{b}"]' for b in LOWER_BONES)
    for fc in list(dst.fcurves):
        if fc.data_path.startswith(lower):
            dst.fcurves.remove(fc)
    lo, hi = (int(v) for v in action.frame_range)
    blo, bhi = (int(v) for v in base.frame_range)
    span = max(1, bhi - blo)
    count = hi - lo + 1
    for fc in src.fcurves:
        if not fc.data_path.startswith(lower):
            continue
        new = dst.fcurves.new(fc.data_path, index=fc.array_index)
        new.keyframe_points.add(count)
        for i in range(count):
            key = new.keyframe_points[i]
            key.co = (lo + i, fc.evaluate(blo + (i % span)))
            key.interpolation = "LINEAR"
        new.update()


def mean_heading(source, hips, start, end):
    """Orientation moyenne de l'acteur (rotation du bassin autour de la verticale, par rapport à son repos) pendant le
    geste : la rotation inverse le remet face à l'avant."""
    scene = bpy.context.scene
    rest = world_rotation(source, hips.bone.matrix_local)
    total = Vector((0.0, 0.0))
    for frame in range(start, end + 1, 4):
        scene.frame_set(frame)
        v = (world_rotation(source, hips.matrix) @ rest.inverted()) @ Vector((1.0, 0.0, 0.0))
        if v.xy.length > 1e-4:
            total += v.xy.normalized()
    angle = math.atan2(total.y, total.x) if total.length > 1e-4 else 0.0
    return Quaternion((0.0, 0.0, 1.0), -angle)


def main(cmu_only=False):
    """cmu_only : ne retraite que les fichiers CMU ; les animations Mixamo de l'exécution précédente (gardées dans
    le fichier Blender) sont réexportées telles quelles."""
    files = [] if cmu_only else sorted(glob.glob(os.path.join(SOURCE, "*.fbx")))
    # Fichiers CMU connus (CMU_CLIPS) : après ceux de Mixamo (un même identifiant : le geste CMU l'emporte).
    cmu = [f for f in sorted(glob.glob(os.path.join(CMU_SOURCE, "*.bvh")))
           if os.path.splitext(os.path.basename(f))[0] in CMU_CLIPS]
    files += cmu
    if not files:
        raise RuntimeError(f"Aucun fichier .fbx dans {SOURCE} (voir docs/animations-mixamo.md)")
    previous = []
    if cmu_only:
        info = os.path.splitext(OUT)[0] + ".json"
        known = json.load(open(info, encoding="utf-8")) if os.path.exists(info) else {}
        known = known.get("clips", known)
        previous = [bpy.data.actions[n] for n in known if n in bpy.data.actions and n not in CMU_CLIPS.values()]
    for obj in list(bpy.data.objects):
        if obj.name.startswith("LifeMocap"):
            bpy.data.objects.remove(obj, do_unlink=True)
    target, skin = import_skeleton()
    bpy.context.scene.render.fps = 30
    actions = list(previous)
    for path in files:
        is_cmu = path.lower().endswith(".bvh")
        name = CMU_CLIPS[os.path.splitext(os.path.basename(path))[0]] if is_cmu else clip_name(path)
        before = set(bpy.data.objects)
        if is_cmu:
            # 120 images/s ramenées à 30 ; première image : la pose en T de référence.
            bpy.ops.import_anim.bvh(filepath=path, global_scale=CMU_SCALE, frame_start=1, use_fps_scale=True,
                                    update_scene_fps=False, update_scene_duration=False, rotate_mode="NATIVE")
        else:
            bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=True)
        imported = [o for o in bpy.data.objects if o not in before]
        source = next((o for o in imported if o.type == "ARMATURE"), None)
        if source is None or not source.animation_data or not source.animation_data.action:
            print(f"[Life Afri] {name} : pas d'animation, ignoré")
        else:
            bpy.context.view_layer.objects.active = target
            bpy.ops.object.mode_set(mode="POSE")
            # Même identifiant deux fois (« Walk.fbx » et « Walking.fbx ») : le dernier, par ordre alphabétique, l'emporte.
            for previous in [a for a in actions if a.name == name]:
                actions.remove(previous)
                bpy.data.actions.remove(previous)
            # Nage : pas de sol, le jeu place le nageur à la surface de l'eau.
            grounded = not name.startswith(AFLOAT) and name.split("_")[0] not in STAIRS
            if is_cmu:
                hips = source.pose.bones.get("Hips")
                first, last = (int(v) for v in source.animation_data.action.frame_range)
                turn = mean_heading(source, hips, first + 1, last) if hips else None
                action = retarget(source, target, name, skin if grounded else (), CMU_BONES, reference=first, turn=turn)
                base = bpy.data.actions.get(CMU_LOWER.get(name, "Idle"))
                if base is not None:
                    graft_lower_body(action, base)
            else:
                action = retarget(source, target, name, skin if grounded else ())
            if skin:
                measure_clip(target, skin, action)
            actions.append(action)
            bpy.ops.object.mode_set(mode="OBJECT")
            print(f"[Life Afri] {name} : adaptée")
        for obj in imported:
            bpy.data.objects.remove(obj, do_unlink=True)
    # Une piste NLA par animation (seules celles-ci sont exportées).
    target.animation_data.action = None
    for track in list(target.animation_data.nla_tracks):
        target.animation_data.nla_tracks.remove(track)
    for action in actions:
        track = target.animation_data.nla_tracks.new()
        track.name = action.name
        track.strips.new(action.name, 1, action)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", use_selection=True, use_active_scene=True, export_yup=True,
                              export_animations=True, export_animation_mode="NLA_TRACKS", export_skins=True,
                              export_morph=False, export_apply=False)
    write_info(actions)
    print(f"[Life Afri] {len(actions)} animations de capture exportées : {OUT}")


def measure_clip(target, skin, action):
    """Mesures d'appui d'une animation, rangées dans l'action : assis (seat) et couché (lie), par rapport au
    bassin et à la tête ; pour les gestes de transition, sur leur première et dernière image."""
    base = action.name.split("_")[0]
    for key in ("seat", "lie"):
        if key in action:
            del action[key]
    seat = lie = None
    if base in SEATED:
        seat = measure_seat(target, skin, action)
    if base in LYING:
        lie = measure_lie(target, skin, action)
    if base in TRANSITIONS:
        first, last = (int(v) for v in action.frame_range)
        start_kind, _ = TRANSITIONS[base]
        seat = measure_seat(target, skin, action, frames=[first if start_kind == "seat" else last])
        lie = measure_lie(target, skin, action, frames=[last if start_kind == "seat" else first])
    if seat:
        action["seat"] = [seat["below"], seat["back"]]
    if lie:
        action["lie"] = [lie["below"], lie["crown"], lie["toward"]]


def write_info(actions):
    """assets/anims/mocap.json : durée, vitesse des pas (m/s), montée (escaliers), décalage final, et appuis :
    seat = {below : bassin -> dessous des fesses, back : bassin -> dos (vers l'arrière)} ;
    lie = {below : bassin -> dessous du corps, crown : os de la tête -> sommet du crâne, toward : +1 tête vers -Z}.
    Distances en mètres sur le corps de référence ; le jeu les met à l'échelle de chaque personnage."""
    info = {}
    for a in actions:
        info[a.name] = {"duration": round((a.frame_range[1] - a.frame_range[0]) / bpy.context.scene.render.fps, 3),
                        "speed": round(float(a.get("speed", 0.0)), 3),
                        "rise": round(float(a.get("rise", 0.0)), 3),
                        "offset": [float(v) for v in a.get("offset", (0.0, 0.0))]}
        if "seat" in a:
            info[a.name]["seat"] = {"below": float(a["seat"][0]), "back": float(a["seat"][1])}
        if "lie" in a:
            below, crown, toward = (float(v) for v in a["lie"])
            info[a.name]["lie"] = {"below": below, "crown": crown, "toward": int(toward)}
    with open(os.path.splitext(OUT)[0] + ".json", "w", encoding="utf-8") as f:
        json.dump(info, f, indent=2, ensure_ascii=False)


def remeasure():
    """Recalcule mocap.json à partir des animations déjà adaptées dans cette session Blender (sans réimporter)."""
    with open(os.path.splitext(OUT)[0] + ".json", encoding="utf-8") as f:
        names = list(json.load(f))
    target = bpy.data.objects["LifeMocap_Squelette"]
    skin = [o for o in bpy.data.objects if o.type == "MESH" and o.name.startswith("LifeMocap_Corps")]
    actions = [bpy.data.actions[n] for n in names if n in bpy.data.actions]
    for action in actions:
        measure_clip(target, skin, action)
    write_info(actions)
    return len(actions)


if __name__ == "__main__":
    main()
