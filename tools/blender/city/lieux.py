"""Lieux de la ville modélisés en détail : la plage, le parc du centre-ville et sa grande statue, le terrain de
foot, le terrain de basket. Un fichier par lieu (assets/city/lieux/<identifiant>.glb), en coordonnées LOCALES de
la parcelle (origine au centre, X vers l'est, Z vers le sud) : le moteur le pose sur la parcelle, où qu'elle soit.
Les dimensions viennent du plan de la ville (neighborhoods.xml) : agrandir une parcelle, relancer, tout suit.

Style : couleurs pastel unies, volumes doux ; le moteur ajoute l'ombrage illustré et les contours."""
import math

from .arbres import add_palm, add_tree
from .common import FLOWERS, MeshBuilder, PALETTE, rng_for
from .eclairage import Lights, lantern
from .vehicules import Frame
from .verdure import add_bush, add_flower_bed, add_tuft

PALETTE.update({
    "lawn": "#93C873", "lawn_dark": "#82BC64", "pitch_a": "#7FC37A", "pitch_b": "#71B76D", "line": "#FFFFFF",
    "court": "#9CC3E6", "court_key": "#F2A7A1", "court_out": "#C3D9EE", "water": "#9ED8EE", "water_deep": "#7FC4E4",
    "stone_light": "#EDE7DE", "statue": "#E9E1D4", "gold": "#F6D776", "net": "#2E2F33", "seat_a": "#C9B3E6",
    "seat_b": "#A9DCC4", "seat_c": "#9CC3E6", "seat_d": "#F2A7A1", "towel_a": "#F7C1D9", "towel_b": "#BFD7F5",
    "towel_c": "#F9E08A", "towel_d": "#A9DCC4", "lily": "#6FAE5E", "rubber": "#E9A27A",
})
PARASOLS = ("flower_pink", "flower_yellow", "flower_lavender", "car_mint", "car_sky", "flower_coral")
TOWELS = ("towel_a", "towel_b", "towel_c", "towel_d")
Y_GROUND = 0.03  # sol du lieu : au-dessus de l'herbe de la parcelle dessinée par le moteur


# ---------------------------------------------------------------- outils de tracé
class PlaceBuilder:
    """Deux maillages par lieu : les volumes (avec trait de contour) et le sol plat avec ses tracés, dans un objet
    « <nom>_Sol » que le moteur dessine sans contour (sinon les lignes fines paraissent en pointillés)."""

    def __init__(self, name):
        self.solid = MeshBuilder(name)
        self.flat = MeshBuilder(name + "_Sol")
        self.obstacles = []  # emprises au sol des objets solides (le moteur bloque le passage dessus)

    def obstacle(self, x, z, w, d):
        """Rectangle (centre x, z ; largeur w selon X, profondeur d selon Z) que les personnages contournent."""
        self.obstacles.append([round(x - w / 2, 3), round(z - d / 2, 3), round(x + w / 2, 3), round(z + d / 2, 3)])

    def __getattr__(self, attr):
        return getattr(self.solid, attr)

    def finish(self, collection):
        self.flat.finish(collection)
        obj = self.solid.finish(collection)
        obj["obstacles"] = self.obstacles  # lu par l'export (fichier <lieu>.obstacles.json)
        return obj


def block(b, x, z, w, d=None):
    """Déclare un obstacle si le constructeur sait les enregistrer (lieux), sans effet sinon."""
    if hasattr(b, "obstacles"):
        b.obstacle(x, z, w, w if d is None else d)


def flat(b):
    return getattr(b, "flat", b)


def ground(b, w, d, color, y=Y_GROUND, cx=0.0, cz=0.0):
    flat(b).polygon([(cx - w / 2, cz - d / 2), (cx + w / 2, cz - d / 2), (cx + w / 2, cz + d / 2), (cx - w / 2, cz + d / 2)], y,
              color)


def line(b, p0, p1, width=0.12, y=Y_GROUND + 0.012, color="line"):
    flat(b).segment_box(p0, p1, width, 0.01, color, y)


def arc(b, center, radius, a0, a1, width=0.12, y=Y_GROUND + 0.012, color="line"):
    n = max(6, int(abs(a1 - a0) * radius / 0.6))
    pts = [(center[0] + radius * math.cos(a0 + (a1 - a0) * i / n), center[1] + radius * math.sin(a0 + (a1 - a0) * i / n))
           for i in range(n + 1)]
    for p, q in zip(pts, pts[1:]):
        line(b, p, q, width, y, color)


def rect(b, cx, cz, w, d, width=0.12, y=Y_GROUND + 0.012, color="line"):
    corners = [(cx - w / 2, cz - d / 2), (cx + w / 2, cz - d / 2), (cx + w / 2, cz + d / 2), (cx - w / 2, cz + d / 2)]
    for p, q in zip(corners, corners[1:] + corners[:1]):
        line(b, p, q, width, y, color)


