"""Accessoires du créateur : barbes, lunettes et bijoux de la communauté MakeHuman (CC0 / CC-BY, voir CREDITS.md).

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_jewelry.py [-- <dossier du journal>]
Contenus installés par tools/content/install_makehuman_packs.py dans %USERPROFILE%/dev/mhassets/clothes.

Ajustement fait comme MakeHuman, directement sur nos corps exportés (assets/cas/<set>/body.glb, attribut _BODYVERT =
numéro du sommet dans le corps de base hm08) : chaque sommet d'un accessoire (.mhclo) est la somme pondérée de trois
sommets du corps plus un décalage, mis à l'échelle sur chaque axe par l'écart de deux sommets de référence
(x_scale / y_scale / z_scale) ; les poids des os et chacune des formes du corps (créateur, expressions, formes
ajoutées) se calculent avec la même règle : l'accessoire suit la morphologie, les animations et le visage. On ne
relance pas build_cas_assets.py (les corps et leurs formes ajoutées restent tels quels).
Sorties : assets/cas/<set>/acc_<zone>_<id>.glb, vignettes assets/cas/thumbs/acc_<zone>_<id>.png, catégories
acc_<zone> du catalogue data/tuning/cas_catalog.xml.
"""
import os
import shutil
import sys
import xml.etree.ElementTree as ET

import bmesh
import bpy
from mathutils import Vector

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
SOURCE = os.path.join(os.environ["USERPROFILE"], "dev", "mhassets", "clothes")
AGES = ["baby", "child", "teen", "young_adult", "adult", "elder"]

# zone, contenu, nom, sexes, âge minimum
ITEMS = [
    ("beard", "elvs_scruffy_beard1", "Barbe longue", "M", "young_adult"),
    ("beard", "rehmanpolanski_beard_viking", "Barbe fournie", "M", "young_adult"),
    ("beard", "culturalibre_faun_beard", "Bouc et favoris", "M", "young_adult"),
    ("beard", "rehmanpolanski_moustache_viking", "Moustache épaisse", "M", "young_adult"),
    ("glasses", "spamrakuen_sagerfrogs_glasses_01", "Lunettes bordeaux", "FM", "child"),
    ("glasses", "spamrakuen_sagerfrogs_glasses_02", "Lunettes rectangulaires", "FM", "child"),
    ("glasses", "spamrakuen_sagerfrogs_glasses_03", "Lunettes demi-cerclées", "FM", "teen"),
    ("glasses", "spamrakuen_sagerfrogs_glasses_04", "Lunettes sans monture", "FM", "teen"),
    ("glasses", "spamrakuen_tbm_glasses_frames_01", "Monture noire épaisse", "FM", "child"),
    ("glasses", "toigo_round_glasses_leopard", "Lunettes de soleil rondes", "FM", "teen"),
    ("glasses", "culturalibre_doc_ock_glasses", "Lunettes rondes cerclées", "FM", "teen"),
    ("earrings", "toigo_pearl_earrings", "Perles", "F", "child"),
    ("earrings", "elvs_double_hoops", "Doubles créoles", "F", "teen"),
    ("earrings", "elvs_twisty_hoops1", "Créoles torsadées", "F", "teen"),
    ("earrings", "punkduck_pearl-chain_earrings", "Pendants de perles", "F", "teen"),
    ("necklace", "toigo_pearl_necklace", "Collier de perles", "F", "teen"),
    ("necklace", "punkduck_lace-choker", "Ras-de-cou en dentelle", "F", "teen"),
    ("necklace", "elvs_chunky_chain~heart_necklace", "Chaîne et cœur", "F", "teen"),
    ("necklace", "punkduck_twisted_pearl_necklace", "Perles torsadées", "F", "young_adult"),
    ("bracelet", "culturalibre_leather_bracelet", "Bracelet en cuir", "FM", "teen"),
    ("bracelet", "culturalibre_cl_spiral_bracelets", "Spirales", "F", "teen"),
    ("bracelet", "elvs_bangle_bracelet1", "Jonc", "F", "child"),
    ("bracelet", "elvs_bracelet_pearls-l1", "Bracelet de perles", "F", "child"),
    ("bracelet", "elvs_multi_bangle_bracelet1", "Joncs empilés", "F", "teen"),
    ("bracelet", "punkduck_bracelet_infinity_love", "Infini", "FM", "teen"),
    ("ring", "toigo_diamond_ring_and_wedding_band", "Solitaire et alliance", "F", "young_adult"),
    ("ring", "joachip_ring_1", "Chevalière", "FM", "teen"),
    ("ring", "wolgade_diamond_ring_01", "Bague diamant", "F", "teen"),
    ("anklet", "elvs_pearl_anklet_1", "Perles", "F", "teen"),
    ("anklet", "elvs_braided_anklet1", "Tressée", "F", "teen"),
    ("anklet", "elvs_circle_chain_anklet1", "Chaîne à anneaux", "F", "teen"),
    ("anklet", "elvs_interlocking_rings_anklet1", "Anneaux entrelacés", "F", "teen"),
    ("anklet", "elvs_chunky_chain_anklet", "Grosse chaîne", "FM", "teen"),
    ("earrings", "elvs_f_earring_array1_l", "Rangée de boucles", "F", "teen"),
    ("necklace", "elvs_goth_statement_necklace1", "Plastron noir", "F", "young_adult"),
    ("navel", "elvs_stars_belly_circlet", "Chaîne d'étoiles", "F", "young_adult"),
    ("navel", "elvs_heart_belly_jewel", "Bijou cœur", "F", "young_adult"),
    ("navel", "elvs_navel_ring_heartfob", "Anneau à breloque", "F", "young_adult"),
    ("navel", "wojackowl_belly_piercing", "Piercing", "FM", "young_adult"),
]


