---
name: vivance-vegetation
description: Créer ou modifier la végétation de Vivance (arbres, palmiers, buissons, haies, gazon, fleurs, plantes en pot) avec la bibliothèque unique tools/blender/plantes.py. À utiliser dès que le joueur demande des arbres, des plantes, un jardin, un massif, ou trouve la végétation pas assez belle ou trop lourde.
---

# Végétation de Vivance

Lire d'abord `docs/methode-modelisation.md` (style, 6 étapes, liste de contrôle). Une **seule bibliothèque** pour la
ville, les lieux, les maisons et le catalogue : `tools/blender/plantes.py`. On n'écrit jamais d'arbre à part.

## Les briques

| Fonction | Pour |
|---|---|
| `tree(sink, pos, rng, species, height, lod)` | arbres ramifiés (tronc évasé, racines, 2 niveaux de branches, grappes de feuilles en cartes) ; espèces : manguier, neem, flamboyant, jacaranda, filao, jeune arbre, arbre de rue |
| `palm(sink, pos, rng, height, lean, kind, lod)` | cocotier, palmier royal (palmes arquées en V) |
| `fan_palm` | arbre du voyageur, palmier éventail |
| `bush`, `hedge`, `cypress`, `tropical_clump` | buissons, haies taillées (cœur plein + cartes), thuya, massifs |
| `tuft`, `blades`, `lawn_grass`, `flower_bed` | herbes, oyats, brins de gazon, fleurs |
| `litter` | feuilles mortes au pied |

Points d'entrée : `MeshBuilder.surface` (ville, `city/common.apply_surface`), `Builder.surface` (maisons,
`maisons/commun` : `palm`, `shrub`, `cypress`, `tree`, `potted_plant`) ; aides de la ville `arbres.bush_at`,
`tropical_at`, `hedge_at`.

## Règles

- Feuillage = cartes texturées découpées, matériaux `PLANTE_*` (le moteur les traite en feuillage : normales de
  couronne, alpha selon le mipmap, vent dans `mesh.vert`). Textures peintes par `tools/art/paint_foliage.py` ->
  `assets/source/plantes/`.
- Une espèce nouvelle = une entrée dans la table des espèces de `plantes.py` (proportions, couleurs, densité), pas
  une copie de fonction.
- **Budget** : la végétation est le premier poste de sommets de la ville (arbres : 435 000 sommets). Utiliser
  `lod < 1` au loin (forêt), espacer avec `common.Spacing`, ne pas planter dans les allées ni devant les portes.
- Espèces et ambiance d'une ville côtière ensoleillée, sans cliché.

## Contrôler

- Reconstruire ce qui la porte : la ville (`build_city.py`), un lieu (`build_lieux.py -- lots=<id>`) ou une maison
  (`tools/blender/maisons/<id>.py`).
- Dans le jeu, de près (6 m) et de loin (18 m), au soleil et par vent : `AfriLife.exe --lieu <id>` ; regarder les bords
  découpés, le scintillement au loin et les images par seconde (journal `afrilife.log`, ligne `Perf`).
