"""Plan de la Villa Hibiscus (image du joueur, 1er décembre 2026 : villa blanche R+1 à bandeaux bordeaux, étage en
débord au-dessus d'un abri à voiture, toit-terrasse habité sous une dalle flottante sur poteaux obliques) :
data/houses/villa_hibiscus.json.

Parcelle de 16 × 20 cases, la rue du côté +Z. Rez-de-chaussée de 10 × 8 m (cases x 1 à 11, z 5 à 13), abri à voiture à
droite (x 11 à 15) sous l'étage de 14 × 8 m (x 1 à 15) ; toit-terrasse au-dessus de tout l'étage. Niveaux de 3 m.

Rez-de-chaussée : cuisine ouverte au fond, salle à manger, séjour sur la façade, toilettes d'invités, escalier (colonne
x 8, vers le fond). Étage : chambre parentale (devant à gauche) et sa salle de bain, chambre 2 (fond), chambre 3 sur
l'abri à voiture et sa salle de bain ; palier central d'où part l'escalier du toit (colonne x 9, vers la rue).
Toit-terrasse : salon d'extérieur sous la dalle, table, plantes.

Lancer : python tools/houses/villa_hibiscus_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=3, level_height=3.0, house=(1, 15, 5, 13), model="assets/houses/villa_hibiscus")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 5, 11, 13, 0)
line(9, 5, 9, 8, 0)           # toilettes d'invités
line(9, 8, 11, 8, 0)
opening(10, 8, True, 0, "door")
opening(9, 13, True, 0, "door")         # porte d'entrée
for x in (2, 4, 6):
    opening(x, 13, True, 0, "window")   # baies du séjour
for z in (7, 11):
    opening(1, z, False, 0, "window")
opening(6, 5, True, 0, "window")
opening(11, 10, False, 0, "window")     # sur l'abri à voiture
opening(11, 6, False, 0, "window")      # toilettes
plan.stair(8, 9, 0, level=0)            # marches (8, 9) à (8, 6) ; entrée (8, 10), arrivée à l'étage (8, 5)

put("fridge", 1, 5, 0, 1, 1, 0)
put("stove", 2, 5, 0, 1, 1, 0)
put("kitchen_sink", 3, 5, 0, 1, 1, 0)
put("kitchen_counter", 4, 5, 0, 1, 1, 0)
put("kitchen_counter", 5, 5, 0, 1, 1, 0)
put("dining_table", 2, 7, 0, 2, 1, 0)
put("chair", 2, 8, 2, 1, 1, 0)
put("chair", 3, 8, 2, 1, 1, 0)
put("tv_stand", 1, 9, 3, 2, 1, 0)
put("sofa", 2, 12, 2, 3, 1, 0)
put("coffee_table", 3, 10, 0, 1, 1, 0)
put("armchair", 6, 10, 1, 1, 1, 0)
put("floor_lamp", 1, 12, 0, 1, 1, 0)
put("plant", 10, 12, 0, 1, 1, 0)
put("toilet", 10, 5, 0, 1, 1, 0)
put("bathroom_sink", 9, 5, 0, 1, 1, 0)

# ---------------------------------------------------------------- étage
room(1, 5, 15, 13, 1)
line(7, 5, 7, 13, 1)          # chambres de gauche | palier
line(10, 5, 10, 13, 1)        # palier | chambre 3 et salle de bain
line(1, 9, 7, 9, 1)           # salle de bain 1, chambre 2 | chambre parentale
line(4, 5, 4, 9, 1)           # salle de bain 1 | chambre 2
line(10, 9, 15, 9, 1)         # salle de bain 2 | chambre 3
opening(7, 11, False, 1, "door")        # chambre parentale
opening(2, 9, True, 1, "door")          # sa salle de bain
opening(7, 7, False, 1, "door")         # chambre 2
opening(10, 11, False, 1, "door")       # chambre 3
opening(12, 9, True, 1, "door")         # sa salle de bain
for x in (2, 4, 5, 8, 12, 13):
    opening(x, 13, True, 1, "window")
for x in (2, 5, 12):
    opening(x, 5, True, 1, "window")
for z in (6, 11):
    opening(1, z, False, 1, "window")
for z in (7, 11):
    opening(15, z, False, 1, "window")
plan.stair(9, 6, 2, level=1)            # marches (9, 6) à (9, 9) ; entrée (9, 5), arrivée au toit (9, 10)

put("bed_double", 1, 10, 3, 2, 2, 1)
put("nightstand", 1, 9, 3, 1, 1, 1)
put("nightstand", 1, 12, 3, 1, 1, 1)
put("wardrobe", 4, 9, 0, 2, 1, 1)
put("shower", 1, 5, 0, 1, 1, 1)
put("toilet", 2, 5, 0, 1, 1, 1)
put("bathroom_sink", 3, 5, 0, 1, 1, 1)
put("bathtub", 1, 7, 3, 2, 1, 1)
put("bed_single", 4, 5, 0, 1, 2, 1)
put("nightstand", 5, 5, 0, 1, 1, 1)
put("wardrobe", 5, 8, 2, 2, 1, 1)
put("bathtub", 10, 5, 0, 2, 1, 1)
put("bathroom_sink", 12, 5, 0, 1, 1, 1)
put("toilet", 13, 5, 0, 1, 1, 1)
put("shower", 14, 5, 0, 1, 1, 1)
put("bed_double", 13, 10, 1, 2, 2, 1)
put("nightstand", 14, 9, 1, 1, 1, 1)
put("nightstand", 14, 12, 1, 1, 1, 1)
put("wardrobe", 10, 9, 0, 2, 1, 1)
put("plant", 8, 12, 0, 1, 1, 1)

# ---------------------------------------------------------------- toit-terrasse
put("sofa", 2, 12, 2, 3, 1, 2)
put("coffee_table", 3, 10, 0, 1, 1, 2)
put("armchair", 5, 10, 1, 1, 1, 2)
put("dining_table", 11, 7, 0, 2, 1, 2)
put("chair", 11, 8, 2, 1, 1, 2)
put("chair", 12, 8, 2, 1, 1, 2)
put("plant", 1, 5, 0, 1, 1, 2)
put("plant", 14, 5, 0, 1, 1, 2)
put("plant", 14, 12, 0, 1, 1, 2)

# ---------------------------------------------------------------- sols
plan.floor(1, 5, 11, 13, "floor_white_tiles", 0)
plan.floor(1, 5, 15, 13, "floor_oak", 1)
plan.floor(1, 5, 4, 9, "floor_white_tiles", 1)
plan.floor(10, 5, 15, 9, "floor_white_tiles", 1)
plan.floor(7, 5, 10, 13, "floor_white_tiles", 1)
plan.floor(1, 5, 15, 13, "floor_walnut", 2)       # terrasse en lames de bois

plan.gate(9, 15)              # portail : allée et abri à voiture
for p in plan.orientation_problems():
    print("à revoir :", p)
plan.write("villa_hibiscus")
