"""Atelier de couture virtuel de Vivance : vêtements réalistes fabriqués comme de vrais vêtements.

Chaîne (chaque étape se contrôle par une image, voir tools/blender/build_couture.py) :
  1. mesures.py     : mensurations du corps (tours pris comme au mètre ruban, longueurs le long des os) ;
  2. patrons.py     : patrons de couture paramétriques en 2D (cm), bords nommés pour l'assemblage ;
  3. assemblage.py  : pièces maillées, posées autour du corps, coutures (paires de bords à coudre) ;
  4. simulation.py  : tissu simulé par Blender (Cloth, ressorts de couture, collision avec le corps) ;
  5. puis attache au corps (os, formes), finitions, contrôle des trous, export pour le jeu.
Les coordonnées de texture d'une pièce sont celles de son patron (le tissu garde son droit fil).
"""
