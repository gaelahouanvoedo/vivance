"""Boutique d'électronique (d'après la photo du joueur) : immeuble de cinq niveaux, magasin au rez-de-chaussée.

Façade : vitrine du magasin sous des auvents rayés rouges, bandeau d'enseignes (panneaux blancs et bleus, panneau
noir), entrée vitrée automatique (deux battants coulissants) ; étages à fines dalles blanches en saillie, bow-windows
de verre vert entre des piles grises, affiches de télés derrière les vitres du premier ; à l'angle, une tour de verre
ceinturée d'un bandeau courbe de lames blanches et une grande lame rouge verticale jusqu'au-dessus du toit ; lettrage
rouge en couronnement.
Magasin (on entre) : mur de télévisions allumées, tables de téléphones et d'ordinateurs, rayon électroménager
(réfrigérateurs, lave-linge, micro-ondes), consoles, caisse. Présentoirs : élément fixe « electronics_display »
(Essayer les appareils). Murs du rez-de-chaussée : morceaux « wall » ; étages : morceau « roof ».
"""
import math

import bpy

from . import kenney, lettrage
from .common import PALETTE, MeshBuilder, poster, rng_for
from .ecoles import Walls
from .lieux import PlaceBuilder, ground
from .loisirs import AMBIENT, FIXTURES, GATES, _fixture_rect, _frame, _obstacle, _use_rotation, fixture_mesh
from .vehicules import Frame

PALETTE.update({
    "elec_clad": "#E4E6E8", "elec_clad_dark": "#BFC3C7", "elec_slab": "#F4F5F6", "elec_glass": "#5E8F86",
    "elec_glass_dark": "#3E6660", "elec_red": "#D42A2A", "elec_red_dark": "#A81E1E", "elec_awning_w": "#F4EFEA",
    "elec_blue": "#1F6FC0", "elec_black": "#1F2124", "elec_floor": "#ECEDEE", "elec_tile_joint": "#D3D6D9",
    "screen_a": "#2C7BD6", "screen_b": "#E0794A", "screen_c": "#3FB37F", "screen_d": "#B85FD0", "screen_off": "#15181B",
    "appliance": "#F2F3F4", "appliance_steel": "#B8BDC2", "elec_table": "#F7F7F7", "sidewalk": "#CFCAC1",
})


def _tv(b, f, lu, lz, y, w, h, screen):
    """Téléviseur plat accroché (repère f, écran vers +lz) : cadre noir fin, écran allumé (image colorée)."""
    f.rbox(lu, lz, y, (w, 0.045, h), "elec_black", 0.012)
    f.box(lu, lz + 0.0235, y + 0.018, (w - 0.036, 0.004, h - 0.036), screen)
    f.box(lu - w * 0.2, lz + 0.036, y + h * 0.35, (w * 0.35, 0.005, h * 0.3), "elec_awning_w")   # image : un motif clair
    f.box(lu + w * 0.15, lz + 0.036, y + h * 0.2, (w * 0.25, 0.005, h * 0.5), "screen_b")


