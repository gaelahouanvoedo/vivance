"""Variante de couleur d'un vêtement du créateur : la texture de couleur de chaque modèle (toutes les tranches d'âge,
assets/cas/<sexe>_<âge>/<catégorie>_<id>.glb) est reteinte — seules les couleurs proches de la teinte d'origine du tissu
changent (chemise blanche, cravate, boutons gardent les leurs) —, puis enregistrée sous un nouvel identifiant, avec
sa liste de peau cachée (assets/cas/hide) et sa vignette (assets/cas/thumbs). Ajouter ensuite l'entrée au catalogue
(data/tuning/cas_catalog.xml).

  python tools/cas/recolor_outfit.py outfit toigo_male_suit_3 toigo_male_suit_3_brown 220 30 0.55 1.15
  (catégorie, id d'origine, nouvel id, teinte d'origine du tissu (degrés), nouvelle teinte, saturation, luminosité)
"""
import colorsys
import glob
import io
import json
import os
import shutil
import struct
import sys

from PIL import Image

CAS = "assets/cas"


def recolor(img, src_hue, dst_hue, sat, val, spread=45.0):
    img = img.convert("RGBA")
    px = img.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            h, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
            d = abs((h * 360 - src_hue + 180) % 360 - 180)
            if d > spread or v > 0.55:   # autre couleur (cravate) ou clair (chemise) : inchangé
                continue
            ns = sat
            nv = min(1.0, v * val + 0.04)
            nr, ng, nb = colorsys.hsv_to_rgb(dst_hue / 360, ns, nv)
            px[x, y] = (int(nr * 255), int(ng * 255), int(nb * 255), a)
    return img


def glb_recolor(src, dst, args):
    data = open(src, "rb").read()
    json_len = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + json_len])
    bin_start = 20 + json_len + 8
    blob = bytearray(data[bin_start:bin_start + struct.unpack("<I", data[20 + json_len:24 + json_len])[0]])
    color_images = {doc["textures"][m["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
                    for m in doc["materials"] if "baseColorTexture" in m.get("pbrMetallicRoughness", {})}
    # Nouveau tampon : chaque vue recopiée ; celles des images de couleur remplacées par l'image reteinte.
    out = bytearray()
    for i, view in enumerate(doc["bufferViews"]):
        chunk = bytes(blob[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]])
        for k in color_images:
            if doc["images"][k].get("bufferView") == i:
                buf = io.BytesIO()
                recolor(Image.open(io.BytesIO(chunk)), *args).save(buf, "PNG", optimize=True)
                chunk = buf.getvalue()
                doc["images"][k]["mimeType"] = "image/png"
        while len(out) % 4:
            out.append(0)
        view["byteOffset"] = len(out)
        view["byteLength"] = len(chunk)
        out += chunk
    while len(out) % 4:
        out.append(0)
    doc["buffers"][0]["byteLength"] = len(out)
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    glb = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(out))
    glb += struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(out), 0x004E4942) + bytes(out)
    open(dst, "wb").write(glb)


def main():
    category, old, new = sys.argv[1:4]
    args = tuple(float(a) for a in sys.argv[4:8])
    for src in glob.glob(f"{CAS}/*/{category}_{old}.glb"):
        dst = os.path.join(os.path.dirname(src), f"{category}_{new}.glb")
        glb_recolor(src, dst, args)
        print(dst)
    hide = f"{CAS}/hide/{category}_{old}.json"
    if os.path.exists(hide):
        shutil.copy(hide, f"{CAS}/hide/{category}_{new}.json")
    thumb = f"{CAS}/thumbs/{category}_{old}.png"
    if os.path.exists(thumb):
        recolor(Image.open(thumb), *args).save(f"{CAS}/thumbs/{category}_{new}.png")


if __name__ == "__main__":
    main()
