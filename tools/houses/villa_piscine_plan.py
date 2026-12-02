"""Plan de la villa contemporaine blanche avec piscine (maison n°7, dossier de photos du joueur) :
data/houses/villa_piscine.json.
Parcelle de la Villa Azur (16 × 20 cases, la rue du côté +Z). Maison de 13 × 9 m (cases x 1 à 14, z 2 à 11), au fond de
la parcelle ; devant, terrasse couverte sur piliers (z 11 à 13), puis la piscine à gauche (x 1 à 8, z 14 à 17), pelouse à
droite, carrelage géométrique autour, gravier le long de la clôture ; portail à droite. Deux niveaux de 3,1 m.

Rez-de-chaussée (d'après le plan proposé) : cuisine FERMÉE (fond gauche), chambre 1 avec sa salle d'eau (devant à
gauche), hall d'entrée et escalier au centre, grand séjour avec salle à manger (droite), baies sur la terrasse.
Étage : chambre 2 (fond gauche), salle de bain, palier, chambres 3 (fond droite) et 4 (devant à droite, sur la terrasse) ;
grande terrasse en L à garde-corps vitré (au-dessus de la chambre 1, du hall et de la terrasse couverte).

Lancer : python tools/houses/villa_piscine_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.1, house=(1, 14, 2, 11), model="assets/houses/villa_piscine")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 2, 14, 11, 0)
line(1, 6, 6, 6, 0)          # cuisine | chambre 1
line(6, 2, 6, 11, 0)         # cuisine, chambre 1 | hall et séjour (ouverts l'un sur l'autre)
line(1, 8, 4, 8, 0)          # salle d'eau de la chambre 1
line(4, 6, 4, 8, 0)
opening(6, 4, False, 0, "door")     # cuisine
opening(6, 9, False, 0, "door")     # chambre 1
opening(3, 8, True, 0, "door")      # sa salle d'eau
opening(7, 11, True, 0, "door")     # porte d'entrée, sous la terrasse couverte
opening(12, 11, True, 0, "door")    # baie du séjour sur la terrasse
for x in (2, 4, 9, 10, 13):
    opening(x, 11, True, 0, "window")    # grandes baies vitrées
for x in (2, 11, 13):
    opening(x, 2, True, 0, "window")
for z in (4, 9):
    opening(1, z, False, 0, "window")
for z in (4, 8):
    opening(14, z, False, 0, "window")
plan.stair(7, 6, 0)          # marches (7, 6) à (7, 3), montée vers -Z ; entrée (7, 7) depuis le hall, palier (7, 2)

# ---------------------------------------------------------------- étage (en L : chambres au fond, chambre 4 en avancée)
line(1, 2, 14, 2, 1)
line(1, 2, 1, 8, 1)
line(1, 8, 9, 8, 1)          # façade sur la terrasse
line(9, 8, 9, 11, 1)
line(9, 11, 14, 11, 1)
line(14, 2, 14, 11, 1)
line(6, 2, 6, 8, 1)          # chambre 2, salle de bain | palier
line(1, 6, 6, 6, 1)          # chambre 2 | salle de bain
line(9, 2, 9, 8, 1)          # palier | chambres 3 et 4
line(9, 6, 14, 6, 1)         # chambre 3 | chambre 4
opening(6, 4, False, 1, "door")     # chambre 2
opening(6, 7, False, 1, "door")     # salle de bain
opening(9, 4, False, 1, "door")     # chambre 3
opening(9, 7, False, 1, "door")     # chambre 4
opening(7, 8, True, 1, "door")      # porte-fenêtre du palier sur la terrasse
opening(11, 11, True, 1, "door")    # porte-fenêtre de la chambre 4 sur la terrasse
for x in (2, 4, 11, 13):
    opening(x, 2, True, 1, "window")
for z in (4, 7):
    opening(1, z, False, 1, "window")
for z in (4, 9):
    opening(14, z, False, 1, "window")
for x in (3, 8):
    opening(x, 8, True, 1, "window")
opening(13, 11, True, 1, "window")
opening(9, 10, False, 1, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Cuisine fermée, le long du mur du fond.
put("fridge", 1, 2, 0, 1, 1, 0)
put("stove", 2, 2, 0, 1, 1, 0)
put("kitchen_sink", 3, 2, 0, 1, 1, 0)
put("kitchen_counter", 4, 2, 0, 1, 1, 0)
put("kitchen_counter", 5, 2, 0, 1, 1, 0)
# Chambre 1 et sa salle d'eau.
put("shower", 1, 6, 0, 1, 1, 0)
put("toilet", 2, 6, 0, 1, 1, 0)
put("bathroom_sink", 3, 6, 0, 1, 1, 0)
put("bed_double", 1, 9, 3, 2, 2, 0)
put("nightstand", 1, 8, 3, 1, 1, 0)
put("wardrobe", 5, 6, 1, 2, 1, 0)
# Séjour : salle à manger au fond, salon devant les baies.
put("dining_table", 10, 3, 2, 2, 1, 0)
put("chair", 10, 2, 0, 1, 1, 0)
put("chair", 11, 2, 0, 1, 1, 0)
put("chair", 10, 4, 2, 1, 1, 0)
put("chair", 11, 4, 2, 1, 1, 0)
put("sofa", 10, 7, 3, 3, 1, 0)
put("coffee_table", 11, 7, 1, 2, 1, 0)
put("tv_stand", 13, 7, 1, 2, 1, 0)
put("armchair", 11, 10, 2, 1, 1, 0)
put("plant", 13, 10, 0, 1, 1, 0)
put("floor_lamp", 13, 5, 0, 1, 1, 0)
put("plant", 8, 10, 0, 1, 1, 0)
# Étage : chambre 2.
put("bed_double", 2, 2, 0, 2, 2, 1)
put("nightstand", 4, 2, 0, 1, 1, 1)
put("wardrobe", 1, 4, 3, 2, 1, 1)
# Salle de bain.
put("shower", 1, 6, 0, 1, 1, 1)
put("toilet", 2, 6, 0, 1, 1, 1)
put("bathroom_sink", 3, 6, 0, 1, 1, 1)
put("bathtub", 4, 6, 0, 2, 1, 1)
# Chambre 3.
put("bed_double", 11, 2, 0, 2, 2, 1)
put("nightstand", 10, 2, 0, 1, 1, 1)
put("wardrobe", 13, 4, 1, 2, 1, 1)
# Chambre 4 (sur la terrasse).
put("bed_double", 12, 7, 1, 2, 2, 1)
put("nightstand", 13, 6, 1, 1, 1, 1)
put("nightstand", 13, 9, 1, 1, 1, 1)
put("wardrobe", 9, 10, 2, 2, 1, 1)
# Palier, terrasse.
put("plant", 8, 2, 0, 1, 1, 1)
put("plant", 1, 8, 0, 1, 1, 1)
put("plant", 13, 12, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 2, 14, 11, "floor_white_tiles", 0)    # grand carrelage clair (photos)
plan.floor(1, 11, 14, 13, "floor_white_tiles", 0)   # terrasse couverte
plan.floor(1, 2, 14, 11, "floor_oak", 1)            # parquet dans les chambres...
plan.floor(1, 6, 6, 8, "floor_white_tiles", 1)      # ...carrelage : salle de bain, palier
plan.floor(6, 2, 9, 8, "floor_white_tiles", 1)
plan.floor(1, 8, 9, 13, "floor_white_tiles", 1)     # terrasse de l'étage (en L)
plan.floor(9, 11, 14, 13, "floor_white_tiles", 1)

# ---------------------------------------------------------------- extérieur : piscine, clôture
plan.pool(1, 14, 8, 17)
put("pool", 1, 14, 0, 7, 3, 0)   # la piscine propose « Nager » (élément de la maison, dessiné par le modèle Blender)
# Clôture : on n'entre et ne sort que par le portail (cases du rang côté rue).
plan.gate(10, 14)
plan.write("villa_piscine")
