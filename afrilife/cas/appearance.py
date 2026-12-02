"""Apparence d'un personnage : données pures, sauvegardables, indépendantes du rendu."""
import random
from dataclasses import asdict, dataclass, field, fields

FIRST_NAMES = {
    "F": ["Ama", "Nadia", "Inès", "Kemi", "Maya", "Yasmine", "Léa", "Amara", "Zoé", "Sarah", "Aïcha", "Nora"],
    "M": ["Kofi", "Yanis", "Malik", "Noah", "Samuel", "Idris", "Hugo", "Moussa", "Elias", "Nathan", "Omar", "Ryan"],
}
OPTIONAL = ("hair", "hat", "shoes")  # emplacements qui acceptent « aucun »


@dataclass
class Appearance:
    first_name: str = ""
    sex: str = "F"
    skin: str = ""
    eyes: str = ""
    hair: str | None = None
    brows: str = ""
    outfit: str = ""
    shoes: str | None = None
    hat: str | None = None
    sliders: dict = field(default_factory=lambda: {"weight": 0.0, "muscle": 0.0, "height": 0.0})

    def to_dict(self) -> dict:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict) -> "Appearance":
        known = {f.name for f in fields(cls)}
        return cls(**{k: v for k, v in data.items() if k in known})

    def copy(self) -> "Appearance":
        return Appearance.from_dict(self.to_dict())

    @classmethod
    def random(cls, catalog, sex: str | None = None, rng: random.Random | None = None) -> "Appearance":
        rng = rng or random.Random()
        sex = sex or rng.choice("FM")

        def pick(category, allow_none=False):
            items = catalog.items(category, sex)
            if not items or (allow_none and rng.random() < 0.15):
                return None
            return rng.choice(items).id

        return cls(
            first_name=rng.choice(FIRST_NAMES[sex]),
            sex=sex,
            skin=rng.choice(catalog.skins_for(sex)).id,
            eyes=rng.choice(catalog.eyes).id,
            hair=pick("hair", allow_none=sex == "M"),
            brows=pick("brows") or "",
            outfit=pick("outfit") or "",
            shoes=pick("shoes"),
            hat=pick("hat") if rng.random() < 0.1 else None,
            sliders={"weight": round(rng.uniform(-0.6, 0.6), 2),
                     "muscle": round(rng.uniform(-0.4, 0.6), 2),
                     "height": round(rng.uniform(-0.5, 0.5), 2)},
        )
