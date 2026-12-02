"""Plan de la Villa Corail (photo du joueur, 1er décembre 2026 : maison de plain-pied rouge vif, chaînes d'angle en
pierre crème, fenêtres blanches, auvent de bois, allée carrelée le long de la maison, jardin en pelouse avec un
palmier sur un rond de galets, pergola de bois à panneaux ajourés au fond du jardin, clôture bleu-vert à panneaux
ajourés) : data/houses/villa_corail.json.

Parcelle de 16 × 20 cases, la rue du côté +Z. Maison de 6 × 13 m le long du côté droit (cases x 9 à 15, z 4 à 17) ;
jardin à gauche (x 0 à 8), pergola au fond (x 1 à 6, z 2 à 6). Plain-pied de 3 m.

Séjour sur la rue, cuisine et coin repas, couloir (colonne x 9), deux chambres et salle de bain au fond ; porte
d'entrée sur l'allée du jardin.

Lancer : python tools/houses/villa_corail_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=1, level_height=3.0, house=(9, 15, 4, 17), model="assets/houses/villa_corail")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

room(9, 4, 15, 17, 0)
line(9, 10, 15, 10, 0)        # cuisine | nuit
line(10, 4, 10, 10, 0)        # couloir | chambres
line(10, 7, 15, 7, 0)         # chambre 2, salle de bain | chambre 1
line(13, 4, 13, 7, 0)         # chambre 2 | salle de bain
opening(9, 10, True, 0, "door")         # couloir
opening(10, 8, False, 0, "door")        # chambre 1
opening(10, 5, False, 0, "door")        # chambre 2
opening(14, 7, True, 0, "door")         # salle de bain (depuis la chambre 1)
opening(9, 15, False, 0, "door")        # porte d'entrée, sur l'allée
for z in (6, 12, 13):
    opening(9, z, False, 0, "window")
for x in (11, 13):
    opening(x, 17, True, 0, "window")
for z in (5, 8, 16):
    opening(15, z, False, 0, "window")
opening(11, 4, True, 0, "window")

put("wardrobe", 11, 9, 2, 2, 1, 0)
put("bed_double", 13, 8, 1, 2, 2, 0)
put("bed_single", 12, 4, 0, 1, 2, 0)
put("nightstand", 11, 4, 0, 1, 1, 0)
put("shower", 14, 4, 0, 1, 1, 0)
put("toilet", 13, 4, 0, 1, 1, 0)
put("bathroom_sink", 13, 6, 3, 1, 1, 0)
put("fridge", 14, 10, 1, 1, 1, 0)
put("stove", 14, 11, 1, 1, 1, 0)
put("kitchen_sink", 14, 12, 1, 1, 1, 0)
put("dining_table", 11, 10, 0, 2, 1, 0)
put("chair", 11, 11, 2, 1, 1, 0)
put("chair", 12, 11, 2, 1, 1, 0)
put("sofa", 10, 16, 2, 3, 1, 0)
put("coffee_table", 11, 14, 0, 1, 1, 0)
put("tv_stand", 14, 14, 1, 2, 1, 0)
put("plant", 9, 16, 0, 1, 1, 0)
put("plant", 14, 16, 0, 1, 1, 0)
# Pergola du jardin : table à manger dehors.
put("dining_table", 2, 3, 0, 2, 1, 0)
put("chair", 2, 4, 2, 1, 1, 0)
put("chair", 3, 4, 2, 1, 1, 0)

plan.floor(9, 4, 15, 17, "floor_white_tiles", 0)
plan.floor(10, 4, 15, 10, "floor_oak", 0)
plan.floor(13, 4, 15, 7, "floor_white_tiles", 0)
plan.floor(1, 2, 6, 6, "floor_walnut", 0)               # plancher de la pergola

plan.gate(5, 9)
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_corail")
