"""Plan de la villa jaune R+1 à arcades (maison n°5, dossier de photos du joueur) : data/houses/villa_jaune.json.
Parcelle de la Villa Citron (16 × 20 cases, la rue du côté +Z). Maison de 13 × 9 m : cases x 1 à 14, z 4 à 13 ; à droite
de la façade, une loggia de 4 × 2 m (x 10 à 14, z 11 à 13) : porche couvert au rez-de-chaussée (porte d'entrée sur
son côté), balcon à deux arcades à l'étage. Cour devant (z 13 à 20) fermée par la clôture, petit jardin derrière.
Deux niveaux de 3,1 m.

Rez-de-chaussée (d'après le plan d'implantation proposé) : cuisine FERMÉE au fond à gauche, salle d'eau, escalier,
chambre au fond à droite, grand salon avec coin repas sur la façade.
Étage : chambre 1 (fond gauche), salle d'eau, palier, grande chambre (droite) qui ouvre sur le balcon, salon familial
sur la façade.

Lancer : python tools/houses/villa_jaune_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.1, house=(1, 14, 4, 13), model="assets/houses/villa_jaune")
line, opening, put = plan.line, plan.opening, plan.put

# ---------------------------------------------------------------- contour (avec le retrait de la loggia), deux niveaux
for lv in (0, 1):
    line(1, 4, 14, 4, lv)        # arrière
    line(1, 4, 1, 13, lv)        # côté gauche
    line(1, 13, 10, 13, lv)      # façade
    line(10, 11, 10, 13, lv)     # côté de la loggia (porte d'entrée au rez-de-chaussée)
    line(10, 11, 14, 11, lv)     # fond de la loggia
    line(14, 4, 14, 11, lv)      # côté droit
    line(10, 4, 10, 11, lv)      # chambre de droite | reste

# ---------------------------------------------------------------- rez-de-chaussée
line(1, 8, 9, 8, 0)              # cuisine, salle d'eau | salon (la colonne de l'escalier reste ouverte)
line(6, 4, 6, 8, 0)              # cuisine | salle d'eau
line(9, 4, 9, 8, 0)              # salle d'eau | escalier
opening(10, 12, False, 0, "door")   # porte d'entrée, sous le porche
opening(5, 8, True, 0, "door")      # cuisine
opening(7, 8, True, 0, "door")      # salle d'eau
opening(10, 9, False, 0, "door")    # chambre
opening(4, 4, True, 0, "door")      # porte de la cuisine sur le jardin
for x in (2, 3, 6, 7):
    opening(x, 13, True, 0, "window")
opening(12, 11, True, 0, "window")
for x in (2, 7, 12):
    opening(x, 4, True, 0, "window")
opening(1, 6, False, 0, "window")
opening(1, 10, False, 0, "window")
opening(14, 6, False, 0, "window")
plan.stair(9, 8, 0)              # marches (9, 8) à (9, 5), montée vers -Z ; entrée (9, 9) depuis le salon, palier (9, 4)

# ---------------------------------------------------------------- étage
line(1, 9, 8, 9, 1)              # chambre 1, salle d'eau | salon familial
line(5, 4, 5, 9, 1)              # chambre 1 | salle d'eau
line(8, 4, 8, 9, 1)              # salle d'eau | palier
opening(3, 9, True, 1, "door")      # chambre 1
opening(6, 9, True, 1, "door")      # salle d'eau
opening(10, 9, False, 1, "door")    # grande chambre
opening(11, 11, True, 1, "door")    # porte-fenêtre du balcon (entre les arcades)
opening(13, 11, True, 1, "window")
for x in (2, 3, 6, 7):
    opening(x, 13, True, 1, "window")
for x in (2, 6, 12):
    opening(x, 4, True, 1, "window")
opening(1, 6, False, 1, "window")
opening(1, 11, False, 1, "window")
opening(14, 6, False, 1, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Cuisine fermée : le long du mur du fond, la porte du jardin libre.
put("fridge", 1, 4, 0, 1, 1, 0)
put("stove", 2, 4, 0, 1, 1, 0)
put("kitchen_sink", 3, 4, 0, 1, 1, 0)
put("kitchen_counter", 5, 4, 0, 1, 1, 0)
# Salle d'eau du rez-de-chaussée.
put("shower", 6, 4, 0, 1, 1, 0)
put("toilet", 7, 4, 0, 1, 1, 0)
put("bathroom_sink", 8, 4, 0, 1, 1, 0)
# Salon : télé contre le mur de la cuisine, table basse, canapé sous les fenêtres ; coin repas ; lampadaire, plante.
put("tv_stand", 1, 8, 0, 2, 1, 0)
put("coffee_table", 1, 10, 0, 2, 1, 0)
put("sofa", 1, 12, 2, 3, 1, 0)
put("dining_table", 6, 10, 0, 2, 1, 0)
put("chair", 6, 9, 0, 1, 1, 0)
put("chair", 7, 9, 0, 1, 1, 0)
put("chair", 6, 11, 2, 1, 1, 0)
put("chair", 7, 11, 2, 1, 1, 0)
put("floor_lamp", 8, 12, 0, 1, 1, 0)
put("plant", 4, 12, 0, 1, 1, 0)
# Chambre du rez-de-chaussée (fond droite).
put("bed_double", 11, 4, 0, 2, 2, 0)
put("nightstand", 10, 4, 0, 1, 1, 0)
put("nightstand", 13, 4, 0, 1, 1, 0)
put("wardrobe", 13, 7, 1, 2, 1, 0)
put("desk", 11, 10, 2, 2, 1, 0)
put("office_chair", 11, 9, 0, 1, 1, 0)
# Étage : chambre 1.
put("bed_double", 1, 4, 0, 2, 2, 1)
put("nightstand", 3, 4, 0, 1, 1, 1)
put("wardrobe", 1, 7, 3, 2, 1, 1)
put("desk", 4, 6, 1, 2, 1, 1)
put("office_chair", 3, 7, 3, 1, 1, 1)
# Salle d'eau de l'étage.
put("shower", 5, 4, 0, 1, 1, 1)
put("toilet", 6, 4, 0, 1, 1, 1)
put("bathroom_sink", 7, 4, 0, 1, 1, 1)
# Grande chambre (ouvre sur le balcon).
put("bed_double", 11, 4, 0, 2, 2, 1)
put("nightstand", 10, 4, 0, 1, 1, 1)
put("nightstand", 13, 4, 0, 1, 1, 1)
put("wardrobe", 13, 7, 1, 2, 1, 1)
put("dresser", 13, 10, 1, 1, 1, 1)
# Salon familial : télé contre le mur de gauche, canapé en face, table basse, bibliothèque, lampadaire, plante.
put("tv_stand", 1, 10, 3, 2, 1, 1)
put("sofa", 5, 10, 1, 3, 1, 1)
put("coffee_table", 3, 10, 1, 2, 1, 1)
put("bookshelf", 9, 12, 2, 1, 1, 1)
put("floor_lamp", 8, 12, 0, 1, 1, 1)
put("plant", 1, 9, 0, 1, 1, 1)
# Balcon.
put("plant", 13, 12, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 4, 14, 13, "floor_white_tiles", 0)    # carrelage crème partout en bas (photos)
plan.floor(1, 4, 14, 13, "floor_oak", 1)            # parquet à l'étage...
plan.floor(5, 4, 8, 9, "floor_white_tiles", 1)      # ...carrelage dans la salle d'eau
plan.floor(8, 4, 10, 9, "floor_white_tiles", 1)     # palier
plan.floor(10, 11, 14, 13, "floor_white_tiles", 1)  # balcon (dalle de la loggia)

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(1, 4)   # portail (voitures)
plan.gate(11, 13) # portillon (vers le porche)
plan.write("villa_jaune")
