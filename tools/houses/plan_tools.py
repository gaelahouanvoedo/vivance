"""Outils communs des plans de maisons (data/houses/<id>.json) : murs, portes, fenêtres, meubles, sols, escaliers ;
vérification des orientations des meubles ; écriture ; maison en miroir (duplex).

Grille de 1 m, cases (x, z) ; une arête horizontale (x, z) va de (x, z) à (x + 1, z), une verticale de (x, z) à
(x, z + 1). Meubles : rotation 0 = dos vers -Z (l'avant regarde +Z), 1 = dos vers +X, 2 = dos vers +Z, 3 = dos vers -X.
"""
import json
import os

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
WALL_BACKED = {"tv_stand", "fridge", "kitchen_counter", "kitchen_sink", "stove", "bookshelf", "wardrobe", "dresser",
               "bed_double", "bed_single", "nightstand", "toilet", "bathroom_sink", "desk", "shower", "bathtub"}
FRONT = {0: (0, 1), 1: (-1, 0), 2: (0, -1), 3: (1, 0)}


class Plan:
    def __init__(self, width, depth, levels=2, level_height=3.3, house=None, model=None):
        self.width, self.depth, self.levels, self.level_height = width, depth, levels, level_height
        self.house = house  # (x0, x1, z0, z1) : cases de la maison (pour les vérifications)
        self.model = model
        self.walls = {}      # (x, z, horizontal, level) -> {"open": ...}
        self.furniture = []
        self.floors = [dict() for _ in range(levels)]
        self.stairs = []
        self.gates = []
        self.water = []
        self.solids = []

    # -------------------------------------------------- structure
    def line(self, x0, z0, x1, z1, level):
        if z0 == z1:
            for x in range(min(x0, x1), max(x0, x1)):
                self.walls.setdefault((x, z0, True, level), {"open": ""})
        else:
            for z in range(min(z0, z1), max(z0, z1)):
                self.walls.setdefault((x0, z, False, level), {"open": ""})

    def room(self, x0, z0, x1, z1, level):
        self.line(x0, z0, x1, z0, level)
        self.line(x0, z1, x1, z1, level)
        self.line(x0, z0, x0, z1, level)
        self.line(x1, z0, x1, z1, level)

    def opening(self, x, z, horizontal, level, kind):
        key = (x, z, horizontal, level)
        assert key in self.walls, f"pas de mur en {key}"
        self.walls[key]["open"] = kind

    def stair(self, x, z, rot, level=0, length=4):
        self.stairs.append({"x": x, "z": z, "rot": rot, "l": level, "len": length})

    def gate(self, x0, x1):
        """Portail de la clôture : cases [x0, x1) du rang côté rue. Une parcelle avec portails est clôturée : le jeu ne
        laisse entrer et sortir que par eux."""
        self.gates.append({"x0": x0, "x1": x1})

    def pool(self, x0, z0, x1, z1):
        """Bassin (piscine) : cases [x0, x1) × [z0, z1) du rez-de-chaussée, infranchissables à pied."""
        self.water.append({"x0": x0, "z0": z0, "x1": x1, "z1": z1})

    def solid(self, x0, z0, x1, z1):
        """Volume plein du décor modélisé (local technique...) : cases [x0, x1) × [z0, z1) infranchissables."""
        self.solids.append({"x0": x0, "z0": z0, "x1": x1, "z1": z1})

    def put(self, id_, x, z, rot, w, d, level):
        self.furniture.append({"id": id_, "x": x, "z": z, "rot": rot, "w": w, "d": d, "l": level})

    def floor(self, x0, z0, x1, z1, id_, level):
        for z in range(z0, z1):
            for x in range(x0, x1):
                self.floors[level].setdefault(id_, []).append(z * self.width + x)

    # -------------------------------------------------- miroir (gauche <-> droite) : l'autre moitié d'un duplex
    def mirrored(self, model=None):
        m = Plan(self.width, self.depth, self.levels, self.level_height,
                 (self.width - self.house[1], self.width - self.house[0], self.house[2], self.house[3]) if self.house else None,
                 model)
        for (x, z, h, l), v in self.walls.items():
            m.walls[((self.width - 1 - x) if h else (self.width - x), z, h, l)] = dict(v)
        swap = {0: 0, 1: 3, 2: 2, 3: 1}
        for f in self.furniture:
            sx = f["w"] if f["rot"] % 2 == 0 else f["d"]
            m.furniture.append({**f, "x": self.width - f["x"] - sx, "rot": swap[f["rot"]]})
        for level, layer in enumerate(self.floors):
            for id_, cells in layer.items():
                m.floors[level][id_] = sorted(z * self.width + (self.width - 1 - x) for z, x in (divmod(c, self.width) for c in cells))
        for st in self.stairs:
            m.stairs.append({**st, "x": self.width - 1 - st["x"], "rot": swap[st["rot"]]})
        m.gates = [{"x0": self.width - g["x1"], "x1": self.width - g["x0"]} for g in self.gates]
        return m

    # -------------------------------------------------- vérifications
    def _span(self, f):
        return (f["w"], f["d"]) if f["rot"] % 2 == 0 else (f["d"], f["w"])

    def _back_edges(self, f):
        sx, sz = self._span(f)
        x, z, r = f["x"], f["z"], f["rot"]
        if r == 0:
            return [(x + i, z, True) for i in range(sx)]
        if r == 2:
            return [(x + i, z + sz, True) for i in range(sx)]
        if r == 1:
            return [(x + sx, z + k, False) for k in range(sz)]
        return [(x, z + k, False) for k in range(sz)]

    def _occupant(self, cx, cz, level):
        for g in self.furniture:
            sx, sz = self._span(g)
            if g["l"] == level and g["x"] <= cx < g["x"] + sx and g["z"] <= cz < g["z"] + sz:
                return g["id"]
        return None

    def orientation_problems(self):
        """Meubles mal tournés : dos pas contre un mur, chaise qui ne regarde pas sa table, siège tourné vers un mur."""
        problems = []
        for f in self.furniture:
            lv = f["l"]
            if f["id"] in WALL_BACKED and not all((x, z, h, lv) in self.walls for x, z, h in self._back_edges(f)):
                problems.append(f"{f['id']} ({f['x']}, {f['z']}) niveau {lv} : dos pas contre un mur (rotation {f['rot']})")
            dx, dz = FRONT[f["rot"]]
            sx, sz = self._span(f)
            if f["id"] == "chair" and self._occupant(f["x"] + dx, f["z"] + dz, lv) != "dining_table":
                problems.append(f"chaise ({f['x']}, {f['z']}) niveau {lv} : ne regarde pas la table")
            if f["id"] in ("sofa", "armchair") and self.house:
                cx = f["x"] + (sx // 2 if dx == 0 else (sx if dx > 0 else -1))
                cz = f["z"] + (sz // 2 if dz == 0 else (sz if dz > 0 else -1))
                x0, x1, z0, z1 = self.house
                if not (x0 <= cx < x1 and z0 <= cz < z1):
                    problems.append(f"{f['id']} ({f['x']}, {f['z']}) niveau {lv} : regarde dehors / un mur")
        return problems

    # -------------------------------------------------- écriture
    def write(self, name):
        out = {"version": 2, "width": self.width, "depth": self.depth, "levels": self.levels, "level_height": self.level_height}
        if self.model:
            out["model"] = self.model
        out["walls"] = [{"x": x, "z": z, "h": h, "open": v["open"], **({"l": l} if l else {})} for (x, z, h, l), v in sorted(self.walls.items())]
        out["furniture"] = self.furniture
        out["floors"] = self.floors[0]
        out["floors_up"] = self.floors[1:]
        out["stairs"] = self.stairs
        if self.gates:
            out["gates"] = self.gates
        if self.water:
            out["water"] = self.water
        if self.solids:
            out["solids"] = self.solids
        import ameublement   # style d'ameublement de la maison (standing, famille, architecture)
        ameublement.apply(name, out)
        path = os.path.join(ROOT, "data", "houses", name + ".json")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            json.dump(out, f, ensure_ascii=False, indent=1)
        problems = self.orientation_problems()
        print(f"{path} : {len(out['walls'])} murs, {len(self.furniture)} meubles, {self.levels} niveaux, {len(self.stairs)} escalier(s)")
        print("  orientations :", "toutes justes" if not problems else "\n    " + "\n    ".join(problems))
        return not problems