def bench(b, x, z, rot, color="wood"):
    """Banc de jardin : assise et dossier en lattes, pieds sombres (rot : dossier vers +Z local tourné)."""
    from . import kenney                       # modèle park_bench (fonte et lattes) ; color : ignorée (bois)
    kenney.model(b, "park_bench", x, z, 0.0, rot + math.pi)


def bin_(b, x, z, color="car_mint"):
    from . import kenney                       # poubelle de rue à lames (modèle trash_bin)
    kenney.model(b, "trash_bin", x, z, 0.0, 0.0)


def ring_wall(b, center, radius, height, width, color, segments=28):
    for i in range(segments):
        a0, a1 = i / segments * math.tau, (i + 1.05) / segments * math.tau
        p = (center[0] + radius * math.cos(a0), center[1] + radius * math.sin(a0))
        q = (center[0] + radius * math.cos(a1), center[1] + radius * math.sin(a1))
        b.segment_box(p, q, width, height, color)


# ---------------------------------------------------------------- la plage
def plage(collection, lot):
    """Bande de sable le long de la mer (ouest) : pontons depuis la rue, parasols et transats, poste de secours,
    filet de volley, petit terrain de foot de plage, douches, kiosque, palmiers."""
    b = PlaceBuilder("Plage")
    lights = Lights(collection)
    rng = rng_for(20)
    w, d = lot["w"], lot["d"]
    hw, hd = w / 2, d / 2
    ground(b, w, d, "sand")
    sea_x, street_x = -hw, hw
    # pontons en bois depuis la rue, avec douche et poubelle à leur bout
    walks = [z for z in range(int(-hd + 14), int(hd - 8), 32)]
    for z in walks:
        for i in range(int(w * 0.55 / 0.5)):  # lattes
            x = street_x - 0.25 - i * 0.5
            b.box((x, z, Y_GROUND), (0.42, 2.2, 0.08), "wood" if i % 2 else "wood_dark")
        end = street_x - w * 0.55
        b.cylinder((end - 0.6, z - 1.6, 0.0), 0.06, 2.3, "white", 6)          # douche
        b.box((end - 0.6, z - 1.45, 2.25), (0.08, 0.35, 0.08), "white")
        b.cylinder((end - 0.6, z - 1.3, 2.05), 0.1, 0.12, "lamp_post", 8)
        b.cylinder((end - 0.6, z - 1.6, 0.0), 0.45, 0.06, "stone_light", 12)
        bin_(b, end - 0.6, z + 1.7)
        lights.add("Lanterne", lantern(b, street_x - 0.6, z + 1.7, 3.0), 80.0, 0.25)
    busy = set()
    # poste de secours au milieu : pilotis, cabine, toit, drapeau
    gz = 0.0 if all(abs(z) > 5 for z in walks) else 10.0
    gx = sea_x + 4.0
    block(b, gx + 0.6, gz + 0.3, 3.4, 3.2)
    for dx in (-0.9, 0.9):
        for dz in (-0.9, 0.9):
            b.cylinder((gx + dx, gz + dz, 0.0), 0.1, 2.4, "wood_dark", 6)
    b.box((gx, gz, 2.4), (2.4, 2.4, 0.12), "wood")
    b.box((gx, gz, 2.52), (2.0, 2.0, 1.5), "white")
    b.box((gx, gz, 2.9), (2.06, 2.06, 0.45), "boat_a")  # bandeau de couleur
    b.cylinder((gx, gz, 4.02), 1.7, 0.6, "boat_a", 4, top_radius=0.1)
    b.segment_box((gx + 1.2, gz + 1.2), (gx + 2.6, gz + 1.2), 0.5, 0.06, "wood", 0.0)
    b.cylinder((gx + 1.05, gz - 1.05, 2.5), 0.04, 3.4, "white", 6)
    b.box((gx + 1.05, gz - 1.45, 5.3), (0.04, 0.8, 0.5), "flower_coral")
    busy.update(range(int(gz) - 6, int(gz) + 7))
    # filet de volley
    vz = -42.0 if all(abs(z + 42) > 7 for z in walks) else -48.0
    for side in (-4.2, 4.2):
        b.cylinder((sea_x + 5.5, vz + side, 0.0), 0.07, 2.5, "white", 6)
    net_mesh(b, (sea_x + 5.5, vz - 4.15), (sea_x + 5.5, vz + 4.15), 1.55, 2.43, 0.1)
    b.segment_box((sea_x + 5.5, vz - 4.15), (sea_x + 5.5, vz + 4.15), 0.03, 0.07, "white", 2.43)   # bande du haut
    b.segment_box((sea_x + 5.5, vz - 4.15), (sea_x + 5.5, vz + 4.15), 0.02, 0.04, "white", 1.53)   # bande du bas
    rect(b, sea_x + 5.5, vz, 8.0, 16.0, 0.12, color="lavender")
    busy.update(range(int(vz) - 9, int(vz) + 10))
    # petit terrain de foot de plage : deux buts
    fz = 58.0
    for gzz in (fz - 9.0, fz + 9.0):
        for side in (-1.5, 1.5):
            b.cylinder((sea_x + 5.5 + side, gzz, 0.0), 0.06, 1.4, "white", 6)
        b.segment_box((sea_x + 4.0, gzz), (sea_x + 7.0, gzz), 0.08, 0.08, "white", 1.36)
        back = gzz + (0.5 if gzz > fz else -0.5)
        net_mesh(b, (sea_x + 4.0, back), (sea_x + 7.0, back), 0.0, 1.36, 0.12)                         # fond du but
        for side in (-1.5, 1.5):
            net_mesh(b, (sea_x + 5.5 + side, gzz), (sea_x + 5.5 + side, back), 0.0, 1.36, 0.12)        # côtés
    b.blob((sea_x + 6.4, fz + 1.2, 0.2), 0.2, "white")  # ballon
    busy.update(range(int(fz) - 11, int(fz) + 12))
    # kiosque à glaces et boissons
    kz = 26.0
    block(b, street_x - 2.2, kz, 3.4, 3.0)
    b.rbox((street_x - 2.0, kz, 0.0), (2.6, 2.4, 2.3), "white", 0.0, 0.04)
    b.rbox((street_x - 2.0, kz, 2.3), (3.0, 2.8, 0.12), "flower_pink", 0.0, 0.04)
    for q in range(10):                                                           # store à rayures
        b.segment_box((street_x - 3.45, kz - 1.3 + q * 0.26), (street_x - 3.45, kz - 1.04 + q * 0.26), 0.9, 0.06,
                      "flower_pink" if q % 2 else "white", 1.85)
    b.rbox((street_x - 3.37, kz, 0.95), (0.28, 2.1, 0.06), "wood", 0.0, 0.015)     # comptoir de service
    b.rbox((street_x - 3.25, kz, 0.6), (0.06, 2.1, 0.35), "flower_pink", 0.0, 0.01)
    for q in range(4):                                                            # bacs de glaces sous vitre
        b.cylinder((street_x - 3.37, kz - 0.75 + q * 0.5, 1.01), 0.11, 0.05,
                   ("flower_yellow", "car_mint", "flower_lavender", "flower_pink")[q], 16)
    b.rbox((street_x - 3.37, kz, 1.0), (0.26, 2.0, 0.2), "glass_clear", 0.0, 0.01)
    for k, color in enumerate(("flower_yellow", "car_mint", "flower_lavender")):
        b.blob((street_x - 2.0 + (k - 1) * 0.7, kz - 0.4, 2.65), 0.25, color)
    busy.update(range(int(kz) - 3, int(kz) + 4))
    # parasols, transats et serviettes, par groupes, entre les équipements
    z = -hd + 4.0
    while z < hd - 3.0:
        if int(z) in busy or any(abs(z - wz) < 2.6 for wz in walks):
            z += 2.0
            continue
        px = sea_x + rng.uniform(4.5, 7.5)
        color = rng.choice(PARASOLS)
        from . import kenney
        kenney.model(b, "parasol", px, z, 0.0, 0.0, 1.2, recolor=color)                 # parasol (Ø 2,9 m)
        if rng.random() < 0.7:  # deux transats tournés vers la mer
            for dz in (-0.8, 0.8):
                kenney.model(b, "sun_lounger", px - 1.1, z + dz, 0.0, -math.pi / 2, recolor=rng.choice(TOWELS))
        else:  # serviettes posées sur le sable
            for dz in (-0.7, 0.7):
                b.box((px - 1.3, z + dz, Y_GROUND), (1.6, 0.8, 0.02), rng.choice(TOWELS), rng.uniform(-0.2, 0.2))
            if rng.random() < 0.4:
                b.blob((px - 2.5, z, 0.25), 0.25, rng.choice(FLOWERS))  # ballon de plage
        z += rng.uniform(6.5, 9.0)
    # châteaux de sable près de l'eau
    for _ in range(6):
        cz = rng.uniform(-hd + 6, hd - 6)
        cx = sea_x + 1.4
        b.cylinder((cx, cz, 0.0), 0.45, 0.35, "sand_wet", 8)
        b.cylinder((cx, cz, 0.35), 0.28, 0.3, "sand_wet", 8)
        b.cylinder((cx, cz, 0.65), 0.14, 0.25, "sand_wet", 6, top_radius=0.02)
    # palmiers côté rue
    for pz in range(int(-hd + 6), int(hd - 4), 17):
        if all(abs(pz - wz) > 3 for wz in walks) and abs(pz - kz) > 4:
            add_palm(b, street_x - 1.0, pz, rng.uniform(0.8, 1.0), rng)
            block(b, street_x - 1.0, pz, 0.8)
    b.finish(collection)


