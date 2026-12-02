"""Taxi de ville : berline trois volumes des années 80, modélisée (pas un assemblage de pavés).

Carrosserie découpée dans un profil de côté (passages de roues arrondis, capot et malle plongeants), extrudée en
largeur, arêtes adoucies (biseau) ; habitacle qui se rétrécit vers le toit, vitres encastrées entourées de leur
cadre noir. Livrée : portières, toit et malle jaunes ; capot, ailes avant, arrière et montants noirs ; bande noire
le long des portes ; galerie de toit et lumineux taxi. Repère Blender : l'avant vers +Y (le jeu : -Z), origine au
sol, au centre ; dimensions réelles (4,2 m).
"""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector

from .common import material

YELLOW, BLACK, GLASS, CHROME = "taxi", "taxi_black", "glass", "chrome"
LAMP, TAIL, AMBER, TYRE, GRILLE = "lamp", "taillight", "amber", "tyre", "taxi_black"

HALF = 0.85           # demi-largeur de la caisse
SILL = 0.30           # bas de caisse
FRONT_AXLE, REAR_AXLE = 1.30, -1.27
WHEEL_R, ARCH_R = 0.31, 0.39
DOOR_FRONT, DOOR_REAR = 0.98, -0.86   # portières jaunes entre ces deux plans (Y)
BELT = 0.89           # ligne de ceinture (bas des vitres)
ROOF = 1.37


class Part:
    """Une pièce en bmesh, avec ses matériaux (indices dans la liste commune du véhicule)."""

    def __init__(self, car):
        self.car = car
        self.bm = bmesh.new()

    def mat(self, face, name):
        face.material_index = self.car.slot(name)


class Car:
    def __init__(self):
        self.materials = []
        self.parts = []

    def slot(self, name):
        if name not in self.materials:
            self.materials.append(name)
        return self.materials.index(name)

    def part(self):
        p = Part(self)
        self.parts.append(p)
        return p

    def finish(self, collection, name):
        """Toutes les pièces dans un seul maillage (un objet, un fichier)."""
        mesh = bpy.data.meshes.new(name)
        merged = bmesh.new()
        for p in self.parts:
            tmp = bpy.data.meshes.new("_tmp")
            p.bm.to_mesh(tmp)
            merged.from_mesh(tmp)
            bpy.data.meshes.remove(tmp)
            p.bm.free()
        bmesh.ops.recalc_face_normals(merged, faces=merged.faces)
        merged.to_mesh(mesh)
        merged.free()
        for m in self.materials:
            mesh.materials.append(material(m))
        for poly in mesh.polygons:
            poly.use_smooth = False
        obj = bpy.data.objects.new(name, mesh)
        collection.objects.link(obj)
        return obj


# ---------------------------------------------------------------- outils
def arc(cy, cz, r, a0, a1, steps):
    return [(cy + r * math.cos(a0 + (a1 - a0) * i / steps), cz + r * math.sin(a0 + (a1 - a0) * i / steps))
            for i in range(steps + 1)]


def extrude_profile(part, profile, half, color, taper_above=None, taper=1.0):
    """Profil (y, z) vu de côté, extrudé de x = -half à +half. Au-dessus de taper_above, la largeur se resserre
    progressivement jusqu'à « taper » au point le plus haut (montants inclinés vers l'intérieur)."""
    bm = part.bm
    top = max(z for _, z in profile)
    left = [bm.verts.new((-half, y, z)) for y, z in profile]
    right = [bm.verts.new((half, y, z)) for y, z in profile]
    if taper_above is not None:
        for v in left + right:
            if v.co.z > taper_above:
                k = (v.co.z - taper_above) / max(top - taper_above, 1e-4)
                v.co.x *= 1.0 - (1.0 - taper) * k
    faces = [bm.faces.new(left), bm.faces.new(list(reversed(right)))]
    n = len(profile)
    for i in range(n):
        j = (i + 1) % n
        faces.append(bm.faces.new((left[i], left[j], right[j], right[i])))
    for f in faces:
        part.mat(f, color)
    return faces


def bevel(part, width, segments=2, angle=30.0):
    """Arêtes vives adoucies (celles dont l'angle dépasse « angle »)."""
    bm = part.bm
    bm.normal_update()
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and
             e.calc_face_angle(0.0) > math.radians(angle)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, segments=segments, profile=0.5, affect="EDGES",
                        clamp_overlap=True)


def bisect(part, co, no):
    bm = part.bm
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=co, plane_no=no)


def box(part, center, size, color, bevel_width=0.0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation(center) @ Matrix.Diagonal((*size, 1.0)))
    if bevel_width > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel_width, segments=2, profile=0.5, affect="EDGES",
                        clamp_overlap=True)
    _merge(part, bm, color)


def cylinder_x(part, center, radius, width, color, segments=20, bevel_width=0.0):
    """Cylindre d'axe X (roues, enjoliveurs)."""
    bm = bmesh.new()
    m = Matrix.Translation(center) @ Matrix.Rotation(math.pi / 2, 4, "Y")
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=width, matrix=m)
    if bevel_width > 0:
        rims = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(60)]
        bmesh.ops.bevel(bm, geom=rims, offset=bevel_width, segments=2, profile=0.5, affect="EDGES", clamp_overlap=True)
    _merge(part, bm, color)


