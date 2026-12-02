"""Gamme de cuisine de Vivance : plans de travail (counter_*) et éviers (sink_kitchen_*), par style, en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Chaque style existe en meuble de plan de travail (on y prépare les
repas : prepare_food) et en meuble d'évier (on s'y lave les mains : wash_hands) : posés côte à côte avec un frigo et une
cuisinière de la gamme, ils forment une ligne continue (une case de large, plan à 0,90 m, 60 cm de profondeur, dos
contre le mur à y = 0,495). Le bec du robinet sort en (0 ; 0,14 ; 1,08) : là où le jeu fait couler l'eau.
Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import lits

BACK = 0.495
W, D, TOP = 0.98, 0.6, 0.9
TAP = (0.0, 0.14, 1.08)

MATERIALS = {
    "MEUBLE_peint_vert_anglais": ((0.2, 0.3, 0.24), None, 1.0),
    "MEUBLE_peint_bleu_canard": ((0.12, 0.3, 0.34), None, 1.0),
    "MEUBLE_ceramique_quartz_blanc": ((0.93, 0.92, 0.9), None, 1.0),
    "MEUBLE_ceramique_quartz_noir": ((0.1, 0.1, 0.11), None, 1.0),
    "MEUBLE_ceramique_granit_noir": ((0.12, 0.12, 0.13), None, 1.0),
}

FINISHES = {
    "vert_anglais": ("Vert anglais", "British racing green"), "bleu_canard": ("Bleu canard", "Teal blue"),
    "blanc_quartz": ("Blanc et quartz", "White and quartz"), "noir_quartz": ("Noir et quartz", "Black and quartz"),
    "chene_quartz": ("Chêne et quartz noir", "Oak and black quartz"), "creme_chene": ("Crème et chêne", "Cream and oak"),
    "sauge_chene": ("Sauge et chêne", "Sage and oak"), "noir_inox": ("Noir et inox", "Black and stainless"),
    "anthracite_inox": ("Anthracite et inox", "Anthracite and stainless"), "chene_inox": ("Chêne et inox", "Oak and stainless"),
    "noyer_marbre": ("Noyer et marbre", "Walnut and marble"), "noir_marbre": ("Noir et marbre", "Black and marble"),
    "chene_marbre_vert": ("Chêne et marbre vert", "Oak and green marble"), "beton_noir": ("Béton et noir", "Concrete and black"),
    "beton_chene": ("Béton et chêne", "Concrete and oak"), "beton_blanc": ("Béton et blanc", "Concrete and white"),
}


# ----------------------------------------------------------------------------------------------- briques
def body(p, M, plinth=0.1, legs=False):
    """Caisson, plinthe en retrait (ou pieds) ; renvoie le devant (y)."""
    y0 = BACK - D
    if legs:
        for sx in (-1, 1):
            for y in (y0 + 0.06, BACK - 0.06):
                p.cylinder(sx * (W / 2 - 0.05), y, 0.0, plinth, 0.02, 0.024, M["poignee"], 12)
    else:
        p.box(-W / 2 + 0.005, y0 + 0.06, 0.0, W / 2 - 0.005, BACK, plinth, M["plinthe"], 0.004)
    p.box(-W / 2, y0 + 0.022, plinth, W / 2, BACK, TOP - 0.04, M["caisson"], 0.006)
    return y0


def front(p, M, x0, x1, z0, z1, y0, kind, handle, horizontal=True):
    """Façade (porte ou tiroir) : plate, à cadre (shaker), à panneau mouluré, rainurée, cannée ; poignée."""
    f = M["facade"]
    y = y0 + 0.022
    p.box(x0 + 0.003, y - 0.02, z0 + 0.003, x1 - 0.003, y, z1 - 0.003, f, 0.004)
    if kind == "cadre":
        p.box(x0 + 0.06, y - 0.024, z0 + 0.06, x1 - 0.06, y - 0.019, z1 - 0.06, f, 0.002)
        for a, b, c, d in ((x0 + 0.003, x0 + 0.06, z0 + 0.003, z1 - 0.003), (x1 - 0.06, x1 - 0.003, z0 + 0.003, z1 - 0.003),
                           (x0 + 0.06, x1 - 0.06, z0 + 0.003, z0 + 0.06), (x0 + 0.06, x1 - 0.06, z1 - 0.06, z1 - 0.003)):
            if d - c > 0.01 and b - a > 0.01:
                p.box(a, y - 0.026, c, b, y - 0.02, d, f, 0.003)
    elif kind == "moulure":
        p.box(x0 + 0.05, y - 0.028, z0 + 0.05, x1 - 0.05, y - 0.02, z1 - 0.05, f, 0.012)
    elif kind == "rainure":
        n = max(3, int((x1 - x0) / 0.04))
        for k in range(1, n):
            x = x0 + k * (x1 - x0) / n
            p.box(x - 0.002, y - 0.021, z0 + 0.01, x + 0.002, y - 0.018, z1 - 0.01, "CITY_dark", 0.0)
    elif kind == "canne":
        p.box(x0 + 0.04, y - 0.023, z0 + 0.04, x1 - 0.04, y - 0.019, z1 - 0.04, "MEUBLE_tissu_cannage", 0.002)
    xc, zc = (x0 + x1) / 2, (z0 + z1) / 2
    yf = y - (0.026 if kind == "cadre" else 0.02)
    if handle == "barre":
        if horizontal:
            p.handle(xc, yf, z1 - 0.05, min(0.32, (x1 - x0) * 0.5), False, M["poignee"])
        else:
            p.handle(x1 - 0.05, yf, z1 - 0.12, 0.18, True, M["poignee"])
    elif handle == "bouton":
        hx = xc if horizontal else x1 - 0.05
        hz = zc if horizontal else z1 - 0.1
        p.bar((hx, yf, hz), (hx, yf - 0.02, hz), 0.01, M["poignee"], 12)
        p.sphere(hx, yf - 0.025, hz, 0.016, M["poignee"], 0.8, 12)
    elif handle == "coquille":
        p.box(xc - 0.05, yf - 0.012, z1 - 0.06, xc + 0.05, yf, z1 - 0.035, M["poignee"], 0.01)
    elif handle == "gorge":
        p.box(x0 + 0.003, y - 0.021, z1 - 0.03, x1 - 0.003, y - 0.012, z1 - 0.003, "CITY_dark", 0.002)
    elif handle == "cuir":
        p.box(xc - 0.06, yf - 0.004, z1 - 0.06, xc + 0.06, yf, z1 - 0.04, M["poignee"], 0.004)
        p.box(xc - 0.05, yf - 0.03, z1 - 0.07, xc + 0.05, yf - 0.004, z1 - 0.055, M["poignee"], 0.004)


def worktop(p, M, y0, hole=None, thick=0.04):
    """Plan de travail débordant ; hole = (x0, x1, ya, yb) : découpe de l'évier."""
    t0, mat = TOP - thick, M["plan"]
    if not hole:
        p.box(-W / 2 - 0.003, y0 - 0.02, t0, W / 2 + 0.003, BACK, TOP, mat, 0.005)
        return
    x0, x1, ya, yb = hole
    p.box(-W / 2 - 0.003, y0 - 0.02, t0, W / 2 + 0.003, ya, TOP, mat, 0.005)
    p.box(-W / 2 - 0.003, yb, t0, W / 2 + 0.003, BACK, TOP, mat, 0.005)
    p.box(-W / 2 - 0.003, ya, t0, x0, yb, TOP, mat, 0.003)
    p.box(x1, ya, t0, W / 2 + 0.003, yb, TOP, mat, 0.003)


