"""Briques d'interface premium : texte, cartes arrondies, boutons pilule, entrées de menu."""
from direct.gui import DirectGuiGlobals as DGG
from direct.gui.DirectGui import DirectButton, DirectFrame
from direct.gui.OnscreenText import OnscreenText
from panda3d.core import TextNode, TransparencyAttrib

from afrilife.geometry import rounded_rect

ALIGN = {"left": TextNode.ALeft, "center": TextNode.ACenter, "right": TextNode.ARight}
SHADOW = (0, 0, 0, 0.45)


def label(parent, style, text, pos, scale=0.05, color="text", font=None, align="left",
          wrap=None, shadow=True):
    return OnscreenText(parent=parent, text=text, pos=pos, scale=scale, fg=style.color(color),
                        font=font or style.body, align=ALIGN[align], wordwrap=wrap, mayChange=True,
                        shadow=SHADOW if shadow else None, shadowOffset=(0.04, 0.04))


def card(parent, style, x, y, w, h, color="glass", alpha=0.9, radius=0.03, color_bottom=None,
         corners=(1, 1, 1, 1)):
    """Rectangle arrondi dont le coin haut-gauche est en (x, y). Renvoie son NodePath."""
    top = style.color(color, alpha)
    bottom = style.color(color_bottom, alpha) if color_bottom else top
    node = rounded_rect(w, h, radius, top, bottom, corners)
    node.setTransparency(TransparencyAttrib.MAlpha)
    node.reparentTo(parent)
    node.setPos(x, 0, y)
    return node


class PillButton:
    """Bouton arrondi avec survol lumineux."""

    def __init__(self, parent, style, text, command, center, size=(0.46, 0.1),
                 kind="secondary", text_scale=0.044):
        w, h = size
        self.root = DirectFrame(parent=parent, frameColor=(0, 0, 0, 0), pos=(center[0], 0, center[1]))
        bg_color = {"primary": "primary", "secondary": "button", "danger": "button", "light": "card"}[kind]
        self.bg = card(self.root, style, -w / 2, h / 2, w, h, color=bg_color, alpha=1.0, radius=h / 2)
        if kind == "danger":
            card(self.root, style, -w / 2 + 0.006, h / 2 - 0.006, w - 0.012, h - 0.012,
                 color="danger", alpha=0.25, radius=h / 2)
        fg = style.color("card_text" if kind == "light" else "text")
        self.button = DirectButton(
            parent=self.root, text=text, command=command, relief=None, pressEffect=1,
            frameSize=(-w / 2, w / 2, -h / 2, h / 2), text_font=style.semibold,
            text_scale=text_scale, text_pos=(0, -text_scale * 0.35), text_fg=fg)
        self.button.bind(DGG.ENTER, lambda _e: self._hover(True))
        self.button.bind(DGG.EXIT, lambda _e: self._hover(False))

    def _hover(self, on: bool) -> None:
        if self.button["state"] == DGG.NORMAL:
            if on:
                self.bg.setColorScale(1.15, 1.15, 1.15, 1)
            else:
                self.bg.clearColorScale()

    def set_enabled(self, enabled: bool) -> None:
        state = DGG.NORMAL if enabled else DGG.DISABLED
        if self.button["state"] != state:
            self.button["state"] = state
            if enabled:
                self.bg.clearColorScale()
                self.button.clearColorScale()
            else:
                self.bg.setColorScale(0.75, 0.75, 0.8, 0.6)
                self.button.setColorScale(0.6, 0.62, 0.72, 1)

    def set_text(self, text: str) -> None:
        if self.button["text"] != text:
            self.button["text"] = text


class MenuItem:
    """Entrée de menu en texte, soulignée d'une barre corail au survol."""

    def __init__(self, parent, style, text, command, pos, scale=0.065, enabled=True, font=None):
        x, y = pos
        self.bar = card(parent, style, x - 0.035, y + scale * 0.62, 0.012, scale * 0.85,
                        color="accent", alpha=1.0, radius=0.006)
        self.bar.hide()
        self.button = DirectButton(
            parent=parent, text=text, command=command, relief=None, pressEffect=0,
            pos=(x, 0, y), scale=scale, text_font=font or style.semibold, text_align=TextNode.ALeft,
            text0_fg=style.color("text"), text1_fg=style.color("accent_hover"),
            text2_fg=style.color("accent_hover"), text3_fg=style.color("disabled"),
            text_shadow=SHADOW, text_shadowOffset=(0.04, 0.04),
            state=DGG.NORMAL if enabled else DGG.DISABLED)
        self.button.bind(DGG.ENTER, lambda _e: self.bar.show())
        self.button.bind(DGG.EXIT, lambda _e: self.bar.hide())