def _merge(part, bm, color):
    index = part.car.slot(color)
    for f in bm.faces:
        f.material_index = index
    tmp = bpy.data.meshes.new("_tmp")
    bm.to_mesh(tmp)
    bm.free()
    part.bm.from_mesh(tmp)
    bpy.data.meshes.remove(tmp)


def panel(part, corners, color, out):
    """Plaque fine posée sur une face (vitre, feu, poignée...) : quatre coins, décalée de « out » (vecteur)."""
    bm = part.bm
    a = [bm.verts.new(Vector(c) + out) for c in corners]
    b = [bm.verts.new(Vector(c) + out * 0.2) for c in corners]
    faces = [bm.faces.new(a), bm.faces.new(list(reversed(b)))]
    for i in range(4):
        j = (i + 1) % 4
        faces.append(bm.faces.new((a[i], b[i], b[j], a[j])))
    for f in faces:
        part.mat(f, color)


# ---------------------------------------------------------------- le taxi
def body(car):
    """Caisse : profil de côté avec passages de roues, capot et malle, extrudé puis biseauté ; livrée bicolore."""
    p = car.part()
    profile = [(-2.06, SILL + 0.06), (-2.10, 0.46), (-2.10, 0.74), (-2.04, 0.83), (-1.30, 0.87), (DOOR_REAR, BELT),
               (DOOR_FRONT, BELT), (1.25, 0.86), (2.00, 0.79), (2.11, 0.72), (2.12, 0.46), (2.07, SILL + 0.06)]
    # Dessous de caisse : de l'avant vers l'arrière, en épousant les passages de roues.
    under = [(FRONT_AXLE + ARCH_R, SILL)] + arc(FRONT_AXLE, WHEEL_R, ARCH_R, 0.0, math.pi, 10)[1:-1] + \
            [(FRONT_AXLE - ARCH_R, SILL), (REAR_AXLE + ARCH_R, SILL)] + \
            arc(REAR_AXLE, WHEEL_R, ARCH_R, 0.0, math.pi, 10)[1:-1] + [(REAR_AXLE - ARCH_R, SILL)]
    outline = profile + under
    # Sens trigonométrique vu de -X (gauche) : on le remet dans l'ordre (arrière bas -> arrière haut -> ... -> dessous).
    extrude_profile(p, outline, HALF, BLACK)
    bevel(p, 0.035, 2, 25.0)
    # Livrée : coupes aux bords des portières, puis couleur selon la position et l'orientation de chaque face.
    bisect(p, (0, DOOR_FRONT, 0), (0, 1, 0))
    bisect(p, (0, DOOR_REAR, 0), (0, 1, 0))
    bisect(p, (0, -1.32, 0), (0, 1, 0))  # couvercle de malle
    p.bm.normal_update()
    for f in p.bm.faces:
        c = f.calc_center_median()
        n = f.normal
        if DOOR_REAR < c.y < DOOR_FRONT and c.z > SILL + 0.05 and abs(n.x) > 0.5:
            p.mat(f, YELLOW)                     # portières (le bas de caisse et le dessus restent noirs)
        elif c.y < -1.32 and abs(n.z) > 0.6 and c.z > 0.7:
            p.mat(f, YELLOW)                     # malle
        else:
            p.mat(f, BLACK)


def cabin(car):
    """Habitacle : pare-brise et lunette inclinés, montants resserrés vers le toit ; vitres encastrées."""
    p = car.part()
    outline = [(DOOR_FRONT - 0.02, BELT), (0.34, ROOF), (-0.52, ROOF), (-1.18, BELT)]
    extrude_profile(p, outline, 0.80, BLACK, taper_above=BELT, taper=0.84)
    bevel(p, 0.03, 2, 20.0)
    for f in p.bm.faces:
        if f.normal.z > 0.9 and f.calc_center_median().z > ROOF - 0.02:
            p.mat(f, YELLOW)                     # pavillon
    glass(car)


def glass(car):
    """Vitres posées sur l'habitacle, en retrait de leur cadre noir (pare-brise, lunette, vitres latérales)."""
    p = car.part()
    top_half = 0.80 * 0.84
    # Pare-brise : de la base (y 0.96, z belt) au haut (y 0.34, z roof), inset de 6 cm.
    def lerp(a, b, t):
        return a + (b - a) * t
    ws = [(0.92, BELT + 0.04, 0.72), (0.92, BELT + 0.04, -0.72), (0.40, ROOF - 0.05, -top_half + 0.06),
          (0.40, ROOF - 0.05, top_half - 0.06)]
    n = Vector((0, 0.47, 0.62)).normalized()  # normale du pare-brise (vers l'avant et le haut)
    panel(p, [(x, y, z) for y, z, x in ws], GLASS, n * 0.012)
    rw = [(-1.12, BELT + 0.04, -0.70), (-1.12, BELT + 0.04, 0.70), (-0.58, ROOF - 0.05, top_half - 0.07),
          (-0.58, ROOF - 0.05, -top_half + 0.07)]
    n = Vector((0, -0.47, 0.66)).normalized()
    panel(p, [(x, y, z) for y, z, x in rw], GLASS, n * 0.012)
    # Vitres latérales : avant et arrière, séparées par le montant milieu (pilier B).
    for side in (-1, 1):
        def side_x(z):  # largeur de l'habitacle à cette hauteur (resserrement)
            k = (z - BELT) / (ROOF - BELT)
            return side * 0.80 * (1.0 - 0.16 * k)
        out = Vector((side * 0.014, 0, 0.002))
        z0, z1 = BELT + 0.05, ROOF - 0.07
        front = [(0.86, z0), (0.36, z1), (-0.06, z1), (-0.06, z0)]
        rear = [(-0.18, z0), (-0.18, z1), (-0.50, z1), (-1.02, z0)]
        for quad in (front, rear):
            pts = [(side_x(z), y, z) for y, z in quad]
            if side < 0:
                pts = pts[::-1]
            panel(p, pts, GLASS, out)


