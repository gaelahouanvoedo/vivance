"""Plan de la cour commune (maison n°4, dossier de photos du joueur) : data/houses/cour_mosaique.json.
Parcelle de la Cour Abricot (16 × 20 cases, la rue du côté +Z). Concession de plain-pied : deux ailes allongées face à
face (cases x 1 à 5 et 11 à 15, z 2 à 18), séparées par la cour carrelée de mosaïque (x 5 à 11) ; le portail est au
centre, sur la rue ; le mur du fond ferme la cour.

Quatre locataires, deux de chaque côté : chaque aile est coupée en deux logements (au fond : z 2 à 10 ; côté rue :
z 10 à 18). Chaque logement est un mini-studio d'environ 32 m² avec UNE porte d'entrée sur la cour, sa salle d'eau
(douche, WC, lavabo), sa kitchenette, un coin repas et un coin nuit ; les quatre sont aménagés différemment.
Logements (data/tuning/neighborhoods.xml <Unit>) : A1 (gauche, fond), A2 (gauche, rue), B1 (droite, fond),
B2 (droite, rue). Seule la cour est commune.

Les meubles sont décrits dans le repère de l'aile gauche (colonnes 1 à 4, la cour du côté de x = 5) ; R() les pose
dans l'aile droite, en miroir. Rotation 0 : dos vers -Z ; 1 : dos vers +X ; 2 : dos vers +Z ; 3 : dos vers -X.

Lancer : python tools/houses/cour_mosaique_plan.py
"""
from plan_tools import Plan

W = 16
plan = Plan(W, 20, levels=1, level_height=3.0, house=(1, 15, 2, 18), model="assets/houses/cour_mosaique")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- murs : deux ailes, deux logements par aile
for left in (True, False):
    X = (lambda x: x) if left else (lambda x: W - x)   # murs : miroir autour de la cour
    x_out, x_in = X(1), X(5)
    lo, hi = min(x_out, x_in), max(x_out, x_in)
    room(lo, 2, hi, 18, 0)
    line(lo, 10, hi, 10, 0)                                   # mur entre les deux logements de l'aile
    # Logement du fond : salle d'eau dans l'angle (colonnes 1-2, z 2 à 5), porte sur le séjour.
    line(X(3), 2, X(3), 5, 0)
    line(min(x_out, X(3)), 5, max(x_out, X(3)), 5, 0)
    opening(X(3), 4, False, 0, "door")
    # Logement côté rue : salle d'eau dans l'angle de la rue (colonnes 1-2, z 15 à 18).
    line(X(3), 15, X(3), 18, 0)
    line(min(x_out, X(3)), 15, max(x_out, X(3)), 15, 0)
    opening(X(3), 15, False, 0, "door")
    # Une seule porte d'entrée par logement, sur la cour ; fenêtres sur la cour et sur le passage extérieur.
    opening(x_in, 6, False, 0, "door")
    opening(x_in, 12, False, 0, "door")
    for z in (8, 14):
        opening(x_in, z, False, 0, "window")
    for z in (3, 7, 12, 16):
        opening(x_out, z, False, 0, "window")

R_ROT = {0: 0, 1: 3, 2: 2, 3: 1}


def L(id_, x, z, rot, w, d):
    put(id_, x, z, rot, w, d, 0)


def R(id_, x, z, rot, w, d):
    span = w if rot % 2 == 0 else d
    put(id_, W - x - span, z, R_ROT[rot], w, d, 0)


def bathroom(side, rows):
    """Salle d'eau : douche, WC et lavabo contre le mur extérieur (colonne 1), passage en colonne 2."""
    for item, z in zip(("shower", "toilet", "bathroom_sink"), rows):
        side(item, 1, z, 3, 1, 1)


# ---------------------------------------------------------------- A1 (gauche, fond) : couple, table de quatre côtés
bathroom(L, (2, 3, 4))
for item, z in (("stove", 2), ("fridge", 3), ("kitchen_counter", 4), ("kitchen_sink", 5)):
    L(item, 4, z, 1, 1, 1)                     # kitchenette le long du mur de la cour
L("dining_table", 1, 5, 0, 2, 1)
L("chair", 1, 6, 2, 1, 1)
L("chair", 2, 6, 2, 1, 1)
L("bed_double", 1, 8, 3, 2, 2)
L("wardrobe", 4, 8, 1, 2, 1)

# ---------------------------------------------------------------- A2 (gauche, rue) : couple, coin télé
bathroom(L, (17, 16, 15))
for item, x in (("fridge", 1), ("stove", 2), ("kitchen_sink", 3), ("kitchen_counter", 4)):
    L(item, x, 10, 0, 1, 1)                    # kitchenette contre le mur du logement voisin
L("dining_table", 1, 13, 0, 2, 1)
L("chair", 1, 12, 0, 1, 1)
L("chair", 2, 12, 0, 1, 1)
L("tv_stand", 4, 13, 1, 2, 1)
L("armchair", 2, 14, 3, 1, 1)
L("bed_double", 3, 16, 2, 2, 2)

# ---------------------------------------------------------------- B1 (droite, fond) : étudiant, bureau et lit simple
bathroom(R, (2, 3, 4))
for item, z in (("fridge", 2), ("stove", 3), ("kitchen_sink", 4), ("kitchen_counter", 5)):
    R(item, 4, z, 1, 1, 1)
R("desk", 1, 5, 0, 2, 1)
R("office_chair", 1, 6, 2, 1, 1)
R("bookshelf", 1, 7, 3, 1, 1)
R("bed_single", 1, 8, 3, 1, 2)
R("dining_table", 4, 8, 1, 2, 1)
R("chair", 3, 9, 3, 1, 1)

# ---------------------------------------------------------------- B2 (droite, rue) : canapé, télé et lit double
bathroom(R, (17, 16, 15))
for item, x in (("kitchen_counter", 1), ("kitchen_sink", 2), ("stove", 3), ("fridge", 4)):
    R(item, x, 10, 0, 1, 1)
R("sofa", 1, 12, 3, 3, 1)
R("dining_table", 2, 12, 1, 2, 1)
R("tv_stand", 4, 13, 1, 2, 1)
R("bed_double", 3, 16, 2, 2, 2)

# ---------------------------------------------------------------- sols (différents d'un logement à l'autre)
for x0, x1 in ((1, 3), (13, 15)):
    plan.floor(x0, 2, x1, 5, "floor_white_tiles", 0)     # salles d'eau
    plan.floor(x0, 15, x1, 18, "floor_white_tiles", 0)
plan.floor(3, 2, 5, 5, "floor_oak", 0)                   # A1 : chêne
plan.floor(1, 5, 5, 10, "floor_oak", 0)
plan.floor(1, 10, 5, 15, "floor_walnut", 0)              # A2 : noyer
plan.floor(3, 15, 5, 18, "floor_walnut", 0)
plan.floor(11, 2, 13, 5, "floor_lavender_tiles", 0)      # B1 : carreaux lavande
plan.floor(11, 5, 15, 10, "floor_lavender_tiles", 0)
plan.floor(11, 10, 15, 15, "floor_oak", 0)               # B2 : chêne, tapis rose côté nuit
plan.floor(11, 15, 13, 18, "floor_carpet_rose", 0)

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(6, 10)  # portail central
plan.write("cour_mosaique")
