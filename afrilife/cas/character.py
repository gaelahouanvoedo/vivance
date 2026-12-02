"""Personnage 3D modulaire : chaque emplacement (tenue, coiffure...) est une pièce de l'Actor.

Toutes les pièces partagent le même squelette et l'animation « Idle » : on peut les
remplacer à chaud. Les formes (corpulence, musculature) pilotent les morph targets de
chaque pièce sous le même nom, pour que les vêtements suivent le corps.
"""
from direct.actor.Actor import Actor
from panda3d.core import Filename, SamplerState

from afrilife.cas.appearance import Appearance
from afrilife.render_fix import prepare_model

SLOTS = ("outfit", "hair", "shoes", "hat", "brows", "eyes", "lashes")
MORPH_SLOTS = ("outfit", "hair", "shoes", "hat")


def _path(p) -> str:
    return Filename.fromOsSpecific(str(p)).getFullpath()


class CharacterView:
    def __init__(self, app, catalog, parent):
        self.app = app
        self.catalog = catalog
        self.actor = Actor()
        self.actor.reparentTo(parent)
        self.loaded: dict[str, str] = {}
        self.morphs: dict[str, dict] = {}
        self._textures = {}

    # ---------- application d'une apparence ----------
    def apply(self, look: Appearance) -> None:
        wanted = self._wanted_paths(look)
        changed = False
        for slot in SLOTS:
            path = wanted.get(slot)
            if self.loaded.get(slot) == path:
                continue
            if slot in self.loaded:
                self.actor.removePart(slot)
                self.morphs.pop(slot, None)
                del self.loaded[slot]
            if path:
                self.actor.loadModel(path, partName=slot)
                prepare_model(self.actor.getPart(slot))
                self.loaded[slot] = path
                self._bind_morphs(slot)
            changed = True
        self._apply_textures(look)
        self._apply_sliders(look)
        if changed:
            self.actor.loop("Idle")  # relance toutes les pièces en même temps : animation synchronisée

    def _wanted_paths(self, look: Appearance) -> dict:
        cat = self.catalog
        wanted = {"eyes": _path(cat.model_path(look.sex, "eyes")),
                  "lashes": _path(cat.model_path(look.sex, "lashes"))}
        for slot in ("outfit", "hair", "shoes", "hat", "brows"):
            item = getattr(look, slot)
            if item:
                path = cat.model_path(look.sex, slot, item)
                if path.exists():
                    wanted[slot] = _path(path)
        return wanted

    # ---------- textures : peau et yeux ----------
    def _texture(self, path):
        key = str(path)
        if key not in self._textures:
            tex = self.app.loader.loadTexture(_path(path))
            tex.setMinfilter(SamplerState.FT_linear_mipmap_linear)
            tex.setAnisotropicDegree(4)
            self._textures[key] = tex
        return self._textures[key]

    def _apply_textures(self, look: Appearance) -> None:
        skin = self.catalog.skin(look.skin)
        if skin and "outfit" in self.loaded:
            tex = self._texture(skin.texture)
            for geom in self.actor.getPart("outfit").findAllMatches("**/+GeomNode"):
                if any(m.getName().endswith(".body") for m in geom.findAllMaterials()):
                    geom.setTexture(tex, 1)
        eye = self.catalog.eye(look.eyes)
        if eye and "eyes" in self.loaded:
            self.actor.getPart("eyes").setTexture(self._texture(eye.texture), 1)

    # ---------- formes ----------
    def _bind_morphs(self, slot: str) -> None:
        if slot not in MORPH_SLOTS:
            return
        controls = {}
        for slider in self.catalog.sliders:
            for morph in (slider.down, slider.up):
                if morph:
                    node = self.actor.controlJoint(None, slot, morph)
                    if node is not None:
                        controls[morph] = node
        self.morphs[slot] = controls

    def _apply_sliders(self, look: Appearance) -> None:
        for slider in self.catalog.sliders:
            value = float(look.sliders.get(slider.id, 0.0))
            if slider.down or slider.up:
                weights = {slider.down: max(0.0, -value), slider.up: max(0.0, value)}
                for controls in self.morphs.values():
                    for morph, weight in weights.items():
                        if morph in controls:
                            controls[morph].setX(weight)
            else:  # taille : simple mise à l'échelle autour des pieds
                t = (value + 1) / 2
                self.actor.setScale(slider.scale_min + (slider.scale_max - slider.scale_min) * t)

    def destroy(self) -> None:
        self.actor.cleanup()
        self.actor.removeNode()
