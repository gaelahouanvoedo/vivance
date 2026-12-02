"""Polices et couleurs de l'interface."""
import os
from pathlib import Path

from panda3d.core import Filename, TextProperties, TextPropertiesManager

from afrilife.config import FONTS_DIR

SYSTEM_FONTS = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"


class Style:
    """Police principale : Libre Franklin (licence libre OFL, fichiers dans assets/fonts)."""

    def __init__(self, app, theme):
        self.theme = theme
        self.body = self._font(app, "LibreFranklin-400.ttf", "segoeui.ttf")
        self.semibold = self._font(app, "LibreFranklin-600.ttf", "seguisb.ttf")
        self.bold = self._font(app, "LibreFranklin-700.ttf", "segoeuib.ttf")
        self.black = self._font(app, "LibreFranklin-900.ttf", "seguibl.ttf")
        self._register_text_colors()

    @staticmethod
    def _font(app, name, fallback):
        for path in (FONTS_DIR / name, SYSTEM_FONTS / fallback):
            if path.exists():
                font = app.loader.loadFont(Filename.fromOsSpecific(str(path)).getFullpath())
                font.setPixelsPerUnit(96)
                return font
        return None  # police par défaut de Panda3D

    def color(self, name, alpha=1.0):
        r, g, b = self.theme[name]
        return (r / 255, g / 255, b / 255, alpha)

    def _register_text_colors(self):
        """Permet d'écrire « \\1accent\\1Life\\2 » pour colorer une partie du texte."""
        manager = TextPropertiesManager.getGlobalPtr()
        for name in ("accent", "text", "text_muted"):
            props = TextProperties()
            props.setTextColor(*self.color(name))
            manager.setProperties(name, props)