def basin(p, M, x0, x1, ya, yb, depth=0.2, mat=None, flange=True):
    mat = mat or M["cuve"]
    z0 = TOP - depth
    p.box(x0, ya, z0, x1, yb, z0 + 0.012, mat, 0.004)
    for a, b, c, d in ((x0, x1, ya, ya + 0.012), (x0, x1, yb - 0.012, yb), (x0, x0 + 0.012, ya, yb), (x1 - 0.012, x1, ya, yb)):
        p.box(a, c, z0, b, d, TOP, mat, 0.003)
    if flange:
        p.box(x0 - 0.015, ya - 0.015, TOP, x1 + 0.015, ya, TOP + 0.003, mat, 0.002)
        p.box(x0 - 0.015, yb, TOP, x1 + 0.015, yb + 0.015, TOP + 0.003, mat, 0.002)
        p.box(x0 - 0.015, ya, TOP, x0, yb, TOP + 0.003, mat, 0.002)
        p.box(x1, ya, TOP, x1 + 0.015, yb, TOP + 0.003, mat, 0.002)
    p.cylinder((x0 + x1) / 2, (ya + yb) / 2, z0 + 0.012, z0 + 0.015, 0.035, 0.035, "MEUBLE_metal_inox", 16)


def faucet(p, M, kind="col"):
    """Robinet : la sortie du bec est en TAP (eau du jeu)."""
    x, y, z = TAP
    r = M["robinet"]
    base_y = BACK - 0.06
    if kind == "col":       # col de cygne
        p.cylinder(x, base_y, TOP, TOP + 0.03, 0.028, 0.026, r, 20)
        p.cylinder(x, base_y, TOP + 0.03, z + 0.16, 0.014, 0.014, r, 16)
        n = 8
        import math
        for k in range(n):
            a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
            ym = (base_y + y) / 2
            rad = (base_y - y) / 2
            p.bar((x, ym + rad * math.cos(a0), z + 0.16 + 0.06 * math.sin(a0)), (x, ym + rad * math.cos(a1), z + 0.16 + 0.06 * math.sin(a1)),
                  0.014, r, 12)
        p.cylinder(x, y, z, z + 0.16, 0.014, 0.014, r, 16)
        p.box(x + 0.03, base_y - 0.008, TOP + 0.08, x + 0.1, base_y + 0.008, TOP + 0.095, r, 0.004)
    elif kind == "pro":      # douchette professionnelle à ressort
        p.cylinder(x, base_y, TOP, z + 0.28, 0.016, 0.016, r, 16)
        p.cylinder(x, base_y, TOP + 0.1, z + 0.22, 0.03, 0.03, "CITY_dark", 16)
        p.bar((x, base_y, z + 0.28), (x, y, z + 0.1), 0.012, r, 12)
        p.cylinder(x, y, z, z + 0.1, 0.02, 0.018, r, 16)
    else:                    # croisillons et bec droit (style ancien)
        p.cylinder(x, base_y, TOP, TOP + 0.03, 0.03, 0.03, r, 20)
        p.cylinder(x, base_y, TOP + 0.03, z + 0.1, 0.016, 0.016, r, 16)
        p.bar((x, base_y, z + 0.1), (x, y, z + 0.05), 0.014, r, 12)
        p.cylinder(x, y, z, z + 0.05, 0.014, 0.014, r, 16)
        for sx in (-1, 1):
            p.cylinder(sx * 0.09, base_y, TOP, TOP + 0.08, 0.016, 0.016, r, 12)
            for d in ((0.03, 0), (0, 0.03)):
                p.bar((sx * 0.09 - d[0], base_y - d[1], TOP + 0.085), (sx * 0.09 + d[0], base_y + d[1], TOP + 0.085), 0.006, r, 8)


