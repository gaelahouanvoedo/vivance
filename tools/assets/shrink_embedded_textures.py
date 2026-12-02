"""Ramène les images intégrées aux modèles glTF binaires (.glb) à une taille maximale, sans repasser par Blender.

Les vêtements de la communauté MakeHuman arrivent avec des textures de 4096 px : sur un personnage vu à quelques mètres,
2048 px suffisent, et chaque image de 4096 px pèse 64 Mo en mémoire vidéo (mipmaps compris) et ralentit l'apparition
des passants. Chaque image plus grande que --max est réduite (filtre de Lanczos), dans son format d'origine (JPEG
qualité 92, PNG optimisé) ; le tampon est reconstruit vue par vue (alignement sur 4 octets gardé), sans octets morts.

    python tools/assets/shrink_embedded_textures.py [--max 2048] [dossier ou fichier ...]   (défaut : assets/cas)
"""
import argparse
import io
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cas"))
from add_body_shapes import read_glb, write_glb  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]


def shrink_image(data, mime, limit):
    """Octets de l'image réduite, ou None si elle tient déjà dans la limite."""
    try:
        image = Image.open(io.BytesIO(data))
    except Exception:   # format non lu (image vide, compressée pour le GPU…) : laissée telle quelle
        return None
    if max(image.size) <= limit:
        return None
    k = limit / max(image.size)
    size = (max(1, round(image.size[0] * k)), max(1, round(image.size[1] * k)))
    small = image.resize(size, Image.LANCZOS)
    out = io.BytesIO()
    if mime == "image/jpeg":
        small.convert("RGB").save(out, "JPEG", quality=92, optimize=True)
    else:
        small.save(out, "PNG", optimize=True)
    return out.getvalue()


def shrink_glb(path, limit):
    doc, binary = read_glb(path)
    images = {im["bufferView"]: im.get("mimeType", "image/png") for im in doc.get("images", []) if "bufferView" in im}
    replaced = {}
    for view, mime in images.items():
        v = doc["bufferViews"][view]
        start = v.get("byteOffset", 0)
        new = shrink_image(bytes(binary[start:start + v["byteLength"]]), mime, limit)
        if new is not None:
            replaced[view] = new
    if not replaced:
        return 0
    out = bytearray()
    for i, v in enumerate(doc["bufferViews"]):
        start = v.get("byteOffset", 0)
        chunk = replaced.get(i, bytes(binary[start:start + v["byteLength"]]))
        out.extend(b"\0" * (-len(out) % 4))
        v["byteOffset"] = len(out)
        v["byteLength"] = len(chunk)
        out.extend(chunk)
    doc["buffers"][0]["byteLength"] = len(out) + (-len(out) % 4)
    write_glb(path, doc, out)
    return len(replaced)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--max", type=int, default=2048)
    parser.add_argument("paths", nargs="*", default=[str(ROOT / "assets" / "cas")])
    args = parser.parse_args()
    files = []
    for p in map(Path, args.paths):
        files += sorted(p.rglob("*.glb")) if p.is_dir() else [p]
    before = sum(f.stat().st_size for f in files)
    images = models = 0
    for f in files:
        n = shrink_glb(f, args.max)
        if n:
            images += n
            models += 1
    after = sum(f.stat().st_size for f in files)
    print(f"{images} images réduites dans {models} modèles ; {before / 1e6:.0f} Mo -> {after / 1e6:.0f} Mo")


if __name__ == "__main__":
    main()
