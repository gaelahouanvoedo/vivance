"""Plan de l'immeuble urbain R+3 à balcons arrondis (maison n°12, dossier de photos du joueur) : data/houses/immeuble.json.
Parcelle de la Résidence du Belvédère (16 × 20 cases, la rue du côté +Z). Immeuble de 9 × 14 m (cases x 3 à 12, z 4 à 18),
quatre niveaux de 3 m, sur la rue (sans clôture : rue de sable devant). Location seulement : quatre locataires, un
appartement par niveau ; l'escalier et les paliers sont communs ; on ne voit pas chez les voisins.

Rez-de-chaussée : entrée commune et escalier au milieu (porte grise sur la rue), petit appartement à gauche (fenêtre à
grille sur la rue), local à grande ouverture sur la rue à droite (fermé).
Étages 1 à 3 : palier commun (escalier en zigzag) ; appartement tout autour : chambres 1 et 2, salle d'eau, cuisine FERMÉE,
séjour sur la façade avec deux balcons arrondis.
Logements : data/tuning/neighborhoods.xml (<Unit level=...>).

Lancer : python tools/houses/immeuble_plan.py
"""
from plan_tools import Plan

LEVELS = 4
plan = Plan(16, 20, levels=LEVELS, level_height=3.0, house=(3, 12, 4, 18), model="assets/houses/immeuble")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(3, 4, 12, 18, 0)
line(7, 4, 7, 18, 0)         # appartement | entrée commune
line(10, 4, 10, 18, 0)       # entrée commune | local
line(3, 7, 7, 7, 0)          # salle d'eau | chambre
line(6, 7, 6, 14, 0)         # chambre, cuisine | dégagement
line(3, 11, 6, 11, 0)        # chambre | cuisine
line(3, 14, 6, 14, 0)        # cuisine | séjour
opening(8, 18, True, 0, "door")     # porte de l'immeuble (grise, sur la rue)
opening(7, 15, False, 0, "door")    # porte de l'appartement du rez-de-chaussée
opening(6, 7, True, 0, "door")      # salle d'eau
opening(6, 9, False, 0, "door")     # chambre
opening(6, 12, False, 0, "door")    # cuisine
opening(4, 18, True, 0, "window")
for z in (5, 9, 12):
    opening(3, z, False, 0, "window")
plan.stair(7, 8, 0, level=0)        # marches (7, 8) à (7, 5) ; entrée (7, 9), arrivée au 1er (7, 4)

# ---------------------------------------------------------------- étages 1 à 3 (même distribution)
for lv in range(1, LEVELS):
    room(3, 4, 12, 18, lv)
    line(7, 4, 7, 10, lv)    # palier commun
    line(10, 4, 10, 10, lv)
    line(7, 10, 10, 10, lv)
    line(3, 8, 7, 8, lv)     # chambre 2
    line(6, 8, 6, 13, lv)    # salle d'eau, chambre 1 | dégagement
    line(3, 10, 6, 10, lv)   # salle d'eau | chambre 1
    line(3, 13, 6, 13, lv)   # chambre 1 | séjour
    line(10, 10, 10, 13, lv)  # cuisine | entrée de l'appartement
    line(10, 13, 12, 13, lv)  # cuisine | séjour
    opening(9, 10, True, lv, "door")    # porte de l'appartement, sur le palier
    opening(6, 8, True, lv, "door")     # chambre 2
    opening(6, 9, False, lv, "door")    # salle d'eau
    opening(6, 11, False, lv, "door")   # chambre 1
    opening(10, 11, False, lv, "door")  # cuisine
    opening(4, 18, True, lv, "door")    # balcon de gauche
    opening(10, 18, True, lv, "door")   # balcon de droite
    for x in (6, 8):
        opening(x, 18, True, lv, "window")
    for z in (5, 11):
        opening(3, z, False, lv, "window")
    for x in (4, 11):
        opening(x, 4, True, lv, "window")
    plan.floor(3, 18, 7, 19, "floor_white_tiles", lv)    # balcons arrondis (dalle en avancée)
    plan.floor(9, 18, 12, 19, "floor_white_tiles", lv)
