"""Objets de la bibliothèque Kenney (licence CC0 : assets/source/library/kenney/<pack>/, voir
tools/library/fetch_kenney.sh) intégrés dans les décors des lieux : le modèle glTF est lu une fois, recentré (origine
au sol, au centre de son emprise), mis à l'échelle, puis ses faces sont ajoutées au MeshBuilder du lieu avec leurs
couleurs (une entrée de palette par couleur de matériau)."""
import os

import bpy
from mathutils import Matrix, Vector

from .common import PALETTE, to_blender

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "source", "library", "kenney"))
_CACHE = {}

# Objets Kenney (volontairement simplistes) remplacés par nos meubles détaillés et texturés (assets/furniture/<id>.glb :
# tools/blender/build_modern_furniture.py et build_real_furniture.py) : même place, même sens (dos vers l'arrière), à leur
# taille réelle (réduits s'ils débordent de l'emprise prévue pour l'objet Kenney). Demande du joueur : plus de low poly.
# Les chaises alignées par dizaines prennent la chaise légère « decor_chair » (la chaise Poly Haven, 13 000 sommets, reste
# dans les maisons) : chaque objet est fondu dans le maillage du lieu, sa géométrie compte autant de fois qu'il est posé.
FURNITURE = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "furniture"))
REAL = {
    "chair": "decor_chair", "chairCushion": "decor_chair", "chairDesk": "office_chair", "loungeChair": "decor_armchair",
    "loungeSofa": "sofa", "loungeDesignSofa": "sofa", "sideTable": "nightstand", "tableCoffee": "coffee_table",
    "tableCoffeeGlass": "coffee_table", "lampRoundFloor": "floor_lamp", "bookcaseOpen": "bookshelf",
    "bookcaseClosedWide": "bookshelf", "computerScreen": "monitor", "tableRound": "round_table",
    # électroménager et petits objets (build_modern_furniture.DECOR) : mis à la hauteur prévue pour l'objet Kenney (FIT)
    "kitchenFridgeLarge": "fridge", "kitchenFridge": "fridge", "kitchenFridgeSmall": "fridge", "kitchenStove": "stove",
    "kitchenStoveElectric": "stove", "washer": "washer", "dryer": "dryer", "washerDryerStacked": "washer_dryer",
    "kitchenMicrowave": "microwave", "toaster": "toaster", "kitchenBlender": "kitchen_blender",
    "kitchenCoffeeMachine": "coffee_machine", "radio": "radio", "speaker": "speaker", "speakerSmall": "speaker_small",
    "laptop": "laptop", "stoolBar": "bar_stool", "ceilingFan": "ceiling_fan", "lampSquareTable": "table_lamp",
    "lampRoundTable": "table_lamp", "rugRectangle": "rug_rect", "rugRounded": "rug_rect", "rugRound": "rug_round",
    "benchCushionLow": "bench_low",
}
# Mise à l'échelle : « height » = même hauteur que l'objet Kenney prévu (échelle uniforme ; une enceinte basse devient
# l'enceinte d'étagère) ; « area » = tapis étiré à l'emprise prévue (épaisseur gardée).
FIT = {"fridge": "height", "stove": "height", "washer": "height", "dryer": "height", "washer_dryer": "height",
       "microwave": "height", "toaster": "height", "kitchen_blender": "height", "coffee_machine": "height",
       "radio": "height", "speaker": "height", "speaker_small": "height", "laptop": "height", "bar_stool": "height",
       "ceiling_fan": "height", "table_lamp": "height", "rug_rect": "area", "rug_round": "area", "bench_low": "height"}
_REAL = {}
# Meubles des lieux posés à part (même logique que les maisons, décision du joueur, 1er décembre 2026) : pendant la
# construction d'un lieu (build_city, section lieux), PROPS est une liste et nos meubles du catalogue
# (assets/furniture/<id>.glb) y sont notés au lieu d'être fondus dans le bâtiment -> <lieu>.furniture.json (repère :
# centre de la parcelle ; yaw autour de la verticale ; scale = largeur, hauteur, profondeur). None : fondus (ville).
# Les meubles recolorés (garniture à la couleur du lieu) restent fondus tant que le jeu ne sait pas les teinter.
PROPS = None
MATERIALS = {}  # clé « meuble:<nom> » -> matériau importé (texture comprise) ; lu par common.material


def _srgb(c):
    c = max(0.0, min(1.0, c))
    return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


def _color_key(rgba):
    hexa = "#%02X%02X%02X" % tuple(round(_srgb(v) * 255) for v in rgba[:3])
    key = "kenney_" + hexa[1:].lower()
    PALETTE.setdefault(key, hexa)
    return key


_PIXELS = {}


def _texel(image, u, v):
    """Couleur (linéaire) de l'image au point (u, v)."""
    if image.name not in _PIXELS:
        _PIXELS[image.name] = (image.size[0], image.size[1], list(image.pixels), image.colorspace_settings.name)
    w, h, px, space = _PIXELS[image.name]
    x = min(w - 1, max(0, int((u % 1.0) * w)))
    y = min(h - 1, max(0, int((v % 1.0) * h)))
    i = (y * w + x) * 4
    rgb = px[i:i + 3]
    if space == "sRGB":  # pixels en sRGB : on repasse en linéaire comme les couleurs des matériaux
        rgb = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb]
    return (*rgb, 1.0)