def counter_items(p, M, kind):
    """Quelques objets sur le plan : planche à découper, bocaux, corbeille de fruits."""
    import math
    if kind % 3 == 0:
        p.box(-0.25, -0.02, TOP, 0.1, 0.2, TOP + 0.02, "MEUBLE_bois_chene", 0.006)
    elif kind % 3 == 1:
        for k in range(3):
            p.cylinder(-0.3 + k * 0.1, BACK - 0.1, TOP, TOP + 0.14 + 0.03 * k, 0.04, 0.04, "VEHICULE_vitre_douche", 16)
            p.cylinder(-0.3 + k * 0.1, BACK - 0.1, TOP + 0.14 + 0.03 * k, TOP + 0.16 + 0.03 * k, 0.042, 0.042, "MEUBLE_bois_chene", 16)
    else:
        p.cylinder(0.2, 0.15, TOP, TOP + 0.06, 0.06, 0.13, "MEUBLE_tissu_osier_naturel", 24)
        for k in range(4):
            a = 2 * math.pi * k / 4
            p.sphere(0.2 + 0.05 * math.cos(a), 0.15 + 0.05 * math.sin(a), TOP + 0.07, 0.04,
                     ("MEUBLE_peint_rouge", "MEUBLE_peint_orange", "MEUBLE_peint_jaune", "MEUBLE_peint_vert")[k], 1.0, 12)


