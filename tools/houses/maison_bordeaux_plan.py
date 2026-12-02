"""Plan de la maison blanche de plain-pied à toits bordeaux (maison n°9, dossier de photos du joueur) :
data/houses/maison_bordeaux.json.
Parcelle de la Maison Menthe (16 × 20 cases, la rue du côté +Z). Maison de 12 × 10 m (cases x 2 à 14, z 3 à 13) ; au
milieu de la façade, la terrasse couverte en retrait (x 6 à 10, z 11 à 14) sous un auvent à poteau bordeaux ; grand
jardin en pelouse devant, passages sur les côtés, petit jardin derrière ; mur blanc et portail au centre. Un niveau de 3 m.

D'après le plan proposé : au fond, chambre 3, salle de bain (et un petit dégagement), chambre 2 ; au milieu, cuisine,
salle à manger, chambre 1 (principale) ; devant, le salon à gauche de la terrasse.

Lancer : python tools/houses/maison_bordeaux_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=1, level_height=3.0, house=(2, 14, 3, 13), model="assets/houses/maison_bordeaux")
line, opening, put = plan.line, plan.opening, plan.put

# ---------------------------------------------------------------- contour (terrasse en retrait au milieu de la façade)
line(2, 3, 14, 3, 0)
line(2, 3, 2, 13, 0)
line(14, 3, 14, 13, 0)
line(2, 13, 6, 13, 0)        # salon
line(10, 13, 14, 13, 0)      # chambre 1
line(6, 11, 6, 13, 0)        # côtés de la terrasse
line(10, 11, 10, 13, 0)
line(6, 11, 10, 11, 0)       # fond de la terrasse (porte d'entrée)
# ---------------------------------------------------------------- cloisons
line(6, 3, 6, 11, 0)         # chambre 3, cuisine, salon | dégagement, salle à manger
line(2, 7, 6, 7, 0)          # chambre 3 | cuisine
line(2, 9, 6, 9, 0)          # cuisine | salon
line(6, 6, 8, 6, 0)          # salle de bain | dégagement
line(8, 3, 8, 7, 0)          # salle de bain, dégagement | chambre 2
line(8, 7, 14, 7, 0)         # chambre 2 | salle à manger, chambre 1
line(10, 7, 10, 11, 0)       # salle à manger | chambre 1
opening(8, 11, True, 0, "door")     # porte d'entrée, sous la terrasse
opening(6, 12, False, 0, "door")    # porte du salon sur la terrasse
opening(6, 6, False, 0, "door")     # chambre 3 (depuis le dégagement)
opening(7, 6, True, 0, "door")      # salle de bain
opening(8, 6, False, 0, "door")     # chambre 2
opening(6, 8, False, 0, "door")     # cuisine
opening(6, 9, False, 0, "door")     # salon (depuis la salle à manger)
opening(10, 9, False, 0, "door")    # chambre 1
for x in (3, 4, 11, 12):
    opening(x, 13, True, 0, "window")
opening(9, 11, True, 0, "window")
opening(10, 12, False, 0, "window")
for x in (3, 7, 10, 12):
    opening(x, 3, True, 0, "window")
for z in (5, 8, 11):
    opening(2, z, False, 0, "window")
for z in (5, 9, 11):
    opening(14, z, False, 0, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Chambre 3.
put("bed_double", 2, 3, 0, 2, 2, 0)
put("nightstand", 4, 3, 0, 1, 1, 0)
put("wardrobe", 2, 5, 3, 2, 1, 0)
# Salle de bain.
put("shower", 6, 3, 0, 1, 1, 0)
put("toilet", 7, 3, 0, 1, 1, 0)
put("bathroom_sink", 6, 5, 3, 1, 1, 0)
# Chambre 2.
put("bed_double", 10, 3, 0, 2, 2, 0)
put("nightstand", 9, 3, 0, 1, 1, 0)
put("nightstand", 12, 3, 0, 1, 1, 0)
put("wardrobe", 13, 5, 1, 2, 1, 0)
# Cuisine.
put("fridge", 2, 7, 0, 1, 1, 0)
put("stove", 3, 7, 0, 1, 1, 0)
put("kitchen_sink", 4, 7, 0, 1, 1, 0)
put("kitchen_counter", 5, 7, 0, 1, 1, 0)
# Salon.
put("sofa", 2, 10, 3, 3, 1, 0)
put("coffee_table", 3, 10, 1, 2, 1, 0)
put("tv_stand", 5, 10, 1, 2, 1, 0)
put("plant", 2, 9, 0, 1, 1, 0)
# Salle à manger.
put("dining_table", 7, 8, 2, 2, 1, 0)
put("chair", 7, 9, 2, 1, 1, 0)
put("chair", 8, 9, 2, 1, 1, 0)
put("chair", 9, 8, 1, 1, 1, 0)
put("plant", 6, 10, 0, 1, 1, 0)
# Chambre 1 (principale).
put("bed_double", 12, 9, 1, 2, 2, 0)
put("nightstand", 13, 8, 1, 1, 1, 0)
put("nightstand", 13, 11, 1, 1, 1, 0)
put("wardrobe", 11, 7, 0, 2, 1, 0)
put("dresser", 10, 12, 2, 1, 1, 0)
# Terrasse.
put("plant", 6, 13, 0, 1, 1, 0)

# ---------------------------------------------------------------- sols
plan.floor(2, 3, 14, 13, "floor_white_tiles", 0)    # carrelage grès clair (photos)
plan.floor(6, 11, 10, 14, "floor_white_tiles", 0)   # terrasse couverte

# Clôture : on n'entre et ne sort que par le portail (cases du rang côté rue).
plan.gate(6, 10)
plan.write("maison_bordeaux")