def _load(pack, name):
    """Pièces du modèle : [(couleur, sommets (Blender, origine au sol au centre), faces)], et sa taille (x, y, z)."""
    if (pack, name) in _CACHE:
        return _CACHE[(pack, name)]
    path = os.path.join(ROOT, pack, "Models", "GLTF format", name + ".glb")
    if not os.path.exists(path):
        path = os.path.join(ROOT, pack, "Models", "GLB format", name + ".glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    parts = {}
    for o in new:
        if o.type != "MESH":
            continue
        mw = o.matrix_world.copy()
        mesh = o.data
        uv = mesh.uv_layers.active.data if mesh.uv_layers.active else None
        for poly in mesh.polygons:
            mat = mesh.materials[poly.material_index] if mesh.materials else None
            rgba = (0.8, 0.8, 0.8, 1.0)
            image = None
            if mat and mat.node_tree:
                for n in mat.node_tree.nodes:
                    if n.type == "BSDF_PRINCIPLED":
                        rgba = tuple(n.inputs[0].default_value)
                    elif n.type == "TEX_IMAGE" and n.image is not None:
                        image = n.image
            if image is not None and uv is not None:
                # Packs récents : couleurs dans une petite texture « colormap » ; on lit le texel au centre de la face.
                u = sum(uv[i].uv.x for i in poly.loop_indices) / len(poly.loop_indices)
                v = sum(uv[i].uv.y for i in poly.loop_indices) / len(poly.loop_indices)
                rgba = _texel(image, u, v)
            key = _color_key(rgba)
            verts, faces = parts.setdefault(key, ([], []))
            base = len(verts)
            verts.extend(mw @ mesh.vertices[i].co for i in poly.vertices)
            faces.append(tuple(range(base, base + len(poly.vertices))))
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    allv = [v for verts, _ in parts.values() for v in verts]
    lo = Vector((min(v.x for v in allv), min(v.y for v in allv), min(v.z for v in allv)))
    hi = Vector((max(v.x for v in allv), max(v.y for v in allv), max(v.z for v in allv)))
    shift = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
    out = [(key, [v - shift for v in verts], faces) for key, (verts, faces) in parts.items()]
    _CACHE[(pack, name)] = (out, hi - lo)
    return _CACHE[(pack, name)]


def size(pack, name):
    return _load(pack, name)[1]


def _load_real(model):
    """Meuble détaillé : [(clé matériau, sommets, faces, uv par face)], taille ; recentré comme les modèles Kenney."""
    if model in _REAL:
        return _REAL[model]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(FURNITURE, model + ".glb"))
    new = [o for o in bpy.data.objects if o not in before]
    parts = {}
    for o in new:
        if o.type != "MESH":
            continue
        mw = o.matrix_world.copy()
        mesh = o.data
        uv = mesh.uv_layers.active.data if mesh.uv_layers.active else None
        for poly in mesh.polygons:
            mat = mesh.materials[poly.material_index] if mesh.materials else None
            name = mat.name.split(".")[0] if mat else "MEUBLE_peint_blanc"
            key = "meuble:" + name
            if mat is not None:
                MATERIALS.setdefault(key, mat)
            verts, faces, uvs = parts.setdefault(key, ([], [], []))
            base = len(verts)
            verts.extend(mw @ mesh.vertices[i].co for i in poly.vertices)
            faces.append(tuple(range(base, base + len(poly.vertices))))
            uvs.append([tuple(uv[i].uv) for i in poly.loop_indices] if uv else [(0.0, 0.0)] * len(poly.vertices))
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    allv = [v for verts, _, _ in parts.values() for v in verts]
    lo = Vector((min(v.x for v in allv), min(v.y for v in allv), min(v.z for v in allv)))
    hi = Vector((max(v.x for v in allv), max(v.y for v in allv), max(v.z for v in allv)))
    shift = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
    out = [(key, [v - shift for v in verts], faces, uvs) for key, (verts, faces, uvs) in parts.items()]
    _REAL[model] = (out, hi - lo)
    return _REAL[model]


def model(b, name, x, z, y=0.0, rot=0.0, scale=1.0, recolor=None):
    """Pose un de nos modèles détaillés (assets/furniture/<name>.glb : build_modern_furniture.py) : centre de son emprise
    en x, z du jeu, au sol y, tourné de rot (son avant, -Y dans Blender, vers le +lz du repère du lieu quand rot = f.rot).
    Renvoie l'emprise (largeur, profondeur) en m."""
    real, rdims = _load_real(name)
    if PROPS is not None and not recolor and type(b).__name__ == "PlaceBuilder":
        PROPS.append({"model": name, "x": round(x, 3), "z": round(z, 3), "y": round(y, 3), "yaw": round(rot, 4),
                      "scale": [round(scale, 4)] * 3})
        return rdims.x * scale, rdims.y * scale
    m = Matrix.Translation(to_blender(x, z, y)) @ Matrix.Rotation(rot, 4, "Z") @ Matrix.Diagonal((scale, scale, scale, 1.0))
    for key, verts, faces, uvs in real:
        if recolor and key.startswith("meuble:MEUBLE_tissu"):   # garniture à la couleur du lieu
            key = recolor
        b.surface([m @ v for v in verts], faces, key, uvs, None, True)
    return rdims.x * scale, rdims.y * scale


