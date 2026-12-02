"""Plan de la grande villa néoclassique en brique (maison n°6, dossier de photos du joueur) : data/houses/villa_brique.json.
Parcelle du Manoir des Lilas (16 × 20 cases, la rue du côté +Z). Maison de 14 × 10 m : cases x 1 à 15, z 3 à 13 ; devant
la moitié droite, un portique de 6 × 3 m (x 9 à 15, z 13 à 16) sur grandes colonnes : porche au rez-de-chaussée,
balcon couvert à l'étage. Cour pavée devant, jardin derrière. Deux niveaux de 3,3 m.

Rez-de-chaussée (d'après le plan proposé) : cuisine FERMÉE (fond gauche), salle à manger (fond droite), hall et
escalier au centre, salle d'eau, bureau (devant à gauche), grand salon (devant à droite, porte d'entrée sous le
portique).
Étage : séjour / palier au centre ; chambre 3 et salle de bain (fond gauche), chambre 4 (fond droite), chambre 2
(devant à gauche), chambre principale avec sa salle d'eau (devant à droite), qui ouvre sur le balcon.

Lancer : python tools/houses/villa_brique_plan.py
"""
from plan_tools import Plan

plan = Plan(16, 20, levels=2, level_height=3.3, house=(1, 15, 3, 13), model="assets/houses/villa_brique")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(1, 3, 15, 13, 0)
line(1, 7, 6, 7, 0)          # cuisine | salle d'eau
line(6, 3, 6, 9, 0)          # cuisine, salle d'eau | hall
line(1, 9, 6, 9, 0)          # salle d'eau | bureau
line(6, 9, 6, 13, 0)         # bureau | salon
line(9, 3, 9, 7, 0)          # hall | salle à manger
line(9, 7, 15, 7, 0)         # salle à manger | salon
opening(6, 5, False, 0, "door")     # cuisine
opening(6, 8, False, 0, "door")     # salle d'eau
opening(6, 11, False, 0, "door")    # bureau
opening(9, 5, False, 0, "door")     # salle à manger (depuis le hall)
opening(11, 7, True, 0, "door")     # salle à manger (depuis le salon)
opening(11, 13, True, 0, "door")    # porte d'entrée, sous le portique
opening(3, 3, True, 0, "door")      # porte de la cuisine sur le jardin
for x in (2, 4, 7, 9, 13):
    opening(x, 13, True, 0, "window")
for x in (5, 10, 13):
    opening(x, 3, True, 0, "window")
for z in (5, 8, 11):
    opening(1, z, False, 0, "window")
for z in (4, 9, 11):
    opening(15, z, False, 0, "window")
plan.stair(7, 7, 0)          # marches (7, 7) à (7, 4), montée vers -Z ; entrée (7, 8) depuis le hall, palier (7, 3)

# ---------------------------------------------------------------- étage
room(1, 3, 15, 13, 1)
line(6, 3, 6, 13, 1)         # chambres de gauche | séjour
line(9, 3, 9, 13, 1)         # séjour | chambres de droite
line(1, 5, 6, 5, 1)          # salle de bain | chambre 3
line(1, 8, 6, 8, 1)          # chambre 3 | chambre 2
line(9, 8, 15, 8, 1)         # chambre 4 | chambre principale
line(12, 8, 12, 10, 1)       # salle d'eau de la chambre principale
line(12, 10, 15, 10, 1)
opening(6, 4, False, 1, "door")     # salle de bain
opening(6, 6, False, 1, "door")     # chambre 3
opening(6, 10, False, 1, "door")    # chambre 2
opening(9, 5, False, 1, "door")     # chambre 4
opening(9, 10, False, 1, "door")    # chambre principale
opening(13, 10, True, 1, "door")    # sa salle d'eau
opening(11, 13, True, 1, "door")    # porte-fenêtre du balcon
for x in (2, 4, 7, 9, 13):
    opening(x, 13, True, 1, "window")
for x in (2, 4, 10, 13):
    opening(x, 3, True, 1, "window")
for z in (4, 7, 11):
    opening(1, z, False, 1, "window")
