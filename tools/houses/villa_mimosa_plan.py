"""Plan de la Villa Mimosa (photo du joueur, 1er décembre 2026 : villa blanche R+1, toits de tuiles orange à quatre
pans, véranda à arcades sur colonnes rondes couverte d'un appentis de tuiles, piscine dans la pelouse, haut mur
blanc) : data/houses/villa_mimosa.json.

Parcelle de 16 × 20 cases, la rue du côté +Z. Maison de 13 × 6 m (cases x 1 à 14, z 4 à 10), véranda devant la
partie droite (x 5 à 14, z 10 à 12), piscine dans le jardin de devant (x 1 à 6, z 14 à 17). Niveaux de 3,1 m.

Rez-de-chaussée : cuisine et salle à manger (gauche), hall et escalier (colonne x 6, vers la rue), séjour (droite)
ouvert sur la véranda. Étage : salle de bain et chambre (gauche), chambre 3, salle de bain et chambre parentale
(droite).

Lancer : python tools/houses/villa_mimosa_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.1, house=(1, 14, 4, 10), model="assets/houses/villa_mimosa")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 4, 14, 10, 0)
line(6, 4, 6, 10, 0)          # cuisine, salle à manger | hall
line(8, 4, 8, 10, 0)          # hall | séjour
opening(6, 9, False, 0, "door")
opening(8, 6, False, 0, "door")
opening(8, 9, False, 0, "door")
opening(7, 10, True, 0, "door")         # porte d'entrée, sous la véranda
opening(13, 10, True, 0, "door")        # porte-fenêtre du séjour sur la véranda
for x in (2, 4, 9, 11):
    opening(x, 10, True, 0, "window")
for x in (2, 12):
    opening(x, 4, True, 0, "window")
for z in (6, 8):
    opening(1, z, False, 0, "window")
    opening(14, z, False, 0, "window")
plan.stair(6, 5, 2, level=0)            # marches (6, 5) à (6, 8) ; entrée (6, 4), arrivée à l'étage (6, 9)

put("fridge", 1, 4, 0, 1, 1, 0)
put("stove", 2, 4, 0, 1, 1, 0)
put("kitchen_sink", 3, 4, 0, 1, 1, 0)
put("kitchen_counter", 4, 4, 0, 1, 1, 0)
put("dining_table", 2, 8, 0, 2, 1, 0)
put("chair", 2, 7, 0, 1, 1, 0)
put("chair", 3, 7, 0, 1, 1, 0)
put("chair", 2, 9, 2, 1, 1, 0)
put("tv_stand", 10, 4, 0, 2, 1, 0)
put("coffee_table", 11, 7, 0, 1, 1, 0)
put("sofa", 10, 9, 2, 3, 1, 0)
put("armchair", 13, 6, 1, 1, 1, 0)
put("floor_lamp", 13, 4, 0, 1, 1, 0)
put("plant", 9, 4, 0, 1, 1, 0)
# Véranda.
put("plant", 13, 11, 0, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 4, 14, 10, 1)
line(6, 4, 6, 10, 1)
line(8, 4, 8, 10, 1)
line(1, 6, 6, 6, 1)           # salle de bain | chambre
line(8, 6, 14, 6, 1)          # chambre 3, salle de bain 2 | chambre parentale
line(11, 4, 11, 6, 1)         # chambre 3 | salle de bain 2
opening(6, 4, False, 1, "door")         # salle de bain
opening(6, 9, False, 1, "door")         # chambre
opening(8, 5, False, 1, "door")         # chambre 3
opening(8, 8, False, 1, "door")         # chambre parentale
opening(12, 6, True, 1, "door")         # sa salle de bain
for x in (2, 4, 10, 12):
    opening(x, 10, True, 1, "window")
for x in (3, 9, 12):
    opening(x, 4, True, 1, "window")
for z in (5, 8):
    opening(1, z, False, 1, "window")
    opening(14, z, False, 1, "window")

put("shower", 1, 4, 0, 1, 1, 1)
put("toilet", 3, 4, 0, 1, 1, 1)
put("bathroom_sink", 4, 4, 0, 1, 1, 1)
put("bed_double", 1, 7, 3, 2, 2, 1)
put("nightstand", 1, 6, 3, 1, 1, 1)
put("nightstand", 1, 9, 3, 1, 1, 1)
put("wardrobe", 4, 6, 0, 2, 1, 1)
put("bed_single", 10, 4, 0, 1, 2, 1)
put("nightstand", 9, 4, 0, 1, 1, 1)
put("bathroom_sink", 11, 4, 0, 1, 1, 1)
put("toilet", 12, 4, 0, 1, 1, 1)
put("shower", 13, 4, 0, 1, 1, 1)
put("bed_double", 12, 7, 1, 2, 2, 1)
put("nightstand", 13, 6, 1, 1, 1, 1)
put("nightstand", 13, 9, 1, 1, 1, 1)
put("wardrobe", 9, 9, 2, 2, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 4, 14, 10, "floor_white_tiles", 0)
plan.floor(5, 10, 14, 12, "floor_white_tiles", 0)       # véranda
plan.floor(1, 4, 14, 10, "floor_oak", 1)
plan.floor(1, 4, 6, 6, "floor_white_tiles", 1)
plan.floor(11, 4, 14, 6, "floor_white_tiles", 1)
plan.floor(6, 4, 8, 10, "floor_white_tiles", 1)

# ---------------------------------------------------------------- piscine dans la pelouse
plan.pool(1, 14, 6, 17)
put("pool", 1, 14, 0, 5, 3, 0)
plan.gate(8, 12)
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_mimosa")