def _potted_plant(b, x, z, y, height):
    """Plante en pot : pot de terre cuite et touffe tropicale du feuillage des arbres (tools/blender/plantes.py)."""
    import random

    import plantes
    PALETTE.setdefault("c_c97b55_peint", "#C97B55")
    size = max(0.5, height / 0.9)
    b.cylinder((x, z, y), 0.17 * size, 0.32 * size, "c_c97b55_peint", segments=18, top_radius=0.21 * size)
    plantes.tropical_clump(b, to_blender(x, z, y + 0.3 * size), random.Random(int(x * 71 + z * 13)), 0.6 * size, 6)


def place(b, pack, name, x, z, y=0.0, rot=0.0, height=None, scale=None, recolor=None):
    """Pose le modèle (centre de son emprise en x, z du jeu, posé à la hauteur y), tourné de rot (comme MeshBuilder.box),
    à la hauteur voulue (m) ou avec une échelle donnée. Renvoie l'emprise (largeur, profondeur) en m."""
    parts, dims = _load(pack, name)
    s = scale if scale is not None else (height / dims.z if height else 1.0)
    if pack == "furniture-kit" and name == "pottedPlant":
        _potted_plant(b, x, z, y, dims.z * s)
        return dims.x * s, dims.y * s
    model = REAL.get(name) if pack == "furniture-kit" else None
    if model and os.path.exists(os.path.join(FURNITURE, model + ".glb")):
        if model == "speaker" and dims.z * s < 0.6:
            model = "speaker_small"
        real, rdims = _load_real(model)
        fit = FIT.get(model)
        if fit == "area":       # tapis : étiré à l'emprise prévue
            kx, ky, kz = dims.x * s / rdims.x, dims.y * s / rdims.y, 1.0
        elif fit == "height":   # même hauteur que l'objet prévu
            kx = ky = kz = dims.z * s / rdims.z
        else:                   # taille réelle, réduite seulement si elle déborde nettement de la place prévue
            kx = ky = kz = max(0.5, min(1.0, 1.15 * dims.x * s / rdims.x, 1.15 * dims.y * s / rdims.y))
        if PROPS is not None and not recolor and type(b).__name__ == "PlaceBuilder":
            PROPS.append({"model": model, "x": round(x, 3), "z": round(z, 3), "y": round(y, 3), "yaw": round(rot, 4),
                          "scale": [round(kx, 4), round(kz, 4), round(ky, 4)]})
            return rdims.x * kx, rdims.y * ky
        m = Matrix.Translation(to_blender(x, z, y)) @ Matrix.Rotation(rot, 4, "Z") @ Matrix.Diagonal((kx, ky, kz, 1.0))
        for key, verts, faces, uvs in real:
            if recolor and key.startswith("meuble:MEUBLE_tissu"):   # garniture à la couleur voulue (tabourets de couleurs)
                key = recolor
            b.surface([m @ v for v in verts], faces, key, uvs, None, True)
        return rdims.x * kx, rdims.y * ky
    m = Matrix.Translation(to_blender(x, z, y)) @ Matrix.Rotation(rot, 4, "Z") @ Matrix.Diagonal((s, s, s, 1.0))
    main = max(parts, key=lambda p: len(p[2]))[0] if recolor else None   # couleur dominante (tissu, coque)
    for key, verts, faces in parts:
        b.add([m @ v for v in verts], faces, recolor if key == main else key)
    return dims.x * s, dims.y * s


def around(b, f, name, lx, lz, table_r, n=4, start=0.785, y=0.04, scale=2.0, gap=0.12, pack="furniture-kit", colors=None):
    """n sièges autour d'une table ronde (centre lx, lz du repère f, rayon table_r en m), chacun TOURNÉ VERS LA TABLE et
    posé juste derrière son bord (la profondeur du siège est lue sur le modèle) ; renvoie le rayon extérieur occupé."""
    import math
    dims = size(pack, name) * scale
    depth = dims.y
    rad = table_r + gap + depth / 2
    for k in range(n):
        ang = start + k * math.tau / n
        dlx, dlz = -math.cos(ang), -math.sin(ang)          # direction vers la table (repère f)
        x, z = f.at(lx + rad * math.cos(ang), lz + rad * math.sin(ang))
        place(b, pack, name, x, z, y, f.rot + math.atan2(dlx, dlz), scale=scale,
              recolor=colors[k % len(colors)] if colors else None)
    return rad + depth / 2
