# Options et sauvegardes

Les options s'ouvrent depuis le menu principal, ou avec la roue dentée en haut à droite pendant la partie.

## Jeu
- **Langue** : français ou anglais. Le changement est immédiat, sans redémarrer et sans perdre ce qui est en cours.
- **Membres par famille** : le nombre maximum de personnages dans le créateur.
- **Taille** : en centimètres ou en pieds et pouces. **Ordre des noms** : « Prénom Nom » ou « Nom Prénom ».
- **(bientôt)** Libre arbitre, sauvegarde automatique, conduite manuelle, température et poids.

## Affichage
- **Préréglage** : Faible, Moyenne, Élevée ou Très élevée. **Détecter** choisit le bon réglage pour votre
  ordinateur. Un préréglage règle d'un coup toutes les options ci-dessous ; si vous en changez une, il affiche
  « Réglages personnalisés ».

  | | Faible | Moyenne | Élevée | Très élevée |
  |---|---|---|---|---|
  | Échelle de résolution | 75 % | 100 % | 100 % | 100 % |
  | Résolution dynamique | oui | non | non | non |
  | Ombres | Faible | Moyenne | Élevée | Ultra |
  | Occlusion ambiante | oui | oui | oui | oui |
  | Anticrénelage | Rapide | Temporel | Temporel | Temporel |
  | Profondeur de champ | non | non | oui | oui |
  | Flou de mouvement | non | non | non | oui |
  | Images par seconde (max.) | 60 | 60 | 60 | 144 |

- **Mode d'affichage** : fenêtre, ou plein écran. En plein écran, l'écran passe à la **résolution** choisie ; en
  fenêtre, c'est la taille de la fenêtre.
- **Échelle de résolution** (50 à 100 %) : le décor et les personnages sont calculés en plus petit, puis agrandis à
  la taille de l'écran ; l'interface reste toujours nette. 75 % allège beaucoup le travail de la carte graphique.
- **Résolution dynamique** : le jeu mesure le temps que met la carte graphique pour chaque image. Si elle n'arrive
  plus à suivre les images par seconde voulues, il baisse l'échelle par paliers de 5 % (jamais sous 50 %), puis la
  remonte quand elle a de la marge, sans dépasser l'échelle que vous avez choisie.
- **Images par seconde** maximum (30, 60, 120, 144 ou illimité) et **synchronisation verticale**.
- **Ombres** : Activées ou Désactivées. Désactivées, plus aucune ombre (ni soleil, ni lampes) : l'image est plus plate
  mais le jeu est nettement plus fluide sur un ordinateur peu puissant. La qualité ci-dessous ne s'affiche que si les
  ombres sont activées.
- **Qualité des ombres** : Faible (ombres du soleil plus grossières, pas d'ombres des lampes), Moyenne, Élevée,
  Ultra (ombres très fines, ombres des lampes détaillées).
- **Occlusion ambiante** : l'ombre douce au creux des recoins, sous les meubles et contre les murs. C'est elle qui donne le relief : elle est active dans tous les préréglages (et a été réactivée une fois pour les anciens réglages qui l'avaient coupée).
- **Anticrénelage** : Temporel (bords les plus lisses, feuillages sans scintillement) ou Rapide (plus léger pour les
  petites cartes graphiques).
- **Profondeur de champ** : au menu et dans le créateur, le personnage net et le fond flou, comme une photo.
- **Flou de mouvement** : quand la caméra tourne ou se déplace sur un terrain ou en ville, ce qui défile vite à
  l'écran s'étire un peu dans le sens du mouvement. Les mouvements des personnages eux-mêmes ne sont pas flous
  **(bientôt)**.

## Écran
- **Champ de vision** et **luminosité**.

## Audio
- **Volume principal** et volume de l'**interface** (les clics). Musique, effets, dialogues : **(bientôt)**.

## Simulation
- **Durée de vie** : combien de journées de jeu vos personnages passent dans chaque âge avant de grandir
  (Très courte, Courte, Normale, Longue, ou Désactivée). Le détail des jours s'affiche sous le réglage.
- **(bientôt)** Mode d'autonomie des personnages.

## Ce qui est sauvegardé

Quand vous quittez une partie puis la rechargez, vous la retrouvez **exactement** comme vous l'avez laissée :

- chaque personnage à sa place, avec ce qu'il faisait (dormir, manger, se doucher…), sa file d'actions, ce qu'il
  porte en main et ses besoins ;
- l'heure, le jour, l'argent de chacun, les factures, la vie de la ville et de ses habitants ;
- **ce qui était en route** : un personnage qui partait au travail ou à l'école (en marche vers le taxi, ou déjà
  monté), une course Cab commandée (le chauffeur arrive toujours, le prix déjà fixé ne change pas), une promenade vers
  un lieu (il continue d'y aller), un livreur en chemin (la commande arrive bien, une seule fois) ;
- un personnage qui attendait dans la rue reste dans la rue.

## Où sont mes parties ?

- Les parties sont dans **Documents\Vivance\Sauvegardes**, un fichier par famille.
- Les réglages sont dans **Documents\Vivance\Réglages.json**.
- Les photos des personnages sont rangées à côté des parties.

Tout reste sur votre ordinateur : rien n'est envoyé sur Internet. Pour garder une partie en sécurité, copiez
simplement son fichier.
