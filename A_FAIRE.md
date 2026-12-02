# À faire

Seulement ce qui reste à faire, **du plus simple au plus compliqué**. Un sujet fini est retiré.
Taille : (S) quelques heures · (M) une journée · (L) plusieurs jours · (XL) un gros chantier de plusieurs semaines.

Pistes de gameplay proposées par l'audit du 2 décembre 2026 : `docs/audit-gameplay.md` (compétences qui progressent
en faisant, rêves suivis, envies du moment, recevoir chez soi, cuisine qui compte, maison qui vit, carrière interactive).

## 1. Petites corrections (S)

1. **Clic sur le sol comme dans Les Sims** (demandé par le joueur, 2 décembre 2026) : aujourd'hui un clic sur le sol
   envoie le personnage directement (`LotScreen` -> `LiveMode::walkTo`). À la place, un petit menu au point cliqué,
   comme celui des meubles : « Aller ici » et « Courir jusqu'ici » (course : animation et vitesse de course déjà en place
   pour la conduite au clavier, Maj) ; l'ordre rejoint la file d'actions (tout de suite si le personnage est libre).
   Dans la rue, le menu propose aussi la promenade ou le lieu visé ; à l'étage, le sol du niveau visé.

## 2. Sujets moyens (M)

2. **Des gens à pied dans les rues** (remarque du joueur, 2 décembre 2026 : les habitants ont presque tous une voiture,
   on voit rarement quelqu'un dans la rue ; plus de passants anonymes depuis le 1er décembre). Donner aux vrais habitants
   (`save["world"]["people"]`, `WorldLife`) des raisons de marcher, visibles par `LotScreen::advanceAmbient` :
   - **trajets courts à pied** : sous une distance réglable (par exemple 600 m), on marche même avec une voiture ;
   - **promenades et sport** : footing le matin, balade du soir, promener le chien (quand il y aura des animaux), aller
     voir la mer, selon les goûts et les traits (`world_life.xml` : nouvelles activités de sortie sans destination
     payante) ;
   - **à pied jusqu'à la voiture** : sortir de chez soi, marcher jusqu'à sa voiture garée le long du trottoir, et
     l'inverse au retour (aujourd'hui la voiture part ou arrive seule) ;
   - **enfants et ados** qui vont à l'école ou rentrent à pied, en groupe ;
   - **gens qui discutent sur le trottoir** quand deux habitants qui se connaissent se croisent.
   Réglage de densité (`world_life.xml`) et contrôle en jeu : compter les passants visibles à différentes heures.