# ----------------------------------------------------------------------------------------------- les styles
# style -> réglages : façade, poignée, pieds, épaisseur du plan, cuve (inox, ceramique, timbre, sous_plan, granit),
# robinet (col, pro, ancien)
STYLES = {
    "basique": dict(kind="plat", handle="barre", legs=False, thick=0.03, cuve="inox", robinet="col"),
    "scandinave": dict(kind="plat", handle="cuir", legs=True, thick=0.04, cuve="inox", robinet="col"),
    "campagne": dict(kind="moulure", handle="bouton", legs=False, thick=0.05, cuve="timbre", robinet="ancien"),
    "shaker": dict(kind="cadre", handle="coquille", legs=False, thick=0.04, cuve="timbre", robinet="ancien"),
    "industrielle": dict(kind="plat", handle="barre", legs=True, thick=0.03, cuve="inox", robinet="pro", inox_top=True),
    "laque": dict(kind="plat", handle="gorge", legs=False, thick=0.02, cuve="granit", robinet="col"),
    "rainuree": dict(kind="rainure", handle="gorge", legs=False, thick=0.03, cuve="sous_plan", robinet="col"),
    "cannee": dict(kind="canne", handle="bouton", legs=True, thick=0.04, cuve="ceramique", robinet="col"),
    "beton": dict(kind="plat", handle="barre", legs=False, thick=0.06, cuve="beton", robinet="pro"),
    "luxe": dict(kind="cadre", handle="barre", legs=False, thick=0.05, cuve="sous_plan", robinet="col"),
}


