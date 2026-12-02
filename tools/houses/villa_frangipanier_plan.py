"""Plan de la Villa Frangipanier (image du joueur, 1er décembre 2026 : villa contemporaine blanche, étage en
porte-à-faux au-dessus d'une terrasse couverte, loggia à persiennes de bois, toit-terrasse à garde-corps vitré sur
l'aile basse, rez-de-chaussée entièrement vitré sur le jardin, bloc habillé de bois, piscine et transats) :
data/houses/villa_frangipanier.json.

Parcelle de 16 × 20 cases, la rue du côté +Z ; le jardin et la piscine sont derrière (côté -Z), comme sur l'image.
Rez-de-chaussée de 12 × 7 m (cases x 3 à 15, z 7 à 14) ; à gauche, terrasse couverte (x 1 à 3) sous l'étage en
porte-à-faux. Étage de 10 × 7 m (x 1 à 11) ; au-dessus de l'aile droite (x 11 à 15), terrasse à garde-corps vitré.
Niveaux de 3,2 m.

Rez-de-chaussée : grand séjour vitré sur le jardin, salle à manger et cuisine (droite), chambre d'amis (devant à
droite), escalier le long de la façade sur rue (rang z 13, vers -X). Étage : chambre parentale et chambre 2 sur le
jardin, salle de bain, couloir, porte sur la terrasse.

Lancer : python tools/houses/villa_frangipanier_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.2, house=(1, 15, 7, 14), model="assets/houses/villa_frangipanier")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(3, 7, 15, 14, 0)
line(12, 10, 15, 10, 0)       # chambre d'amis
line(12, 10, 12, 14, 0)
opening(12, 12, False, 0, "door")
opening(10, 14, True, 0, "door")        # porte d'entrée (rue)
opening(8, 7, True, 0, "door")          # baie coulissante sur le jardin
opening(3, 12, False, 0, "door")        # sur la terrasse couverte
for x in (3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14):
    opening(x, 7, True, 0, "window")    # façade vitrée du jardin
for x in (4, 13):
    opening(x, 14, True, 0, "window")
opening(15, 12, False, 0, "window")
opening(3, 9, False, 0, "window")
plan.stair(8, 13, 3, level=0)           # marches (8, 13) à (5, 13) ; entrée (9, 13), arrivée à l'étage (4, 13)

put("tv_stand", 3, 9, 3, 2, 1, 0)
put("coffee_table", 5, 9, 0, 1, 1, 0)
put("sofa", 7, 8, 1, 3, 1, 0)
put("armchair", 5, 11, 0, 1, 1, 0)
put("plant", 3, 7, 0, 1, 1, 0)
put("floor_lamp", 3, 11, 0, 1, 1, 0)
put("fridge", 14, 7, 1, 1, 1, 0)
put("stove", 14, 8, 1, 1, 1, 0)
put("kitchen_sink", 14, 9, 1, 1, 1, 0)
put("kitchen_counter", 12, 7, 0, 1, 1, 0)
put("dining_table", 10, 10, 0, 2, 1, 0)
put("chair", 10, 9, 0, 1, 1, 0)
put("chair", 11, 9, 0, 1, 1, 0)
put("chair", 10, 11, 2, 1, 1, 0)
put("chair", 11, 11, 2, 1, 1, 0)
put("bed_double", 13, 10, 0, 2, 2, 0)
put("nightstand", 12, 10, 0, 1, 1, 0)
put("shower", 14, 13, 2, 1, 1, 0)
put("toilet", 13, 13, 2, 1, 1, 0)
put("bathroom_sink", 12, 13, 2, 1, 1, 0)
# Terrasse couverte (sous le porte-à-faux).
put("armchair", 1, 10, 3, 1, 1, 0)
put("plant", 1, 13, 0, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 7, 11, 14, 1)
line(1, 11, 11, 11, 1)        # chambres | couloir et salle de bain
line(6, 7, 6, 11, 1)          # chambre parentale | chambre 2
line(4, 11, 4, 14, 1)         # salle de bain | couloir
opening(5, 11, True, 1, "door")         # chambre parentale
opening(9, 11, True, 1, "door")         # chambre 2
opening(4, 12, False, 1, "door")        # salle de bain
opening(11, 12, False, 1, "door")       # terrasse
for x in (2, 3, 4, 7, 8, 9):
    opening(x, 7, True, 1, "window")    # loggia à persiennes, côté jardin
for x in (2, 9):
    opening(x, 14, True, 1, "window")
opening(1, 9, False, 1, "window")
opening(11, 9, False, 1, "window")

put("bed_double", 2, 7, 0, 2, 2, 1)
put("nightstand", 1, 7, 0, 1, 1, 1)
put("nightstand", 4, 7, 0, 1, 1, 1)
put("wardrobe", 1, 10, 2, 2, 1, 1)
put("bed_double", 8, 7, 0, 2, 2, 1)
put("nightstand", 7, 7, 0, 1, 1, 1)
put("nightstand", 10, 7, 0, 1, 1, 1)
put("wardrobe", 6, 10, 2, 2, 1, 1)
put("shower", 1, 13, 2, 1, 1, 1)
put("toilet", 2, 13, 2, 1, 1, 1)
put("bathroom_sink", 3, 13, 2, 1, 1, 1)
put("bathtub", 1, 11, 0, 2, 1, 1)
put("plant", 10, 13, 0, 1, 1, 1)
# Terrasse de l'étage.
put("armchair", 13, 9, 3, 1, 1, 1)
put("armchair", 13, 11, 3, 1, 1, 1)
put("plant", 14, 7, 0, 1, 1, 1)
put("plant", 14, 13, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(3, 7, 15, 14, "floor_white_tiles", 0)
plan.floor(1, 7, 3, 14, "floor_concrete", 0)            # terrasse couverte
plan.floor(1, 7, 11, 14, "floor_oak", 1)
plan.floor(1, 11, 4, 14, "floor_white_tiles", 1)
plan.floor(4, 11, 11, 14, "floor_white_tiles", 1)
plan.floor(11, 7, 15, 14, "floor_walnut", 1)            # terrasse en lames

# ---------------------------------------------------------------- jardin : piscine derrière
plan.pool(5, 2, 12, 5)
put("pool", 5, 2, 0, 7, 3, 0)
plan.gate(8, 12)
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_frangipanier")