# ------------------------------------------------------------------------------------------- fichiers MakeHuman

def find_file(folder, ext):
    return next((os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.lower().endswith(ext)), None)


def read_mhclo(path):
    """En-tête (échelles, fichiers) et, pour chaque sommet, (sommets du corps, poids, décalage) en repère MakeHuman."""
    info = {"verts": [], "scales": {}, "offset": 0}
    reading = False
    for raw in open(path, encoding="utf-8", errors="replace"):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if reading:
            if len(parts) >= 9 and all(p.lstrip("-").replace(".", "", 1).replace("e-", "", 1).isdigit() for p in parts[:3]):
                v = [int(p) for p in parts[:3]]
                w = [float(p) for p in parts[3:6]]
                d = [float(p) for p in parts[6:9]]
                info["verts"].append((v, w, d))
                continue
            if len(parts) == 1 and parts[0].isdigit():   # sommet collé à un seul sommet du corps
                info["verts"].append(([int(parts[0])] * 3, [1.0, 0.0, 0.0], [0.0, 0.0, 0.0]))
                continue
            reading = False
        key = parts[0]
        if key in ("x_scale", "y_scale", "z_scale") and len(parts) >= 4:
            info["scales"][key[0]] = (int(parts[1]), int(parts[2]), float(parts[3]))
        elif key in ("obj_file", "material", "name"):
            info[key] = parts[1] if len(parts) > 1 else ""
        elif key == "verts":
            reading = True
            info["offset"] = int(parts[1]) if len(parts) > 1 else 0
    return info


def read_obj(path):
    uvs, faces = [], []
    for raw in open(path, encoding="utf-8", errors="replace"):
        parts = raw.split()
        if not parts:
            continue
        if parts[0] == "vt":
            uvs.append((float(parts[1]), float(parts[2])))
        elif parts[0] == "f":
            face = []
            for token in parts[1:]:
                ids = token.split("/")
                v = int(ids[0]) - 1
                t = int(ids[1]) - 1 if len(ids) > 1 and ids[1] else None
                face.append((v, t))
            faces.append(face)
    return uvs, faces


def read_mhmat(path):
    mat = {}
    if not path or not os.path.exists(path):
        return mat
    for raw in open(path, encoding="utf-8", errors="replace"):
        parts = raw.split()
        if len(parts) >= 2 and not parts[0].startswith(("#", "//")):
            mat[parts[0]] = parts[1:]
    return mat


# ------------------------------------------------------------------------------------------- géométrie d'aide
BASE_OBJ = os.path.join(os.environ["USERPROFILE"], "mpfbdata", "3dobjs", "base.obj")
_BASE = {}


def _base_mesh():
    """Sommets du maillage de base hm08 (repère MakeHuman, décimètres), arbre des sommets de peau, hauteur du corps."""
    if not _BASE:
        from mathutils.kdtree import KDTree
        verts = [Vector([float(x) for x in raw.split()[1:4]]) for raw in open(BASE_OBJ, encoding="utf-8")
                 if raw.startswith("v ")]
        _BASE["verts"] = verts
        _BASE["rules"] = {}
    return _BASE["verts"]


