# À faire

Seulement ce qui reste à faire, **du plus simple au plus compliqué**. Un sujet fini est retiré.
Taille : (S) quelques heures · (M) une journée · (L) plusieurs jours · (XL) un gros chantier de plusieurs semaines.

## 1. Petites corrections (S)

## 2. Sujets moyens (M)


7. **Crushy comme une vraie appli de rencontre** : on « aime » un profil, l'autre répond plus tard selon la
   compatibilité et sa sélectivité (pas toujours) ; match seulement s'il aime aussi ; on s'écrit d'abord ; « On se
   fréquente » seulement après un premier rendez-vous réussi.
9. **Placards et lave-linge qui s'ouvrent** : le système de portes des meubles est prêt (frigo, armoire) ; à brancher
   quand une action s'en servira.

## 3. Gros sujets (L)

11. **Discussions approfondies** : plan par étapes dans `docs/plan-discussions.md` (sujets de conversation, ambiance,
    se présenter, interactions selon l'émotion et les traits, malice et ragots, conversations à plusieurs…).
12. **Autonomie façon Les Sims** : recommandations de `docs/etude-freeso.md` (score unique d'après ce que les objets
    apportent, actions interruptibles, emplacements d'usage, note de pièce).
13. **Rentrer seul** : hors de chez lui, un besoin vital sans solution sur place, le personnage rentre de lui-même ;
    toilettes publiques dans les lieux (`public_toilet`, `loisirs.FIXTURES`).
16. **Passer d'un âge à l'autre** à l'écran (moment marquant, corps et tenue qui changent).
18. **Héritage et testament**.
20. **Points d'interaction** sur chaque meuble : point de départ et orientation exacts de chaque animation.
22. **Éclairage par l'image (IBL)** : vraie carte d'environnement.
23. **Reflets** : sondes de reflets / SSR pour carrelages, meubles laqués, miroirs.
24. **Démarche et posture selon l'émotion** (triste, joyeux, fatigué, énervé).

## 4. Chantiers (XL)

- **Vêtements refaits par nous (décision du joueur, 1er décembre 2026 : personnages et tenues jugés « 2/10 face aux Sims » ;
  Character Creator écarté : sa licence exige une licence Enterprise pour un créateur à curseurs)**. Défauts de la veste
  verte (`build_tailored.py`) : couleur unie sans plis ni ombre, revers dessinés à plat, épaules tombantes sans
  structure, manches et pantalon trop larges, bords en escalier. Méthode : patron -> simulation de tissu haute définition
  (atelier `tools/blender/couture/`) -> maillage de jeu propre ajusté dessus -> plis, coutures et ombre cuits dans des
  cartes (couleur, relief, occlusion) -> tissu scanné CC0 -> attache aux os et formes de chaque âge -> contrôle
  `--essayage`. Pilote : la veste croisée verte, puis 10 tenues soignées plutôt que 80 moyennes.

25. **Mourir et naître** : généalogie complète de la famille et des habitants, cycle de vie entier.
26. **Interactions simultanées** (manger en regardant la télé et en discutant).
27. **Ozz Animation** : couches partielles du corps, compression.
28. **Lumière indirecte par sondes (light probes)**.
29. **Bibliothèque d'animations** : 57 aujourd'hui, objectif 400 (CMU gratuit, puis packs ou capture vidéo).
30. **Python embarqué** (pybind11) pour le gameplay.
31. **Lumière volumétrique** (rayons aux fenêtres).
33. **Ville sans chargement (streaming)** : demandé par le joueur (2 décembre 2026). Aujourd'hui chaque terrain est un
   écran à part (on décharge l'ancien, on charge le nouveau : maison ou lieu, meubles, habitants, navigation). À faire :
   une seule scène pour toute la ville, terrains et lieux chargés en arrière-plan à l'approche et déchargés au loin,
   navigation et habitants par terrain actif ; prérequis : préparation des fichiers sur un fil de travail (déjà faite
   pour les personnages), découpe de la ville en tuiles, mémoire bornée.
34. **Hottes de cuisine** (demandé par le joueur, 2 décembre 2026) : la cheminée d'une hotte doit monter jusqu'au
   plafond de la pièce où elle est posée, quelle que soit la maison (hauteur sol à sol de chaque maison :
   `Blueprint::levelHeight`, sinon 2,8 m ; moins l'épaisseur du plancher). Modèle en deux morceaux : la hotte à hauteur
   fixe au-dessus des feux (~1,6 m), la cheminée à part, étirée en hauteur par le jeu au moment de la poser ; contrôle
   dans chaque maison (plain-pied et étages), en vue murs levés.
32. **Asset Studio** : outil interne de production (catalogue, aperçu 3D, rigging des vêtements, LOD, animations).

Notes : le rendu haut de gamme est à contrôler sur une machine avec carte graphique dédiée (PC actuel : Intel Iris Xe).
Pas retenus pour l'instant : Jolt / Bullet, Assimp, Recast & Detour.
