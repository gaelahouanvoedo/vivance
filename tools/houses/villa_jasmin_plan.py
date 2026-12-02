"""Plan de la Villa Jasmin (photo du joueur, 1er décembre 2026 : villa blanche R+1, véranda à arcades au
rez-de-chaussée, loggia à arcades et balustres à l'étage, toit à quatre pans gris ardoise, petit fronton à deux
oculi) : data/houses/villa_jasmin.json.

Parcelle de 16 × 20 cases, la rue du côté +Z. Maison de 14 × 7 m (cases x 1 à 15, z 4 à 11) ; devant, sur toute la
largeur, véranda (rez-de-chaussée) et loggia (étage) de 2 m (z 11 à 13), ouvertes sous les arcades. Niveaux de 3,2 m.

Rez-de-chaussée : cuisine (fond gauche), chambre d'amis et sa salle d'eau (devant gauche), hall et escalier
(colonne x 7, vers le fond), grand séjour avec salle à manger (droite). Étage : salle de bain (fond gauche),
chambre (devant gauche), chambre 3 (fond droite), chambre parentale (devant droite) et sa salle de bain ; les deux
chambres de devant s'ouvrent sur la loggia.

Lancer : python tools/houses/villa_jasmin_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.2, house=(1, 15, 4, 11), model="assets/houses/villa_jasmin")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 4, 15, 11, 0)
line(7, 4, 7, 11, 0)          # cuisine, chambre d'amis | hall
line(9, 4, 9, 11, 0)          # hall | séjour
line(1, 7, 7, 7, 0)           # cuisine | chambre d'amis
line(4, 7, 4, 9, 0)           # salle d'eau
line(1, 9, 4, 9, 0)
opening(7, 4, False, 0, "door")         # cuisine
opening(6, 4, True, 0, "door")          # porte de service, sur le jardin de derrière
opening(7, 10, False, 0, "door")        # chambre d'amis
opening(4, 8, False, 0, "door")         # sa salle d'eau
opening(9, 10, False, 0, "door")        # séjour (deux passages)
opening(9, 6, False, 0, "door")
opening(8, 11, True, 0, "door")         # porte d'entrée, sous la véranda
for x in (2, 4, 10, 12, 14):
    opening(x, 11, True, 0, "window")
for x in (2, 4, 11, 13):
    opening(x, 4, True, 0, "window")
for z in (5, 9):
    opening(1, z, False, 0, "window")
for z in (6, 9):
    opening(15, z, False, 0, "window")
plan.stair(7, 9, 0, level=0)            # marches (7, 9) à (7, 6) ; entrée (7, 10), arrivée à l'étage (7, 5)
# Le hall est la colonne x 8 (et x 7 hors des marches).

put("fridge", 1, 4, 0, 1, 1, 0)
put("stove", 2, 4, 0, 1, 1, 0)
put("kitchen_sink", 3, 4, 0, 1, 1, 0)
put("kitchen_counter", 4, 4, 0, 1, 1, 0)
put("kitchen_counter", 5, 4, 0, 1, 1, 0)
put("shower", 1, 7, 0, 1, 1, 0)
put("toilet", 2, 7, 0, 1, 1, 0)
put("bathroom_sink", 3, 7, 0, 1, 1, 0)
put("bed_double", 5, 7, 0, 2, 2, 0)
put("nightstand", 4, 7, 0, 1, 1, 0)
put("wardrobe", 1, 9, 3, 2, 1, 0)
put("dining_table", 10, 5, 0, 2, 1, 0)
put("chair", 10, 4, 0, 1, 1, 0)
put("chair", 11, 4, 0, 1, 1, 0)
put("chair", 10, 6, 2, 1, 1, 0)
put("chair", 11, 6, 2, 1, 1, 0)
put("tv_stand", 13, 4, 0, 2, 1, 0)
put("sofa", 12, 10, 2, 3, 1, 0)
put("coffee_table", 13, 8, 0, 1, 1, 0)
put("armchair", 14, 8, 1, 1, 1, 0)
put("floor_lamp", 14, 6, 0, 1, 1, 0)
put("plant", 11, 10, 0, 1, 1, 0)
# Véranda.
put("plant", 1, 12, 0, 1, 1, 0)
put("plant", 14, 12, 0, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 4, 15, 11, 1)
line(7, 4, 7, 11, 1)
line(9, 4, 9, 11, 1)
line(1, 7, 7, 7, 1)           # salle de bain | chambre de devant
line(9, 7, 15, 7, 1)          # chambre 3, salle de bain parentale | chambre parentale
line(12, 4, 12, 7, 1)         # chambre 3 | salle de bain parentale
opening(7, 5, False, 1, "door")         # salle de bain
opening(7, 10, False, 1, "door")        # chambre de devant
opening(9, 5, False, 1, "door")         # chambre 3
opening(9, 9, False, 1, "door")         # chambre parentale
opening(13, 7, True, 1, "door")         # sa salle de bain
opening(3, 11, True, 1, "door")         # portes-fenêtres sur la loggia
opening(11, 11, True, 1, "door")
for x in (5, 8, 13):
    opening(x, 11, True, 1, "window")
for x in (2, 5, 10, 13):
    opening(x, 4, True, 1, "window")
for z in (5, 9):
    opening(1, z, False, 1, "window")
    opening(15, z, False, 1, "window")

put("shower", 1, 4, 0, 1, 1, 1)
put("toilet", 2, 4, 0, 1, 1, 1)
put("bathroom_sink", 3, 4, 0, 1, 1, 1)
put("bathtub", 4, 4, 0, 2, 1, 1)
put("bed_double", 1, 8, 3, 2, 2, 1)
put("nightstand", 1, 7, 3, 1, 1, 1)
put("nightstand", 1, 10, 3, 1, 1, 1)
put("wardrobe", 5, 7, 0, 2, 1, 1)
put("bed_single", 11, 4, 0, 1, 2, 1)
put("nightstand", 10, 4, 0, 1, 1, 1)
put("wardrobe", 10, 6, 2, 2, 1, 1)
put("bathroom_sink", 12, 4, 0, 1, 1, 1)
put("toilet", 13, 4, 0, 1, 1, 1)
put("shower", 14, 4, 0, 1, 1, 1)
put("bed_double", 13, 8, 1, 2, 2, 1)
put("nightstand", 14, 7, 1, 1, 1, 1)
put("nightstand", 14, 10, 1, 1, 1, 1)
put("wardrobe", 10, 7, 0, 2, 1, 1)
put("plant", 8, 4, 0, 1, 1, 1)
# Loggia.
put("plant", 1, 12, 0, 1, 1, 1)
put("plant", 14, 12, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 4, 15, 11, "floor_white_tiles", 0)
plan.floor(1, 11, 15, 13, "floor_white_tiles", 0)       # véranda
plan.floor(1, 4, 15, 11, "floor_oak", 1)
plan.floor(1, 4, 7, 7, "floor_white_tiles", 1)
plan.floor(12, 4, 15, 7, "floor_white_tiles", 1)
plan.floor(7, 4, 9, 11, "floor_white_tiles", 1)
plan.floor(1, 11, 15, 13, "floor_white_tiles", 1)       # loggia

plan.gate(7, 10)
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_jasmin")