def helper_rule(n, by_base):
    """Point d'aide n exprimé d'après les 4 sommets de peau les plus proches (poids en inverse de la distance) +
    décalage en repère MakeHuman, rapporté à la hauteur du corps de base : il suit corps, formes et os."""
    verts = _base_mesh()
    rules = _BASE["rules"]
    key = (n, len(by_base))
    if key not in rules:
        tree = _BASE.get(("tree", len(by_base)))
        if tree is None:
            from mathutils.kdtree import KDTree
            skin = [i for i in by_base if i < len(verts)]
            tree = KDTree(len(skin))
            for i in skin:
                tree.insert(verts[i], i)
            tree.balance()
            _BASE[("tree", len(by_base))] = tree
            ys = [verts[i].y for i in skin]
            _BASE["height"] = max(ys) - min(ys)
        found = tree.find_n(verts[n], 4)
        inv = [1.0 / max(d, 1e-4) for _co, _i, d in found]
        total = sum(inv)
        weights = [w / total for w in inv]
        refs = [i for _co, i, _d in found]
        mean = Vector((0.0, 0.0, 0.0))
        for i, w in zip(refs, weights):
            mean += verts[i] * w
        rules[key] = (refs, weights, (verts[n] - mean) / _BASE["height"])
    return rules[key]


# ------------------------------------------------------------------------------------------- ajustement

def build_item(zone, item_id, set_id, report):
    return fit(os.path.join(SOURCE, item_id), set_id, f"acc_{zone}_{item_id}", report) is not None


def read_delete_verts(path):
    """Sommets du corps de base que le vêtement cache (section delete_verts du .mhclo : nombres et plages « a - b »)."""
    out, reading = set(), False
    for raw in open(path, encoding="utf-8", errors="replace"):
        parts = raw.split()
        if not parts or parts[0].startswith("#"):
            continue
        if parts[0] == "delete_verts":
            reading = True
            continue
        if not reading:
            continue
        if not all(p == "-" or p.isdigit() for p in parts):
            break
        i = 0
        while i < len(parts):
            if i + 2 < len(parts) and parts[i + 1] == "-":
                out.update(range(int(parts[i]), int(parts[i + 2]) + 1))
                i += 3
            else:
                out.add(int(parts[i]))
                i += 1
    return out