def build_counter(style, k):
    s = STYLES[style]

    def fn(p, M):
        # Meuble bas creux : tiroir en haut ; dessous, un placard (étagère, casseroles, bocaux) fermé par une porte
        # à part qui s'ouvre quand on prépare un repas (on sort les ingrédients : catalogue open_minutes).
        plinth = 0.12 if s["legs"] else 0.1
        y0 = BACK - D
        if s["legs"]:
            for sx in (-1, 1):
                for y in (y0 + 0.06, BACK - 0.06):
                    p.cylinder(sx * (W / 2 - 0.05), y, 0.0, plinth, 0.02, 0.024, M["poignee"], 12)
        else:
            p.box(-W / 2 + 0.005, y0 + 0.06, 0.0, W / 2 - 0.005, BACK, plinth, M["plinthe"], 0.004)
        z1 = TOP - 0.045
        mid = z1 - 0.205
        c, t, inner = M["caisson"], 0.018, "MEUBLE_peint_interieur_frigo"
        p.box(-W / 2, y0 + 0.022, plinth, -W / 2 + t, BACK, TOP - 0.04, c, 0.004)          # côtés
        p.box(W / 2 - t, y0 + 0.022, plinth, W / 2, BACK, TOP - 0.04, c, 0.004)
        p.box(-W / 2 + t, BACK - 0.012, plinth, W / 2 - t, BACK, mid, c, 0.002)              # fond
        p.box(-W / 2 + t, y0 + 0.022, plinth, W / 2 - t, BACK, plinth + t, inner, 0.002)     # dessous
        p.box(-W / 2 + t, y0 + 0.022, mid - t, W / 2 - t, BACK, TOP - 0.04, c, 0.004)         # bloc du tiroir
        shelf = (plinth + mid) / 2
        p.box(-W / 2 + t, y0 + 0.04, shelf, W / 2 - t, BACK - 0.012, shelf + 0.016, inner, 0.002)
        for i, x in enumerate((-0.28, 0.0, 0.26)):   # casseroles en bas, bocaux sur l'étagère
            p.cylinder(x, BACK - 0.25, plinth + t, plinth + t + 0.13, 0.11 - 0.015 * i, 0.11 - 0.015 * i, "MEUBLE_metal_inox", 24)
            p.cylinder(x, BACK - 0.22, shelf + 0.016, shelf + 0.13 + 0.03 * i, 0.045, 0.045, "VEHICULE_vitre_douche", 16)
            p.cylinder(x, BACK - 0.22, shelf + 0.13 + 0.03 * i, shelf + 0.15 + 0.03 * i, 0.047, 0.047, "MEUBLE_bois_chene", 16)
        front(p, M, -W / 2, W / 2, z1 - 0.2, z1, y0, s["kind"], s["handle"])
        door = type(p)(p.name + "_door")
        front(door, M, -W / 2, W / 2, plinth + 0.005, mid, y0, s["kind"], s["handle"])
        worktop(p, M, y0, None, s["thick"])
        counter_items(p, M, k)
        return {"parts": [("door", door, (-W / 2, y0, 0.0), -100.0)]}
    return fn


def build_sink(style):
    s = STYLES[style]

    def fn(p, M):
        plinth = 0.12 if s["legs"] else 0.1
        y0 = body(p, M, plinth, s["legs"])
        z1 = TOP - 0.045
        cuve = s["cuve"]
        if cuve == "timbre":   # timbre d'office : grande cuve en céramique qui avance en façade
            for x0, x1 in ((-W / 2, -0.004), (0.004, W / 2)):
                front(p, M, x0, x1, plinth + 0.005, TOP - 0.27, y0, s["kind"], s["handle"], horizontal=False)
            ya, yb = y0 - 0.03, BACK - 0.12
            worktop(p, M, y0, (-0.36, 0.36, ya, yb), s["thick"])
            p.box(-0.36, ya, TOP - 0.26, 0.36, yb, TOP - 0.24, M["cuve"], 0.01)
            p.box(-0.36, ya, TOP - 0.26, 0.36, ya + 0.04, TOP + 0.005, M["cuve"], 0.012)   # tablier de la cuve
            basin(p, M, -0.34, 0.34, ya + 0.04, yb, 0.22, flange=False)
        else:
            for x0, x1 in ((-W / 2, -0.004), (0.004, W / 2)):
                front(p, M, x0, x1, plinth + 0.005, z1, y0, s["kind"], s["handle"], horizontal=False)
            ya, yb = y0 + 0.07, BACK - 0.12
            worktop(p, M, y0, (-0.33, 0.33, ya, yb), s["thick"])
            mats = {"inox": "MEUBLE_metal_inox", "granit": "MEUBLE_ceramique_granit_noir", "ceramique": "MEUBLE_ceramique_blanc",
                    "sous_plan": M["cuve"], "beton": M["plan"]}
            basin(p, M, -0.33, 0.33, ya, yb, 0.2, mats.get(cuve, M["cuve"]), flange=cuve in ("inox", "granit", "ceramique"))
        faucet(p, M, s["robinet"])
    return fn


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
NOIR, CHROME, LAITON, INOX = "MEUBLE_metal_noir", "MEUBLE_metal_chrome", "MEUBLE_metal_laiton", "MEUBLE_metal_inox"
MARBLE = "MEUBLE_ceramique_marbre"


