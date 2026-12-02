"""Greffe les formes mesurées par tools/blender/build_body_shapes.py dans les modèles du créateur.

    python tools/cas/add_body_shapes.py [<set> ...]

Pour chaque jeu de corps mesuré (build/cas_shapes/<set>.npz) et chaque modèle assets/cas/<set>/*.glb :
  - chaque sommet du modèle est retrouvé dans la mesure par sa position de base (le glTF découpe les sommets aux
    coutures : plusieurs sommets du fichier pour un sommet de Blender) ;
  - la déformation de chaque forme est ajoutée comme cible de forme glTF (POSITION), nommée comme le curseur du
    catalogue (breast_up, buttocks_down...). Une forme déjà présente est remplacée (l'outil peut être relancé).
Les variantes de couleur (recolor_outfit.py) ont la géométrie de leur vêtement d'origine : retrouvées par position.
Les maillots et sous-vêtements (découpés dans le corps, légèrement décollés) ne correspondent à aucune mesure : ils
sont refaits ensuite par build_swimwear.py / build_underwear.py, qui reprennent les formes du corps.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree

ROOT = Path(__file__).resolve().parents[2]
SHAPES = ROOT / "build" / "cas_shapes"
CAS = ROOT / "assets" / "cas"
TOLERANCE = 2e-4  # m : positions de base identiques (arrondis de l'export)
CUT_FROM_BODY = ("underwear_", "undertop_", "bottom_swim_", "outfit_swimsuit_")


def read_glb(path):
    data = path.read_bytes()
    json_len = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + json_len])
    rest = data[20 + json_len:]
    binary = bytearray(rest[8:8 + struct.unpack("<I", rest[:4])[0]]) if rest else bytearray()
    return doc, binary


def write_glb(path, doc, binary):
    text = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    text += b" " * (-len(text) % 4)
    binary = bytes(binary) + b"\0" * (-len(binary) % 4)
    total = 12 + 8 + len(text) + 8 + len(binary)
    out = struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(text), 0x4E4F534A) + text
    out += struct.pack("<II", len(binary), 0x004E4942) + binary
    tmp = path.with_suffix(".glb.tmp")
    tmp.write_bytes(out)
    tmp.replace(path)


def read_positions(doc, binary, index):
    acc = doc["accessors"][index]
    view = doc["bufferViews"][acc["bufferView"]]
    offset = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = view.get("byteStride", 12)
    raw = np.frombuffer(bytes(binary), np.uint8, count=stride * (acc["count"] - 1) + 12, offset=offset)
    rows = np.lib.stride_tricks.as_strided(raw, shape=(acc["count"], 12), strides=(stride, 1))
    return rows.copy().view(np.float32).reshape(-1, 3).astype(np.float64)


def add_accessor(doc, binary, values):
    values = values.astype(np.float32)
    binary.extend(b"\0" * (-len(binary) % 4))
    offset = len(binary)
    binary.extend(values.tobytes())
    doc["bufferViews"].append({"buffer": 0, "byteOffset": offset, "byteLength": values.nbytes})
    doc["accessors"].append({"bufferView": len(doc["bufferViews"]) - 1, "componentType": 5126, "count": len(values),
                             "type": "VEC3", "min": values.min(axis=0).tolist(), "max": values.max(axis=0).tolist()})
    return len(doc["accessors"]) - 1


def to_gltf(blender):
    """Repère Blender (Z vers le haut) -> glTF (Y vers le haut)."""
    return np.stack([blender[:, 0], blender[:, 2], -blender[:, 1]], axis=1)


def load_measure(set_id):
    data = np.load(SHAPES / f"{set_id}.npz")
    base, shapes = {}, {}
    for name in data.files:
        shape, key = name.split("|", 1)
        if shape == "base":
            base[key] = to_gltf(data[name].astype(np.float64))
        else:
            shapes.setdefault(shape, {})[key] = to_gltf(data[name].astype(np.float64))
    return base, shapes


def match(positions, base, candidates):
    """(clé mesurée, indices) dont les positions de base correspondent à toutes celles du modèle."""
    for key in candidates:
        if key not in base:
            continue
        distance, index = cKDTree(base[key]).query(positions)
        if distance.max() <= TOLERANCE:
            return key, index
    return None, None


def patch(path, base, shapes):
    doc, binary = read_glb(path)
    stem = path.stem
    if stem == "body":
        candidates = ["body"]
    else:
        category = stem.split("_", 1)[0]
        exact = f"{category}:{stem.split('_', 1)[1]}" if "_" in stem else stem
        candidates = [exact] + sorted(k for k in base if k.startswith(category + ":") and k != exact)
    names = sorted(shapes)
    patched = 0
    for mesh in doc.get("meshes", []):
        target_names = mesh.setdefault("extras", {}).setdefault("targetNames", [])
        prims = [p for p in mesh["primitives"] if "POSITION" in p["attributes"]]
        found = []
        for prim in prims:
            positions = read_positions(doc, binary, prim["attributes"]["POSITION"])
            key, index = match(positions, base, candidates)
            if key is None:
                return f"aucune mesure ne correspond ({stem})"
            found.append((prim, key, index))
        for name in names:
            for prim, key, index in found:
                deformed = shapes[name].get(key)
                delta = (deformed - base[key])[index] if deformed is not None else np.zeros((len(index), 3))
                accessor = add_accessor(doc, binary, delta)
                targets = prim.setdefault("targets", [])
                if name in target_names:
                    targets[target_names.index(name)] = {"POSITION": accessor}
                else:
                    targets.append({"POSITION": accessor})
            if name not in target_names:
                target_names.append(name)
                if "weights" in mesh:
                    mesh["weights"].append(0.0)
        # Toutes les primitives d'un maillage ont le même nombre de cibles (règle glTF).
        count = len(target_names)
        if any(len(p.get("targets", [])) != count for p in mesh["primitives"]):
            return f"cibles incohérentes ({stem})"
        patched += 1
    if not patched:
        return f"aucun maillage ({stem})"
    doc["buffers"][0]["byteLength"] = len(binary) + (-len(binary) % 4)
    write_glb(path, doc, binary)
    return None


def main():
    wanted = sys.argv[1:]
    measured = sorted(p.stem for p in SHAPES.glob("*.npz"))
    for set_id in measured:
        if wanted and set_id not in wanted:
            continue
        base, shapes = load_measure(set_id)
        done, skipped = 0, []
        for path in sorted((CAS / set_id).glob("*.glb")):
            if path.name.startswith(CUT_FROM_BODY):
                continue  # refait par build_swimwear.py / build_underwear.py
            problem = patch(path, base, shapes)
            if problem:
                skipped.append(problem)
            else:
                done += 1
        print(f"[formes] {set_id} : {done} modèles, {len(shapes)} formes" + (f" ; ignorés : {skipped}" if skipped else ""))


if __name__ == "__main__":
    main()
