"""Plan de la villa blanche R+1 (maison n°1, photo du joueur) pour le moteur : data/houses/villa_blanche.json.

Parcelle de 16 × 20 cases (1 m), la rue du côté +Z. Maison de 12 × 10 m : cases x 1 à 13, z 4 à 14 (façade sur
l'arête z = 14), deux niveaux de 3,3 m. Mêmes ouvertures que le modèle Blender (tools/blender/maisons/villa_blanche.py).

Rez-de-chaussée : salon (gauche, devant), entrée avec l'escalier, salle à manger (droite, devant), cuisine FERMÉE
(une vraie pièce, comme souvent en Afrique : pas de cuisine ouverte), WC invités, porte de service de la cuisine.
Étage : trois chambres, une salle de bain, palier autour de la trémie.

Lancer : python tools/houses/villa_blanche_plan.py  (écrit le fichier, imprime un résumé).
"""
from plan_tools import Plan

X0, X1, Z0, Z1 = 1, 13, 4, 14
plan = Plan(16, 20, levels=2, level_height=3.3, house=(X0, X1, Z0, Z1), model="assets/houses/villa_blanche")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put


# ---------------------------------------------------------------- rez-de-chaussée (niveau 0)
room(X0, Z0, X1, Z1, 0)
line(7, 9, 7, 14, 0)        # salon | entrée
line(10, 9, 10, 14, 0)      # entrée | salle à manger
line(1, 9, 13, 9, 0)        # devant | derrière
line(6, 4, 6, 9, 0)         # cuisine | WC
line(8, 4, 8, 9, 0)         # WC | salle à manger arrière
line(10, 4, 10, 9, 0)
opening(7, 14, True, 0, "door")     # porte d'entrée (sous le porche, comme sur la photo)
opening(7, 11, False, 0, "door")    # entrée -> salon
opening(10, 13, False, 0, "door")   # entrée -> salle à manger (devant le pied de l'escalier, pas sur son côté)
opening(5, 9, True, 0, "door")      # salon -> cuisine (à côté du meuble télé, jamais derrière)
opening(7, 9, True, 0, "door")      # entrée -> WC
opening(8, 9, True, 0, "door")      # entrée -> bureau (à côté du pied de l'escalier)
opening(11, 9, True, 0, "door")     # salle à manger -> coin lecture (derrière)
opening(1, 4, True, 0, "door")      # porte de service de la cuisine (jardin)
for x in (2, 3, 11, 12):
    opening(x, 14, True, 0, "window")    # salon, salle à manger (façade)
for x in (3, 4, 11):
    opening(x, 4, True, 0, "window")     # cuisine, salle à manger (arrière)
opening(1, 11, False, 0, "window")
opening(13, 11, False, 0, "window")
opening(13, 6, False, 0, "window")

# ---------------------------------------------------------------- étage (niveau 1)
room(X0, Z0, X1, Z1, 1)
line(6, 4, 6, 14, 1)        # chambre 1 / salle de bain | palier
line(1, 9, 6, 9, 1)         # chambre 1 | salle de bain
line(6, 8, 13, 8, 1)        # palier | chambre 3
line(11, 8, 11, 14, 1)      # palier (sous la fenêtre encadrée de la façade) | chambre 2
opening(6, 10, False, 1, "door")    # chambre 1
opening(6, 8, False, 1, "door")     # salle de bain
opening(7, 8, True, 1, "door")      # chambre 3
opening(11, 12, False, 1, "door")   # chambre 2 (le bureau est dans l'angle, devant la façade)
for x in (2, 3, 11, 12):
    opening(x, 14, True, 1, "window")
for x in (2, 7, 8, 11, 12):
    opening(x, 4, True, 1, "window")
opening(1, 11, False, 1, "window")
opening(13, 10, False, 1, "window")

