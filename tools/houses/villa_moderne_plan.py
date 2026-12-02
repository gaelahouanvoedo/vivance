"""Plan de la villa moderne blanche et grise de plain-pied (maison n°10, dossier de photos du joueur) :
data/houses/villa_moderne.json.
Parcelle de la Villa des Saules (16 × 20 cases, la rue du côté +Z). Même distribution que la planche (identique à celle
de la maison n°9) : maison de 12 × 10 m (cases x 2 à 14, z 3 à 13), porche couvert en retrait au milieu de la façade
(x 6 à 10, z 11 à 14) sous une dalle blanche en débord ; grande cour carrelée devant, jardin engazonné derrière ; hauts
murs blancs, portail au centre. Un niveau de 3 m. Mobilier différent de la maison n°9 (chambre 3 en bureau, salon en L).

Lancer : python tools/houses/villa_moderne_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=1, level_height=3.0, house=(2, 14, 3, 13), model="assets/houses/villa_moderne")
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
# Chambre 3 : chambre d'amis et bureau.
put("bed_single", 2, 3, 0, 1, 2, 0)
put("nightstand", 3, 3, 0, 1, 1, 0)
put("desk", 2, 6, 2, 2, 1, 0)
put("office_chair", 2, 5, 0, 1, 1, 0)
put("bookshelf", 5, 3, 1, 1, 1, 0)
# Salle de bain.
put("shower", 6, 3, 0, 1, 1, 0)
put("toilet", 7, 3, 0, 1, 1, 0)
put("bathroom_sink", 6, 5, 3, 1, 1, 0)
# Chambre 2.
put("bed_double", 11, 3, 0, 2, 2, 0)
put("nightstand", 10, 3, 0, 1, 1, 0)
put("nightstand", 13, 3, 0, 1, 1, 0)
put("dresser", 9, 6, 2, 1, 1, 0)
put("wardrobe", 12, 6, 2, 2, 1, 0)
# Cuisine (meubles gris, plan de travail sombre sur la planche).
put("kitchen_counter", 2, 7, 0, 1, 1, 0)
put("stove", 3, 7, 0, 1, 1, 0)
put("kitchen_sink", 4, 7, 0, 1, 1, 0)
put("fridge", 5, 7, 0, 1, 1, 0)
# Salon : télé contre le mur de la cuisine, canapé sous les fenêtres, table basse, fauteuil, lampadaire.
put("tv_stand", 2, 9, 0, 2, 1, 0)
put("coffee_table", 3, 10, 0, 2, 1, 0)
put("sofa", 2, 12, 2, 3, 1, 0)
put("armchair", 5, 10, 1, 1, 1, 0)
put("floor_lamp", 4, 9, 0, 1, 1, 0)
# Salle à manger : table et trois chaises (le passage vers la cuisine et le couloir reste libre).
put("dining_table", 7, 8, 2, 2, 1, 0)
put("chair", 7, 9, 2, 1, 1, 0)
put("chair", 8, 9, 2, 1, 1, 0)
put("chair", 9, 8, 1, 1, 1, 0)
# Chambre 1 (principale).
put("bed_double", 12, 9, 1, 2, 2, 0)
put("nightstand", 13, 8, 1, 1, 1, 0)
put("nightstand", 13, 11, 1, 1, 1, 0)
put("wardrobe", 10, 7, 0, 2, 1, 0)
put("armchair", 10, 12, 2, 1, 1, 0)
# Porche.
put("plant", 9, 13, 0, 1, 1, 0)

# ---------------------------------------------------------------- sols
plan.floor(2, 3, 14, 13, "floor_white_tiles", 0)    # grand carrelage clair (photos)
plan.floor(6, 11, 10, 14, "floor_white_tiles", 0)   # porche couvert

# Clôture : on n'entre et ne sort que par le portail (cases du rang côté rue).
plan.gate(6, 10)
plan.write("villa_moderne")
