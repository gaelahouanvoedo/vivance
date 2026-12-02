# Étude de FreeSO et de l'IA des Sims (28 novembre 2026)

FreeSO (https://github.com/riperiperi/FreeSO, licence MPL-2.0) refait le moteur des Sims Online. On lit ses
algorithmes pour s'en inspirer ; **on ne copie pas son code**. Fichiers lus dans `TSOClient/tso.simantics/` (branche
master). Points marqués *(non vérifié)* : connaissance générale, pas lus dans le code.

## 1. Autonomie : les objets « annoncent » ce qu'ils apportent

`Primitives/VMFindBestAction.cs`.
- Chaque interaction déclare, pour chaque besoin : un gain, un seuil (envisagée seulement si le besoin est en dessous)
  et un trait de personnalité qui module le gain.
- Bonheur du moment : `Σ poids_m × courbe_m(besoin_m)`. Les courbes sont raides quand le besoin est bas, plates
  quand il est haut : on ne va pas dormir à 50 % d'énergie, le divertissement reste attirant plus longtemps.
- Score d'une action : bonheur après le gain (`courbe(besoin + gain × facteur)`) moins bonheur actuel, divisé par
  `1 + atténuation × distance` (en cases, un étage = 20 cases).
- Filtres : objet occupé, test de disponibilité en mode autonome, score trop faible ignoré.
- Choix : les 4 meilleures, puis tirage au sort au prorata des scores.
- File d'actions à priorités : inactif 0, autonome 2, ordre du joueur 50, maximum 100.

**Pour Vivance** : remplacer l'ordre fixe (vessie, faim, énergie…) par ce score unique. L'urgence absolue reste
réservée aux besoins à zéro (`AtZero`). Courbes et atténuation dans `needs.xml`, gains dans `interactions.xml`.

## 2. Besoins

`Entities/VMTS1MotiveDecay.cs`, `Entities/VMAvatarMotiveDecay.cs`, `Model/VMMotiveChange.cs`.
- Besoins de -100 à 100 en entiers, plus un reste en millièmes : calcul exact, sauvegarde sans dérive. Mise à jour
  toutes les 2 minutes de jeu.
- Baisses liées entre elles : la faim baisse plus vite quand elle est haute, la vessie suit la faim, le social dépend
  du trait « extraverti », le sommeil ralentit hygiène et vessie.
- Humeur = moyenne des besoins et de la note de la pièce.
- Effet d'une action : « tant par heure jusqu'à un plafond » ; il suspend la baisse naturelle de ce besoin.

**Pour Vivance** : restes en millièmes (sauvegarder puis recharger = identique), humeur nourrie par la note de
pièce, effets par heure jusqu'au plafond au lieu d'une récompense à la fin.

## 3. Comportement des objets en données (SimAntics)

`Engine/VMThread.cs`, `VMScheduler.cs`, `Primitives/VMIdleForInput.cs`, `VMSleep.cs`, `VMPushInteraction.cs`.
- Arbres de comportement par objet : chaque instruction appelle une primitive qui répond vrai ou faux.
- « Réveille-moi dans N pas » : un objet qui dort ne coûte rien.
- Attente interruptible : une action est interrompue seulement aux points prévus, quand la file contient une priorité
  plus haute ; l'action sort proprement (se lever, reposer l'objet).
- Test de disponibilité sans effet de bord, partagé par le menu et l'autonomie.
- Un objet peut « pousser » une action dans la file d'un personnage (la porte qui fait passer, demander à quelqu'un
  de se pousser).

**Pour Vivance** : points d'interruption propres dans les actions à étapes (au lieu de « toujours jusqu'au bout ») ;
planificateur de réveils pour les 250 habitants de `WorldLife`.

## 4. Déplacements

`Engine/VMRoutingFrame.cs`, `Engine/Routing/VMRectRouter.cs`, `Model/VMRoomMap.cs`, `Model/Routing/VMRouteFailCode.cs`.
- Deux niveaux : A* sur le graphe des pièces (nœuds = portes), puis A* sur des rectangles libres dans la pièce.
- Porte en échec : exclue, chemin recalculé.
- Emplacements d'usage : positions candidates autour de l'objet, essayées de la plus proche à la plus lointaine ;
  échec final avec un code (pas de chemin, chaise prise, mur…) qui déclenche une animation ou une bulle.
- Autres personnages : ignorés d'abord ; en cas de collision, on contourne celui qui est arrêté, on attend celui qui
  marche (10 s, 5 essais), sinon on lui demande de se pousser.

**Pour Vivance** : graphe pièces-portes au-dessus de notre grille ; liste d'emplacements candidats par meuble avec
code d'échec montré au joueur ; politique « ignorer, attendre, contourner, demander de se pousser » au lieu des
délais fixes de 2 s et 6 s.

## 5. Relations

`Primitives/VMRelationship.cs`.
- Relation stockée de A vers B : **pas symétrique**. Valeurs bornées à ±100, gains multipliés par un réglage.
- Les Sims 1 : lien du jour et lien de fond, qui se rapprochent l'un de l'autre chaque jour *(non vérifié)*.

**Pour Vivance** : séparer lien du jour et lien de fond ; relations non symétriques (elle t'adore, tu l'apprécies).
Va avec `docs/plan-discussions.md`.

## 6. Autres

- Note de pièce (`VMContext.cs`) : somme de la beauté des objets divisée par la surface (÷ 12 m² dedans, ÷ 30
  dehors), puis -10 dedans, -15 dehors, bornée à ±100. Lumière ambiante calculée de la même façon, recalculée par lots.
- Règles de pose des objets (`Model/VMPlacementError.cs`) : une quarantaine de codes d'erreur déclarés en données
  (contre un mur, dehors seulement, sur l'eau, hauteur de comptoir, argent…). Bon modèle pour le mode Mobilier.

## Recommandations, de la plus utile à la moins utile

1. Score unique fondé sur les annonces des objets, à la place de l'ordre fixe des besoins.
2. Actions interruptibles par priorité, avec une sortie propre.
3. Emplacements d'usage candidats et codes d'échec visibles.
4. Graphe pièces-portes au-dessus de l'A*, et politique face aux autres personnages.
5. Besoins avec reste en millièmes, baisses liées entre elles, effets par heure jusqu'au plafond.
6. Note de pièce dans l'humeur.
7. Planificateur de réveils (habitants, objets).
8. Plus tard : le multitâche des Sims 4 (« Concurrent Interactions in The Sims 4 », Peter Ingebretson, GDC 2014) :
   deux actions compatibles si leurs contraintes (posture, mains, position) se recoupent.

## Sources

- FreeSO : https://github.com/riperiperi/FreeSO
- Concurrent Interactions in The Sims 4 (GDC 2014) :
  https://www.slideshare.net/clairehyunjunglee/concurrent-interactions-in-sims4-by-peter-ingebretson
- The Sims Under the Hood : https://users.cs.northwestern.edu/~forbus/c95-gd/lectures/The_Sims_Under_the_Hood_files/outline.htm
- Will Wright sur l'autonomie : https://www.pcgamer.com/games/the-sims/will-wright-says-the-original-sims-ai-was-actually-too-good-almost-anything-the-player-did-was-worse-than-the-sims-running-on-autopilot
- Rez Graham sur l'IA des Sims 4 : https://www.pcgamer.com/games/the-sims/i-took-those-files-and-deleted-them-former-sims-4-developer-says-he-totally-rewrote-the-sims-ai-in-the-middle-of-development-and-that-was-a-scary-thing-to-do
