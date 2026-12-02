---
name: vivance-objet
description: Modéliser un meuble, un appareil ou un objet de décor de Vivance dans Blender par script Python (build_modern_furniture.py, classe Piece), d'après une photo ou un objet réel. À utiliser dès que le joueur demande un meuble, un électroménager, un objet de lieu (chaise, comptoir, appareil de sport, filet, poubelle…) ou envoie la photo d'un objet à reproduire.
---

# Modéliser un objet de Vivance

Lire d'abord `docs/methode-modelisation.md` (style, 6 étapes, liste de contrôle) : cette fiche ne fait que la
préciser pour les objets.

## Où va l'objet

- **Meuble du catalogue** (acheté en mode Mobilier) ou **objet de décor d'un lieu** : une fonction dans
  `tools/blender/build_modern_furniture.py`, inscrite dans `FURNITURE` (catalogue), `DECOR` (décor des lieux) ou `GYM`.
  Petits objets (moins de 40 cm) : aussi dans `LOW_DETAIL` (moitié moins de segments).
- **Objet tenu en main** (téléphone, arrosoir, barre…) : `tools/blender/build_props.py`, avec ses repères `grip`
  (paume : X pouce, Y doigts, Z hors de la paume) et `contact…` ; contrôle `AfriLife.exe --prises`.
- **Élément fixe d'un lieu** qui propose une action (banc, présentoir, bassin) : voir la fiche `vivance-lieu`
  (`loisirs.FIXTURES`), l'objet lui-même reste ici.
- Un modèle CC0 de Poly Haven convient tel quel ? `tools/library/fetch_polyhaven.py` puis
  `tools/blender/build_real_furniture.py` (table `FURNITURE` : mise aux mesures). Sinon on le modélise.

## Les briques (classe `Piece` de build_modern_furniture.py)

Repère : X largeur, **-Y devant**, dos contre +Y, Z en haut, sol à 0, en mètres.

| Brique | Pour |
|---|---|
| `p.box(x0, y0, z0, x1, y1, z1, mat, bevel=0.01, segments=3)` | caissons, plateaux, montants (biseautés) |
| `p.cushion(...)` | coussins, matelas, assises bombées |
| `p.cylinder(x, y, z0, z1, r0, r1, mat, segments, axis)` | pieds fuselés, tubes, poteaux |
| `p.bar(a, b, r, mat)` | barre entre deux points (structure, filet, cadre) |
| `p.sphere`, `p.disc` | boutons, plaques, cadrans |
| `p.handle(x, y, z, length, vertical)` | poignées |
| `p.prism(points, z0, z1, mat)` | contours galbés (piano, comptoir arrondi) |
| `_tilted(p, bm, angle, at)` | pièce inclinée |

`p.build()` assemble, pose les UV en projection boîte à la taille réelle et règle les arêtes vives au-delà de 40°.

## Matériaux (préfixes lus par le moteur)

- `MEUBLE_bois_*`, `MEUBLE_tissu_*`, `MEUBLE_peint_*`, `MEUBLE_metal_*`, `MEUBLE_ceramique_*` : à déclarer dans
  `MATERIALS` (couleur, texture Poly Haven ou None, taille du carreau en m, teinte facultative).
- `LAMPE_*` : abat-jour lumineux la nuit. `CITY_screen` : écran. `VEHICULE_vitre_*` : verre transparent.
- Une nouvelle texture : l'ajouter à `fetch_polyhaven.TEXTURES`, jamais une image d'origine inconnue.

## Construire, exporter, contrôler

```
blender-launcher.exe -b --factory-startup --python tools/blender/build_modern_furniture.py -- - build/apercus <id>
```

- Sortie par défaut : `assets/furniture/<id>.glb` ; aperçu : `build/apercus/<id>.png` (vue de trois quarts).
- Meuble du catalogue : vérifier son emprise et ses cotes d'usage dans `data/tuning/build_catalog.xml` (assise, plan,
  `stand`), puis le poser en jeu (mode Mobilier) et le regarder de près et de loin.
- Objet de décor : le relier à son lieu (`city/kenney.py` `REAL` / `model(b, nom, x, z, y, rot)`), puis
  reconstruire le lieu (`build_lieux.py -- lots=<id>`) et le visiter (`AfriLife.exe --lieu <id>`).
- Montrer au joueur la photo du jeu à côté de sa référence avant de dire que c'est fini.
