"""Plan de la Villa Bougainvillier (photo du joueur, 1er décembre 2026 : villa R+1 orangée, soubassement taupe,
balcon filant à garde-corps vitrés et métal, rive du toit habillée de pierre en brisis, grande baie à grille
accordéon au rez-de-chaussée, perron carrelé, allée goudronnée) : data/houses/villa_bougainvillier.json.

Parcelle de 16 × 20 cases, la rue du côté +Z. Maison de 14 × 8 m (cases x 1 à 15, z 4 à 12), perron au
rez-de-chaussée et balcon filant à l'étage (z 12 à 13). Niveaux de 3,1 m.

Rez-de-chaussée : grand séjour à gauche (baie à grille sur le perron), hall et escalier au milieu (colonne x 9, vers
la rue), cuisine ouverte sur la salle à manger à droite. Étage : chambre et salle de bain à gauche, chambre 2 au
fond, palier, chambre parentale (devant à droite), sa salle de bain, petit bureau ; trois portes-fenêtres sur le
balcon.

Lancer : python tools/houses/villa_bougainvillier_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.1, house=(1, 15, 4, 12), model="assets/houses/villa_bougainvillier")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 4, 15, 12, 0)
line(8, 4, 8, 12, 0)          # séjour | hall
line(10, 4, 10, 12, 0)        # hall | cuisine et salle à manger
opening(8, 9, False, 0, "door")
opening(10, 10, False, 0, "door")
opening(8, 12, True, 0, "door")         # porte d'entrée
opening(8, 4, True, 0, "door")          # porte de derrière, sur le jardin
for x in (2, 3, 4, 5, 6):
    opening(x, 12, True, 0, "window")   # grande baie du séjour (grille accordéon)
for x in (11, 13):
    opening(x, 12, True, 0, "window")
for x in (3, 6, 12, 14):
    opening(x, 4, True, 0, "window")
for z in (6, 10):
    opening(1, z, False, 0, "window")
    opening(15, z, False, 0, "window")
plan.stair(9, 5, 2, level=0)            # marches (9, 5) à (9, 8) ; entrée (9, 4), arrivée à l'étage (9, 9)

put("tv_stand", 2, 4, 0, 2, 1, 0)
put("coffee_table", 3, 6, 0, 1, 1, 0)
put("sofa", 2, 8, 2, 3, 1, 0)
put("armchair", 5, 6, 1, 1, 1, 0)
put("floor_lamp", 1, 11, 0, 1, 1, 0)
put("plant", 7, 11, 0, 1, 1, 0)
put("fridge", 10, 4, 0, 1, 1, 0)
put("stove", 11, 4, 0, 1, 1, 0)
put("kitchen_sink", 12, 4, 0, 1, 1, 0)
put("kitchen_counter", 13, 4, 0, 1, 1, 0)
put("kitchen_counter", 14, 4, 0, 1, 1, 0)
put("dining_table", 12, 9, 0, 2, 1, 0)
put("chair", 12, 8, 0, 1, 1, 0)
put("chair", 13, 8, 0, 1, 1, 0)
put("chair", 12, 10, 2, 1, 1, 0)
put("chair", 13, 10, 2, 1, 1, 0)
put("plant", 14, 11, 0, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 4, 15, 12, 1)
line(8, 4, 8, 12, 1)
line(10, 4, 10, 12, 1)
line(1, 8, 8, 8, 1)           # salle de bain, chambre 2 | chambre de devant
line(4, 4, 4, 8, 1)           # salle de bain | chambre 2
line(10, 8, 15, 8, 1)         # bureau, salle de bain parentale | chambre parentale
line(12, 4, 12, 8, 1)         # bureau | salle de bain parentale
opening(8, 10, False, 1, "door")        # chambre de devant
opening(2, 8, True, 1, "door")          # salle de bain (depuis la chambre)
opening(8, 6, False, 1, "door")         # chambre 2
opening(10, 10, False, 1, "door")       # chambre parentale
opening(13, 8, True, 1, "door")         # sa salle de bain
opening(10, 4, False, 1, "door")        # bureau
for x in (4, 9, 13):
    opening(x, 12, True, 1, "door")     # portes-fenêtres sur le balcon
for x in (2, 6, 11):
    opening(x, 12, True, 1, "window")
for x in (2, 6, 11, 14):
    opening(x, 4, True, 1, "window")
for z in (6, 10):
    opening(1, z, False, 1, "window")
    opening(15, z, False, 1, "window")

put("bed_double", 1, 9, 3, 2, 2, 1)
put("nightstand", 1, 8, 3, 1, 1, 1)
put("nightstand", 1, 11, 3, 1, 1, 1)
put("wardrobe", 5, 8, 0, 2, 1, 1)
put("shower", 1, 4, 0, 1, 1, 1)
put("toilet", 2, 4, 0, 1, 1, 1)
put("bathroom_sink", 3, 4, 0, 1, 1, 1)
put("bathtub", 1, 6, 3, 2, 1, 1)
put("bed_single", 5, 4, 0, 1, 2, 1)
put("nightstand", 6, 4, 0, 1, 1, 1)
put("wardrobe", 5, 7, 2, 2, 1, 1)
put("bed_double", 13, 9, 1, 2, 2, 1)
put("nightstand", 14, 8, 1, 1, 1, 1)
put("nightstand", 14, 11, 1, 1, 1, 1)
put("wardrobe", 11, 11, 2, 2, 1, 1)
put("bathroom_sink", 12, 4, 0, 1, 1, 1)
put("toilet", 13, 4, 0, 1, 1, 1)
put("shower", 14, 4, 0, 1, 1, 1)
put("desk", 10, 7, 2, 2, 1, 1)
put("plant", 8, 11, 0, 1, 1, 1)
# Balcon.
put("plant", 1, 12, 0, 1, 1, 1)
put("plant", 14, 12, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 4, 15, 12, "floor_white_tiles", 0)
plan.floor(1, 12, 15, 14, "floor_white_tiles", 0)       # perron
plan.floor(1, 4, 15, 12, "floor_oak", 1)
plan.floor(1, 4, 4, 8, "floor_white_tiles", 1)
plan.floor(12, 4, 15, 8, "floor_white_tiles", 1)
plan.floor(8, 4, 10, 12, "floor_white_tiles", 1)
plan.floor(1, 12, 15, 13, "floor_white_tiles", 1)       # balcon filant

plan.gate(1, 5)               # allée goudronnée, à gauche
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_bougainvillier")
