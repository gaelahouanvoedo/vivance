"""Grille de vignettes défilante (vêtements, coiffures...) ou de pastilles de couleur (peau, yeux)."""
from dataclasses import dataclass
from pathlib import Path

from direct.gui.DirectGui import DirectButton, DirectFrame
from panda3d.core import Filename, TransparencyAttrib

from afrilife.ui.widgets import card, label

COLS, ROWS = 3, 4
CELL, GAP = 0.27, 0.025


@dataclass
class GridEntry:
    id: str | None          # None = « aucun »
    label: str
    thumb: Path | None = None
    color: tuple | None = None  # RGB 0-255 pour une pastille


class ItemGrid:
    def __init__(self, app, parent, style, origin, on_pick):
        self.app = app
        self.style = style
        self.origin = origin
        self.on_pick = on_pick
        self.root = DirectFrame(parent=parent, frameColor=(0, 0, 0, 0))
        self.entries: list[GridEntry] = []
        self.selected = None
        self.row = 0
        self._textures = {}
        self.page = label(parent, style, "", (origin[0] + COLS * (CELL + GAP) - GAP, origin[1] - ROWS * (CELL + GAP) - 0.035),
                          scale=0.028, color="text_muted", align="right", shadow=False)

    def show(self, entries, selected) -> None:
        self.entries, self.selected = entries, selected
        index = next((i for i, e in enumerate(entries) if e.id == selected), 0)
        self.row = max(0, min(index // COLS - 1, self._max_row()))
        self._refresh()

    def select(self, selected) -> None:
        self.selected = selected
        self._refresh()

    def scroll(self, rows: int) -> None:
        new = max(0, min(self.row + rows, self._max_row()))
        if new != self.row:
            self.row = new
            self._refresh()

    def _max_row(self) -> int:
        total_rows = (len(self.entries) + COLS - 1) // COLS
        return max(0, total_rows - ROWS)

    def _texture(self, path: Path):
        key = str(path)
        if key not in self._textures:
            self._textures[key] = self.app.loader.loadTexture(Filename.fromOsSpecific(key).getFullpath())
        return self._textures[key]

    def _refresh(self) -> None:
        for child in self.root.getChildren():
            child.removeNode()
        s, (x0, y0) = self.style, self.origin
        visible = self.entries[self.row * COLS:(self.row + ROWS) * COLS]
        for i, entry in enumerate(visible):
            x = x0 + (i % COLS) * (CELL + GAP)
            y = y0 - (i // COLS) * (CELL + GAP)
            self._cell(entry, x, y)
        total_rows = max(1, (len(self.entries) + COLS - 1) // COLS)
        self.page.setText(f"{min(self.row + ROWS, total_rows)} / {total_rows} rangées" if total_rows > ROWS else "")

    def _cell(self, entry: GridEntry, x, y) -> None:
        s = self.style
        selected = entry.id == self.selected
        if selected:
            card(self.root, s, x - 0.012, y + 0.012, CELL + 0.024, CELL + 0.024, color="accent", alpha=1.0, radius=0.035)
        if entry.color:
            r, g, b = entry.color
            bg = card(self.root, s, x, y, CELL, CELL, color="card", alpha=1.0, radius=0.03)
            bg.setColorScale(r / 255, g / 255, b / 255, 1)
        else:
            bg = card(self.root, s, x, y, CELL, CELL, color="card", alpha=1.0, radius=0.03)
        button = DirectButton(
            parent=self.root, relief=None, frameSize=(x, x + CELL, y - CELL, y),
            command=self.on_pick, extraArgs=[entry.id], pressEffect=0)
        if entry.thumb and entry.thumb.exists():
            button["image"] = self._texture(entry.thumb)
            button["image_scale"] = CELL * 0.44
            button["image_pos"] = (x + CELL / 2, 0, y - CELL / 2)
            button.setTransparency(TransparencyAttrib.MAlpha)
        elif not entry.color:
            label(self.root, s, entry.label, (x + CELL / 2, y - CELL / 2 - 0.01), scale=0.032,
                  color="card_text", font=s.semibold, align="center", shadow=False, wrap=7)
        button.bind("enter-", lambda _e: bg.setColorScale(*self._hover(entry)))
        button.bind("exit-", lambda _e: bg.setColorScale(*self._rest(entry)))

    @staticmethod
    def _rest(entry):
        if entry.color:
            return tuple(c / 255 for c in entry.color) + (1,)
        return (1, 1, 1, 1)

    def _hover(self, entry):
        r, g, b, a = self._rest(entry)
        return (r * 0.88, g * 0.88, b * 0.92, a)