# Escalier dans l'entrée, le long du mur droit : marches (9, 12) à (9, 9), montée vers -Z ; on y entre depuis la case
# (9, 13), on arrive à l'étage sur le palier en (9, 8).
plan.stair(9, 12, 0)

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Salon : canapé face à la télé, table basse, lampadaire, plante.
put("tv_stand", 2, 9, 0, 2, 1, 0)
put("sofa", 2, 13, 2, 3, 1, 0)
put("coffee_table", 2, 11, 0, 2, 1, 0)
put("floor_lamp", 5, 13, 0, 1, 1, 0)
put("plant", 6, 9, 0, 1, 1, 0)
put("armchair", 5, 11, 1, 1, 1, 0)   # tourné vers la table basse (-X)
# Salle à manger : table et chaises, buffet.
put("dining_table", 11, 11, 0, 2, 1, 0)
put("chair", 11, 10, 0, 1, 1, 0)   # au nord de la table, tournées vers elle (+Z)
put("chair", 12, 10, 0, 1, 1, 0)
put("chair", 11, 12, 2, 1, 1, 0)   # au sud, tournées vers -Z
put("chair", 12, 12, 2, 1, 1, 0)
# Cuisine fermée : plan de travail, évier, cuisinière, frigo le long du mur du fond.
put("fridge", 2, 4, 0, 1, 1, 0)
put("kitchen_counter", 3, 4, 0, 1, 1, 0)
put("kitchen_sink", 4, 4, 0, 1, 1, 0)
put("stove", 5, 4, 0, 1, 1, 0)
put("kitchen_counter", 1, 6, 3, 1, 1, 0)   # contre le mur de gauche (la cuisinière reste accessible)
# WC invités.
put("toilet", 6, 4, 0, 1, 1, 0)
put("bathroom_sink", 7, 4, 0, 1, 1, 0)
# Bureau (derrière l'entrée) : bureau et sa chaise, bibliothèque.
put("desk", 8, 4, 0, 2, 1, 0)
put("office_chair", 8, 5, 2, 1, 1, 0)
put("bookshelf", 9, 7, 1, 1, 1, 0)   # dos au mur droit du bureau
# Coin lecture (derrière la salle à manger) : fauteuil, bibliothèque, plante.
put("armchair", 11, 5, 0, 1, 1, 0)
put("bookshelf", 12, 4, 0, 1, 1, 0)
put("plant", 10, 4, 0, 1, 1, 0)
# Étage : chambre 1 (lit double), salle de bain, chambre 3 (lit double), chambre 2 (deux lits simples).
put("bed_double", 2, 9, 0, 2, 2, 1)
put("nightstand", 1, 9, 0, 1, 1, 1)
put("nightstand", 4, 9, 0, 1, 1, 1)
put("wardrobe", 2, 13, 2, 2, 1, 1)
put("shower", 1, 4, 0, 1, 1, 1)
put("bathtub", 2, 4, 0, 2, 1, 1)
put("toilet", 4, 4, 0, 1, 1, 1)
put("bathroom_sink", 5, 4, 0, 1, 1, 1)
put("bed_double", 10, 4, 0, 2, 2, 1)
put("nightstand", 9, 4, 0, 1, 1, 1)
put("nightstand", 12, 4, 0, 1, 1, 1)
put("dresser", 6, 4, 0, 1, 1, 1)
put("wardrobe", 7, 4, 0, 2, 1, 1)
put("bed_single", 11, 8, 0, 1, 2, 1)
put("bed_single", 12, 8, 0, 1, 2, 1)
put("desk", 11, 13, 2, 2, 1, 1)

# Sols : carrelage en bas (cuisine, WC, entrée), parquet au salon, à l'étage ; carreaux à la salle de bain.
plan.floor(1, 9, 7, 14, "floor_oak", 0)
plan.floor(7, 9, 10, 14, "floor_white_tiles", 0)
plan.floor(10, 9, 13, 14, "floor_oak", 0)
plan.floor(1, 4, 13, 9, "floor_white_tiles", 0)
plan.floor(1, 9, 6, 14, "floor_oak", 1)
plan.floor(1, 4, 6, 9, "floor_white_tiles", 1)
plan.floor(6, 4, 13, 14, "floor_oak", 1)

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(6, 9)   # portail noir (grand vantail et porte piétonne)
plan.write("villa_blanche")
