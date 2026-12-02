"""Remplace une image intégrée à un modèle glTF binaire (.glb) par un fichier PNG, sans repasser par Blender : affiche
publicitaire retouchée, texture corrigée. L'image est retrouvée par son nom (images[].name) ; les nouveaux octets sont
ajoutés au tampon et l'image y pointe (l'ancienne vue reste, sans effet).

    python tools/assets/replace_embedded_image.py <modèle.glb> <nom de l'image> <image.png>
    python tools/assets/replace_embedded_image.py --all <nom de l'image> <image.png>   (tous les .glb de assets/)
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cas"))
from add_body_shapes import read_glb, write_glb  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]


def replace(path, name, png):
    doc, binary = read_glb(path)
    hits = [im for im in doc.get("images", []) if im.get("name") == name and "bufferView" in im]
    if not hits:
        return False
    data = png.read_bytes()
    binary.extend(b"\0" * (-len(binary) % 4))
    offset = len(binary)
    binary.extend(data)
    doc["bufferViews"].append({"buffer": 0, "byteOffset": offset, "byteLength": len(data)})
    for im in hits:
        im["bufferView"] = len(doc["bufferViews"]) - 1
        im["mimeType"] = "image/png"
    doc["buffers"][0]["byteLength"] = len(binary) + (-len(binary) % 4)
    write_glb(path, doc, binary)
    return True


def main():
    args = sys.argv[1:]
    if len(args) != 3:
        sys.exit(__doc__)
    target, name, png = args[0], args[1], Path(args[2])
    paths = sorted(ROOT.glob("assets/**/*.glb")) if target == "--all" else [Path(target)]
    done = [p for p in paths if replace(p, name, png)]
    for p in done:
        print(f"[image] {name} remplacée dans {p.relative_to(ROOT) if p.is_absolute() else p}")
    if not done:
        print(f"[image] {name} : aucun modèle ne l'intègre")


if __name__ == "__main__":
    main()