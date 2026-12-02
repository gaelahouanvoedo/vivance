from direct.gui.DirectGui import DirectButton, DirectFrame

from afrilife import save_system
from afrilife.screens.base import Screen
from afrilife.ui.format import format_date, household_summary
from afrilife.ui.widgets import PillButton, card, label

W, H = 1.8, 1.5
VISIBLE_ROWS = 5
ROW_W, ROW_H, ROW_GAP = 1.6, 0.15, 0.025


class LoadGame(Screen):
    def build(self):
        s = self.style
        self.saves = save_system.list_saves()
        self.selected = 0 if self.saves else None
        self.scroll = 0
        self.confirm_delete = False

        root = self.anchor()
        card(root, s, -W / 2, H / 2, W, H, color="glass", alpha=0.94, radius=0.045)
        label(root, s, "CHARGER UNE PARTIE", (0, 0.63), scale=0.032, color="accent", font=s.bold, align="center")
        label(root, s, "Choisis une famille", (0, 0.54), scale=0.06, font=s.bold, align="center")
        self.rows = DirectFrame(parent=root, frameColor=(0, 0, 0, 0))

        PillButton(root, s, "Retour", self._back, (-0.55, -0.62))
        self.delete_btn = PillButton(root, s, "Supprimer", self._delete, (0, -0.62), kind="danger")
        self.load_btn = PillButton(root, s, "Charger", self._load, (0.55, -0.62), kind="primary")

        for event, handler in (("escape", self._back), ("enter", self._load),
                               ("arrow_up", lambda: self._move(-1)), ("arrow_down", lambda: self._move(1)),
                               ("wheel_up", lambda: self._scroll(-1)), ("wheel_down", lambda: self._scroll(1))):
            self.accept(event, handler)
        self._refresh()

    # ---------- affichage ----------
    def _refresh(self):
        s = self.style
        for child in self.rows.getChildren():
            child.removeNode()
        if not self.saves:
            label(self.rows, s, "Aucune partie sauvegardée pour l'instant.", (0, 0.05),
                  scale=0.045, color="text_muted", align="center")
        for offset, save in enumerate(self.saves[self.scroll:self.scroll + VISIBLE_ROWS]):
            self._make_row(save, self.scroll + offset, 0.43 - offset * (ROW_H + ROW_GAP))

        has_sel = self.selected is not None
        self.load_btn.set_enabled(has_sel)
        self.delete_btn.set_enabled(has_sel)
        self.delete_btn.set_text("Confirmer ?" if self.confirm_delete else "Supprimer")

    def _make_row(self, save, index, top):
        s = self.style
        selected = index == self.selected
        x = -ROW_W / 2
        bg = card(self.rows, s, x, top, ROW_W, ROW_H, color="button_hover" if selected else "button",
                  alpha=1.0, radius=0.03)
        if selected:
            card(self.rows, s, x, top, 0.014, ROW_H, color="accent", alpha=1.0, radius=0.007)
        name_col = "accent" if selected else "text"
        label(self.rows, s, f"Famille {save.get('family_name', '?')}", (x + 0.05, top - 0.065),
              scale=0.046, color=name_col, font=s.bold, shadow=False)
        label(self.rows, s, household_summary(save), (x + 0.05, top - 0.115), scale=0.03,
              color="text_muted", shadow=False)
        label(self.rows, s, "Modifiée le " + format_date(save.get("updated_at")),
              (-x - 0.05, top - 0.09), scale=0.028, color="text_muted", align="right", shadow=False)
        hit = DirectButton(parent=self.rows, relief=None, frameSize=(x, -x, top - ROW_H, top),
                           command=self._select, extraArgs=[index])
        hit.bind("enter-", lambda _e: bg.setColorScale(1.12, 1.12, 1.12, 1))
        hit.bind("exit-", lambda _e: bg.clearColorScale())

    # ---------- actions ----------
    def _select(self, index):
        if index != self.selected:
            self.confirm_delete = False
        self.selected = index
        if index < self.scroll:
            self.scroll = index
        elif index >= self.scroll + VISIBLE_ROWS:
            self.scroll = index - VISIBLE_ROWS + 1
        self._refresh()

    def _move(self, step):
        if self.saves:
            self._select(max(0, min(len(self.saves) - 1, (self.selected or 0) + step)))

    def _scroll(self, step):
        self.scroll = max(0, min(self.scroll + step, max(0, len(self.saves) - VISIBLE_ROWS)))
        self._refresh()

    def _delete(self):
        if self.selected is None:
            return
        if not self.confirm_delete:  # 1er clic : demande de confirmation
            self.confirm_delete = True
        else:
            save_system.delete_save(self.saves.pop(self.selected))
            self.confirm_delete = False
            self.selected = min(self.selected, len(self.saves) - 1) if self.saves else None
            self.scroll = max(0, min(self.scroll, len(self.saves) - VISIBLE_ROWS))
        self._refresh()

    def _load(self):
        if self.selected is None:
            return
        from afrilife.screens.play import Play
        self.app.show(Play, self.saves[self.selected])

    def _back(self):
        from afrilife.screens.main_menu import MainMenu
        self.app.show(MainMenu)