def fit(folder, set_id, name, report, mhmat_path=None, hide=False, max_texture=2048):
    """Ajuste le contenu MakeHuman de `folder` sur le corps <set_id> et l'exporte en assets/cas/<set_id>/<name>.glb.
    mhmat_path : autre matière (variante de couleur d'un vêtement). Formes qui ne bougent pas le contenu retirées ;
    textures ramenées à max_texture px. hide : renvoie aussi les sommets du corps cachés (règle prudente de MPFB : un
    sommet n'est caché que si toutes ses faces le sont). Renvoie la liste cachée (vide si hide est faux) ou None."""
    mhclo_path = find_file(folder, ".mhclo")
    if not mhclo_path:
        report(f"[ajustement] {name} : introuvable ({folder})")
        return None
    clo = read_mhclo(mhclo_path)
    obj_path = os.path.join(folder, clo.get("obj_file", "")) if clo.get("obj_file") else find_file(folder, ".obj")
    uvs, faces = read_obj(obj_path)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, set_id, "body.glb"))
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    mesh = body.data
    tags = mesh.attributes.get("_BODYVERT")
    if tags is None:
        report(f"[ajustement] {set_id} : corps sans _BODYVERT")
        return None
    base_of = {}
    for i, value in enumerate(tags.data):
        base_of.setdefault(int(round(value.value)), i)
    hidden = []
    if hide:
        doomed = read_delete_verts(mhclo_path)
        if doomed:
            base_ids = [int(round(v.value)) for v in tags.data]
            faces_of = {}
            for poly in mesh.polygons:
                ids = {base_ids[k] for k in poly.vertices}
                for b in ids:
                    faces_of.setdefault(b, []).append(ids)
            hidden = sorted(b for b in doomed if all(ids <= doomed for ids in faces_of.get(b, [])))
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    deform = bm.verts.layers.deform.active
    shapes = list(bm.verts.layers.shape.values())
    uv_layer = bm.loops.layers.uv.active or bm.loops.layers.uv.new("UVMap")
    original = list(bm.verts)

    # Sommets du corps par numéro du corps de base (pris avant d'ajouter les sommets de l'accessoire).
    by_base = {n: bm.verts[k] for n, k in base_of.items()}
    # Géométrie d'aide de MakeHuman (collant, jupe : sommets au-delà du corps) absente de nos corps exportés : chaque
    # point d'aide est recréé d'après les sommets de peau les plus proches sur le maillage de base (voir helper_rule).
    helper_scale = {}

    def layer_height(layer):
        if layer not in helper_scale:
            zs = [position(v, layer).z for v in original]
            helper_scale[layer] = max(zs) - min(zs)  # hauteur du corps (m)
        return helper_scale[layer]

    def position(v, layer=None):
        return Vector(v[layer]) if layer is not None else v.co

    def pos(n, layer=None):
        n += clo["offset"]
        if n in by_base:
            return position(by_base[n], layer)
        refs, weights, d = helper_rule(n, by_base)
        p = Vector((0.0, 0.0, 0.0))
        for r, w in zip(refs, weights):
            p += position(by_base[r], layer) * w
        k = layer_height(layer)
        return p + Vector((d[0] * k, -d[2] * k, d[1] * k))

    def groups_of(n):
        n += clo["offset"]
        if n in by_base:
            return list(by_base[n][deform].items())
        refs, weights, _d = helper_rule(n, by_base)
        acc = {}
        for r, w in zip(refs, weights):
            for g, wt in by_base[r][deform].items():
                acc[g] = acc.get(g, 0.0) + w * wt
        return list(acc.items())

    def scales(layer=None):
        # Repère MakeHuman (x, y vers le haut, z vers l'avant) = Blender (x, -y, z) après l'import glTF.
        axis = {"x": lambda q: q.x, "y": lambda q: q.z, "z": lambda q: q.y}
        out = {}
        for a, (v1, v2, den) in clo["scales"].items():
            out[a] = abs(axis[a](pos(v1, layer)) - axis[a](pos(v2, layer))) / den if den else 0.1
        return out

    def place(entry, layer, sc):
        verts, weights, d = entry
        q = Vector((0.0, 0.0, 0.0))
        for n, w in zip(verts, weights):
            q += pos(n, layer) * w
        return q + Vector((d[0] * sc.get("x", 0.1), -d[2] * sc.get("z", 0.1), d[1] * sc.get("y", 0.1)))

    helpers = {n + clo["offset"] for verts, _w, _d in clo["verts"] for n in verts if n + clo["offset"] not in by_base}
    if helpers and not os.path.exists(BASE_OBJ):
        report(f"[ajustement] {set_id} : {name} ignoré (géométrie d'aide, {BASE_OBJ} introuvable)")
        return None
    base_scales = scales()
    key_scales = {sl: scales(sl) for sl in shapes}
    new = []
    for entry in clo["verts"]:
        co = place(entry, None, base_scales)
        v = bm.verts.new(co)
        acc = {}
        for n, w in zip(entry[0], entry[1]):
            for g, wt in groups_of(n):
                acc[g] = acc.get(g, 0.0) + w * wt
        best = sorted(((g, wt) for g, wt in acc.items() if wt > 0), key=lambda kv: -kv[1])[:4]
        total = sum(wt for _g, wt in best) or 1.0
        for g, wt in best:
            v[deform][g] = wt / total
        for sl in shapes:
            v[sl] = place(entry, sl, key_scales[sl])
        new.append(v)
    if helpers:
        report(f"[ajustement] {set_id} : {name} : {len(helpers)} points d'aide recréés d'après la peau")
    made = 0
    for face in faces:
        try:
            f = bm.faces.new([new[vi] for vi, _t in face])
        except (ValueError, IndexError):
            continue
        f.smooth = True
        for lp, (_vi, ti) in zip(f.loops, face):
            if ti is not None and ti < len(uvs):
                lp[uv_layer].uv = uvs[ti]
        made += 1
    bmesh.ops.delete(bm, geom=original, context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    # Formes qui ne déplacent aucun sommet du contenu (visage pour une robe…) : retirées (fichier plus léger).
    if mesh.shape_keys:
        import numpy as np
        count = len(mesh.vertices) * 3
        base = np.empty(count, dtype=np.float32)
        mesh.vertices.foreach_get("co", base)
        for block in list(mesh.shape_keys.key_blocks)[1:]:
            co = np.empty(count, dtype=np.float32)
            block.data.foreach_get("co", co)
            if not len(co) or np.abs(co - base).max() < 1e-5:
                body.shape_key_remove(block)
    for attr in [a.name for a in mesh.attributes if a.name.startswith("_")]:
        mesh.attributes.remove(mesh.attributes[attr])
    # Matière : texture de couleur (et carte de relief) du .mhmat, sinon sa couleur.
    if mhmat_path is None:
        mhmat_path = os.path.join(folder, clo["material"]) if clo.get("material") else find_file(folder, ".mhmat")
    mhmat = read_mhmat(mhmat_path)
    tex_folder = os.path.dirname(mhmat_path) if mhmat_path else folder
    mat = bpy.data.materials.new(f"Human.{name}")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    def load_image(file_name):
        image = bpy.data.images.load(os.path.join(tex_folder, file_name))
        if max(image.size) > max_texture:
            k = max_texture / max(image.size)
            image.scale(max(1, int(image.size[0] * k)), max(1, int(image.size[1] * k)))
        return image

    tex_name = (mhmat.get("diffuseTexture") or [None])[0]
    if tex_name and os.path.exists(os.path.join(tex_folder, tex_name)):
        tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image = load_image(tex_name)
        mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        mat.node_tree.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    elif "diffuseColor" in mhmat:
        rgb = [float(x) for x in mhmat["diffuseColor"][:3]]
        bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    normal_name = (mhmat.get("normalmapTexture") or [None])[0]
    if normal_name and os.path.exists(os.path.join(tex_folder, normal_name)):
        ntex = mat.node_tree.nodes.new("ShaderNodeTexImage")
        ntex.image = load_image(normal_name)
        ntex.image.colorspace_settings.name = "Non-Color"
        nmap = mat.node_tree.nodes.new("ShaderNodeNormalMap")
        mat.node_tree.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
        mat.node_tree.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    mesh.materials.clear()
    mesh.materials.append(mat)
    body.name = name
    out = os.path.join(OUT, set_id, f"{name}.glb")
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_apply=False,
                              export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
                              export_attributes=False, export_yup=True, export_image_format="AUTO")
    report(f"[ajustement] {set_id} : {name} ({made} faces, {len(new)} sommets, {len(hidden)} sommets de peau cachés)")
    return hidden


