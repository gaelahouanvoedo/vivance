"""Personnages AfriLife dessinés en formes simples, avec respiration et clignement des yeux."""
import math
from dataclasses import dataclass

import pygame


@dataclass
class Person:
    x: int
    y: int          # position des pieds
    scale: float
    skin: tuple
    outfit: tuple   # couleur du pagne / boubou
    pattern: tuple  # motif wax
    hair: tuple
    headwrap: bool = False
    phase: float = 0.0


FAMILY = [
    Person(640, 650, 1.15, (92, 58, 38), (108, 52, 131), (240, 200, 80), (25, 18, 14), phase=0.4),
    Person(760, 655, 1.3, (120, 76, 48), (31, 111, 139), (242, 193, 78), (20, 14, 10), phase=1.3),
    Person(850, 658, 1.22, (138, 90, 58), (192, 57, 43), (247, 215, 116), (20, 14, 10),
           headwrap=True, phase=2.1),
    Person(925, 664, 0.85, (110, 70, 45), (46, 139, 87), (255, 255, 255), (20, 14, 10), phase=3.0),
]


def draw_person(surf, p: Person, t: float) -> None:
    s, x, y = p.scale, p.x, p.y
    bob = math.sin(t * 2.2 + p.phase) * 2 * s

    pygame.draw.ellipse(surf, (140, 100, 50), (x - 24 * s, y - 6 * s, 48 * s, 12 * s))
    for lx in (x - 10 * s, x + 2 * s):
        pygame.draw.rect(surf, (45, 32, 26), (lx, y - 36 * s, 8 * s, 34 * s), border_radius=3)

    by = y - 34 * s + bob
    arm_w = max(3, int(7 * s))
    pygame.draw.line(surf, p.skin, (x - 15 * s, by - 44 * s), (x - 24 * s, by - 6 * s), arm_w)
    pygame.draw.line(surf, p.skin, (x + 15 * s, by - 44 * s), (x + 24 * s, by - 6 * s), arm_w)

    body = pygame.Rect(x - 18 * s, by - 54 * s, 36 * s, 58 * s)
    pygame.draw.rect(surf, p.outfit, body, border_radius=int(12 * s))
    for i in range(3):
        for j in range(4):
            pygame.draw.circle(surf, p.pattern,
                               (body.x + 8 * s + i * 10 * s, body.y + 10 * s + j * 12 * s),
                               max(1, int(2.5 * s)))

    hy = body.y - 15 * s
    pygame.draw.circle(surf, p.skin, (x, hy), 16 * s)
    if p.headwrap:
        pygame.draw.ellipse(surf, p.outfit, (x - 20 * s, hy - 34 * s, 40 * s, 28 * s))
        pygame.draw.circle(surf, p.pattern, (x + 12 * s, hy - 28 * s), 6 * s)
    else:
        pygame.draw.circle(surf, p.hair, (x, hy - 5 * s), 16 * s,
                           draw_top_left=True, draw_top_right=True)

    eye = (30, 20, 15)
    blinking = (t + p.phase) % 4.0 < 0.13
    for ex in (x - 5 * s, x + 5 * s):
        if blinking:
            pygame.draw.line(surf, eye, (ex - 2 * s, hy), (ex + 2 * s, hy), 2)
        else:
            pygame.draw.circle(surf, eye, (ex, hy), max(2, int(2.2 * s)))
    pygame.draw.arc(surf, eye, (x - 5 * s, hy + 1 * s, 10 * s, 8 * s), math.pi * 1.1, math.pi * 1.9, 2)