def details(car):
    p = car.part()
    # Bande noire le long des portières, poignées, joints de portes.
    for s in (-1, 1):
        x = s * (HALF + 0.004)
        box(p, (x, (DOOR_FRONT + DOOR_REAR) / 2, 0.57), (0.012, DOOR_FRONT - DOOR_REAR, 0.07), BLACK)
        box(p, (x, -0.08, 0.6), (0.012, 0.012, 0.56), BLACK)          # joint entre les deux portières
        for y in (0.42, -0.5):
            box(p, (x * 1.002, y, 0.79), (0.02, 0.15, 0.03), CHROME, 0.006)
        # Rétroviseur sur son pied.
        box(p, (s * 0.9, 0.86, BELT + 0.06), (0.1, 0.05, 0.04), BLACK)
        box(p, (s * 0.97, 0.86, BELT + 0.1), (0.1, 0.07, 0.09), BLACK, 0.015)
    # Pare-chocs (noirs, arrondis), calandre chromée, phares, feux arrière.
    for y in (2.15, -2.13):
        box(p, (0, y, 0.40), (1.74, 0.12, 0.15), BLACK, 0.03)
        for s in (-1, 1):
            box(p, (s * 0.83, y - math.copysign(0.12, y), 0.40), (0.1, 0.26, 0.15), BLACK, 0.03)  # coins
    box(p, (0, 2.115, 0.6), (0.72, 0.03, 0.17), CHROME, 0.008)
    for x in (-0.2, 0.0, 0.2):
        box(p, (x, 2.125, 0.6), (0.012, 0.02, 0.14), BLACK)
    for s in (-1, 1):
        box(p, (s * 0.6, 2.115, 0.6), (0.34, 0.03, 0.17), LAMP, 0.01)
        box(p, (s * 0.83, 2.10, 0.6), (0.06, 0.03, 0.17), AMBER, 0.005)
        box(p, (s * 0.62, -2.105, 0.6), (0.36, 0.03, 0.2), TAIL, 0.01)
        box(p, (s * 0.38, -2.105, 0.6), (0.12, 0.03, 0.2), AMBER, 0.005)
    box(p, (0, -2.11, 0.6), (0.5, 0.02, 0.13), BLACK)  # plaque (sans inscription)
    # Galerie de toit : deux longerons sur pieds, deux barres ; lumineux taxi à l'avant du toit.
    top = 0.80 * 0.84
    for s in (-1, 1):
        box(p, (s * (top - 0.08), -0.08, ROOF + 0.07), (0.035, 0.95, 0.035), BLACK, 0.008)
        for y in (0.3, -0.48):
            box(p, (s * (top - 0.08), y, ROOF + 0.03), (0.04, 0.05, 0.06), BLACK)
    for y in (0.18, -0.36):
        box(p, (0, y, ROOF + 0.1), (2 * top - 0.08, 0.04, 0.03), BLACK, 0.008)
    box(p, (0, 0.24, ROOF + 0.02), (0.36, 0.17, 0.13), YELLOW, 0.02)
    box(p, (0, 0.325, ROOF + 0.08), (0.24, 0.01, 0.05), BLACK)


def wheels(car):
    p = car.part()
    for y in (FRONT_AXLE, REAR_AXLE):
        for s in (-1, 1):
            c = Vector((s * 0.76, y, WHEEL_R))
            cylinder_x(p, c, WHEEL_R, 0.2, TYRE, 22, 0.04)
            cylinder_x(p, c + Vector((s * 0.07, 0, 0)), 0.19, 0.08, CHROME, 18, 0.015)   # enjoliveur
            cylinder_x(p, c + Vector((s * 0.115, 0, 0)), 0.05, 0.02, BLACK, 10)          # moyeu
            # Fond du passage de roue (sombre), pour ne pas voir à travers la caisse.
            cylinder_x(p, Vector((s * 0.55, y, WHEEL_R)), ARCH_R - 0.01, 0.5, TYRE, 16)


def build(collection, name="taxi"):
    car = Car()
    body(car)
    cabin(car)
    details(car)
    wheels(car)
    return [car.finish(collection, name)]