def electronique(collection, lot, city):
    b = PlaceBuilder("Electronique")
    rng = rng_for(95)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    GATES["electronique"] = []
    FIXTURES["electronique"] = []
    ground(b, lot["w"], lot["d"], "lawn")
    W = Walls(f, "electronique", "Electronique")
    bw = min(L - 0.8, 14.0)
    x0, x1 = -bw / 2, bw / 2
    zf = hd - 3.2                                                                  # façade (trottoir devant : 3,2 m)
    z0 = max(-hd + 0.6, zf - 12.0)
    H1, FH, n_up = 4.0, 3.2, 4
    top = H1 + FH * n_up
    T = 0.3
    tw = 3.0                                                                       # tour de verre à l'angle (droite)
    tx0 = x1 - tw
    ff.box(0.0, (zf + hd) / 2, 0.05, (L - 0.2, hd - zf, 0.02), "sidewalk")        # trottoir
    ff.box(0.0, (z0 + zf) / 2, 0.05, (bw, zf - z0, 0.02), "elec_floor")           # carrelage du magasin
    for k in range(int(bw / 0.6)):
        ff.box(x0 + 0.3 + k * 0.6, (z0 + zf) / 2, 0.072, (0.01, zf - z0, 0.001), "elec_tile_joint")
    # ------------------------------------------------ rez-de-chaussée : murs (morceaux « wall »)
    W.box("fond", 0.0, z0, bw, T, 0.0, H1, "elec_clad")
    _obstacle(b, f, 0.0, z0, bw, 0.4)
    for key, sx in (("gauche", x0), ("droite", x1)):
        W.box(key, sx, (z0 + zf) / 2, T, zf - z0, 0.0, H1, "elec_clad")
        _obstacle(b, f, sx, (z0 + zf) / 2, 0.4, zf - z0)
    d0, d1 = -1.1, 1.1                                                             # entrée automatique
    fw = W.frame("facade")
    for u0, u1 in ((x0, d0), (d1, tx0)):                                           # vitrines
        W.box("facade", (u0 + u1) / 2, zf, u1 - u0, T, 0.0, 0.4, "elec_clad_dark")
        W.box("facade", (u0 + u1) / 2, zf, u1 - u0, T, 3.0, H1, "elec_clad")
        n = max(1, int((u1 - u0) / 1.6))
        for q in range(n):
            u = u0 + (q + 0.5) * (u1 - u0) / n
            fw.box(u, zf, 0.4, ((u1 - u0) / n - 0.1, 0.05, 2.6), "elec_glass_dark")
            W.box("facade", u0 + q * (u1 - u0) / n, zf, 0.12, T + 0.05, 0.0, 3.0, "elec_clad_dark")
        _obstacle(b, f, (u0 + u1) / 2, zf, u1 - u0, 0.4)
    W.box("facade", 0.0, zf, d1 - d0, T, 2.6, H1, "elec_clad")
    W.box("facade", (tx0 + x1) / 2, zf, tw, T, 0.0, H1, "elec_glass")             # pied de la tour (vitré)
    _obstacle(b, f, (tx0 + x1) / 2, zf, tw, 0.4)
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # portes coulissantes
        leaf = MeshBuilder("Electro_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        cu = s_ * (d1 - d0) / 4
        lf.box(cu, zf + 0.02, 0.02, ((d1 - d0) / 2 - 0.03, 0.05, 2.56), "elec_glass")
        for y in (0.02, 2.52):
            lf.box(cu, zf + 0.02, y, ((d1 - d0) / 2, 0.07, 0.06), "elec_clad_dark")
        p0_, p1_ = f.at(0.0, 0.0), f.at(s_ * ((d1 - d0) / 2 - 0.05), 0.0)
        gx, gz = f.at(0.0, zf)
        GATES["electronique"].append({"obj": leaf.finish(W.coll), "name": name,
                                      "slide": [round(p1_[0] - p0_[0], 3), 0.0, round(p1_[1] - p0_[1], 3)],
                                      "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    # Bandeau d'enseignes et auvents rayés (avec la façade du rez-de-chaussée).
    fm = W.mesh("facade")
    fw.box((x0 + tx0) / 2, zf + 0.2, 3.0, (tx0 - x0, 0.12, 0.95), "elec_awning_w")
    for (u, w, col, txt, ink) in ((x0 + 1.4, 2.4, "elec_blue", "ÉLECTRO", "elec_awning_w"),
                                  ((x0 + tx0) / 2 - 0.4, 4.0, "elec_black", "TÉLÉS · TÉLÉPHONES", "elec_awning_w"),
                                  (tx0 - 1.6, 2.6, "elec_blue", "LILAS", "elec_awning_w")):
        fw.box(u, zf + 0.28, 3.12, (w, 0.04, 0.7), col)
        lettrage.text(fm, fw, u, zf + 0.31, 3.27, txt.replace("·", "-"), 0.3 if len(txt) < 8 else 0.2, ink, 0.02)
    for u0, u1 in ((x0 + 0.2, d0 - 0.2), (d1 + 0.2, tx0 - 0.2)):                   # auvents (lames rouges et blanches)
        n = int((u1 - u0) / 0.3)
        for q in range(n):
            u = u0 + (q + 0.5) * (u1 - u0) / n
            x_, z_ = f.at(u, zf + 0.75)
            m_ = Frame(fm, x_, z_, f.rot)
            m_.box(0.0, 0.0, 2.55, ((u1 - u0) / n, 1.3, 0.06), "elec_red" if q % 2 else "elec_red_dark")
        fw.box((u0 + u1) / 2, zf + 1.4, 2.35, (u1 - u0, 0.05, 0.25), "elec_red")
    # ------------------------------------------------ magasin
    for k in range(6):                                                             # mur de télévisions (fond)
        u = x0 + 1.0 + k * (tx0 - x0 - 2.2) / 5                                     # (les climatiseurs à part, à droite)
        for r in range(2):
            _tv(b, f, u, z0 + 0.2, 1.0 + r * 1.0, 1.1 if r == 0 else 0.9, 0.65 if r == 0 else 0.55,
                ("screen_a", "screen_c", "screen_d", "screen_b")[(k + r) % 4])
    f.rbox((x0 + tx0) / 2, z0 + 0.45, 0.06, (tx0 - x0 - 0.6, 0.5, 0.64), "elec_black", 0.02)   # meuble bas (barres de son)
    f.rbox((x0 + tx0) / 2, z0 + 0.47, 0.0, (tx0 - x0 - 0.7, 0.42, 0.06), "relief_dark" if "relief_dark" in PALETTE else "elec_black", 0.01)
    for k in range(int((tx0 - x0 - 0.6) / 0.9)):                                          # façades à poignée creuse
        u = x0 + 0.3 + 0.45 + k * 0.9
        f.rbox(u, z0 + 0.2, 0.62, (0.6, 0.01, 0.015), "appliance_steel", 0.004)
    for k in range(5):
        x_, z_ = f.at(x0 + 1.5 + k * 2.0, z0 + 0.45)
        kenney.place(b, "furniture-kit", "speakerSmall", x_, z_, 0.7, f.rot, height=0.4)
    m, fm2 = fixture_mesh("Electro_MurTV", f)
    fm2.box((x0 + tx0) / 2, z0 + 0.75, 0.0, (tx0 - x0 - 0.6, 0.02, 0.02), "elec_black")
    FIXTURES["electronique"].append({"id": "electronics_display", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                     **_fixture_rect(f, (x0 + tx0) / 2 - 1.0, z0 + 0.25, (x0 + tx0) / 2 + 1.0, z0 + 0.95)})
    _obstacle(b, f, (x0 + tx0) / 2, z0 + 0.45, tx0 - x0 - 0.6, 0.7)
    for k, (lu, lv) in enumerate(((x0 + 3.2, (z0 + zf) / 2 - 0.6), (x0 + 7.4, (z0 + zf) / 2 - 0.6))):   # tables d'essai
        m, fm2 = fixture_mesh("Electro_Table_%d" % k, f)
        fm2.rbox(lu, lv, 0.0, (2.1, 0.9, 0.08), "elec_black", 0.01)              # socle en retrait
        fm2.rbox(lu, lv, 0.08, (2.2, 1.0, 0.77), "elec_table", 0.025)
        fm2.rbox(lu, lv, 0.85, (2.3, 1.1, 0.04), "elec_clad_dark", 0.015)
        for q in range(4):
            x_, z_ = f.at(lu - 0.8 + q * 0.53, lv + (0.25 if (q % 2 or k == 1) else -0.25))   # portables : rang de devant
            if k == 0:                                                             # téléphones sur supports
                m.rbox((x_, z_, 0.89), (0.12, 0.1, 0.012), "appliance_steel", f.rot, 0.004)   # support
                m.rbox((x_, z_, 0.9), (0.08, 0.012, 0.16), "elec_black", f.rot, 0.006)         # téléphone
                fx_, fz_ = Frame(m, x_, z_, f.rot).at(0.0, 0.007)
                m.box((fx_, fz_, 0.906), (0.072, 0.002, 0.148), ("screen_a", "screen_c", "screen_d", "screen_b")[q], f.rot)
            else:                                                                  # ordinateurs portables
                kenney.place(m, "furniture-kit", "laptop", x_, z_, 0.89, f.rot, scale=1.6)
        FIXTURES["electronique"].append({"id": "electronics_display", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                         **_fixture_rect(f, lu - 1.1, lv - 0.5, lu + 1.1, lv + 0.5)})
    menager = ("kitchenFridgeLarge", "kitchenFridgeLarge", "kitchenFridge", "kitchenStove", "kitchenStoveElectric",
               "washer", "washer", "washerDryerStacked", "dryer", "kitchenFridgeSmall")
    for k, name in enumerate(menager):                                             # électroménager (mur de gauche)
        lz = z0 + 1.3 + k * 0.82
        if lz > zf - 1.6:
            break
        x_, z_ = f.at(x0 + 0.5, lz)
        tall = "Fridge" in name and "Small" not in name or name == "washerDryerStacked"
        kenney.place(b, "furniture-kit", name, x_, z_, 0.06, f.rot + math.pi / 2, height=1.85 if tall else 0.95)   # porte vers la salle
        f.box(x0 + 0.95, lz, 0.0, (0.02, 0.5, 0.12), "elec_red")                     # étiquette de prix au sol
    m, fm2 = fixture_mesh("Electro_Menager", f)
    fm2.box(x0 + 0.55, z0 + 1.0, 0.0, (0.9, 0.06, 0.06), "elec_clad_dark")
    FIXTURES["electronique"].append({"id": "electronics_display", "rotation": _use_rotation(f, 1.0, 0.0), "mesh": m,
                                     **_fixture_rect(f, x0 + 0.1, z0 + 1.0, x0 + 1.0, zf - 1.4)})
    _obstacle(b, f, x0 + 0.5, (z0 + 1.0 + zf - 1.3) / 2, 1.0, zf - z0 - 2.3)
    f.rbox(tx0 - 0.5, zf - 3.4, 0.0, (0.5, 1.8, 1.6), "elec_clad_dark", 0.02)     # consoles (étagère)
    for r in range(3):
        for q in range(4):
            x_, z_ = f.at(tx0 - 0.5, zf - 4.1 + q * 0.45)
            b.rbox((x_, z_, 0.25 + r * 0.5), (0.3, 0.06, 0.38), ("screen_d", "screen_a", "elec_black")[r], f.rot, 0.008)
    _obstacle(b, f, tx0 - 0.5, zf - 3.4, 0.6, 1.9)
    cx_, cz_ = tx0 - 1.4, zf - 1.6                                                 # caisse, près de l'entrée
    f.rbox(cx_, cz_, 0.0, (1.8, 0.6, 1.0), "elec_blue", 0.02)
    f.rbox(cx_, cz_, 1.0, (1.9, 0.7, 0.05), "elec_clad", 0.015)
    x_, z_ = f.at(cx_ - 0.4, cz_)
    kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.05, f.rot - math.pi / 2, scale=1.4)
    _obstacle(b, f, cx_, cz_, 1.9, 0.7)
    x_, z_ = f.at(cx_ + 0.2, cz_ - 0.75)                                            # place du vendeur à la caisse
    AMBIENT.setdefault("spots", {}).setdefault("electronique", {})["caisse"] = {
        "x": round(x_, 3), "z": round(z_, 3), "yaw": round(math.atan2(f.at(0, 1)[0] - f.at(0, 0)[0], f.at(0, 1)[1] - f.at(0, 0)[1]), 4)}
    corners = [f.at(x0 + 0.3, z0 + 0.3), f.at(x1 - 0.3, zf - 0.3)]                   # zone du conseiller
    AMBIENT.setdefault("zones", {}).setdefault("electronique", {})["magasin"] = [
        round(min(c[0] for c in corners), 3), round(min(c[1] for c in corners), 3),
        round(max(c[0] for c in corners), 3), round(max(c[1] for c in corners), 3)]
    # Mur de droite : grandes télés au-dessus d'un meuble bas, barres de son et enceintes (deuxième mur d'images).
    m, fm2 = fixture_mesh("Electro_MurTV_Droite", f)
    gr = Frame(m, *f.at(x1 - 0.2, (z0 + zf) / 2 - 1.5), f.rot - math.pi / 2)        # repère tourné vers la salle
    gr.rbox(0.0, 0.25, 0.0, (5.0, 0.5, 0.55), "elec_black", 0.02)
    for k in range(3):
        _tv(m, gr, -1.7 + k * 1.7, 0.02, 0.95, 1.5, 0.85, ("screen_c", "screen_a", "screen_d")[k])
        _tv(m, gr, -1.7 + k * 1.7, 0.02, 2.0, 1.2, 0.7, ("screen_b", "screen_d", "screen_a")[k])
        x_, z_ = gr.at(-1.7 + k * 1.7, 0.3)
        kenney.place(m, "furniture-kit", "speaker", x_, z_, 0.55, gr.rot, height=0.35)
    for s_ in (-1, 1):
        x_, z_ = gr.at(s_ * 2.8, 0.35)
        kenney.place(m, "furniture-kit", "speaker", x_, z_, 0.0, gr.rot, height=1.1)        # colonnes
    FIXTURES["electronique"].append({"id": "electronics_display", "rotation": _use_rotation(f, -1.0, 0.0), "mesh": m,
                                     **_fixture_rect(f, x1 - 0.75, (z0 + zf) / 2 - 4.3, x1 - 0.1, (z0 + zf) / 2 + 1.3)})
    _obstacle(b, f, x1 - 0.45, (z0 + zf) / 2 - 1.5, 0.7, 5.8)
    # Îlot central de petit électroménager (trois étagères, deux faces) : micro-ondes, grille-pain, mixeurs, cafetières,
    # radios, bouilloires.
    ix0, ix1, iz = x0 + 1.9, -1.1, zf - 3.6
    m, fm2 = fixture_mesh("Electro_Ilot", f)
    fm2.rbox((ix0 + ix1) / 2, iz, 0.0, (ix1 - ix0, 0.9, 0.12), "elec_clad_dark", 0.015)
    fm2.rbox((ix0 + ix1) / 2, iz, 0.12, (ix1 - ix0, 0.06, 1.5), "elec_clad", 0.01)
    small = ("kitchenMicrowave", "toaster", "kitchenBlender", "kitchenCoffeeMachine", "radio", "kitchenMicrowave")
    for r in range(3):
        y = 0.12 + r * 0.5
        fm2.rbox((ix0 + ix1) / 2, iz, y, (ix1 - ix0, 0.9, 0.03), "elec_slab", 0.008)
        n = int((ix1 - ix0) / 0.55)
        for q in range(n):
            u = ix0 + 0.3 + q * (ix1 - ix0 - 0.6) / max(1, n - 1)
            for side in (-1, 1):
                x_, z_ = f.at(u, iz + side * 0.24)
                name = small[(q + r + (side > 0)) % len(small)]
                kenney.place(m, "furniture-kit", name, x_, z_, y + 0.03, f.rot + (0.0 if side > 0 else math.pi),
                             height=0.3 if name == "kitchenMicrowave" else 0.25)
    FIXTURES["electronique"].append({"id": "electronics_display", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                     **_fixture_rect(f, ix0, iz - 0.45, ix1, iz + 0.45)})
    _obstacle(b, f, (ix0 + ix1) / 2, iz, ix1 - ix0, 1.0)
    # Coin du fond à droite : climatiseurs au mur, ventilateurs sur pied, boîtes de télés en réserve.
    for k in range(3):
        f.rbox(tx0 + 0.6 + k * 0.95, z0 + 0.2, 2.2, (0.85, 0.22, 0.3), "appliance", 0.05)   # climatiseurs muraux
        f.rbox(tx0 + 0.6 + k * 0.95, z0 + 0.31, 2.24, (0.72, 0.02, 0.04), "elec_clad_dark", 0.008)
        x_, z_ = f.at(tx0 + 0.3 + k * 1.0, z0 + 0.9)
        b.cylinder((x_, z_, 0.0), 0.16, 0.035, "elec_clad_dark", 24)                    # ventilateurs sur pied
        b.cylinder((x_, z_, 0.035), 0.016, 1.0, "appliance_steel", 12)
        b.cylinder((x_, z_, 1.02), 0.24, 0.1, "appliance", 32)                           # tête
        b.cylinder((x_, z_, 1.12), 0.06, 0.03, "appliance_steel", 16)
    for k in range(4):
        x_, z_ = f.at(tx0 + 1.6, z0 + 1.9 + (k % 2) * 0.05)
        b.box((x_, z_, k * 0.55), (1.2, 0.2, 0.55), "box_brown" if "box_brown" in PALETTE else "elec_clad_dark", f.rot)
    _obstacle(b, f, tx0 + 1.3, z0 + 1.1, 2.8, 1.8)
    # Écrans d'ordinateur et chaîne hi-fi sur la table d'essai de droite.
    for q in range(3):                                                             # écrans : rang du fond, vers les clients
        x_, z_ = f.at(x0 + 7.4 - 0.7 + q * 0.7, (z0 + zf) / 2 - 1.0)
        kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 0.89, f.rot, scale=1.3)
    # ------------------------------------------------ étages, tour de verre, lame rouge (morceau « roof »)
    rf = W.rf
    rm = W.roof
    posters = []
    rf.box(0.0, (z0 + zf) / 2, H1 - 0.1, (bw, zf - z0, 0.3), "elec_clad")
    for lvl in range(n_up):
        y = H1 + lvl * FH
        rf.box(0.0, z0, y, (bw, T, FH), "elec_clad")
        rf.box(x0, (z0 + zf) / 2, y, (T, zf - z0, FH), "elec_clad")
        rf.box((x0 + tx0) / 2, zf + 0.5, y - 0.05, (tx0 - x0 + 0.3, 1.0, 0.14), "elec_slab")    # dalle en saillie
        nb = 3
        bayw = (tx0 - x0) / nb
        for q in range(nb):
            u = x0 + (q + 0.5) * bayw
            rf.box(x0 + q * bayw, zf, y, (0.4, 0.5, FH), "elec_clad_dark")                    # pile
            rf.box(u, zf + 0.18, y + 0.35, (bayw - 0.6, 0.36, FH - 0.7), "elec_glass")         # bow-window
            rf.box(u, zf + 0.37, y + 0.35, (bayw - 0.6, 0.02, 0.05), "elec_slab")
            rf.box(u, zf + 0.37, y + FH - 0.4, (bayw - 0.6, 0.02, 0.05), "elec_slab")
            rf.box(u, zf + 0.37, y + 0.35, (0.05, 0.02, FH - 0.7), "elec_slab")
            if lvl == 0:                                                           # affiches publicitaires au premier
                pw_ = min(bayw - 0.9, (FH - 1.0) / 0.86)
                posters.append(poster(collection, f, u, zf + 0.385, y + 0.45 + (FH - 0.9 - pw_ * 0.86) / 2, pw_,
                                      pw_ * 0.86, ("electro_tele", "electro_phone", "electro_menager")[q]))
        rf.box(x0, zf, y, (0.4, 0.5, FH), "elec_clad_dark")
        rf.box(0.0, zf - 0.2, y, (bw, 0.1, FH), "elec_glass_dark")                 # fond vitré derrière
    # Tour de verre à l'angle : mur-rideau, bandeau courbe de lames blanches, grande lame rouge.
    tcx = (tx0 + x1) / 2
    rf.box(tcx, zf + 0.1, H1, (tw, 0.3, top - H1), "elec_glass")
    rf.box(x1, (z0 + zf) / 2, H1, (T, zf - z0, top - H1), "elec_glass")
    for k in range(int((top - H1) / 1.2)):                                         # meneaux horizontaux
        rf.box(tcx, zf + 0.27, H1 + k * 1.2, (tw, 0.04, 0.05), "elec_glass_dark")
    for q in range(3):
        rf.box(tx0 + q * tw / 3, zf + 0.27, H1, (0.05, 0.04, top - H1), "elec_glass_dark")
    cyl_y0 = H1 + FH * 2.1
    for k in range(10):                                                            # lames courbes autour de l'angle
        y = cyl_y0 + k * 0.32
        for q in range(12):
            a0 = -math.pi / 2 + q * math.pi / 12
            u = tcx + (tw / 2 + 0.35) * math.sin(a0)
            v = zf + 0.1 + (0.9) * math.cos(a0)
            x_, z_ = f.at(u, v)
            rm.box((x_, z_, y), ((tw + 0.7) * math.pi / 24 + 0.03, 0.08, 0.1), "elec_slab", f.rot - a0)
    for s_ in (0.0,):                                                              # lame rouge verticale
        rf.box(x1 + 0.3, zf + 0.5, 0.0, (0.5, 0.35, top + 2.2), "elec_red")
        rf.box(x1 + 0.3, zf + 0.5, 0.0, (0.52, 0.06, top + 2.2), "elec_red_dark")
        x_, z_ = f.at(x1 + 0.3, zf + 0.75)
        rm.cylinder((x_, z_, top + 2.2), 0.45, 0.12, "elec_red", 16)
    rf.box(0.0, (z0 + zf) / 2, top, (bw + 0.4, zf - z0 + 0.4, 0.5), "elec_clad_dark")             # couronnement
    rf.box((x0 + tx0) / 2, zf + 0.15, top + 0.5, (tx0 - x0, 0.12, 0.9), "elec_clad")
    lettrage.text(rm, rf, (x0 + tx0) / 2, zf + 0.22, top + 0.62, "ÉLECTRO ROUGE", 0.5, "elec_red", 0.05)   # groupe RedBird
    W.finish()
    # Les affiches font partie des étages (elles s'effacent avec eux en vue coupée).
    etages = next(g["obj"] for g in GATES["electronique"] if g["name"] == "etages")
    for p_ in posters:
        for c_ in list(p_.users_collection):
            c_.objects.unlink(p_)
        W.coll.objects.link(p_)
    with bpy.context.temp_override(active_object=etages, selected_editable_objects=[etages, *posters],
                                   selected_objects=[etages, *posters]):
        bpy.ops.object.join()
    # Devant : panneau de signalisation, lampadaire.
    x_, z_ = f.at(x1 - 0.2, hd - 0.5)
    b.cylinder((x_, z_, 0.0), 0.04, 2.3, "elec_clad_dark", 6)
    b.box((x_, z_, 2.0), (0.6, 0.04, 0.6), "elec_red", f.rot)
    b.box((x_, z_ + 0.0, 2.25), (0.4, 0.05, 0.1), "elec_awning_w", f.rot)
    b.obstacle(x_, z_, 0.3, 0.3)
    b.finish(collection)


PLACES = {}  # boutique retirée de la ville (1er décembre 2026)