def K(vid, swatch, facade, plan, caisson=P + "blanc", poignee=INOX, robinet=INOX, plinthe="CITY_dark", cuve="MEUBLE_ceramique_blanc"):
    return V(vid, swatch, facade=facade, plan=plan, caisson=caisson, poignee=poignee, robinet=robinet, plinthe=plinthe, cuve=cuve)


# style -> (nom, nom anglais, prix plan, prix évier, coloris)
RANGE = {
    "basique": ("Cuisine simple", "Simple kitchen", 20000, 30000, [
        K("blanc", "#F1EFEA", P + "blanc", "MEUBLE_peint_stratifie_blanc"), K("gris_perle", "#C2C2C0", P + "gris_perle", B + "chene"),
        K("chene", "#C69C6D", B + "chene", "MEUBLE_peint_stratifie_blanc")]),
    "scandinave": ("Cuisine scandinave", "Scandinavian kitchen", 40000, 55000, [
        K("blanc_chene", "#F1EFEA", P + "blanc", B + "chene", poignee="MEUBLE_tissu_cuir_cognac", robinet=NOIR),
        K("sauge_chene", "#9DB29D", P + "sauge", B + "chene", poignee="MEUBLE_tissu_cuir_cognac", robinet=NOIR),
        K("chene", "#C69C6D", B + "chene", B + "chene", poignee="MEUBLE_tissu_cuir_noir", robinet=NOIR)]),
    "industrielle": ("Cuisine industrielle", "Industrial kitchen", 60000, 80000, [
        K("noir_inox", "#1C1C1D", P + "noir_mat", "MEUBLE_metal_inox_brosse", caisson=P + "noir_mat", poignee=INOX, robinet=INOX, plinthe=NOIR),
        K("anthracite_inox", "#333537", P + "anthracite", "MEUBLE_metal_inox_brosse", caisson=P + "anthracite", plinthe=NOIR),
        K("chene_inox", "#C69C6D", B + "chene", "MEUBLE_metal_inox_brosse", caisson=P + "noir_mat", plinthe=NOIR)]),
    "laque": ("Cuisine laquée sans poignée", "Handleless lacquered kitchen", 75000, 100000, [
        K("blanc_quartz", "#F1EFEA", P + "blanc", "MEUBLE_ceramique_quartz_blanc", robinet=INOX),
        K("noir_quartz", "#1C1C1D", P + "noir_mat", "MEUBLE_ceramique_quartz_noir", caisson=P + "noir_mat", robinet=NOIR),
        K("chene_quartz", "#C69C6D", B + "chene", "MEUBLE_ceramique_quartz_noir", robinet=NOIR)]),
    "cannee": ("Cuisine cannée", "Cane kitchen", 85000, 110000, [
        K("chene", "#C69C6D", B + "chene", B + "chene", poignee=LAITON, robinet=LAITON),
        K("creme_chene", "#EDE8DC", P + "creme", B + "chene", poignee=LAITON, robinet=LAITON),
        K("noir_mat", "#1C1C1D", P + "noir_mat", B + "chene", caisson=P + "noir_mat", poignee=LAITON, robinet=LAITON)]),
    "campagne": ("Cuisine de campagne", "Country kitchen", 90000, 130000, [
        K("creme_chene", "#EDE8DC", P + "creme", B + "chene", poignee=LAITON, robinet=LAITON),
        K("sauge_chene", "#9DB29D", P + "sauge", B + "chene", poignee=LAITON, robinet=LAITON),
        K("bleu_canard", "#1F4D57", P + "bleu_canard", B + "chene", caisson=P + "bleu_canard", poignee=LAITON, robinet=LAITON)]),
    "rainuree": ("Cuisine rainurée", "Reeded kitchen", 100000, 140000, [
        K("noyer_marbre", "#5B4232", B + "noyer_fume", MARBLE, robinet=LAITON, cuve="MEUBLE_ceramique_blanc"),
        K("noir_marbre", "#1C1C1D", P + "noir_mat", MARBLE, caisson=P + "noir_mat", robinet=NOIR),
        K("chene_marbre_vert", "#C69C6D", B + "chene", "MEUBLE_ceramique_marbre_vert", robinet=LAITON)]),
    "beton": ("Cuisine béton", "Concrete kitchen", 110000, 150000, [
        K("beton_noir", "#1C1C1D", P + "noir_mat", "MEUBLE_ceramique_beton", caisson=P + "noir_mat", poignee=NOIR, robinet=NOIR),
        K("beton_chene", "#C69C6D", B + "chene", "MEUBLE_ceramique_beton", poignee=NOIR, robinet=NOIR),
        K("beton_blanc", "#F1EFEA", P + "blanc", "MEUBLE_ceramique_beton", poignee=NOIR, robinet=INOX)]),
    "shaker": ("Cuisine anglaise", "Shaker kitchen", 130000, 180000, [
        K("vert_anglais", "#33493D", P + "vert_anglais", MARBLE, caisson=P + "vert_anglais", poignee=LAITON, robinet=LAITON),
        K("bleu_nuit", "#24324F", P + "bleu_nuit", MARBLE, caisson=P + "bleu_nuit", poignee=LAITON, robinet=LAITON),
        K("creme_chene", "#EDE8DC", P + "creme", B + "chene", poignee="MEUBLE_metal_chrome", robinet=CHROME)]),
    "luxe": ("Cuisine noyer et marbre", "Walnut and marble kitchen", 160000, 220000, [
        K("noyer_marbre", "#5B4232", B + "noyer_fume", MARBLE, poignee=LAITON, robinet=LAITON),
        K("noir_marbre", "#1C1C1D", P + "noir_mat", "MEUBLE_ceramique_marbre_gris", caisson=P + "noir_mat", poignee=LAITON, robinet=LAITON),
        K("chene_marbre_vert", "#C69C6D", B + "chene", "MEUBLE_ceramique_marbre_vert", poignee=LAITON, robinet=LAITON)]),
}


