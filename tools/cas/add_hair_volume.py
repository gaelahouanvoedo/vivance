"""Volume des coiffures du créateur : deux couches de mèches en plus de la coiffure d'origine.

    python tools/cas/add_hair_volume.py [<set> ...]

Les coiffures MakeHuman sont des nappes de mèches (cartes découpées) collées au crâne : vues de près, elles
paraissent plates. Pour chaque modèle assets/cas/<set>/hair_*.glb, chaque primitive est dupliquée deux fois,
décollée le long de ses normales (SHELLS, en mètres) : les mèches se superposent en épaisseur et la chevelure
gagne du volume. Les couches partagent tout le reste avec l'original (coordonnées de texture, normales, os et
poids, formes du créateur et expressions, indices, matériau) : seules les positions sont nouvelles, donc elles
suivent exactement les animations et les curseurs. Le modèle est marqué (extras.hair_shells) : relancer l'outil ne
rajoute rien.

Coiffures déjà denses (plus de DENSE sommets, comme les boucles serrées) : pas de couches, elles ont le volume et les
couches tripleraient le dessin de chaque personnage qui les porte ; des couches déjà ajoutées y sont retirées.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from add_body_shapes import add_accessor, read_glb, read_positions, write_glb  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CAS = ROOT / "assets" / "cas"
SHELLS = (0.004, 0.009)  # décollement de chaque couche (m)
DENSE = 40000  # sommets de la coiffure d'origine au-delà desquels on n'ajoute pas de couches


def generated_styles():
    """Coiffures générées par tools/blender/build_hair.py (table STYLES) : faites mèche par mèche, sans couches."""
    import re
    text = (ROOT / "tools" / "blender" / "build_hair.py").read_text(encoding="utf-8")
    block = text[text.index("STYLES = {"):]
    return set(re.findall(r'^    "(\w+)": ', block, flags=re.M))


def read_vectors(doc, binary, index):
    """Accesseur VEC3 flottant (normales) -> tableau n × 3."""
    return read_positions(doc, binary, index)


def base_vertices(doc):
    """Sommets de la coiffure d'origine (primitives distinctes, sans les couches qui en sont des copies)."""
    seen, total = set(), 0
    for mesh in doc.get("meshes", []):
        for prim in mesh["primitives"]:
            key = (prim.get("indices"), prim["attributes"].get("NORMAL"))
            if key in seen:
                continue
            seen.add(key)
            total += doc["accessors"][prim["attributes"]["POSITION"]]["count"]
    return total


def strip_shells(path, doc, binary):
    """Retire les couches (copies d'une primitive : mêmes indices et normales) d'une coiffure dense."""
    for mesh in doc.get("meshes", []):
        seen, kept = set(), []
        for prim in mesh["primitives"]:
            key = (prim.get("indices"), prim["attributes"].get("NORMAL"))
            if key not in seen:
                seen.add(key)
                kept.append(prim)
        mesh["primitives"] = kept
    doc["extras"]["hair_shells"] = 0
    doc["extras"]["hair_dense"] = True
    write_glb(path, doc, binary)


def thicken(path):
    doc, binary = read_glb(path)
    extras = doc.setdefault("extras", {})
    if base_vertices(doc) > DENSE:
        if extras.get("hair_shells"):
            strip_shells(path, doc, binary)
            print(f"[cheveux] {path.parent.name}/{path.name} : dense, couches retirées")
        else:
            extras["hair_shells"] = 0
        return False
    if extras.get("hair_shells") is not None:
        return False
    for mesh in doc.get("meshes", []):
        added = []
        for prim in mesh["primitives"]:
            attrs = prim["attributes"]
            if "POSITION" not in attrs or "NORMAL" not in attrs:
                continue
            positions = read_positions(doc, binary, attrs["POSITION"])
            normals = read_vectors(doc, binary, attrs["NORMAL"])
            lengths = np.linalg.norm(normals, axis=1, keepdims=True)
            normals = normals / np.maximum(lengths, 1e-8)
            for offset in SHELLS:
                shell = dict(prim)
                shell["attributes"] = dict(attrs)
                shell["attributes"]["POSITION"] = add_accessor(doc, binary, (positions + normals * offset).astype(np.float32))
                added.append(shell)
        mesh["primitives"].extend(added)
    extras["hair_shells"] = len(SHELLS)
    doc["buffers"][0]["byteLength"] = len(binary) + (-len(binary) % 4)
    write_glb(path, doc, binary)
    return True


def main():
    wanted = set(sys.argv[1:])
    generated = generated_styles()
    done = 0
    for folder in sorted(p for p in CAS.iterdir() if p.is_dir() and (p / "body.glb").exists()):
        if wanted and folder.name not in wanted:
            continue
        for path in sorted(folder.glob("hair_*.glb")):
            if path.stem[len("hair_"):] in generated:
                continue
            if thicken(path):
                done += 1
    print(f"[cheveux] {done} coiffures épaissies")


if __name__ == "__main__":
    main()
