"""Suivi « objet -> actions » : régénère docs/objets-actions.md depuis le catalogue des meubles et objets
(data/tuning/build_catalog.xml) et les interactions (data/tuning/interactions.xml), avec les noms affichés en jeu
(data/lang/fr.xml). À relancer après chaque changement d'actions :

    python tools/docs/objets_actions.py
"""
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATEGORIES = {
    "living": "Salon", "bedroom": "Chambre", "kitchen": "Cuisine", "bathroom": "Salle de bain", "office": "Bureau",
    "outdoor": "Extérieur", "lighting": "Lumière", "decor": "Décoration", "kids": "Enfants",
}


def texts():
    out = {}
    for t in ET.parse(ROOT / "data" / "lang" / "fr.xml").getroot().iter("Text"):
        out[t.get("key")] = (t.text or "").strip()
    return out


def interactions():
    out = {}
    for n in ET.parse(ROOT / "data" / "tuning" / "interactions.xml").getroot().iter("Interaction"):
        out[n.get("id")] = n.attrib
    return out


AGES = {"baby": "bébés", "child": "enfants", "teen": "ados", "young_adult": "jeunes adultes", "adult": "adultes",
        "elder": "seniors"}


def ages(attrs):
    """Âges en français, seulement quand l'action est réservée à certains âges."""
    words = attrs.get("ages", "").split()
    if not words or {"child", "teen", "young_adult", "adult", "elder"} <= set(words):
        return ""
    return "réservé : " + ", ".join(AGES.get(w, w) for w in words)


def duration(attrs):
    m = attrs.get("minutes")
    if not m:
        return ""
    m = int(m)
    return f"{m // 60} h {m % 60:02d}" if m >= 60 and m % 60 else (f"{m // 60} h" if m >= 60 else f"{m} min")


def main():
    tr = texts()
    acts = interactions()
    rows = {}
    for f in ET.parse(ROOT / "data" / "tuning" / "build_catalog.xml").getroot().iter("Furniture"):
        cat = ("Maison (livraisons)" if f.get("id") == "delivery_bag"
               else "Lieux de la ville (éléments fixes)" if f.get("fixture") == "true"
               else CATEGORIES.get(f.get("category", ""), f.get("category") or "Autres"))
        name = f.get("name") or f.get("id")
        actions = []
        for a in (f.get("actions") or "").split():
            attrs = acts.get(a)
            label = tr.get(f"action.{a}") or a
            if attrs is None:
                actions.append(f"{label} (`{a}` : pas une action jouable, état interne)")
                continue
            if attrs.get("held") == "true":
                continue   # état du bébé pendant un soin (pas une action)
            extra = [x for x in (duration(attrs), ages(attrs)) if x]
            if attrs.get("hidden") == "true":
                extra.append("automatique, pas dans le menu")
            actions.append(f"{label}" + (f" ({' · '.join(extra)})" if extra else ""))
        rows.setdefault(cat, []).append((name, f.get("id"), actions))
    lines = ["# Objets et leurs actions", "",
             "Fichier généré par `python tools/docs/objets_actions.py` depuis `data/tuning/build_catalog.xml` et",
             "`data/tuning/interactions.xml` : ne pas modifier à la main, relancer le script après chaque changement.", ""]
    for cat in sorted(rows):
        lines += [f"## {cat}", "", "| Objet | Identifiant | Actions |", "|---|---|---|"]
        for name, fid, actions in rows[cat]:
            lines.append(f"| {name} | `{fid}` | {'<br>'.join(actions) if actions else '—'} |")
        lines.append("")
    out = ROOT / "docs" / "objets-actions.md"
    out.write_text("\n".join(lines), encoding="utf-8")
    print(f"{sum(len(r) for r in rows.values())} objets -> {out}")


if __name__ == "__main__":
    main()