for z in (4, 6, 11):
    opening(15, z, False, 1, "window")

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Cuisine fermée : le long du mur du fond (porte du jardin libre), plan de travail sur le côté.
put("fridge", 1, 3, 0, 1, 1, 0)
put("stove", 2, 3, 0, 1, 1, 0)
put("kitchen_sink", 4, 3, 0, 1, 1, 0)
put("kitchen_counter", 5, 3, 0, 1, 1, 0)
put("kitchen_counter", 1, 5, 3, 1, 1, 0)
# Salle d'eau du rez-de-chaussée.
put("toilet", 1, 7, 3, 1, 1, 0)
put("bathroom_sink", 1, 8, 3, 1, 1, 0)
put("shower", 4, 7, 0, 1, 1, 0)
# Salle à manger : grande table (deux tables mises bout à bout), six chaises, plante.
for x in (10, 12):
    put("dining_table", x, 4, 2, 2, 1, 0)   # tournée vers le fond : on la sert depuis le côté libre
    put("chair", x, 5, 2, 1, 1, 0)
    put("chair", x + 1, 5, 2, 1, 1, 0)
put("chair", 10, 3, 0, 1, 1, 0)   # deux chaises côté fond, aux bouts : le milieu reste libre pour servir
put("chair", 13, 3, 0, 1, 1, 0)
put("plant", 9, 6, 0, 1, 1, 0)
# Bureau.
put("desk", 1, 10, 3, 2, 1, 0)
put("office_chair", 2, 10, 1, 1, 1, 0)
put("bookshelf", 1, 9, 3, 1, 1, 0)
put("armchair", 4, 12, 2, 1, 1, 0)
put("floor_lamp", 5, 12, 0, 1, 1, 0)
# Salon : canapé face à la télé, table basse, lampadaire, plantes.
put("sofa", 10, 9, 3, 3, 1, 0)
put("tv_stand", 14, 9, 1, 2, 1, 0)
put("coffee_table", 12, 9, 1, 2, 1, 0)
put("armchair", 12, 12, 2, 1, 1, 0)
put("floor_lamp", 14, 12, 0, 1, 1, 0)
put("plant", 9, 12, 0, 1, 1, 0)
put("plant", 6, 3, 0, 1, 1, 0)
# Étage : salle de bain commune.
put("shower", 1, 3, 0, 1, 1, 1)
put("toilet", 2, 3, 0, 1, 1, 1)
put("bathroom_sink", 3, 3, 0, 1, 1, 1)
put("bathtub", 4, 3, 0, 2, 1, 1)
# Chambre 3.
put("bed_double", 1, 5, 3, 2, 2, 1)
put("nightstand", 1, 7, 3, 1, 1, 1)
put("wardrobe", 3, 5, 0, 2, 1, 1)
# Chambre 2.
put("bed_double", 1, 9, 3, 2, 2, 1)
put("nightstand", 1, 8, 3, 1, 1, 1)
put("nightstand", 1, 11, 3, 1, 1, 1)
put("wardrobe", 5, 8, 1, 2, 1, 1)
put("desk", 3, 12, 2, 2, 1, 1)
put("office_chair", 4, 11, 0, 1, 1, 1)
# Chambre 4.
put("bed_double", 11, 3, 0, 2, 2, 1)
put("nightstand", 10, 3, 0, 1, 1, 1)
put("nightstand", 13, 3, 0, 1, 1, 1)
put("wardrobe", 14, 5, 1, 2, 1, 1)
put("dresser", 12, 7, 2, 1, 1, 1)
# Chambre principale et sa salle d'eau.
put("bed_double", 13, 11, 1, 2, 2, 1)
put("nightstand", 14, 10, 1, 1, 1, 1)
put("wardrobe", 9, 8, 0, 2, 1, 1)
put("armchair", 10, 12, 2, 1, 1, 1)
put("shower", 12, 8, 0, 1, 1, 1)
put("toilet", 13, 8, 0, 1, 1, 1)
put("bathroom_sink", 14, 8, 0, 1, 1, 1)
# Séjour de l'étage.
put("sofa", 6, 12, 2, 3, 1, 1)
put("plant", 8, 8, 0, 1, 1, 1)
# Balcon couvert.
put("plant", 14, 15, 0, 1, 1, 1)
put("plant", 9, 15, 0, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 3, 15, 13, "floor_white_tiles", 0)    # marbre clair en bas (photos)
plan.floor(1, 3, 15, 13, "floor_oak", 1)            # parquet dans les chambres...
plan.floor(6, 3, 9, 13, "floor_white_tiles", 1)     # ...carrelage au séjour et dans les salles d'eau
plan.floor(1, 3, 6, 5, "floor_white_tiles", 1)
plan.floor(12, 8, 15, 10, "floor_white_tiles", 1)
plan.floor(9, 13, 15, 16, "floor_white_tiles", 1)   # balcon (dalle du portique)

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(1, 4)   # portail (voitures)
plan.gate(10, 12) # portillon (vers le portique)
plan.write("villa_brique")
