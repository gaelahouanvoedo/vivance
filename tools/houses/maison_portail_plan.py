"""Plan de la maison moderne de plain-pied à grand portail gris (maison n°11, dossier de photos du joueur) :
data/houses/maison_portail.json.
Parcelle de la Maison du Verger (16 × 20 cases, la rue du côté +Z). La façade est alignée sur la rue (z = 16) : la maison
(cases x 1 à 11, z 4 à 16) et, à droite, le grand portail de la cour des voitures (x 11 à 16, z 4 à 16) ; devant, un
jardinet planté et l'allée jusqu'à la porte d'entrée (z 16 à 20) ; derrière, le jardin. Un niveau de 3 m.

D'après le plan proposé : au fond, chambre 2, salle de bain, chambre 1 (principale) ; devant, salon, salle à manger
(porte d'entrée), cuisine, qui ouvre sur la cour des voitures. À pied, on entre par la porte d'entrée : le grand portail
est celui des voitures (on ne le traverse pas).

Lancer : python tools/houses/maison_portail_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=1, level_height=3.0, house=(1, 11, 4, 16), model="assets/houses/maison_portail")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

room(1, 4, 11, 16, 0)
line(1, 9, 11, 9, 0)         # chambres, salle de bain | pièces de devant
line(5, 4, 5, 9, 0)          # chambre 2 | salle de bain
line(7, 4, 7, 9, 0)          # salle de bain | chambre 1
line(5, 9, 5, 16, 0)         # salon | salle à manger
line(8, 9, 8, 16, 0)         # salle à manger | cuisine
opening(3, 9, True, 0, "door")      # chambre 2
opening(6, 9, True, 0, "door")      # salle de bain
opening(7, 9, True, 0, "door")      # chambre 1
opening(5, 13, False, 0, "door")    # salon
opening(8, 13, False, 0, "door")    # cuisine
opening(6, 16, True, 0, "door")     # porte d'entrée, sur la rue (entre les piliers de pierre)
opening(11, 12, False, 0, "door")   # porte de la cuisine sur la cour des voitures
for x in (2, 3, 9):
    opening(x, 16, True, 0, "window")    # persiennes du salon, fenêtre haute de la cuisine
for x in (2, 6, 9):
    opening(x, 4, True, 0, "window")
for z in (6, 12):
    opening(1, z, False, 0, "window")
opening(11, 6, False, 0, "window")
opening(11, 14, False, 0, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Chambre 2.
put("bed_double", 1, 4, 0, 2, 2, 0)
put("nightstand", 3, 4, 0, 1, 1, 0)
put("wardrobe", 1, 7, 3, 2, 1, 0)
# Salle de bain.
put("shower", 5, 4, 0, 1, 1, 0)
put("toilet", 6, 4, 0, 1, 1, 0)
put("bathroom_sink", 5, 6, 3, 1, 1, 0)
# Chambre 1 (principale).
put("bed_double", 8, 4, 0, 2, 2, 0)
put("nightstand", 7, 4, 0, 1, 1, 0)
put("nightstand", 10, 4, 0, 1, 1, 0)
put("wardrobe", 10, 7, 1, 2, 1, 0)
# Salon.
put("sofa", 1, 11, 3, 3, 1, 0)
put("coffee_table", 2, 11, 1, 2, 1, 0)
put("tv_stand", 4, 11, 1, 2, 1, 0)
put("armchair", 2, 15, 2, 1, 1, 0)
put("plant", 1, 15, 0, 1, 1, 0)
# Salle à manger.
put("dining_table", 5, 11, 0, 2, 1, 0)   # le long du salon : l'allée (x 7) mène de l'entrée aux chambres
put("chair", 5, 10, 0, 1, 1, 0)
put("chair", 6, 10, 0, 1, 1, 0)
put("chair", 5, 12, 2, 1, 1, 0)
put("chair", 6, 12, 2, 1, 1, 0)
# Cuisine.
put("fridge", 8, 9, 0, 1, 1, 0)
put("stove", 9, 9, 0, 1, 1, 0)
put("kitchen_sink", 10, 9, 0, 1, 1, 0)
put("kitchen_counter", 10, 11, 1, 1, 1, 0)

# ---------------------------------------------------------------- sols
plan.floor(1, 4, 11, 16, "floor_white_tiles", 0)

# ---------------------------------------------------------------- extérieur
plan.solid(11, 16, 16, 17)   # le grand portail des voitures : on ne le traverse pas à pied
# Façade sur la rue : on arrive par le jardinet et l'allée (tout le rang côté rue est ouvert).
plan.gate(0, 16)
plan.write("maison_portail")