def resolve(roles):
    m = {"facade": P + "blanc", "plan": MARBLE, "caisson": P + "blanc", "poignee": INOX, "robinet": INOX, "plinthe": "CITY_dark",
         "cuve": "MEUBLE_ceramique_blanc"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for k, (style, (name, en, p_counter, p_sink, variants)) in enumerate(RANGE.items()):
        out["counter_" + style] = {
            "name": "Plan de travail — " + name.lower().replace("cuisine ", ""), "description": name + " : meuble bas à tiroir et porte, plan de travail.",
            "price": p_counter, "w": 1, "d": 1, "category": "kitchen",
            "attrs": [("stand", "0.24"), ("actions", "prepare_food"), ("open_minutes", "3")],
            "color": "#A9DCC4", "variants": variants, "build": build_counter(style, k), "resolve": resolve,
            "en": ("Worktop — " + en.lower().replace(" kitchen", ""), en + ": base unit with drawer and door, worktop."),
            "style": style, "size": "counter"}
        out["sink_kitchen_" + style] = {
            "name": "Évier — " + name.lower().replace("cuisine ", ""), "description": name + " : meuble d'évier assorti et son robinet.",
            "price": p_sink, "w": 1, "d": 1, "category": "kitchen", "attrs": [("stand", "0.22"), ("actions", "wash_hands")],
            "color": "#A9DCC4", "variants": variants, "build": build_sink(style), "resolve": resolve,
            "en": ("Sink — " + en.lower().replace(" kitchen", ""), en + ": matching sink unit and its tap."),
            "style": style, "size": "sink"}
    return out
