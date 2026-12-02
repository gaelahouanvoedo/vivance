"""Décor animé du village AfriLife, dessiné entièrement par le code."""
import math
import random

import pygame

from afrilife.ui.characters import FAMILY, draw_person

KENTE_HEIGHT = 18


def _lerp(a, b, k):
    k = max(0.0, min(1.0, k))
    return tuple(int(a[i] + (b[i] - a[i]) * k) for i in range(3))


def _shade(color, factor):
    return tuple(max(0, min(255, int(c * factor))) for c in color)


class SavannaBackground:
    def __init__(self, size, theme):
        self.size = size
        self.theme = theme
        self.horizon = int(size[1] * 0.62)
        self.time = 0.0
        rng = random.Random(7)
        self.clouds = [[rng.uniform(0, size[0]), rng.uniform(50, 200), rng.uniform(0.7, 1.3),
                        rng.uniform(6, 14)] for _ in range(5)]
        self.birds = [[rng.uniform(0, size[0]), rng.uniform(80, 240), rng.uniform(30, 50),
                       rng.uniform(0, 6)] for _ in range(4)]
        self.base = self._build()

    # ---------- décor statique (calculé une seule fois) ----------
    def _build(self) -> pygame.Surface:
        w, h = self.size
        t = self.theme
        surf = pygame.Surface(self.size)

        for y in range(self.horizon + 40):
            pygame.draw.line(surf, _lerp(t["sky_top"], t["sky_bottom"], y / self.horizon), (0, y), (w, y))
        self._draw_sun(surf, (1120, 110), 52)

        far = [(x, self.horizon - 40 - 30 * math.sin(x / 210) - 12 * math.sin(x / 73))
               for x in range(0, w + 20, 20)]
        pygame.draw.polygon(surf, t["hills_far"], far + [(w, h), (0, h)])
        near = [(x, self.horizon - 6 * math.sin(x / 130)) for x in range(0, w + 20, 20)]
        pygame.draw.polygon(surf, t["hills_near"], near + [(w, h), (0, h)])

        for y in range(self.horizon + 10, h):
            k = (y - self.horizon) / (h - self.horizon)
            pygame.draw.line(surf, _lerp(t["ground"], t["ground_near"], k), (0, y), (w, y))
        pygame.draw.polygon(surf, t["path"], [(600, h), (860, h), (700, 560), (650, 560)])

        self._draw_baobab(surf, 1190, 565)
        self._draw_house(surf, pygame.Rect(530, 430, 240, 135))
        self._draw_hut(surf, 990, 568)
        self._draw_kente(surf)
        return surf

    def _draw_sun(self, surf, center, radius):
        glow = pygame.Surface(self.size, pygame.SRCALPHA)
        for i in range(6, 0, -1):
            pygame.draw.circle(glow, (*self.theme["sun"], 22), center, radius + i * 14)
        surf.blit(glow, (0, 0))
        pygame.draw.circle(surf, self.theme["sun"], center, radius)

    def _draw_house(self, surf, r):
        """Maison en banco peinte, avec frise de triangles."""
        wall, deco = (232, 211, 168), (181, 85, 43)
        pygame.draw.rect(surf, wall, r)
        pygame.draw.rect(surf, _shade(wall, 0.8), (r.x, r.bottom - 14, r.w, 14))
        for x in range(r.x, r.right - 10, 24):  # frise
            pygame.draw.polygon(surf, deco, [(x, r.y + 22), (x + 12, r.y + 8), (x + 24, r.y + 22)])
        pygame.draw.rect(surf, _shade(wall, 0.7), (r.x - 12, r.y - 10, r.w + 24, 14), border_radius=3)
        door = pygame.Rect(r.centerx - 22, r.bottom - 78, 44, 78)
        pygame.draw.rect(surf, (47, 111, 168), door, border_top_left_radius=22, border_top_right_radius=22)
        pygame.draw.circle(surf, (250, 210, 90), (door.right - 10, door.centery + 6), 3)
        for wx in (r.x + 28, r.right - 72):
            win = pygame.Rect(wx, r.y + 42, 44, 40)
            pygame.draw.rect(surf, (60, 40, 30), win, border_radius=4)
            pygame.draw.rect(surf, (47, 111, 168), win.inflate(-8, -8), border_radius=3)
            pygame.draw.line(surf, (60, 40, 30), win.midtop, win.midbottom, 3)

    def _draw_hut(self, surf, cx, base):
        """Case ronde au toit de chaume."""
        wall = (181, 85, 43)
        body = pygame.Rect(cx - 75, base - 95, 150, 95)
        pygame.draw.rect(surf, wall, body, border_bottom_left_radius=18, border_bottom_right_radius=18)
        pygame.draw.rect(surf, _shade(wall, 0.75), (body.x, base - 12, body.w, 12),
                         border_bottom_left_radius=18, border_bottom_right_radius=18)
        pygame.draw.rect(surf, (55, 30, 20), (cx - 20, base - 62, 40, 62),
                         border_top_left_radius=20, border_top_right_radius=20)
        roof, roof_dark = (217, 164, 65), (168, 119, 42)
        apex, left, right = (cx, base - 210), (cx - 105, base - 85), (cx + 105, base - 85)
        pygame.draw.polygon(surf, roof, [apex, left, right])
        for i in range(1, 7):
            k = i / 7
            pygame.draw.line(surf, roof_dark, apex, (left[0] + (right[0] - left[0]) * k, left[1]), 2)
        pygame.draw.line(surf, roof_dark, left, right, 4)

    def _draw_baobab(self, surf, x, base):
        trunk, leaves = (122, 90, 67), (94, 138, 58)
        pygame.draw.polygon(surf, trunk, [(x - 48, base), (x - 30, base - 150), (x - 22, base - 215),
                                          (x + 22, base - 215), (x + 30, base - 150), (x + 48, base)])
        for dx, dy in ((-70, -270), (-30, -290), (20, -295), (70, -265)):
            pygame.draw.line(surf, trunk, (x, base - 205), (x + dx, base + dy), 9)
            pygame.draw.circle(surf, leaves, (x + dx, base + dy - 8), 26)

    def _draw_kente(self, surf):
        w, h = self.size
        y = h - KENTE_HEIGHT
        colors = [self.theme[f"kente_{i}"] for i in range(1, 5)]
        x, i = 0, 0
        while x < w:
            block = 44 if i % 2 == 0 else 14
            pygame.draw.rect(surf, colors[i % 4], (x, y, block, KENTE_HEIGHT))
            pygame.draw.rect(surf, (0, 0, 0), (x + block - 3, y, 3, KENTE_HEIGHT))
            x, i = x + block, i + 1
        pygame.draw.line(surf, self.theme["accent"], (0, y), (w, y), 2)

    # ---------- animation ----------
    def update(self, dt) -> None:
        self.time += dt
        w = self.size[0]
        for cloud in self.clouds:
            cloud[0] += cloud[3] * dt
            if cloud[0] > w + 120:
                cloud[0] = -120
        for bird in self.birds:
            bird[0] += bird[2] * dt
            if bird[0] > w + 30:
                bird[0] = -30

    def _draw_cloud(self, surface, x, y, s):
        layer = pygame.Surface((220, 90), pygame.SRCALPHA)
        c = (*self.theme["cloud"], 215)
        for cx, cy, r in ((60, 55, 30), (100, 40, 38), (145, 55, 30), (100, 62, 30)):
            pygame.draw.circle(layer, c, (cx, cy), r)
        if s != 1:
            layer = pygame.transform.smoothscale(layer, (int(220 * s), int(90 * s)))
        surface.blit(layer, (x - layer.get_width() // 2, y))

    def draw(self, surface, dim: int = 0, family: bool = True) -> None:
        surface.blit(self.base, (0, 0))
        for x, y, s, _ in self.clouds:
            self._draw_cloud(surface, x, y, s)
        for x, y, _, phase in self.birds:
            flap = math.sin(self.time * 7 + phase) * 5
            pygame.draw.lines(surface, self.theme["silhouette"], False,
                              [(x - 9, y - flap), (x, y), (x + 9, y - flap)], 2)
        if family:
            for person in FAMILY:
                draw_person(surface, person, self.time)
        if dim:
            veil = pygame.Surface(self.size, pygame.SRCALPHA)
            veil.fill((0, 0, 0, dim))
            surface.blit(veil, (0, 0))
