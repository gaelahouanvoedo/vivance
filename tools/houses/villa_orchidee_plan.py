"""Plan de la Villa Orchidée (image du joueur, 1er décembre 2026 : étage enveloppé de lames de bois horizontales,
posé sur un rez-de-chaussée entièrement vitré à fins poteaux d'acier, pergola de lames au-dessus de l'entrée, longue
piscine et terrasse en bois) : data/houses/villa_orchidee.json.

Parcelle de 16 × 20 cases, la rue du côté +Z ; piscine et terrasse derrière (côté -Z). Maison de 14 × 6 m (cases
x 1 à 15, z 8 à 14), deux niveaux de 3,2 m.

Rez-de-chaussée : séjour vitré sur la piscine (gauche), salle à manger et cuisine (fond droite), toilettes d'invités
(devant droite), escalier le long de la façade sur rue (rang z 13, vers +X). Étage : chambre parentale, chambre 2 et sa
salle de bain côté piscine, couloir sur la rue, petite chambre 3.

Lancer : python tools/houses/villa_orchidee_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.2, house=(1, 15, 8, 14), model="assets/houses/villa_orchidee")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 8, 15, 14, 0)
line(12, 11, 15, 11, 0)       # toilettes d'invités
line(12, 11, 12, 14, 0)
opening(12, 12, False, 0, "door")
opening(9, 14, True, 0, "door")         # porte d'entrée (rue)
opening(5, 8, True, 0, "door")          # baies coulissantes sur la piscine
opening(8, 8, True, 0, "door")
for x in (1, 2, 3, 4, 6, 7, 9, 10, 11, 12, 13, 14):
    opening(x, 8, True, 0, "window")    # rez-de-chaussée vitré
for x in (1, 7, 10, 11):
    opening(x, 14, True, 0, "window")
for z in (9, 11):
    opening(1, z, False, 0, "window")
opening(15, 9, False, 0, "window")
plan.stair(3, 13, 1, level=0)           # marches (3, 13) à (6, 13) ; entrée (2, 13), arrivée à l'étage (7, 13)

put("tv_stand", 1, 9, 3, 2, 1, 0)
put("coffee_table", 3, 10, 0, 1, 1, 0)
put("sofa", 4, 9, 1, 3, 1, 0)
put("armchair", 6, 10, 3, 1, 1, 0)
put("floor_lamp", 8, 12, 0, 1, 1, 0)
put("plant", 1, 12, 0, 1, 1, 0)
put("fridge", 11, 8, 0, 1, 1, 0)
put("stove", 12, 8, 0, 1, 1, 0)
put("kitchen_sink", 13, 8, 0, 1, 1, 0)
put("kitchen_counter", 14, 8, 0, 1, 1, 0)
put("dining_table", 10, 10, 0, 2, 1, 0)
put("chair", 11, 11, 2, 1, 1, 0)
put("chair", 10, 11, 2, 1, 1, 0)
put("toilet", 14, 13, 2, 1, 1, 0)
put("bathroom_sink", 13, 13, 2, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 8, 15, 14, 1)
line(1, 12, 11, 12, 1)        # chambres | couloir
line(7, 8, 7, 12, 1)          # chambre parentale | chambre 2
line(11, 8, 11, 14, 1)        # chambre 2, couloir | salle de bain, chambre 3
line(11, 12, 15, 12, 1)       # salle de bain | chambre 3
opening(5, 12, True, 1, "door")         # chambre parentale
opening(9, 12, True, 1, "door")         # chambre 2
opening(11, 10, False, 1, "door")       # salle de bain (depuis la chambre 2)
opening(11, 13, False, 1, "door")       # chambre 3
for x in (2, 4, 5, 8, 9, 12, 13):
    opening(x, 8, True, 1, "window")    # derrière les lames de bois
for x in (2, 8, 13):
    opening(x, 14, True, 1, "window")
opening(1, 10, False, 1, "window")
opening(15, 13, False, 1, "window")

put("bed_double", 3, 8, 0, 2, 2, 1)
put("nightstand", 2, 8, 0, 1, 1, 1)
put("nightstand", 5, 8, 0, 1, 1, 1)
put("wardrobe", 1, 11, 2, 2, 1, 1)
put("bed_double", 8, 8, 0, 2, 2, 1)
put("nightstand", 7, 8, 0, 1, 1, 1)
put("wardrobe", 7, 11, 2, 2, 1, 1)
put("bathroom_sink", 12, 8, 0, 1, 1, 1)
put("toilet", 13, 8, 0, 1, 1, 1)
put("shower", 14, 8, 0, 1, 1, 1)
put("bathtub", 14, 10, 1, 2, 1, 1)
put("bed_single", 14, 12, 0, 1, 2, 1)
put("nightstand", 13, 12, 0, 1, 1, 1)
put("plant", 1, 13, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 8, 15, 14, "floor_concrete", 0)           # béton ciré clair
plan.floor(1, 8, 15, 14, "floor_oak", 1)
plan.floor(11, 8, 15, 12, "floor_white_tiles", 1)
plan.floor(1, 12, 11, 14, "floor_white_tiles", 1)

# ---------------------------------------------------------------- piscine derrière
plan.pool(2, 2, 14, 5)
put("pool", 2, 2, 0, 12, 3, 0)
plan.gate(8, 12)
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_orchidee")
