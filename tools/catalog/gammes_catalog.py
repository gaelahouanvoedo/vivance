"""Écrit les gammes de meubles (tools/blender/gammes.py : lits, sièges…) dans le catalogue et les textes du jeu.

  python tools/catalog/gammes_catalog.py

- data/tuning/build_catalog.xml : une entrée <Furniture> par meuble, avec ses <Variant> (coloris), entre les balises
  « gammes de meubles » (remplacées à chaque passage) ;
- data/lang/fr.xml et en.xml : noms des coloris (finish.<id>) ; en.xml : noms et descriptions anglais des meubles.
Les modèles viennent de tools/blender/build_modern_furniture.py (assets/furniture/<id>.glb et <id>__<coloris>.glb).
"""
import os
import sys
from xml.sax.saxutils import quoteattr, escape

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "blender"))
import gammes  # noqa: E402

BEGIN = "<!-- gammes de meubles (tools/catalog/gammes_catalog.py : ne pas modifier à la main) -->"
END = "<!-- fin des gammes de meubles -->"
OLD = ("<!-- gamme de lits (tools/catalog/lits_catalog.py : ne pas modifier à la main) -->", "<!-- fin de la gamme de lits -->")


def replace_block(path, block, anchor, element=False):
    """Remplace le bloc entre BEGIN et END ; s'il n'existe pas, l'insère après la ligne qui contient `anchor` (ou
    après la fin de son élément quand il s'étend sur plusieurs lignes : element=True)."""
    text = open(path, encoding="utf-8").read()
    if BEGIN in text:
        start = text.index(BEGIN)
        stop = text.index(END) + len(END)
        text = text[:start] + block.lstrip() + text[stop:]
    else:
        line_end = text.index("\n", text.index(anchor)) + 1
        if element:
            close = text.index("/>", text.index(anchor)) + 2
            line_end = text.index("\n", close) + 1
        text = text[:line_end] + block + "\n" + text[line_end:]
    open(path, "w", encoding="utf-8", newline="").write(text)


def drop_old(path):
    """Ancien bloc (gamme de lits seule) : retiré, le nouveau bloc le remplace."""
    text = open(path, encoding="utf-8").read()
    if OLD[0] in text:
        start = text.index(OLD[0])
        start = text.rfind("\n", 0, start) + 1
        stop = text.index("\n", text.index(OLD[1])) + 1
        open(path, "w", encoding="utf-8", newline="").write(text[:start] + text[stop:])


def main():
    items = gammes.catalog()
    finishes = gammes.finishes()
    catalog_file = os.path.join(ROOT, "data", "tuning", "build_catalog.xml")
    drop_old(catalog_file)
    rows = ["  " + BEGIN]
    for fid, b in items.items():
        attrs = [("id", fid)] + list(b["attrs"])
        attrs += [("category", b["category"]), ("name", b["name"]), ("price", str(b["price"])), ("w", str(b["w"])),
                  ("d", str(b["d"])), ("color", b["color"]), ("description", b["description"])]
        rows.append("  <Furniture " + " ".join("%s=%s" % (k, quoteattr(v)) for k, v in attrs) + ">")
        for vid, swatch, _roles in b["variants"]:
            rows.append('    <Variant id=%s color=%s/>' % (quoteattr(vid), quoteattr(swatch)))
        rows.append("  </Furniture>")
    rows.append("  " + END)
    replace_block(catalog_file, "\n".join(rows), '<Furniture id="crib"', element=True)

    used = {vid for b in items.values() for vid, _s, _r in b["variants"]}
    missing = sorted(used - set(finishes))
    if missing:
        raise SystemExit("coloris sans nom (FINISHES) : " + ", ".join(missing))
    for lang, k in (("fr", 0), ("en", 1)):
        path = os.path.join(ROOT, "data", "lang", lang + ".xml")
        drop_old(path)
        rows = ["  " + BEGIN]
        for vid in sorted(used):
            rows.append('  <Text key="finish.%s">%s</Text>' % (vid, escape(finishes[vid][k])))
        if lang == "en":
            for fid, b in items.items():
                name, desc = b["en"]
                rows.append('  <Text key="furniture.%s.name">%s</Text>' % (fid, escape(name)))
                rows.append('  <Text key="furniture.%s.description">%s</Text>' % (fid, escape(desc)))
        rows.append("  " + END)
        replace_block(path, "\n".join(rows), '<Text key="relations.grudge">')
    print("meubles :", len(items), "| coloris :", sum(len(b["variants"]) for b in items.values()))


if __name__ == "__main__":
    main()
