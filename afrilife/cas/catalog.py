"""Catalogue du créateur de personnage, lu depuis data/tuning/cas_catalog.xml (généré par le pipeline)."""
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from pathlib import Path

from afrilife.config import ASSETS_DIR, TUNING_DIR

CATALOG_FILE = TUNING_DIR / "cas_catalog.xml"
FIXED_PARTS = ("eyes", "lashes")


def _hex(value: str) -> tuple:
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


@dataclass(frozen=True)
class Item:
    id: str
    label: str
    sex: str      # "F", "M" ou "FM"
    thumb: Path


@dataclass(frozen=True)
class Swatch:
    id: str
    color: tuple  # RGB 0-255
    texture: Path
    sex: str = "FM"


@dataclass(frozen=True)
class Slider:
    id: str
    label: str
    down: str = ""
    up: str = ""
    scale_min: float = 1.0
    scale_max: float = 1.0


class Catalog:
    def __init__(self, path: Path = CATALOG_FILE):
        root = ET.parse(path).getroot()
        self.body_sets = {b.get("sex"): ASSETS_DIR / b.get("folder") for b in root.iter("BodySet")}
        self.categories = {
            c.get("id"): [Item(i.get("id"), i.get("label"), i.get("sex"), ASSETS_DIR / i.get("thumb"))
                          for i in c.iter("Item")]
            for c in root.iter("Category")
        }
        self.skins = [Swatch(s.get("id"), _hex(s.get("swatch")), ASSETS_DIR / s.get("texture"), s.get("sex"))
                      for s in root.iter("Skin")]
        self.eyes = [Swatch(e.get("id"), _hex(e.get("swatch")), ASSETS_DIR / e.get("texture"))
                     for e in root.iter("Eye")]
        self.sliders = [Slider(s.get("id"), s.get("label"), s.get("down", ""), s.get("up", ""),
                               float(s.get("scale_min", 1)), float(s.get("scale_max", 1)))
                        for s in root.iter("Slider")]
        # Teintes de peau triées de la plus claire à la plus foncée (pas d'étiquettes « ethniques »).
        self.skins.sort(key=lambda s: -(0.299 * s.color[0] + 0.587 * s.color[1] + 0.114 * s.color[2]))

    @staticmethod
    def exists() -> bool:
        return CATALOG_FILE.exists()

    def items(self, category: str, sex: str) -> list[Item]:
        return [i for i in self.categories.get(category, []) if sex in i.sex]

    def skins_for(self, sex: str) -> list[Swatch]:
        return [s for s in self.skins if sex in s.sex]

    def skin(self, skin_id: str) -> Swatch | None:
        return next((s for s in self.skins if s.id == skin_id), None)

    def eye(self, eye_id: str) -> Swatch | None:
        return next((e for e in self.eyes if e.id == eye_id), None)

    def model_path(self, sex: str, part: str, item_id: str | None = None) -> Path:
        folder = self.body_sets[sex]
        if part in FIXED_PARTS:
            return folder / f"{part}.glb"
        return folder / f"{part}_{item_id}.glb"
