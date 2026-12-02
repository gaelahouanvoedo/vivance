"""Plan du duplex (maison n°2, photos du joueur) : deux logements mitoyens à louer, en miroir.
data/houses/duplex_gauche.json et data/houses/duplex_droite.json.

Chaque logement a sa parcelle de 8 × 20 cases (1 m), la rue du côté +Z ; le mur mitoyen est sur le bord commun des
deux parcelles (x = 8 pour celui de gauche). Maison de 7 × 11 m : cases x 1 à 8, z 4 à 15 ; devant, une cour fermée par
le portail (z 15 à 20) ; derrière, le jardin (z 0 à 4). Deux niveaux de 3,3 m.

Rez-de-chaussée : cuisine FERMÉE et entrée sur la façade (derrière la cour), WC, grand séjour (salon et repas) ouvert
sur le jardin par une baie vitrée, escalier le long du mur mitoyen (on y monte depuis le fond du séjour).
Étage : grande chambre sur la façade (les deux balcons), deuxième chambre, salle de bain, palier.

Lancer : python tools/houses/duplex_plan.py
"""
from plan_tools import Plan

X0, X1, Z0, Z1 = 1, 8, 4, 15
plan = Plan(8, 20, levels=2, level_height=3.3, house=(X0, X1, Z0, Z1), model="assets/houses/duplex_gauche")
line, room, opening, put = plan.line, plan.room, plan.opening, plan.put

# ---------------------------------------------------------------- rez-de-chaussée
room(X0, Z0, X1, Z1, 0)
line(1, 11, 8, 11, 0)       # devant (cuisine, entrée) | séjour
line(4, 11, 4, 15, 0)       # cuisine | entrée
line(1, 9, 3, 9, 0)         # WC (dans l'angle du séjour)
line(3, 9, 3, 11, 0)
opening(5, 15, True, 0, "door")     # porte d'entrée (depuis la cour)
opening(4, 13, False, 0, "door")    # entrée -> cuisine
opening(6, 11, True, 0, "door")     # entrée -> séjour
opening(2, 9, True, 0, "door")      # séjour -> WC
opening(3, 4, True, 0, "door")      # baie vitrée sur le jardin
for x in (2, 3):
    opening(x, 15, True, 0, "window")    # cuisine (façade)
opening(5, 4, True, 0, "window")         # séjour (arrière)
opening(1, 6, False, 0, "window")        # séjour (côté)
opening(1, 13, False, 0, "window")       # cuisine (côté)
plan.stair(7, 5, 2)          # marches (7, 5) à (7, 8), montée vers +Z ; entrée (7, 4), arrivée à l'étage en (7, 9)

# ---------------------------------------------------------------- étage
room(X0, Z0, X1, Z1, 1)
line(1, 11, 8, 11, 1)       # grande chambre (façade) | reste
line(5, 4, 5, 11, 1)        # chambre 2, salle de bain | palier
line(1, 8, 5, 8, 1)         # chambre 2 | salle de bain
opening(6, 11, True, 1, "door")     # grande chambre
opening(5, 9, False, 1, "door")     # chambre 2
opening(5, 6, False, 1, "door")     # salle de bain
for x in (2, 3, 5, 6):
    opening(x, 15, True, 1, "window")    # balcons de la façade
for x in (2, 3):
    opening(x, 4, True, 1, "window")     # salle de bain (arrière)
opening(1, 9, False, 1, "window")        # chambre 2 (côté)

# ---------------------------------------------------------------- meubles (rotation 0 : dos vers -Z)
# Cuisine fermée : plan de travail et évier sous la fenêtre de la façade ; frigo, cuisinière et plan de travail contre
# le mur du côté (l'angle reste libre : on atteint chaque meuble).
put("fridge", 1, 11, 3, 1, 1, 0)
put("kitchen_counter", 2, 14, 2, 1, 1, 0)
put("kitchen_sink", 3, 14, 2, 1, 1, 0)
put("stove", 1, 12, 3, 1, 1, 0)
put("kitchen_counter", 1, 13, 3, 1, 1, 0)
# Entrée : bibliothèque contre le mur mitoyen.
put("bookshelf", 7, 12, 1, 1, 1, 0)
# Séjour : télé contre le mur du côté, canapé face à elle, table basse ; table à manger et ses quatre chaises.
put("tv_stand", 1, 6, 3, 2, 1, 0)
put("coffee_table", 2, 6, 1, 2, 1, 0)
put("sofa", 4, 5, 1, 3, 1, 0)
put("dining_table", 4, 9, 0, 2, 1, 0)
put("chair", 4, 8, 0, 1, 1, 0)
put("chair", 5, 8, 0, 1, 1, 0)
put("chair", 4, 10, 2, 1, 1, 0)
put("chair", 5, 10, 2, 1, 1, 0)
put("plant", 1, 4, 0, 1, 1, 0)
put("floor_lamp", 1, 8, 0, 1, 1, 0)
# WC.
put("toilet", 1, 10, 3, 1, 1, 0)
put("bathroom_sink", 2, 10, 2, 1, 1, 0)
# Étage : grande chambre (lit double tête contre la façade, entre les balcons), armoire, bureau.
put("bed_double", 3, 13, 2, 2, 2, 1)
put("nightstand", 2, 14, 2, 1, 1, 1)
put("nightstand", 5, 14, 2, 1, 1, 1)
put("wardrobe", 1, 11, 3, 2, 1, 1)
put("desk", 6, 14, 2, 2, 1, 1)
# Chambre 2 : lit simple, table de nuit, commode.
put("bed_single", 1, 9, 3, 1, 2, 1)
put("nightstand", 1, 10, 3, 1, 1, 1)
put("dresser", 4, 8, 0, 1, 1, 1)
# Salle de bain.
put("shower", 1, 4, 0, 1, 1, 1)
put("bathtub", 2, 4, 0, 2, 1, 1)
put("toilet", 4, 4, 0, 1, 1, 1)
put("bathroom_sink", 1, 7, 3, 1, 1, 1)

# ---------------------------------------------------------------- sols
plan.floor(1, 11, 8, 15, "floor_white_tiles", 0)   # cuisine, entrée
plan.floor(1, 4, 8, 11, "floor_oak", 0)            # séjour
plan.floor(1, 9, 3, 11, "floor_white_tiles", 0)    # WC
plan.floor(1, 8, 8, 15, "floor_oak", 1)            # chambres, palier
plan.floor(5, 4, 8, 8, "floor_oak", 1)
plan.floor(1, 4, 5, 8, "floor_white_tiles", 1)     # salle de bain

# Clôture : on n'entre et ne sort que par les portails (cases du rang côté rue).
plan.gate(4, 7)   # portail du logement (en miroir pour celui de droite)
ok = plan.write("duplex_gauche")
ok = plan.mirrored(model="assets/houses/duplex_droite").write("duplex_droite") and ok
