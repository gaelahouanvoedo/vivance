"""Bouteilles modelées (profil tourné, pas un simple cylindre) : champagne (épaules douces, col long, coiffe dorée),
vin (épaules marquées, capsule), spiritueux carré (whisky), rhum (rond trapu), gin (droit, bouchon de bois), liqueur
(fiole), eau minérale, canette de soda ; étiquettes. Utilisées par les bars, la boîte de nuit, les frigos."""
import math

from .common import PALETTE

PALETTE.update({
    "glass_green_dark": "#1F3A2A", "glass_wine": "#3A1E24", "glass_amber": "#B8742A", "glass_clear": "#CFE6EE",
    "glass_teal": "#3F9AA0", "glass_brown": "#5A3A22", "foil_gold": "#D8B04C", "cork": "#B98B5A", "label_cream": "#F1E7D2",
    "label_black": "#1E1E22", "label_red": "#B8433C", "cap_red": "#C8453C", "cap_silver": "#C9CED3", "can_red": "#D2343A",
    "can_green": "#3E9A4E", "can_orange": "#F08A24", "can_blue": "#2F6FC0", "liquor_berry": "#8A2E5A",
})


def _lathe(b, x, z, y, profile, color, n=10):
    """Profil tourné : profile = [(hauteur, rayon)] du bas vers le haut ; tronçons coniques empilés."""
    for (h0, r0), (h1, r1) in zip(profile, profile[1:]):
        if h1 > h0:
            b.cylinder((x, z, y + h0), r0, h1 - h0, color, n, top_radius=r1)


def bottle(b, x, z, y, kind, s=1.0, rot=0.0):
    """Une bouteille posée en (x, z) à la hauteur y ; kind : champagne, wine, red_wine, whisky, rum, gin, liqueur, water,
    can_red, can_green, can_orange, can_blue ; s : échelle."""
    S = lambda v: v * s
    if kind == "champagne":
        _lathe(b, x, z, y, [(0, S(0.045)), (S(0.2), S(0.045)), (S(0.26), S(0.03)), (S(0.29), S(0.016)), (S(0.33), S(0.015))], "glass_green_dark")
        _lathe(b, x, z, y, [(S(0.26), S(0.031)), (S(0.29), S(0.017)), (S(0.35), S(0.017))], "foil_gold")
        b.cylinder((x, z, y + S(0.06)), S(0.046), S(0.08), "label_cream", 10)
    elif kind in ("wine", "red_wine"):
        glass = "glass_wine" if kind == "red_wine" else "glass_green_dark"
        _lathe(b, x, z, y, [(0, S(0.037)), (S(0.2), S(0.037)), (S(0.22), S(0.03)), (S(0.24), S(0.013)), (S(0.31), S(0.013))], glass)
        b.cylinder((x, z, y + S(0.29)), S(0.014), S(0.035), "cap_red" if kind == "red_wine" else "foil_gold", 8)
        b.cylinder((x, z, y + S(0.05)), S(0.038), S(0.09), "label_cream", 10)
    elif kind == "whisky":
        b.box((x, z, y), (S(0.08), S(0.08), S(0.2)), "glass_amber", rot)
        b.box((x, z, y + S(0.05)), (S(0.082), S(0.082), S(0.08)), "label_black", rot)
        _lathe(b, x, z, y + S(0.2), [(0, S(0.03)), (S(0.03), S(0.015)), (S(0.06), S(0.015))], "glass_amber")
        b.cylinder((x, z, y + S(0.26)), S(0.018), S(0.03), "label_black", 8)
    elif kind == "rum":
        _lathe(b, x, z, y, [(0, S(0.042)), (S(0.15), S(0.042)), (S(0.19), S(0.022)), (S(0.24), S(0.014))], "glass_brown")
        b.cylinder((x, z, y + S(0.04)), S(0.043), S(0.07), "label_red", 10)
        b.cylinder((x, z, y + S(0.235)), S(0.016), S(0.03), "label_black", 8)
    elif kind == "gin":
        _lathe(b, x, z, y, [(0, S(0.035)), (S(0.21), S(0.035)), (S(0.235), S(0.016)), (S(0.27), S(0.016))], "glass_teal")
        b.cylinder((x, z, y + S(0.27)), S(0.018), S(0.035), "cork", 8)
        b.cylinder((x, z, y + S(0.07)), S(0.036), S(0.07), "label_cream", 10)
    elif kind == "liqueur":
        _lathe(b, x, z, y, [(0, S(0.03)), (S(0.06), S(0.045)), (S(0.14), S(0.04)), (S(0.18), S(0.014)), (S(0.23), S(0.012))], "liquor_berry")
        b.blob((x, z, y + S(0.24)), S(0.02), "foil_gold")
    elif kind == "water":
        _lathe(b, x, z, y, [(0, S(0.032)), (S(0.18), S(0.032)), (S(0.22), S(0.014)), (S(0.24), S(0.014))], "glass_clear")
        b.cylinder((x, z, y + S(0.235)), S(0.016), S(0.02), "can_blue", 8)
        b.cylinder((x, z, y + S(0.08)), S(0.033), S(0.05), "can_blue", 10)
    elif kind.startswith("can_"):
        b.cylinder((x, z, y), S(0.033), S(0.12), kind, 10)
        b.cylinder((x, z, y + S(0.12)), S(0.03), S(0.008), "cap_silver", 10)


BAR_SHELF = ("whisky", "rum", "gin", "liqueur", "champagne", "red_wine", "whisky", "gin", "wine", "rum")
FRIDGE = ("champagne", "wine", "water", "can_red", "can_green", "can_orange", "can_blue", "champagne", "water")
