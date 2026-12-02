"""Plan de la Résidence Bel-Air (photo du joueur, 1er décembre 2026 : immeuble crème à balcons arrondis en fer forgé,
volets gris, hublots de part et d'autre de la porte d'entrée vitrée) : data/houses/bel_air.json.

Parcelle de 21 × 18 cases, la rue du côté +Z. Immeuble de 17 × 11 m (cases x 2 à 19, z 4 à 15), trois niveaux de 3 m.
Location seulement : six appartements, deux par niveau, de part et d'autre de la cage d'escalier commune (x 9 à 12 :
deux volées en zigzag, colonne 11 libre pour le palier).

Chaque appartement (7 × 11 m) : deux chambres au fond, salle d'eau, dégagement, cuisine fermée au milieu, séjour sur
la façade (balcon arrondi aux étages). Porte d'entrée sur le palier, au bord du séjour.
Logements : data/tuning/neighborhoods.xml (<Unit level=... cells=...>).

Lancer : python tools/houses/bel_air_plan.py
"""
from plan_tools import Plan

LEVELS = 3
W, D = 21, 18
plan = Plan(W, D, levels=LEVELS, level_height=3.0, house=(2, 19, 4, 15), model="assets/houses/bel_air")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put


def mx(x):
    """Ligne de mur (x) de l'appartement de droite, en miroir de celui de gauche."""
    return W - x


def mc(x, w=1):
    """Case (x) de l'appartement de droite, en miroir (largeur w)."""
    return W - x - w


def apartment(lv, right):
    lx = (lambda x: mx(x)) if right else (lambda x: x)
    cx = (lambda x, w=1: mc(x, w)) if right else (lambda x, w=1: x)
    line(lx(2), 8, lx(9), 8, lv)          # fond (chambres) | milieu
    line(lx(5), 4, lx(5), 8, lv)          # chambre 1 | chambre 2
    line(lx(4), 8, lx(4), 11, lv)         # salle d'eau | dégagement
    line(lx(6), 8, lx(6), 11, lv)         # dégagement | cuisine
    line(lx(2), 11, lx(4), 11, lv)        # salle d'eau | séjour
    line(lx(6), 11, lx(9), 11, lv)        # cuisine | séjour (le dégagement s'ouvre sur le séjour)
    opening(cx(4), 8, True, lv, "door")   # chambre 1
    opening(cx(5), 8, True, lv, "door")   # chambre 2
    opening(lx(4), 9, False, lv, "door")  # salle d'eau
    opening(lx(6), 9, False, lv, "door")  # cuisine
    opening(lx(9), 11, False, lv, "door")  # porte de l'appartement, sur le palier
    # Fenêtres : chambres au fond, salle d'eau sur le pignon, séjour sur la rue (porte-fenêtre du balcon aux étages).
    opening(cx(3), 4, True, lv, "window")
    opening(cx(7), 4, True, lv, "window")
    opening(lx(2), 9, False, lv, "window")
    opening(lx(2), 13, False, lv, "window")
    opening(cx(3), 15, True, lv, "window")
    opening(cx(5), 15, True, lv, "window")
    opening(cx(7), 15, True, lv, "door" if lv > 0 else "window")   # porte-fenêtre du balcon (passage libre devant)
    # Meubles (rotation 0 : dos vers -Z ; 1 : dos vers +X ; 2 : dos vers +Z ; 3 : dos vers -X).
    r = (lambda rot: {1: 3, 3: 1}.get(rot, rot)) if right else (lambda rot: rot)
    put("bed_double", cx(2, 2), 4, r(0), 2, 2, lv)        # chambre 1
    put("nightstand", cx(4), 4, r(0), 1, 1, lv)
    put("bed_single", cx(6), 4, r(0), 1, 2, lv)           # chambre 2
    put("wardrobe", cx(7, 2), 7, 2, 2, 1, lv)
    put("shower", cx(2), 8, r(3), 1, 1, lv)               # salle d'eau
    put("toilet", cx(3), 8, r(0), 1, 1, lv)
    put("bathroom_sink", cx(2), 10, r(3), 1, 1, lv)
    put("fridge", cx(8), 8, r(1), 1, 1, lv)               # cuisine fermée
    put("stove", cx(8), 9, r(1), 1, 1, lv)
    put("kitchen_sink", cx(8), 10, r(1), 1, 1, lv)
    put("kitchen_counter", cx(6), 8, r(0), 1, 1, lv)
    put("tv_stand", cx(2), 11, r(3), 2, 1, lv)            # séjour (2 × 1, posé de côté)
    put("sofa", cx(3, 3), 14, 2, 3, 1, lv)
    put("coffee_table", cx(4), 12, 0, 1, 1, lv)
    put("dining_table", cx(6, 2), 12, 0, 2, 1, lv)
    put("chair", cx(6), 13, 2, 1, 1, lv)
    put("chair", cx(7), 13, 2, 1, 1, lv)
    put("plant", cx(2), 14, 0, 1, 1, lv)                 # coin libre : passage vers le balcon par x = 8


for lv in range(LEVELS):
    room(2, 4, 19, 15, lv)
    line(9, 4, 9, 15, lv)     # appartement de gauche | cage d'escalier
    line(12, 4, 12, 15, lv)   # cage d'escalier | appartement de droite
    apartment(lv, False)
    apartment(lv, True)
    opening(10, 4, True, lv, "window")       # fenêtre de la cage, au fond
    plan.floor(2, 4, 19, 15, "floor_white_tiles", lv)
    plan.floor(2, 4, 9, 8, "floor_oak", lv)     # chambres
    plan.floor(12, 4, 19, 8, "floor_oak", lv)
    if lv > 0:
        plan.floor(3, 15, 8, 16, "floor_white_tiles", lv)     # balcons arrondis (dalle en avancée)
        plan.floor(13, 15, 18, 16, "floor_white_tiles", lv)
opening(10, 15, True, 0, "door")      # porte d'entrée vitrée de l'immeuble
opening(11, 15, True, 1, "window")    # cage d'escalier : fenêtres sur la rue aux étages
opening(11, 15, True, 2, "window")
# Escalier en zigzag : rez -> 1er dans la colonne x 9 (vers le fond), 1er -> 2e dans la colonne x 10 (vers la rue) ;
# la colonne x 11 reste libre (palier, portes des appartements en z 11).
plan.stair(9, 8, 0, level=0)     # marches (9, 8) à (9, 5) ; entrée (9, 9), arrivée au 1er (9, 4)
plan.stair(10, 5, 2, level=1)    # marches (10, 5) à (10, 8) ; entrée (10, 4), arrivée au 2e (10, 9)

problems = plan.orientation_problems()
for p in problems:
    print("à revoir :", p)
plan.write("bel_air")