# ---------------------------------------------------------------- le parc et sa grande statue
def fountain_jets(collection, lot_id, x, z, radius=3.9, count=8, base=0.4):
    """Jets d'eau du bassin, chacun en morceau à part qui jaillit et retombe (le jeu les anime : « pulse ») : colonne
    d'eau, gerbe au sommet, gouttes, et rides sur l'eau à son pied (qui s'élargissent en rythme)."""
    from .loisirs import GATES
    parts = GATES.setdefault(lot_id, [])
    for i in range(count):
        a = i / count * math.tau
        jx, jz = x + radius * math.cos(a), z + radius * math.sin(a)
        jet = MeshBuilder("Jet_%d" % i)
        jet.cylinder((jx, jz, base), 0.11, 1.15, "foam", 8, top_radius=0.05)
        jet.blob((jx, jz, base + 1.2), 0.16, "foam", (1.0, 1.0, 0.7))              # gerbe au sommet
        for k in range(5):                                                         # gouttes qui retombent
            u = k / 5 * math.tau + a
            jet.blob((jx + 0.28 * math.cos(u), jz + 0.28 * math.sin(u), base + 0.75 + 0.12 * (k % 2)), 0.05, "pool_foam")
        period, phase = 1.1 + 0.1 * (i % 3), i * 0.9
        parts.append({"obj": jet.finish(collection), "name": "jet_%d" % i, "side": "decor",
                      "pulse": (jx, base, jz), "amp": (0.12, 0.3, 0.12), "period": period, "phase": phase})
        ripple = MeshBuilder("Rides_%d" % i)
        ripple.cylinder((jx, jz, base + 0.005), 0.35, 0.01, "pool_foam", 16)
        ripple.cylinder((jx, jz, base + 0.008), 0.24, 0.01, "water", 16)
        parts.append({"obj": ripple.finish(collection), "name": "rides_%d" % i, "side": "decor",
                      "pulse": (jx, base, jz), "amp": (0.35, 0.0, 0.35), "period": period, "phase": phase + 1.2})