# ------------------------------------------------------------------------------------------- catalogue

def update_catalog(built):
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    labels = {(z, i): (label, sexes) for z, i, label, sexes, _a in ITEMS}
    for (zone, item_id), ages in built.items():
        cat_id = f"acc_{zone}"
        node = next((c for c in root.findall("Category") if c.get("id") == cat_id), None)
        if node is None:
            node = ET.SubElement(root, "Category", id=cat_id)
        item = next((i for i in node.findall("Item") if i.get("id") == item_id), None)
        if item is None:
            item = ET.SubElement(node, "Item", id=item_id)
        label, sexes = labels[(zone, item_id)]
        item.set("label", label)
        item.set("sex", sexes)
        item.set("ages", " ".join(a for a in AGES if a in ages))
        item.set("thumb", f"cas/thumbs/acc_{zone}_{item_id}.png")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    log = open(os.path.join(args[0], "journal_accessoires.txt"), "w", encoding="utf-8") if args else None

    def report(msg):
        print(msg)
        if log:
            log.write(msg + "\n")
            log.flush()

    only = set(args[1:])
    built = {}
    os.makedirs(os.path.join(OUT, "thumbs"), exist_ok=True)
    for zone, item_id, _label, sexes, min_age in ITEMS:
        if only and item_id not in only:
            continue
        for sex in sexes:
            for age in AGES[AGES.index(min_age):]:
                if build_item(zone, item_id, f"{sex.lower()}_{age}", report):
                    built.setdefault((zone, item_id), set()).add(age)
        thumb = find_file(os.path.join(SOURCE, item_id), ".thumb") if os.path.isdir(os.path.join(SOURCE, item_id)) else None
        if thumb:
            shutil.copy(thumb, os.path.join(OUT, "thumbs", f"acc_{zone}_{item_id}.png"))
    update_catalog(built)
    report(f"[accessoires] {len(built)} accessoires au catalogue")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        traceback.print_exc()
        if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1:
            with open(os.path.join(sys.argv[sys.argv.index("--") + 1], "journal_accessoires.txt"), "a", encoding="utf-8") as f:
                f.write(traceback.format_exc())
        raise
