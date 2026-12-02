# AGENTS.md — Vivance

Consignes pour tous les agents (IA ou humains) qui travaillent sur ce projet. À lire avant toute modification.

## On fait un JEU, pas un site web

Vivance est un jeu de simulation de vie haut de gamme (concurrent des Sims), en C++ natif (moteur Vulkan
maison, interface RmlUi). Chaque écran doit donner l'impression d'un jeu vidéo, jamais d'un site ou d'une
application de gestion.

### Règles de conception de l'interface

1. **Le personnage est la star.** Il occupe l'écran, dans un décor ; l'interface flotte autour de lui.
   Jamais un « cadre » réservé au personnage entre des colonnes de formulaires.
2. **Panneaux flottants et translucides**, posés par-dessus la scène 3D (pas de cartes blanches opaques
   rangées en colonnes façon tableau de bord).
3. **Moins de formulaires, plus d'objets de jeu.** Éviter champs de saisie, listes déroulantes et cases à
   cocher « web » : préférer silhouettes cliquables, vignettes, curseurs illustrés, pastilles, frises.
4. **Tout bouge.** Entrée/sortie animées des panneaux, survols et clics animés, transitions entre
   catégories, caméra qui accompagne (gros plan visage, plan large corps). Rien d'instantané ni de figé.
5. **Profondeur.** Ombres portées, flou d'arrière-plan derrière les panneaux, légère lueur sur la sélection.
6. **Retour à chaque action** : son, animation, réaction du personnage (pose, regard, sourire).
7. **Contenu sur mesure** : vignettes rendues sur le personnage ou un mannequin, avec le même éclairage ;
   icônes et cadres au style du jeu. Pas de vignettes grises par défaut ni de rendu « bibliothèque standard ».
8. **Lisibilité** : hiérarchie typographique claire, contraste suffisant, rien ne déborde ni ne se chevauche,
   adaptation automatique de 1280×720 à 2560×1440 (flexbox + mise à l'échelle, pas de positions fixes).
9. **Design system unique** : couleurs, tailles, espacements et composants dans `data/ui/design.rcss`.
   Palette : fond #F8F1E9, texte #392C43, accent #A77BC4, bordure #DFD0E6, cartes #FFFFFF.
   Police : Nunito (ronde, assortie au logo). Logo : `assets/ui/branding/`.

## Seule contrainte artistique imposée : des personnages réalistes

**Décision du joueur (25 novembre 2026).** Les personnages sont **réalistes** : peaux haute définition avec relief
(pores, plis), cheveux en mèches fines semi-transparentes, vêtements drapés ; lumière en dégradé lisse, **ni contour
dessiné ni liseré**. L'image n'a **aucun effet de couleur** en post-traitement (ni étalonnage, ni courbe de tons, ni
saturation, ni vignettage, ni halo) : elle sort telle que la scène est éclairée.
Le reste de la direction artistique est libre tant qu'il reste chaleureux, moderne et cohérent.

## Rappels techniques

- Architecture, pipeline de contenu et état du projet : voir `CLAUDE.md`.
- L'interface est décrite en RML/RCSS (`data/ui/`) et dessinée par le moteur C++ : ce n'est pas du web.
- Toute nouvelle donnée de jeu (traits, aspirations, goûts, noms…) va dans `data/tuning/*.xml`, pas dans le code.