def statue(b, x, z, rng, jets=True, collection=None):
    """« La Lumière » : grande figure stylisée qui élève une sphère dorée, sur un socle à gradins, au milieu d'un
    bassin. Œuvre originale de la ville (pas la copie d'un monument réel)."""
    # bassin : margelle et eau, jets d'eau autour du socle
    ring_wall(b, (x, z), 5.1, 0.5, 0.5, "stone_light")
    b.cylinder((x, z, 0.0), 4.9, 0.4, "water", 32)
    for i in range(8 if jets else 0):                                               # jets fixes (sans animation)
        a = i / 8 * math.tau
        b.cylinder((x + 3.9 * math.cos(a), z + 3.9 * math.sin(a), 0.4), 0.12, 1.2, "foam", 6, top_radius=0.02)
    # socle à gradins
    b.box((x, z, 0.0), (4.2, 4.2, 0.7), "stone_light")
    b.box((x, z, 0.7), (3.2, 3.2, 0.7), "stone_light")
    b.box((x, z, 1.4), (2.2, 2.2, 2.4), "statue")
    b.box((x, z, 3.8), (2.6, 2.6, 0.3), "stone_light")
    b.box((x, z - 1.12, 2.1), (1.3, 0.04, 0.5), "gold")  # plaque
    # La figure : une grande femme de la ville, en pierre (nos personnages, sculptés), bras levé tenant la lumière dorée.
    if collection is not None:
        from .statue_figure import stone_figure
        stone_figure(collection, x, z, 4.1, height=6.8)


def gazebo(b, x, z):
    b.cylinder((x, z, 0.0), 3.3, 0.12, "stone_light", 8)                       # plinthe
    b.cylinder((x, z, 0.12), 3.2, 0.33, "stone_light", 8)
    b.cylinder((x, z, 0.45), 3.3, 0.06, "white", 8)                             # corniche du socle
    b.rbox((x, z - 3.55, 0.0), (1.6, 0.5, 0.17), "stone_light", 0.0, 0.02)      # marches (côté -z)
    b.rbox((x, z - 3.3, 0.17), (1.6, 0.4, 0.17), "stone_light", 0.0, 0.02)
    for i in range(8):
        a = (i + 0.5) / 8 * math.tau
        cx_, cz_ = x + 2.8 * math.cos(a), z + 2.8 * math.sin(a)
        b.cylinder((cx_, cz_, 0.51), 0.16, 0.12, "white", 16)                   # base de colonne
        b.cylinder((cx_, cz_, 0.63), 0.1, 2.35, "white", 16)
        b.cylinder((cx_, cz_, 2.98), 0.16, 0.12, "white", 16)                   # chapiteau
        a1 = (i + 1.5) / 8 * math.tau
        nx_, nz_ = x + 2.8 * math.cos(a1), z + 2.8 * math.sin(a1)
        if abs(math.sin((a + a1) / 2) + 1) < 0.2:                               # entrée (côté -z) : pas de balustrade
            continue
        b.segment_box((cx_, cz_), (nx_, nz_), 0.08, 0.06, "white", 1.4)         # main courante
        b.segment_box((cx_, cz_), (nx_, nz_), 0.06, 0.05, "white", 0.6)
        for q in range(1, 8):                                                   # balustres
            t = q / 8
            b.cylinder((cx_ + (nx_ - cx_) * t, cz_ + (nz_ - cz_) * t, 0.65), 0.025, 0.75, "white", 8)
    b.cylinder((x, z, 3.1), 3.4, 0.25, "white", 8)
    b.cylinder((x, z, 3.35), 3.3, 1.6, "flower_lavender", 8, top_radius=0.2)
    b.blob((x, z, 5.05), 0.25, "gold")


