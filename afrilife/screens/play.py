from afrilife import save_system
from afrilife.screens.base import Screen
from afrilife.ui.format import household_summary
from afrilife.ui.widgets import card, label


class Play(Screen):
    """Écran de jeu provisoire : le monde d'AfriLife viendra ici."""

    def __init__(self, app, save: dict):
        self.save = save
        super().__init__(app)

    def build(self):
        s = self.style
        self.app.stage.orbit = False
        hud = self.anchor("a2dTopLeft")
        card(hud, s, 0.05, -0.05, 0.85, 0.2, color="glass", alpha=0.85, radius=0.035)
        label(hud, s, f"Famille {self.save['family_name']}", (0.1, -0.13), scale=0.055, font=s.bold)
        label(hud, s, household_summary(self.save), (0.1, -0.195), scale=0.034, color="text_muted")

        bottom = self.anchor("a2dBottomCenter")
        label(bottom, s, "Le monde d'AfriLife arrive bientôt…", (0, 0.16), scale=0.05, align="center")
        label(bottom, s, "Échap : sauvegarder et revenir au menu", (0, 0.09), scale=0.034,
              color="text_muted", align="center")
        self.accept("escape", self._back)

    def _back(self):
        save_system.write_save(self.save)
        from afrilife.screens.main_menu import MainMenu
        self.app.show(MainMenu)
