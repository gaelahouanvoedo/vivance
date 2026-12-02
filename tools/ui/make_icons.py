"""Génère les icônes d'interface d'AfriLife (assets/ui/*.png) : python tools/ui/make_icons.py"""
import os
import pygame

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "ui")
GOLD = (245, 184, 61)
DARK = (13, 23, 20)


def dice(size=128):
    """Dé arrondi doré, face « cinq », dessiné en 4x puis réduit (bords lissés)."""
    big = size * 4
    surf = pygame.Surface((big, big), pygame.SRCALPHA)
    pad = big // 10
    pygame.draw.rect(surf, GOLD, (pad, pad, big - 2 * pad, big - 2 * pad), border_radius=big // 5)
    r = big // 13
    c, lo, hi = big // 2, big // 2 - big // 4, big // 2 + big // 4
    for x, y in ((lo, lo), (hi, lo), (c, c), (lo, hi), (hi, hi)):
        pygame.draw.circle(surf, DARK, (x, y), r)
    return pygame.transform.smoothscale(surf, (size, size))


WHITE = (255, 255, 255)


def _canvas(size):
    return pygame.Surface((size * 4, size * 4), pygame.SRCALPHA), size * 4


def aspiration_icon(name, size=128):
    """Pictogrammes blancs des aspirations (posés sur une pastille de couleur par l'interface)."""
    s, b = _canvas(size)
    c = b // 2
    u = b / 16  # unité de dessin
    w = int(u * 1.1)
    if name == "fortune":
        for i in range(3):
            y = int(c + u * 3 - i * u * 2.4)
            pygame.draw.ellipse(s, WHITE, (c - u * 5, y - u * 1.6, u * 10, u * 3.2))
            pygame.draw.ellipse(s, (0, 0, 0, 0), (c - u * 3.6, y - u * 0.8, u * 7.2, u * 1.6), w)
    elif name == "love":
        pygame.draw.circle(s, WHITE, (int(c - u * 2.6), int(c - u * 1.5)), int(u * 3.3))
        pygame.draw.circle(s, WHITE, (int(c + u * 2.6), int(c - u * 1.5)), int(u * 3.3))
        pygame.draw.polygon(s, WHITE, [(c - u * 5.8, c - u * 0.6), (c + u * 5.8, c - u * 0.6), (c, c + u * 6)])
    elif name == "family":
        for dx, r, h in ((-u * 4, 1.6, 5), (u * 4, 1.6, 5), (0, 1.2, 3.6)):
            top = c - u * 3 + (u * 1.4 if r < 1.5 else 0)
            pygame.draw.circle(s, WHITE, (int(c + dx), int(top)), int(u * r))
            pygame.draw.rect(s, WHITE, (c + dx - u * r * 1.2, top + u * r * 1.3, u * r * 2.4, u * h), border_radius=int(u))
    elif name == "music":
        pygame.draw.ellipse(s, WHITE, (c - u * 5, c + u * 2, u * 5, u * 3.6))
        pygame.draw.rect(s, WHITE, (c - u * 0.9, c - u * 5.5, u * 1.3, u * 9.5))
        pygame.draw.polygon(s, WHITE, [(c - u * 0.9, c - u * 5.5), (c + u * 4.5, c - u * 3.5), (c + u * 4.5, c - u * 1.4), (c, c - u * 3)])
    elif name == "art":
        pygame.draw.ellipse(s, WHITE, (c - u * 6, c - u * 4.5, u * 12, u * 9.5))
        for dx, dy in ((-3, -1.5), (0, -2.8), (3, -1.5)):
            pygame.draw.circle(s, (0, 0, 0, 0), (int(c + u * dx), int(c + u * dy)), int(u * 1.1))
        pygame.draw.circle(s, (0, 0, 0, 0), (int(c + u * 2.4), int(c + u * 2.2)), int(u * 1.5))
    elif name == "chef":
        for dx in (-3, 0, 3):
            pygame.draw.circle(s, WHITE, (int(c + u * dx), int(c - u * 2)), int(u * 2.8))
        pygame.draw.rect(s, WHITE, (c - u * 4, c - u * 1, u * 8, u * 4.5))
        pygame.draw.rect(s, WHITE, (c - u * 4.4, c + u * 4, u * 8.8, u * 1.6), border_radius=int(u * 0.6))
    elif name == "sport":
        pygame.draw.rect(s, WHITE, (c - u * 4, c - u * 6, u * 8, u * 5.5), border_bottom_left_radius=int(u * 4), border_bottom_right_radius=int(u * 4))
        pygame.draw.circle(s, WHITE, (int(c - u * 4.4), int(c - u * 4)), int(u * 2), w)
        pygame.draw.circle(s, WHITE, (int(c + u * 4.4), int(c - u * 4)), int(u * 2), w)
        pygame.draw.rect(s, WHITE, (c - u * 0.8, c - u * 1, u * 1.6, u * 4))
        pygame.draw.rect(s, WHITE, (c - u * 3.5, c + u * 3, u * 7, u * 2), border_radius=int(u * 0.6))
    elif name == "mind":
        pygame.draw.circle(s, WHITE, (c, int(c - u * 1.8)), int(u * 4.5))
        pygame.draw.rect(s, WHITE, (c - u * 2.4, c + u * 1.5, u * 4.8, u * 2.6))
        pygame.draw.rect(s, WHITE, (c - u * 2, c + u * 4.6, u * 4, u * 1.2), border_radius=int(u * 0.6))
    elif name == "community":
        for angle in range(0, 360, 72):
            import math
            x = c + math.cos(math.radians(angle - 90)) * u * 4.4
            y = c + math.sin(math.radians(angle - 90)) * u * 4.4
            pygame.draw.circle(s, WHITE, (int(x), int(y)), int(u * 1.7))
        pygame.draw.circle(s, WHITE, (c, c), int(u * 1.6))
    elif name == "explorer":
        pygame.draw.circle(s, WHITE, (c, c), int(u * 6.2), w)
        pygame.draw.polygon(s, WHITE, [(c, c - u * 5), (c + u * 1.6, c), (c, c + u * 5), (c - u * 1.6, c)])
        pygame.draw.circle(s, (0, 0, 0, 0), (c, c), int(u * 0.8))
    return pygame.transform.smoothscale(s, (size, size))


def chevron(size=32):
    """Flèche du menu déroulant (accent foncé #8A5FAE), traits arrondis."""
    s = pygame.Surface((size * 4, size * 4), pygame.SRCALPHA)
    b = size * 4
    w = int(b * 0.12)
    points = [(b * 0.25, b * 0.38), (b * 0.5, b * 0.63), (b * 0.75, b * 0.38)]
    pygame.draw.lines(s, (138, 95, 174), False, points, w)
    for p in (points[0], points[2], points[1]):
        pygame.draw.circle(s, (138, 95, 174), (int(p[0]), int(p[1])), w // 2)
    return pygame.transform.smoothscale(s, (size, size))


ASPIRATIONS = ["fortune", "love", "family", "music", "art", "chef", "sport", "mind", "community", "explorer"]

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    # Logo du jeu : tools/ui/build_logo.py.
    pygame.image.save(dice(), os.path.join(OUT, "dice.png"))
    pygame.image.save(chevron(), os.path.join(OUT, "chevron-down.png"))
    os.makedirs(os.path.join(OUT, "aspirations"), exist_ok=True)
    for name in ASPIRATIONS:
        pygame.image.save(aspiration_icon(name), os.path.join(OUT, "aspirations", name + ".png"))
    print("icônes générées dans", os.path.abspath(OUT))