def picnic_table(b, x, z, rot):
    from . import kenney                       # table de pique-nique en bois (modèle picnic_table)
    kenney.model(b, "picnic_table", x, z, 0.0, rot)


def net_mesh(b, p0, p1, z0, z1, step):
    """Filet à mailles : cordelettes verticales et horizontales fines (on voit au travers), de p0 à p1 (x, z du jeu),
    entre les hauteurs z0 et z1."""
    import math as _m
    length = _m.hypot(p1[0] - p0[0], p1[1] - p0[1])
    n = max(1, int(length / step))
    for k in range(n + 1):
        t = k / n
        x, z = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
        b.box((x, z, z0), (0.012, 0.012, z1 - z0), "net")
    h = max(1, int((z1 - z0) / step))
    for k in range(h + 1):
        b.segment_box(p0, p1, 0.012, 0.012, "net", z0 + (z1 - z0) * k / h)


def parc(collection, lot):
    """Parc du centre-ville : pelouse, allées en croix et en diagonale, place centrale avec la grande statue et son
    bassin, kiosque à musique, tables de pique-nique, bancs, lanternes, massifs et arbres."""
    b = PlaceBuilder("Parc")
    lights = Lights(collection)
    rng = rng_for(21)
    w, d = lot["w"], lot["d"]
    hw, hd = w / 2, d / 2
    ground(b, w, d, "lawn")
    # allées : en croix vers les quatre côtés, en diagonale vers les coins
    paths = [((0, -hd), (0, hd)), ((-hw, 0), (hw, 0))]
    paths += [((sx * (hw - 2.2), sz * (hd - 2.2)), (sx * 4.0, sz * 4.0)) for sx in (-1, 1) for sz in (-1, 1)]
    for p, q in paths:
        flat(b).segment_box(p, q, 2.6, 0.02, "path", Y_GROUND)
    plaza_r = 8.5
    flat(b).cylinder((0, 0, 0.0), plaza_r, Y_GROUND + 0.03, "path", 40)
    ring_wall(b, (0, 0), plaza_r, 0.08, 0.3, "stone_light", 40)
    statue(b, 0.0, 0.0, rng, jets=False, collection=collection)
    fountain_jets(collection, "parc", 0.0, 0.0)                                    # jets animés, à part
    block(b, 0.0, 0.0, 10.4)  # bassin de la statue

    def near_path(x, z, margin):
        def dist(p, q):
            dx, dz = q[0] - p[0], q[1] - p[1]
            t = max(0.0, min(1.0, ((x - p[0]) * dx + (z - p[1]) * dz) / (dx * dx + dz * dz)))
            return math.hypot(x - p[0] - dx * t, z - p[1] - dz * t)
        return any(dist(p, q) < margin for p, q in paths) or math.hypot(x, z) < plaza_r + margin

    # Bancs autour de la place, tournés vers la statue (on s'y assoit : éléments fixes « park_bench », alignés sur la
    # grille du jeu : deux de chaque côté, de part et d'autre de l'allée) ; lanternes entre eux.
    from .loisirs import FIXTURES, fixture_mesh
    FIXTURES["parc"] = []
    grid = Frame(b, 0.0, 0.0, 0.0)
    for i in range(8):
        a = (i + 0.5) / 8 * math.tau
        side = round(a / (math.pi / 2)) % 4                                          # côté de la place le plus proche
        ax, az = (1.0, 0.0, -1.0, 0.0)[side], (0.0, 1.0, 0.0, -1.0)[side]
        bx, bz = (plaza_r - 1.0) * math.cos(a), (plaza_r - 1.0) * math.sin(a)
        # Sur les cases du jeu (une de large, deux de long) : le personnage s'assoit au milieu de l'élément fixe.
        if abs(ax) > 0.5:
            bx, bz = math.floor(bx + hw) + 0.5 - hw, round(bz + hd) - hd
        else:
            bx, bz = round(bx + hw) - hw, math.floor(bz + hd) + 0.5 - hd
        m, _ = fixture_mesh("Parc_Banc_%d" % i, grid)
        bench(m, bx, bz, -math.atan2(az, ax) + math.pi / 2)
        along = abs(ax) < 0.5                                                        # banc parallèle à l'axe x
        hx, hz = (0.95, 0.3) if along else (0.3, 0.95)
        FIXTURES["parc"].append({"id": "park_bench", "rotation": (1, 2, 3, 0)[side], "mesh": m,
                                 "x0": round(bx - hx, 3), "z0": round(bz - hz, 3), "x1": round(bx + hx, 3), "z1": round(bz + hz, 3)})
    for i in range(4):
        a = i / 4 * math.tau + math.pi / 4
        lights.add("Lanterne", lantern(b, (plaza_r + 0.6) * math.cos(a), (plaza_r + 0.6) * math.sin(a), 3.4), 110.0, 0.25)
    for p, q in paths[:2]:  # lanternes le long des grandes allées
        for t in (0.15, 0.85):
            x, z = p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t
            ox, oz = (1.8, 0.0) if p[0] == q[0] else (0.0, 1.8)
            lights.add("Lanterne", lantern(b, x + ox, z + oz, 3.4), 90.0, 0.25)
    # kiosque à musique (nord-est), pique-nique (nord-ouest), massifs (sud-est)
    qx, qz = hw * 0.55, hd * 0.55
    gazebo(b, qx, -qz)
    block(b, qx, -qz, 6.2)
    for k in range(3):
        picnic_table(b, -qx + (k - 1) * 3.2, -qz + (k % 2) * 1.6, 0.25 * (k - 1))
        block(b, -qx + (k - 1) * 3.2, -qz + (k % 2) * 1.6, 1.9, 1.6)
    for k in range(4):
        add_flower_bed(b, qx + (k % 2 - 0.5) * 4.0, qz + (k // 2 - 0.5) * 4.0, rng)
    # arbres et buissons dans les pelouses, haie basse le long des bords (ouverte aux entrées)
    placed = 0
    for _ in range(400):
        if placed >= 16:
            break
        x, z = rng.uniform(-hw + 2, hw - 2), rng.uniform(-hd + 2, hd - 2)
        if near_path(x, z, 3.2) or math.hypot(x - qx, z + qz) < 5:
            continue
        add_tree(b, x, z, rng.uniform(0.85, 1.2), rng, kind=rng.choice((0.05, 0.3, 0.3, 0.3)))
        block(b, x, z, 0.9)
        placed += 1
    for _ in range(30):
        x, z = rng.uniform(-hw + 1, hw - 1), rng.uniform(-hd + 1, hd - 1)
        if not near_path(x, z, 2.2):
            (add_bush if rng.random() < 0.5 else add_tuft)(b, x, z, rng)
    for (ax, az), (bx, bz) in (((-hw, -hd), (hw, -hd)), ((hw, -hd), (hw, hd)), ((hw, hd), (-hw, hd)), ((-hw, hd), (-hw, -hd))):
        n = int(math.hypot(bx - ax, bz - az))
        for i in range(n):
            x, z = ax + (bx - ax) * (i + 0.5) / n, az + (bz - az) * (i + 0.5) / n
            x -= 0.4 * (1 if x > 0 else -1) * (abs(x) > hw - 0.1)
            z -= 0.4 * (1 if z > 0 else -1) * (abs(z) > hd - 0.1)
            if near_path(x, z, 2.0):
                continue
            b.box((x, z, 0.0), (1.05, 0.6, 0.7), "hedge", 0.0 if az == bz else math.pi / 2)
    for x, z in ((2.2, -hd + 1.5), (-2.2, hd - 1.5), (hw - 1.5, 2.2), (-hw + 1.5, -2.2)):
        bin_(b, x, z)
    b.finish(collection)


# ---------------------------------------------------------------- le terrain de foot
def foot(collection, lot):
    """Terrain de foot : pelouse rayée, tracés réglementaires (à l'échelle de la parcelle), buts avec filets,
    bancs de touche abrités, petite tribune colorée, projecteurs aux quatre coins."""
    b = PlaceBuilder("Terrain_Foot")
    lights = Lights(collection)
    w, d = lot["w"], lot["d"]
    hw, hd = w / 2, d / 2
    ground(b, w, d, "lawn_dark")
    fw, fd = min(w - 8.0, 22.0), min(d - 4.0, 30.0)   # surface de jeu (largeur X, longueur Z)
    bands = 8
    for i in range(bands):  # bandes de tonte
        z0 = -fd / 2 + fd * i / bands
        ground(b, fw + 2.0, fd / bands, "pitch_a" if i % 2 else "pitch_b", Y_GROUND + 0.004, 0.0, z0 + fd / bands / 2)
    rect(b, 0, 0, fw, fd, 0.2)
    line(b, (-fw / 2, 0), (fw / 2, 0), 0.2)
    arc(b, (0, 0), 3.0, 0, math.tau, 0.2)
    b.cylinder((0, 0, Y_GROUND + 0.01), 0.18, 0.02, "line", 10)
    for s in (-1, 1):
        goal_z = s * fd / 2
        rect(b, 0, goal_z - s * 2.6, 12.0, 5.2, 0.2)    # surface de réparation
        rect(b, 0, goal_z - s * 0.9, 6.0, 1.8, 0.2)     # surface de but
        b.cylinder((0, goal_z - s * 3.6, Y_GROUND + 0.01), 0.15, 0.02, "line", 10)
        arc(b, (0, goal_z - s * 3.6), 3.0, (0.2 if s < 0 else math.pi + 0.2), (math.pi - 0.2 if s < 0 else math.tau - 0.2), 0.2)
        for cx in (-fw / 2, fw / 2):  # arcs de coin
            a0 = math.atan2(-s, -1 if cx > 0 else 1)
            arc(b, (cx, goal_z), 0.7, a0 - math.pi / 4, a0 + math.pi / 4, 0.12)
        # but : poteaux, barre, filet (fond et côtés)
        for gx in (-2.5, 2.5):
            b.cylinder((gx, goal_z, 0.0), 0.07, 2.1, "white", 8)
            b.segment_box((gx, goal_z), (gx, goal_z + s * 1.2), 0.03, 2.05, "net")
        b.segment_box((-2.55, goal_z), (2.55, goal_z), 0.12, 0.12, "white", 2.0)
        b.segment_box((-2.5, goal_z + s * 1.2), (2.5, goal_z + s * 1.2), 0.03, 2.05, "net")
        b.segment_box((-2.5, goal_z + s * 0.6), (2.5, goal_z + s * 0.6), 1.2, 0.03, "net", 2.05)
    for s in (-1, 1):  # buts
        block(b, 0.0, s * (fd / 2 + 0.6), 5.4, 1.4)
    # bancs de touche abrités (côté est)
    for s in (-1, 1):
        bz = s * 4.5
        block(b, fw / 2 + 2.2, bz, 1.3, 4.3)
        f = Frame(b, fw / 2 + 2.2, bz, math.pi / 2)
        f.rbox(0, 0.4, 0.0, (4.0, 0.1, 2.0), "white", 0.02)                 # dos
        f.rbox(0, 0.0, 2.0, (4.2, 1.2, 0.08), "car_sky", 0.03)               # toit
        for lx in (-2.0, 2.0):
            f.rbox(lx, 0.0, 0.0, (0.08, 0.9, 2.0), "glass_clear", 0.01)      # joues vitrées
            f.rbox(lx, 0.0, 1.95, (0.1, 0.95, 0.06), "white", 0.01)
        from . import kenney
        for q in range(7):                                                   # sièges coques
            x_, z_ = f.at(-1.62 + q * 0.54, 0.1)
            kenney.model(b, "stadium_seat", x_, z_, 0.0, f.rot + math.pi, 1.0, recolor="seat_c")
    # tribune à gradins (côté ouest) : sièges de couleurs alternées
    tx = -fw / 2 - 2.0
    block(b, tx - 0.9, 0.0, 2.8, 16.0)
    for step in range(3):
        x = tx - step * 0.9
        b.box((x, 0, 0.0), (0.9, 16.0, 0.45 * (step + 1)), "stone_light")
        from . import kenney
        for k in range(16):                                                  # sièges coques tournés vers le terrain
            for e in (-0.22, 0.22):
                kenney.model(b, "stadium_seat", x, -7.5 + k + e, 0.45 * (step + 1), math.pi / 2, 1.0,
                             recolor=("seat_a", "seat_b", "seat_c", "seat_d")[(k + step) % 4])
    # projecteurs aux coins
    for cx in (-1, 1):
        for cz in (-1, 1):
            x, z = cx * (hw - 0.8), cz * (hd - 0.8)
            block(b, x, z, 0.6)
            b.cylinder((x, z, 0.0), 0.2, 10.0, "stone_light", 8)
            f = Frame(b, x, z, math.atan2(-cz, -cx) + math.pi)
            f.box(0, 0, 10.0, (1.6, 0.4, 0.9), "stone_light")
            f.box(0, -0.21, 10.1, (1.4, 0.04, 0.7), "lamp")
            lights.add("Projecteur", (x - cx * 0.8, z - cz * 0.8, 10.0), 1800.0, 0.5, "#FFF4E0")
    b.blob((1.5, 2.0, 0.2), 0.13, "white")  # ballon
    bin_(b, hw - 1.2, 0.0)
    b.finish(collection)


# ---------------------------------------------------------------- le terrain de basket
def basket(collection, lot):
    """Terrain de basket en dur : revêtement bleu ciel, raquettes corail, tracés (ligne à trois points, cercles),
    deux paniers sur pied, clôture basse, bancs et éclairage."""
    b = PlaceBuilder("Terrain_Basket")
    lights = Lights(collection)
    w, d = lot["w"], lot["d"]
    hw, hd = w / 2, d / 2
    ground(b, w, d, "court_out")
    cw, cd = min(w - 3.0, 26.0), min(d - 2.0, 14.0)   # terrain (long selon X)
    ground(b, cw, cd, "court", Y_GROUND + 0.004)
    rect(b, 0, 0, cw, cd, 0.14)
    line(b, (0, -cd / 2), (0, cd / 2), 0.14)
    arc(b, (0, 0), 1.8, 0, math.tau, 0.14)
    for s in (-1, 1):
        base = s * cw / 2
        key_len = 5.8
        ground(b, key_len, 4.9, "court_key", Y_GROUND + 0.008, base - s * key_len / 2, 0.0)
        rect(b, base - s * key_len / 2, 0, key_len, 4.9, 0.14)
        arc(b, (base - s * key_len, 0), 1.8, 0, math.tau, 0.14)
        hoop_x = base - s * 1.575
        r3 = 6.75
        side = cd / 2 - 0.9                          # lignes droites du trois points, près des touches
        a = math.asin(min(1.0, side / r3))
        if s > 0:
            arc(b, (hoop_x, 0), r3, math.pi - a, math.pi + a, 0.14)
        else:
            arc(b, (hoop_x, 0), r3, -a, a, 0.14)
        edge_x = hoop_x - s * r3 * math.cos(a)
        for zz in (-side, side):
            line(b, (base, zz), (edge_x, zz), 0.14)
        # panier : poteau derrière la ligne de fond, bras, planche, cercle, filet
        px = base + s * 1.1
        block(b, px, 0.0, 0.6)
        b.cylinder((px, 0, 0.0), 0.12, 3.4, "boat_a", 8)
        b.segment_box((px, 0), (base - s * 1.2, 0), 0.12, 0.12, "boat_a", 3.3)
        bx = base - s * 1.2
        b.box((bx, 0, 2.9), (0.06, 1.8, 1.05), "white")
        rect_x = bx - s * 0.035
        for zz, y0, size in ((0.0, 3.05, (0.02, 0.6, 0.04)), (0.0, 3.47, (0.02, 0.6, 0.04))):
            b.box((rect_x, zz, y0), size, "boat_a")
        for zz in (-0.3, 0.3):
            b.box((rect_x, zz, 3.05), (0.02, 0.04, 0.46), "boat_a")
        rim_x = base - s * 1.575
        for i in range(12):
            a0 = i / 12 * math.tau
            b.box((rim_x + 0.23 * math.cos(a0), 0.23 * math.sin(a0), 3.05), (0.05, 0.13, 0.03), "rubber", -a0)
        b.cylinder((rim_x, 0, 2.65), 0.15, 0.4, "net", 10, top_radius=0.22)
    # clôture basse (poteaux et lisses), ouverte au milieu des longs côtés
    for zz in (-hd + 0.3, hd - 0.3):
        for seg in ((-hw + 0.3, -1.5), (1.5, hw - 0.3)):
            b.segment_box((seg[0], zz), (seg[1], zz), 0.06, 0.06, "stone_light", 1.1)
            b.segment_box((seg[0], zz), (seg[1], zz), 0.06, 0.06, "stone_light", 0.5)
            x = seg[0]
            while x <= seg[1] + 0.01:
                b.cylinder((x, zz, 0.0), 0.07, 1.2, "stone_light", 6)
                x += 2.0
    for xx in (-hw + 0.3, hw - 0.3):
        b.segment_box((xx, -hd + 0.3), (xx, hd - 0.3), 0.06, 0.06, "stone_light", 1.1)
    # bancs côté nord, éclairage aux angles
    for x in (-6.0, 6.0):
        bench(b, x, -hd + 1.1, 0.0, "seat_a")
    for x in (-hw + 0.6, hw - 0.6):
        for z in (-hd + 0.6, hd - 0.6):
            b.cylinder((x, z, 0.0), 0.16, 6.5, "stone_light", 8)
            b.box((x, z, 6.5), (0.7, 0.7, 0.25), "stone_light")
            b.box((x, z, 6.42), (0.55, 0.55, 0.08), "lamp")
            lights.add("Projecteur", (x, z, 6.3), 700.0, 0.4, "#FFF4E0")
    b.blob((3.0, 1.5, 0.15), 0.12, "rubber")  # ballon
    b.finish(collection)


PLACES = {"plage": plage, "parc": parc}  # (terrains de foot et de basket retirés le 1er décembre 2026)


def all_places():
    """Tous les lieux modélisés : ceux de ce module et les bâtiments (restaurants...) qui ont besoin du plan."""
    from . import loisirs, restaurants
    places = {k: (lambda f: (lambda coll, lot, city: f(coll, lot)))(f) for k, f in PLACES.items()}
    places.update(restaurants.PLACES)
    places.update(loisirs.PLACES)
    from . import commerces, ecoles, electronique, jeux, publics
    places.update(commerces.PLACES)
    places.update(jeux.PLACES)
    places.update(publics.PLACES)
    places.update(ecoles.PLACES)
    places.update(electronique.PLACES)
    return places
