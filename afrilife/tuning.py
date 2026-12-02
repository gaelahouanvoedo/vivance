"""Chargement des fichiers XML de tuning (données du jeu séparées du code)."""
import xml.etree.ElementTree as ET

from afrilife.config import TUNING_DIR


def _hex_to_rgb(value: str) -> tuple[int, int, int]:
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def load_theme(name: str = "theme") -> dict[str, tuple[int, int, int]]:
    root = ET.parse(TUNING_DIR / f"{name}.xml").getroot()
    return {el.get("name"): _hex_to_rgb(el.get("value")) for el in root.iter("Color")}
