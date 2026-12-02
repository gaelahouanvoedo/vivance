"""Plan de la villa bordeaux R+1 (maison n°3, dossier de photos du joueur) : data/houses/villa_bordeaux.json.
Parcelle de la Villa Glycine (16 × 20 cases, la rue du côté +Z). Maison de 14 × 12 m : cases x 1 à 15, z 3 à 15 ; cour
pavée devant (z 15 à 20), fermée par la clôture et le portail. Deux niveaux de 3,3 m.

Rez-de-chaussée (d'après le plan proposé) : grand salon sur la façade, cuisine FERMÉE à l'arrière gauche, salle à
manger à l'arrière droite, salle d'eau, escalier au centre (on y monte depuis le salon).
Étage : quatre chambres (la chambre principale avec sa salle d'eau), une salle d'eau, dégagement central jusqu'au balcon.

Lancer : python tools/houses/villa_bordeaux_plan.py
"""
from plan_tools import Plan

X0, X1, Z0, Z1 = 1, 15, 3, 15
plan = Plan(16, 20, levels=2, level_height=3.3, house=(X0, X1, Z0, Z1), model="assets/houses/villa_bordeaux")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(X0, Z0, X1, Z1, 0)
line(1, 8, 6, 8, 0)          # cuisine | salon
line(9, 8, 15, 8, 0)         # salle à manger | salon (le centre reste ouvert : l'escalier)
line(6, 3, 6, 8, 0)          # cuisine | escalier
line(9, 3, 9, 8, 0)          # escalier | salle à manger
line(1, 11, 4, 11, 0)        # salle d'eau (dans l'angle du salon)
line(4, 8, 4, 11, 0)
opening(8, 15, True, 0, "door")     # porte d'entrée (sous l'avancée de l'étage)
opening(6, 6, False, 0, "door")     # cuisine
opening(9, 6, False, 0, "door")     # salle à manger
opening(4, 10, False, 0, "door")    # salle d'eau
opening(12, 3, True, 0, "door")     # porte du jardin (salle à manger)
for x in (2, 3, 11, 12, 13):
    opening(x, 15, True, 0, "window")
for x in (2, 3, 4):
    opening(x, 3, True, 0, "window")
opening(1, 13, False, 0, "window")
opening(15, 12, False, 0, "window")
plan.stair(7, 7, 0)          # marches (7, 7) à (7, 4), montée vers -Z ; entrée (7, 8) depuis le salon, arrivée (7, 3)

# ---------------------------------------------------------------- étage
room(X0, Z0, X1, Z1, 1)
line(6, 3, 6, 15, 1)         # chambres de gauche | dégagement
line(9, 3, 9, 15, 1)         # dégagement | chambres de droite
line(1, 9, 6, 9, 1)          # chambre 3 | chambre 2
line(9, 9, 15, 9, 1)         # chambre 4 | chambre 1
line(11, 3, 11, 6, 1)        # salle d'eau (dans l'angle de la chambre 4)
line(9, 6, 11, 6, 1)
line(12, 9, 12, 11, 1)       # salle d'eau de la chambre 1 (3 × 2 m)
line(12, 11, 15, 11, 1)
opening(6, 6, False, 1, "door")     # chambre 3
opening(6, 11, False, 1, "door")    # chambre 2
opening(9, 7, False, 1, "door")     # chambre 4
opening(9, 4, False, 1, "door")     # salle d'eau
opening(9, 11, False, 1, "door")    # chambre 1
opening(14, 11, True, 1, "door")    # salle d'eau de la chambre 1
opening(7, 15, True, 1, "door")     # porte-fenêtre du balcon
for x in (2, 3, 4, 11, 12, 13):
    opening(x, 15, True, 1, "window")
for x in (2, 3, 12, 13):
    opening(x, 3, True, 1, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Cuisine fermée, le long du mur du fond.
put("fridge", 1, 3, 0, 1, 1, 0)
put("kitchen_counter", 2, 3, 0, 1, 1, 0)
put("kitchen_sink", 3, 3, 0, 1, 1, 0)
put("stove", 4, 3, 0, 1, 1, 0)
put("kitchen_counter", 5, 3, 0, 1, 1, 0)
# Salle à manger : table de quatre, plante.
put("dining_table", 11, 5, 0, 2, 1, 0)
put("chair", 11, 4, 0, 1, 1, 0)
put("chair", 12, 4, 0, 1, 1, 0)
put("chair", 11, 6, 2, 1, 1, 0)
put("chair", 12, 6, 2, 1, 1, 0)
put("plant", 14, 7, 0, 1, 1, 0)
# Salon : télé contre le mur de la cuisine, table basse, canapé, fauteuils, lampadaire, plantes.
put("tv_stand", 4, 8, 0, 2, 1, 0)
put("coffee_table", 5, 10, 0, 2, 1, 0)
put("sofa", 4, 12, 2, 3, 1, 0)
put("armchair", 8, 10, 1, 1, 1, 0)
put("armchair", 12, 11, 2, 1, 1, 0)
put("floor_lamp", 14, 14, 0, 1, 1, 0)
put("plant", 1, 14, 0, 1, 1, 0)
put("bookshelf", 14, 9, 1, 1, 1, 0)
# Salle d'eau du rez-de-chaussée.
put("toilet", 1, 8, 0, 1, 1, 0)
put("bathroom_sink", 2, 8, 0, 1, 1, 0)
put("shower", 1, 10, 3, 1, 1, 0)
# Étage : chambre 2 (devant, à gauche).
put("bed_double", 2, 13, 2, 2, 2, 1)
put("nightstand", 1, 14, 2, 1, 1, 1)
put("nightstand", 4, 14, 2, 1, 1, 1)
put("wardrobe", 1, 9, 0, 2, 1, 1)
# Chambre 3 (derrière, à gauche ; ou bureau).
put("bed_single", 1, 3, 0, 1, 2, 1)
put("nightstand", 2, 3, 0, 1, 1, 1)
put("desk", 4, 3, 0, 2, 1, 1)
put("office_chair", 4, 4, 2, 1, 1, 1)
# Chambre 4 (derrière, à droite) et salle d'eau partagée.
put("bed_double", 13, 3, 0, 2, 2, 1)
put("nightstand", 12, 3, 0, 1, 1, 1)
put("wardrobe", 13, 8, 2, 2, 1, 1)
put("shower", 9, 3, 0, 1, 1, 1)
put("toilet", 10, 3, 0, 1, 1, 1)
put("bathroom_sink", 10, 5, 1, 1, 1, 1)
# Chambre principale (devant, à droite) et sa salle d'eau.
put("bed_double", 10, 13, 2, 2, 2, 1)
put("nightstand", 9, 14, 2, 1, 1, 1)
put("nightstand", 12, 14, 2, 1, 1, 1)
put("dresser", 14, 14, 2, 1, 1, 1)
put("shower", 12, 9, 0, 1, 1, 1)
put("toilet", 13, 9, 0, 1, 1, 1)
put("bathroom_sink", 14, 9, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 3, 15, 15, "floor_white_tiles", 0)    # carrelage clair partout en bas
plan.floor(1, 3, 15, 15, "floor_oak", 1)            # parquet à l'étage...
plan.floor(9, 3, 11, 6, "floor_white_tiles", 1)     # ...carrelage dans les salles d'eau
plan.floor(12, 9, 15, 11, "floor_white_tiles", 1)
plan.floor(5, 15, 10, 16, "floor_concrete", 1)     # balcon de la façade (dalle en avancée de 1 m)

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(1, 4)   # grand portail
plan.gate(8, 9)   # portillon
plan.write("villa_bordeaux")
