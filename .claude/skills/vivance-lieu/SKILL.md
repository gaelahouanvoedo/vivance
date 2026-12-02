---
name: vivance-lieu
description: Modéliser une maison ou un lieu de la ville de Vivance (bâtiment, terrain de sport, commerce, restaurant, école…) dans Blender par script Python, d'après les photos du joueur. À utiliser dès que le joueur envoie la photo d'une maison ou d'un lieu, ou demande de changer un bâtiment, un décor de lieu, des portes, portails, filets, enseignes.
---

# Modéliser une maison ou un lieu de Vivance

Lire d'abord `docs/methode-modelisation.md` (style, 6 étapes, liste de contrôle). Décision du joueur : **pas de mode
construction** ; maisons et lieux sont modélisés fidèlement d'après ses photos, le joueur n'achète que le mobilier.
Exigence : un lieu aussi soigné qu'une maison (on y entre, il est meublé, son lettrage est vrai).

## Une maison

1. **Le plan** : `tools/houses/<id>_plan.py` avec `plan_tools.py` (`Plan(width, depth, levels)`, `line`, `room`,
   `opening` portes et fenêtres, `stair`, `gate` portail, `pool` bassin, `solid`, `put` meubles, `floor`), vérifier
   `orientation_problems()`, écrire `data/houses/<id>.json`.
2. **Le modèle** : `tools/blender/maisons/<id>.py` avec `maisons/commun.py` (`Builder` : `box`, `cylinder`, `surface` ;
   `wall_piece` murs percés, `window_front/side/back`, `interior` cloisons, plinthes et chambranles, `lawn`, `flower_bed`, `palm`, `shrub`, `tree` ; `Parts` : morceaux à part, `gate`), export `export_parts` ->
   `assets/houses/<id>/` (morceaux + `parts.json`), aperçus `preview`. Toit à quatre pans : `hip_roof` de
   `maisons/maison_bordeaux.py` (à remonter dans `commun.py` s'il sert à une autre maison). S'inspirer de la maison la
   plus proche déjà faite (villa_jaune, villa_brique, immeuble…).
3. **La déclarer** dans `data/tuning/neighborhoods.xml` (prix, location, `<Unit>` pour les logements partagés).

## Un lieu de la ville

- Bibliothèques par famille dans `tools/blender/city/` : `loisirs.py` (boîte de nuit, piscine, musée, gym…),
  `commerces.py`, `restaurants.py`, `publics.py` (mairie, tour, aéroport), `ecoles.py`, `lieux.py` (plage, parc,
  terrains de foot et de basket), `jeux.py`, `electronique.py`.
- Briques de `city/common.py` (`MeshBuilder` : `box`, `rbox` biseautée, `segment_box`, `cylinder`, `surface`,
  `rock` ; `poster` pour les affiches) ; enseignes en volume `city/lettrage.py` ; meubles et objets par
  `city/kenney.py` (`model`, `place`, remplacés par nos meubles via `REAL`).
- **Morceaux à part** (`loisirs.GATES` -> `<lieu>.parts.json`) : battants `hinge`/`swing`, portails `slide`, toits
  `side=roof` (cachés en vue coupée), murs `side=wall` + `facing`, jets d'eau `pulse`, animaux `roam`.
- **Éléments fixes qui proposent une action** (`loisirs.FIXTURES` -> `<lieu>.fixtures.json`, `rotation` = côté
  d'accès ; modèle à part `fixture_mesh` -> `<lieu>_fx<n>.glb`) ; obstacles exacts `obstacles.json`.
- Personnel et habitants : `data/tuning/townies.xml` (postes, zones nommées `<lieu>.ambient.json`).

## Matériaux (préfixes lus par le moteur)

`MUR_enduit|brique|pierre_*`, `TOIT_tole|tuiles_*`, `SOL_gazon|asphalte|trottoir|bordure|marquage|sable_*`,
`ROCHE_*`, `EAU_<genre>_<couleur>`, `MEUBLE_*`, `LAMPE_*` (lampes de nuit), verre transparent (`common.TRANSPARENT`),
feuillage `PLANTE_*` (fiche `vivance-vegetation`). Couleurs listées dans `city/common.MINERAL`, `WATER`,
`maisons/commun.GROUND`.

## Construire et contrôler

- Lieux : `build_lieux.py -- lots=<id>[,<id>]` (seulement ceux-là) ; toute la ville : `build_city.py`.
- Contrôle dans le jeu : `AfriLife.exe --lieu <id>`, de jour et de nuit
  (`AfriLife.exe --copie --heure 21:00 --lieu <id>`), vue coupée et murs levés, collisions (F4) ; audit des
  déplacements : `AfriLife.exe --audit-deplacements <id>` (zones hors d'atteinte, meubles sans accès).
- Montrer au joueur la photo du jeu à côté de sa photo de référence.
