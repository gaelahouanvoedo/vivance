"""Toutes les gammes de meubles de Vivance (une fiche par famille : lits.py, sieges.py…), réunies.

Chaque fiche fournit MATERIALS, FINISHES (coloris : français, anglais) et catalog() au format commun :
id -> {name, description, price, w, d, category, attrs, color, variants, build(p, M), resolve(roles), en}.
  - tools/blender/build_modern_furniture.py en tire les modèles (<id>.glb, <id>__<coloris>.glb) ;
  - tools/catalog/gammes_catalog.py en tire le catalogue (build_catalog.xml) et les textes (fr, en) ;
  - tools/library/fetch_polyhaven.py en tire les matières à télécharger et à teindre.
Pas de bpy ici.
"""
import importlib

NAMES = ["lits", "sieges", "teles", "frigos", "cuisinieres", "tables", "canapes", "chaises", "salle_de_bain", "bureaux", "rangements", "luminaires", "cuisine"]   # une fiche par famille, dans l'ordre du catalogue


def _modules():
    return [importlib.import_module(n) for n in NAMES]


def materials():
    out = {}
    for m in _modules():
        out.update(m.MATERIALS)
    return out


def finishes():
    out = {}
    for m in _modules():
        out.update(m.FINISHES)
    return out


def catalog():
    out = {}
    for m in _modules():
        out.update(m.catalog())
    return out


def textures():
    return sorted({v[1].rsplit(".", 1)[0] for v in materials().values() if v[1]})


def tints():
    out = {}
    for v in materials().values():
        if v[1] and len(v) > 3:
            lst = out.setdefault(v[1].rsplit(".", 1)[0], [])
            if v[3] not in lst:
                lst.append(v[3])
    return out