# Escalier en zigzag : 1er -> 2e dans la colonne x 8 (montée vers la rue), 2e -> 3e dans la colonne x 7.
plan.stair(8, 5, 2, level=1)        # marches (8, 5) à (8, 8) ; entrée (8, 4), arrivée au 2e (8, 9)
plan.stair(7, 8, 0, level=2)        # marches (7, 8) à (7, 5) ; entrée (7, 9), arrivée au 3e (7, 4)

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Rez-de-chaussée : petit appartement.
put("shower", 3, 4, 0, 1, 1, 0)
put("toilet", 4, 4, 0, 1, 1, 0)
put("bathroom_sink", 5, 4, 0, 1, 1, 0)
put("bed_double", 3, 8, 3, 2, 2, 0)
put("nightstand", 3, 7, 3, 1, 1, 0)
put("dresser", 3, 10, 3, 1, 1, 0)
put("fridge", 3, 11, 3, 1, 1, 0)
put("stove", 3, 12, 3, 1, 1, 0)
put("kitchen_sink", 3, 13, 3, 1, 1, 0)
put("kitchen_counter", 5, 11, 0, 1, 1, 0)
put("tv_stand", 3, 14, 0, 2, 1, 0)
put("sofa", 3, 17, 2, 3, 1, 0)
put("dining_table", 6, 16, 1, 2, 1, 0)
put("chair", 5, 16, 3, 1, 1, 0)


def apartment(lv):
    """Appartement d'un étage ; le mobilier change un peu d'un étage à l'autre."""
    # Chambre 2.
    put("bed_double", 3, 4, 0, 2, 2, lv)
    put("nightstand", 5, 4, 0, 1, 1, lv)
    if lv == 2:   # chambre d'enfant / bureau
        put("desk", 3, 7, 2, 2, 1, lv)
        put("office_chair", 4, 6, 0, 1, 1, lv)
    else:
        put("wardrobe", 3, 6, 3, 2, 1, lv)
    # Salle d'eau.
    put("shower", 3, 8, 3, 1, 1, lv)
    put("toilet", 3, 9, 3, 1, 1, lv)
    put("bathroom_sink", 5, 8, 0, 1, 1, lv)
    # Chambre 1.
    put("bed_double", 3, 10, 3, 2, 2, lv)
    put("nightstand", 3, 12, 3, 1, 1, lv)
    # Cuisine fermée.
    put("fridge", 11, 4, 1, 1, 1, lv)
    put("stove", 11, 5, 1, 1, 1, lv)
    put("kitchen_sink", 11, 6, 1, 1, 1, lv)
    put("kitchen_counter", 11, 7, 1, 1, 1, lv)
    # Séjour : télé contre la chambre, canapé, coin repas ; plantes.
    put("tv_stand", 3, 13, 0, 2, 1, lv)
    put("sofa", 3, 16, 2, 3, 1, lv)
    put("dining_table", 8, 15, 0, 2, 1, lv)
    put("chair", 8, 14, 0, 1, 1, lv)
    put("chair", 9, 14, 0, 1, 1, lv)
    put("chair", 8, 16, 2, 1, 1, lv)
    put("chair", 9, 16, 2, 1, 1, lv)
    if lv == 3:
        put("armchair", 6, 15, 3, 1, 1, lv)
    put("plant", 11, 13, 0, 1, 1, lv)


for lv in range(1, LEVELS):
    apartment(lv)

# ---------------------------------------------------------------- sols
for lv in range(LEVELS):
    plan.floor(3, 4, 12, 18, "floor_white_tiles", lv)
plan.floor(3, 7, 6, 11, "floor_oak", 0)
for lv in range(1, LEVELS):
    plan.floor(3, 4, 7, 8, "floor_oak", lv)
    plan.floor(3, 10, 6, 13, "floor_oak", lv)

# ---------------------------------------------------------------- extérieur
plan.solid(10, 4, 12, 18)    # local du rez-de-chaussée (grande ouverture sur la rue) : fermé
plan.write("immeuble")
