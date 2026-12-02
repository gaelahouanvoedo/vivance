"""Plan de la villa rose saumon de plain-pied, terrasse à arcades et piscine (maison n°8, dossier de photos du joueur) :
data/houses/villa_rose.json.
Parcelle de la Villa Pivoine (16 × 20 cases, la rue du côté +Z). Maison de 14 × 9 m (cases x 1 à 15, z 3 à 12), toit plat
(chauffe-eau solaire) ; devant la partie gauche, la terrasse couverte à trois arcades (x 1 à 10, z 12 à 15) avec la
cuisine d'été et la table ; à droite, la piscine (x 10 à 15, z 13 à 18) ; cour dallée avec plantes en pots jusqu'au
portail ; au fond à droite, un petit local à toit de tuiles. Un niveau de 3 m.

D'après le plan proposé : au fond, chambre 2, salle de bain, chambre 1, cuisine ; devant, une petite chambre 3, le
salon et la salle à manger, qui ouvrent sur la terrasse et la piscine.

Lancer : python tools/houses/villa_rose_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=1, level_height=3.0, house=(1, 15, 3, 12), model="assets/houses/villa_rose")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

room(1, 3, 15, 12, 0)
line(1, 7, 15, 7, 0)         # chambres, salle de bain, cuisine | pièces de devant
line(5, 3, 5, 7, 0)          # chambre 2 | salle de bain
line(8, 3, 8, 7, 0)          # salle de bain | chambre 1
line(12, 3, 12, 7, 0)        # chambre 1 | cuisine
line(4, 7, 4, 12, 0)         # chambre 3 | salon (salon et salle à manger ouverts l'un sur l'autre)
opening(4, 7, True, 0, "door")      # chambre 2
opening(6, 7, True, 0, "door")      # salle de bain
opening(9, 7, True, 0, "door")      # chambre 1
opening(13, 7, True, 0, "door")     # cuisine
opening(4, 9, False, 0, "door")     # chambre 3
opening(7, 12, True, 0, "door")     # porte d'entrée, sur la terrasse
opening(12, 12, True, 0, "door")    # porte-fenêtre de la salle à manger, vers la piscine
for x in (2, 5, 9, 13):
    opening(x, 12, True, 0, "window")
for x in (2, 6, 10, 13):
    opening(x, 3, True, 0, "window")
for z in (5, 9):
    opening(1, z, False, 0, "window")
    opening(15, z, False, 0, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Chambre 2.
put("bed_double", 1, 3, 0, 2, 2, 0)
put("nightstand", 3, 3, 0, 1, 1, 0)
put("wardrobe", 1, 5, 3, 2, 1, 0)
# Salle de bain.
put("shower", 5, 3, 0, 1, 1, 0)
put("toilet", 6, 3, 0, 1, 1, 0)
put("bathroom_sink", 7, 3, 0, 1, 1, 0)
# Chambre 1.
put("bed_double", 9, 3, 0, 2, 2, 0)
put("nightstand", 8, 3, 0, 1, 1, 0)
put("wardrobe", 11, 5, 1, 2, 1, 0)
# Cuisine.
put("fridge", 12, 3, 0, 1, 1, 0)
put("stove", 13, 3, 0, 1, 1, 0)
put("kitchen_sink", 14, 3, 0, 1, 1, 0)
put("kitchen_counter", 14, 5, 1, 1, 1, 0)
# Chambre 3 (petite).
put("bed_single", 1, 7, 0, 1, 2, 0)
put("nightstand", 2, 7, 0, 1, 1, 0)
put("desk", 1, 10, 3, 2, 1, 0)
put("office_chair", 2, 10, 1, 1, 1, 0)
# Salon.
put("tv_stand", 7, 7, 0, 2, 1, 0)
put("coffee_table", 7, 9, 0, 2, 1, 0)
put("sofa", 6, 10, 2, 3, 1, 0)
put("armchair", 5, 8, 3, 1, 1, 0)
put("plant", 4, 11, 0, 1, 1, 0)
# Salle à manger (devant la piscine).
put("dining_table", 11, 9, 0, 2, 1, 0)
put("chair", 11, 8, 0, 1, 1, 0)
put("chair", 12, 8, 0, 1, 1, 0)
put("chair", 11, 10, 2, 1, 1, 0)
put("chair", 12, 10, 2, 1, 1, 0)
put("plant", 14, 11, 0, 1, 1, 0)
# Terrasse couverte : cuisine d'été contre le mur de la maison, grande table.
put("kitchen_counter", 1, 12, 0, 1, 1, 0)
put("kitchen_sink", 2, 12, 0, 1, 1, 0)
put("kitchen_counter", 3, 12, 0, 1, 1, 0)
put("dining_table", 4, 13, 2, 2, 1, 0)
put("chair", 3, 13, 3, 1, 1, 0)
put("chair", 6, 13, 1, 1, 1, 0)
put("chair", 4, 14, 2, 1, 1, 0)
put("chair", 5, 14, 2, 1, 1, 0)

# ---------------------------------------------------------------- sols
plan.floor(1, 3, 15, 12, "floor_white_tiles", 0)    # carrelage beige partout (photos)
plan.floor(5, 3, 8, 7, "floor_white_tiles", 0)
plan.floor(1, 12, 10, 15, "floor_white_tiles", 0)   # terrasse couverte

# ---------------------------------------------------------------- extérieur : piscine, local technique, clôture
plan.pool(10, 13, 15, 18)
put("pool", 10, 13, 0, 5, 5, 0)      # la piscine propose « Nager » (élément de la maison)
plan.solid(0, 0, 16, 3)              # derrière la maison (sans accès) : local à toit de tuiles, jardinières
# Clôture : on n'entre et ne sort que par le portail (cases du rang côté rue).
plan.gate(2, 6)
plan.write("villa_rose")