3. **Lessive** : linge sale, lave-linge et sèche-linge au catalogue (aujourd'hui décor de lieu seulement), porte qui
   s'ouvre pour charger, tenues propres ou sales, humeur.

4. **Compétences qui progressent en faisant** (audit du 2 décembre 2026 : aujourd'hui elles ne montent qu'à l'école
    et aux cours ; `LiveMode` ne touche jamais `skills`). Chaque action liée à une compétence donne de l'expérience :
    cuisiner -> cuisine, lire et écrire -> écriture, tapis de course / pompes / squats -> forme, piano et musique ->
    musique, danser -> danse, discuter -> charisme, programmer -> programmation, peindre / dessiner -> créativité,
    réparer -> bricolage. Niveaux 1 à 10 annoncés, plus vite si l'on aime l'activité ou avec le bon trait (tuning XML :
    action -> compétence, points par heure). Effets visibles : qualité des repas (humeur), réussite des discussions
    (charisme), embauches et promotions (Jobly les exige déjà), fenêtre des compétences du personnage.

5. **Heures d'ouverture et de fermeture des lieux publics** (demandé par le joueur, 2 décembre 2026). Aujourd'hui les
    horaires ne sont qu'un texte affiché sur la carte (`neighborhoods.xml hours="9 h – 20 h"`) ; seules les sorties des
    habitants les respectent à peu près (`world_life.xml Activity hours`, réglées à part). À faire : des horaires
    lisibles par le jeu, une seule source pour tout (`neighborhoods.xml` : plages par jour de la semaine, jours de
    fermeture comme le lundi du musée, ouverture après minuit pour la boîte de nuit), et les faire respecter :
    - carte et Cab : lieu marqué « Ouvert » ou « Fermé » (avec l'heure d'ouverture), course refusée ou prévenue si
      on arrive fermé ;
    - sur place : portes et portails fermés hors des heures, personnel présent seulement aux heures de travail,
      menus et actions payantes indisponibles ; à la fermeture, annonce puis les visiteurs sortent (la famille comprise),
      lumières éteintes ;
    - lieux toujours ouverts (plage, parc) : mais personnel et services (glaces, transats) à leurs heures ;
    - habitants (`WorldLife`) et rendez-vous de Crushy ou des amis : jamais dans un lieu fermé ; Dlivr suit déjà les
      heures des cuisines.

## 3. Gros sujets (L)

6. **Discussions approfondies** : plan par étapes dans `docs/plan-discussions.md`. Faits (2 décembre 2026) : sujets de
    conversation, ambiance, se présenter. Reste : interactions selon l'émotion et les traits, malice et ragots,
    conversations à plusieurs, sentiments durables, compatibilité amoureuse détaillée, bribes de paroles.
7. **Recevoir chez soi** (audit du 2 décembre 2026 : aujourd'hui on ne peut que sortir ensemble). Depuis le
    téléphone (Messages ou une appli d'invitations), inviter des habitants à la maison à une heure choisie ; ils
    viennent vraiment (Cab ou à pied, `WorldLife` les y envoie comme pour un rendez-vous), sonnent, entrent, utilisent
    la maison (s'asseoir, manger, discuter) et repartent. Événements organisés : dîner, soirée, anniversaire (gâteau,
    souffler les bougies), avec une liste d'invités, des objectifs à remplir pendant l'événement (servir à manger, faire
    danser, discuter avec chacun, ambiance) et une note à la fin (bronze, argent, or) qui donne humeur, amitié et
    réputation ; un invité mécontent part plus tôt. Tuning XML : genres d'événements, objectifs, durées, récompenses.
8. **Autonomie façon Les Sims** : recommandations de `docs/etude-freeso.md` (score unique d'après ce que les objets
    apportent, actions interruptibles, emplacements d'usage, note de pièce).
9. **Toilettes publiques dans les lieux** (rentrer seul est fait, 2 décembre 2026) : un bloc sanitaire modélisé
    dans chaque lieu sans toilettes (parc, plage, musée, bibliothèque, gym…), élément fixe `public_toilet`
    (`loisirs.FIXTURES`), placé dans un endroit libre, aperçus vérifiés.
10. **Points d'interaction** sur chaque meuble : point de départ et orientation exacts de chaque animation.
11. **Éclairage par l'image (IBL)** : vraie carte d'environnement.
12. **Reflets** : sondes de reflets / SSR pour carrelages, meubles laqués, miroirs.
13. **Démarche et posture selon l'émotion** (triste, joyeux, fatigué, énervé).

## 4. Chantiers (XL)

- **Vêtements refaits par nous (décision du joueur, 1er décembre 2026 : personnages et tenues jugés « 2/10 face aux Sims » ;
  Character Creator écarté : sa licence exige une licence Enterprise pour un créateur à curseurs)**. Défauts de la veste
  verte (`build_tailored.py`) : couleur unie sans plis ni ombre, revers dessinés à plat, épaules tombantes sans
  structure, manches et pantalon trop larges, bords en escalier. Méthode : patron -> simulation de tissu haute définition
  (atelier `tools/blender/couture/`) -> maillage de jeu propre ajusté dessus -> plis, coutures et ombre cuits dans des
  cartes (couleur, relief, occlusion) -> tissu scanné CC0 -> attache aux os et formes de chaque âge -> contrôle
  `--essayage`. Pilote : la veste croisée verte, puis 10 tenues soignées plutôt que 80 moyennes.

14. **Grandes étapes de vie** (audit du 2 décembre 2026 ; réunit « passer d'un âge à l'autre », « héritage et
    testament », « mourir et naître ») :
    - **Anniversaires** : le jour du passage d'âge, un moment à l'écran (gâteau, bougies, famille réunie, peut se fêter
      avec des invités : voir « Recevoir chez soi »), le corps et la tenue changent sous les yeux du joueur, nouveau
      trait ou rêve à choisir en grandissant ;
    - **Mort** : de vieillesse (`aging.xml death_after`, déjà pour les habitants), aussi pour la famille, annoncée et
      montrée avec pudeur ; tombe ou urne à la maison ou au cimetière ;
    - **Deuil** : humeur « En deuil » qui dure des jours pour les proches (selon l'amitié et la romance), souvenirs,
      se recueillir sur la tombe, Agora et Palabre en parlent ;
    - **Héritage et testament** : l'argent, la maison et les biens (voitures, actions, biens loués) partagés entre
      les héritiers selon un testament fait dans eGov, sinon selon la loi (conjoint, enfants) ; dettes réglées d'abord ;
    - **Naissance** : grossesse visible, accouchement, nouveau bébé dans la famille ; généalogie complète (arbre de la
      famille et des habitants).
15. **Interactions simultanées** (manger en regardant la télé et en discutant).
16. **Ozz Animation** : couches partielles du corps, compression.
17. **Lumière indirecte par sondes (light probes)**.
18. **Bibliothèque d'animations** : 57 aujourd'hui, objectif 400 (CMU gratuit, puis packs ou capture vidéo).
19. **Python embarqué** (pybind11) pour le gameplay.
20. **Lumière volumétrique** (rayons aux fenêtres).
21. **Monde réel, sans simulation d'arrière-plan** (décision du joueur, 2 décembre 2026) : plan dans
   `docs/plan-streaming.md`. Faits : la ville gardée d'un terrain à l'autre ; les véhicules réels (voitures des
   habitants qui vont vraiment de A à B et se garent, 6 Cab permanents, plus si besoin) ; les trajets à pied sur leur
   vrai chemin, à l'heure, dans toute la ville ; les habitants au parc, à la plage et à la piscine visibles depuis les
   terrains voisins (ils s'y promènent, y entrent et en repartent à pied) ; d'un terrain à l'autre sans écran de
   chargement (~0,5 s, caméra sans coupure) ; suivre n'importe qui dans la ville (double-clic). Reste : suivre quelqu'un
   dans un bâtiment ou une voiture (le terrain où il entre devient vivant sans quitter la famille : plusieurs terrains
   vivants à la fois), les habitants dans les lieux fermés et les maisons voisines (vus par les fenêtres), aller à sa
   voiture à pied, garer la voiture de la famille par l'allée (elle part encore du trottoir), parkings modélisés des
   lieux publics et entrée côté rue des villas du rang du milieu (Citron, Pivoine, Lavande, Glycine : portail côté
   jardin, pas de place), personnages lointains en version légère, assembler un personnage en plusieurs images (encore
   50 à 300 ms chacun), la sauvegarde de tout.
22. **Hottes de cuisine** (demandé par le joueur, 2 décembre 2026) : la cheminée d'une hotte doit monter jusqu'au
   plafond de la pièce où elle est posée, quelle que soit la maison (hauteur sol à sol de chaque maison :
   `Blueprint::levelHeight`, sinon 2,8 m ; moins l'épaisseur du plancher). Modèle en deux morceaux : la hotte à hauteur
   fixe au-dessus des feux (~1,6 m), la cheminée à part, étirée en hauteur par le jeu au moment de la poser ; contrôle
   dans chaque maison (plain-pied et étages), en vue murs levés.
23. **Mode construction, après la phase 5 de `docs/plan-beau-jeu.md`** (décision du joueur, 2 décembre 2026 : revient
   sur le « pas de mode construction » du 22 novembre ; les maisons d'après photos restent la vitrine). En trois paliers :
   1. **Rénovation** des maisons existantes (avant l'accès anticipé) : peinture et papiers peints des murs, sols,
      carrelages, pièce par pièce, sans toucher à la géométrie modélisée dans Blender.
   2. **Construire sur un terrain nu** (pendant l'accès anticipé, grosse mise à jour gratuite) : murs, portes et
      fenêtres découpées, sols, toit simple, un niveau ; part du dessin des murs du moteur (`LotView::wallMesh_`) et de
      la navigation recalculée (`rebuildNav`) ; terrains libres à vendre sur la carte.
   3. **Plus tard** : étages, escaliers, toits complexes, piscines, terrasses.
24. **Gestion du mobilier : boutique, livraison, revente** (demandé par le joueur, 2 décembre 2026). Aujourd'hui : le
   mode Mobilier achète tout le catalogue depuis chez soi, le meuble apparaît aussitôt, et un meuble revendu est
   remboursé à 100 % (`build_catalog.xml Structure refund="1.0"`, `LotScreen` vendre). Proposition : garder l'achat
   depuis chez soi (comme Les Sims) mais en vrai : commande puis livraison (camionnette ou drone, délai selon la
   taille, comme Dlivr ; meuble posé par le joueur à l'arrivée, `save["deliveries"]` existe déjà) ; revente à un
   prix d'occasion (environ 50 %, moins pour un meuble ancien) au lieu de 100 % ; magasin de meubles en ville (le
   modèle « Meuble Rouge » existe, retiré de la carte) où l'on voit les meubles en vrai, avec ses vendeurs et ses
   promotions, pour qui préfère sortir (le marché d'occasion de Palabre est retiré : décision du joueur, 2 décembre 2026).
25. **Déménagement et meubles** (demandé par le joueur, 2 décembre 2026). Aujourd'hui : au départ, les meubles restent
   dans l'ancien logement (gardés dans `save["lots"][terrain]`), ni rendus ni emportés ; le nouveau logement arrive
   avec les meubles de son plan, s'il en a. À faire : au départ, choisir meuble par meuble (ou tout d'un coup) entre
   les vendre (prix d'occasion) et les emporter (camion de déménagement payant selon le volume, cartons visibles,
   meubles à reposer dans la nouvelle maison depuis un inventaire du mode Mobilier, comme les livraisons) ; à
   l'arrivée, logement vide ou meublé (location meublée plus chère ; achat d'une maison meublée : meubles du
   vendeur compris dans le prix) ; l'ancien logement est vidé (un propriétaire qui le garde pour le louer peut
   aussi le laisser meublé pour son locataire).
26. **Asset Studio** : outil interne de production (catalogue, aperçu 3D, rigging des vêtements, LOD, animations).

Notes : le rendu haut de gamme est à contrôler sur une machine avec carte graphique dédiée (PC actuel : Intel Iris Xe).
Pas retenus pour l'instant : Jolt / Bullet, Assimp, Recast & Detour.
