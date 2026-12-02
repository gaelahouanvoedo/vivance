# Plan : un beau jeu qui marche

Validé par le joueur le 27 novembre 2026. Un jeu **beau**, c'est un jeu cohérent, bien éclairé et vivant (pas forcément
détaillé) ; un jeu **qui marche**, c'est un périmètre petit, fini, stable, montré à de vrais joueurs.

## Règles
- **Un style, et on n'en change plus** : semi-réaliste façon Sims 4 (ce que MakeHuman sait faire).
- **Un chantier à la fois**, photos avant / après validées par le joueur avant de passer au suivant.
- **Moins, mais parfait** : mieux vaut 3 lieux superbes que 30 moyens ; ce qui n'est pas au niveau est caché.
- **Zéro achat** : ressources gratuites utilisables dans un jeu commercial (CC0).
- **Prévenir avant** quand une idée ne pourra pas atteindre le niveau.
- Cible de performance : un bon PC moderne (classe RTX 3060 ou mieux) ; le PC de développement (Iris Xe) n'est pas la
  référence.

## Phase 0 : décider et remettre d'aplomb (1 à 2 jours)
- Style Paralives retiré (paliers de lumière, contours, halo) ; gardés : peaux sans cheveux peints sur le crâne, yeux
  refaits (`tools/art/build_skins.py`, `tools/blender/build_eyes.py`, `tools/art/paint_eyes.py`).
- **Gel des nouvelles fonctionnalités de gameplay** jusqu'à la phase 5.

## Phase 1 : la lumière (1 à 2 semaines)
- Vrai ciel qui éclaire (HDRI Poly Haven) : lumière d'environnement diffuse et reflets.
- Ombres douces, occlusion ambiante dosée, rebond de couleur des murs et du sol.
- Heure dorée, nuits chaudes et lisibles (plus de voile mauve).
- Rendu des couleurs neutre et naturel, réglé avec le joueur (rendu trop saturé refusé le 25 novembre).
- Critère : le même parc, de jour et de nuit, avant / après, validé.

## Phase 2 : caméra et cadrage (quelques jours)
- Caméra plus proche et plus basse par défaut, léger flou au loin.
- Mode photo (belles images du jeu, aussi pour le présenter).

## Phase 3 : les personnages (3 à 4 semaines)
- Peau et yeux (faits, à affiner).
- Cheveux : meilleures coiffures de la communauté MakeHuman, abîmées retirées, nos coiffures en mèches finies.
- Vêtements : tri du catalogue, ajustement propre, plus de traversées.
- Mouvements : animations Mixamo plus naturelles (marche, attente, variantes), expressions du visage.
- Critère : une famille de 4 en gros plan qui donne envie.

## Phase 4 : les décors (4 à 6 semaines), une zone parfaite d'abord
- D'abord : la maison de départ, le parc, un café ou restaurant.
- Matières : ambientCG, Poly Haven. Meubles et objets : Poly Haven, Quaternius, KayKit, Kenney.
- Garnissage : objets du quotidien, plantes, petits désordres.
- Les autres lieux suivent un par un au même niveau ; en attendant, fermés.

## Phase 5 : finition et stabilité (3 à 4 semaines)
- Chasse aux bugs (contrôles automatiques : vie, sauvegarde, déplacements ; parties longues).
- Son : bruits du quotidien, ambiances (Freesound CC0), musique libre de droits.
- Interface cohérente partout, au niveau de l'écran Météo.
- Performance mesurée sur un PC moderne (emprunter un PC avec une vraie carte graphique le temps d'un test).

## Phase 6 : une démo et de vrais joueurs (2 à 3 semaines)
- Démo de 1 à 2 heures : créer sa famille, emménager, travailler, se faire des amis, sortir.
- 5 à 10 testeurs, corrections.
- Mise en ligne gratuite sur itch.io (vidéo, captures du mode photo) ; ensuite page Steam « bientôt disponible »
  (environ 100 dollars d'inscription : seule dépense du plan).

Durée totale : environ 4 à 5 mois pour une démo belle et stable.

## Ressources gratuites (CC0, usage commercial)
| Besoin | Source |
|---|---|
| Ciels, matières, meubles | Poly Haven, ambientCG |
| Décors et objets | Quaternius, KayKit, Kenney |
| Personnages, vêtements, coiffures | MakeHuman / MPFB et sa communauté |
| Animations | Mixamo |
| Sons | Freesound (filtre CC0) |
