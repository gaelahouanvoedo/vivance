# Méthode de modélisation de Vivance

Méthode commune aux fiches de compétences `.claude/skills/vivance-objet`, `vivance-lieu` et `vivance-vegetation`.
Chaque objet du jeu est **construit par un script Python dans Blender**, jamais modelé à la main ni généré par une
IA : le script est la source, on le relance pour corriger, il reste reproductible.

## Le style (décision du joueur, plan du 27 novembre 2026 : `docs/plan-beau-jeu.md`)

- **Semi-réaliste façon Les Sims 4.** Pas de « low poly » (refusé : « on dirait du low poly »), pas de dessin, pas
  d'ultra réalisme.
- **Proportions réelles, au centimètre.** On part des cotes d'un vrai objet (assise à 45 cm, plan de travail à
  92 cm, porte de 2,10 m…) et des cotes d'usage du jeu (`data/tuning/build_catalog.xml`).
- **Arêtes adoucies** : boîtes biseautées (1 à 2 cm, 2 à 4 segments) qui accrochent la lumière ; arêtes vives
  seulement au-delà de 40° (`set_sharp_from_angle`). Pas de faces planes bombées par un lissage.
- **Matières réelles** : textures scannées CC0 de Poly Haven à leur taille réelle (le grain du bois ne s'étire pas),
  ou couleur unie pour le peint ; le moteur ajoute le détail selon le nom du matériau (genres de `mesh.frag`).
- **Détails qui se voient à 5 m** (poignées, plinthes, joints, pieds fuselés) ; rien de plus petit qu'un doigt sur un
  objet de décor.
- **Jamais de marque ni de logo réel**, jamais de cliché « africain » ; lettrage inventé (`city/lettrage.py`).
- **Ressources gratuites CC0 seulement** (Poly Haven, Kenney, ambientCG, Quaternius) ; CC-BY seulement pour les
  contenus MakeHuman, crédités dans `CREDITS.md`.

## La méthode, en 6 étapes

1. **Comprendre la référence.** Photo du joueur ou objet réel : noter les volumes principaux, les cotes (estimées à
   partir d'une porte, d'une personne, d'une marche) et les matières. Annoncer en une phrase ce qu'on va construire.
2. **Construire par grands volumes, puis les détails.** Une fonction par objet dans la bonne bibliothèque (voir la
   fiche), avec les briques existantes ; ne jamais réinventer une brique qui existe.
3. **Nommer les matériaux pour le moteur** (préfixes de la fiche). Un mauvais préfixe = un mauvais rendu.
4. **Exporter en glTF** au bon endroit, au repère du jeu (Y en haut, sol à 0, devant vers -Y dans Blender).
5. **Contrôler en image**, d'abord l'aperçu Blender, puis **dans le rendu du jeu** (la seule référence) ; comparer à
   la photo, côte à côte.
6. **Itérer** : corriger le script (paramètres, pas de retouche manuelle), relancer, recontrôler. Une demande du
   joueur = un sujet ; photos avant / après.

## Liste de contrôle avant de livrer

- [ ] Cotes réelles respectées ; l'objet tient dans son emprise du catalogue.
- [ ] Sol à 0 ; dos contre le fond de l'emprise ; devant vers -Y (Blender) ; échelle 1 m = 1 unité.
- [ ] Matériaux nommés avec les préfixes du moteur ; textures ≤ 2048 px (512 px pour les meubles).
- [ ] Pas de faces inversées ni de trous visibles ; arêtes biseautées ; lissage sans bosses.
- [ ] Nombre de sommets raisonnable pour son rôle (objet de décor : quelques milliers ; meuble : < 20 000 ; un lieu
      entier : découpé en morceaux).
- [ ] Ce qui bloque bloque (collisions : murs, meubles, géométrie du décor entre 0,5 et 1,7 m) ; ce qui s'ouvre est un
      morceau à part (portes, portails, toits).
- [ ] Vu dans le jeu, de jour et de nuit, à la distance de jeu (18 m) et de près (6 m).
- [ ] Ni marque, ni texte réel, ni contenu sous licence non libre.
- [ ] CLAUDE.md et le guide du joueur mis à jour si c'est visible par le joueur.

## Commandes utiles

- Blender en ligne de commande : `%LOCALAPPDATA%/Microsoft/WindowsApps/blender-launcher.exe -b --factory-startup --python <script> -- <arguments>`.
- Visite directe d'un lieu : `AfriLife.exe --lieu <id>` ; photo à une heure donnée : `AfriLife.exe --copie --heure HH:MM --lieu <id>` (ou `--terrain`).
- Personnages et vêtements : `AfriLife.exe --essayage <fichier.xml>` -> `build/essayage/`.
- Objets tenus en main : `AfriLife.exe --prises` -> `build/prises/`.
- Collisions en jeu : F4 en mode vie.
