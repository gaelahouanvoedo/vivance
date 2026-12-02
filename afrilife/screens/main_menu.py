from afrilife import config, save_system
from afrilife.screens.base import Screen
from afrilife.ui.format import household_summary
from afrilife.ui.widgets import MenuItem, PillButton, card, label

CARD_W, CARD_H, THUMB_H, CARD_GAP = 0.66, 0.43, 0.17, 0.05


class MainMenu(Screen):
    def build(self):
        saves = save_system.list_saves()
        self.latest = saves[0] if saves else None
        self.app.stage.orbit = True
        self._build_header()
        self._build_menu()
        self._build_featured()
        self.accept("escape", self.app.quit)

    # ---------- en-tête : logo + onglets ----------
    def _build_header(self):
        s = self.style
        top_left = self.anchor("a2dTopLeft")
        label(top_left, s, "Afri\1accent\1Life\2", (0.1, -0.17), scale=0.11, font=s.black)
        label(top_left, s, "Vis ta vie.", (0.105, -0.25), scale=0.038, color="text_muted")

        top = self.anchor("a2dTopCenter")
        card(top, s, -0.33, -0.055, 0.66, 0.085, color="glass", alpha=0.75, radius=0.0425)
        PillButton(top, s, "ACCUEIL", None, (-0.165, -0.0975), size=(0.3, 0.065),
                   kind="primary", text_scale=0.032)
        gallery = PillButton(top, s, "GALERIE", None, (0.165, -0.0975), size=(0.3, 0.065),
                             text_scale=0.032)
        gallery.set_enabled(False)

        bottom_left = self.anchor("a2dBottomLeft")
        label(bottom_left, s, f"AfriLife  v{config.VERSION}", (0.05, 0.05), scale=0.03,
              color="disabled", shadow=False)

    # ---------- menu principal à gauche ----------
    def _build_menu(self):
        s, left = self.style, self.anchor("a2dLeftCenter")
        if self.latest:
            label(left, s, "FOYER ACTUEL", (0.1, 0.36), scale=0.03, color="accent", font=s.bold)
            label(left, s, f"Famille {self.latest.get('family_name', '?')}", (0.1, 0.28),
                  scale=0.062, font=s.bold)
            label(left, s, household_summary(self.latest), (0.1, 0.215), scale=0.036, color="text_muted")
            MenuItem(left, s, "Continuer", self._continue, (0.1, 0.03), scale=0.1, font=s.black)
        else:
            label(left, s, "Bienvenue !", (0.1, 0.28), scale=0.062, font=s.bold)
            label(left, s, "Crée ta première famille pour commencer.", (0.1, 0.215),
                  scale=0.036, color="text_muted")
        MenuItem(left, s, "Charger une partie", self._load, (0.1, -0.12), enabled=self.latest is not None)
        MenuItem(left, s, "Nouvelle partie", self._new, (0.1, -0.235))
        MenuItem(left, s, "Quitter", self.app.quit, (0.1, -0.43), scale=0.045)

    # ---------- cartes « À la une » à droite ----------
    def _build_featured(self):
        s, right = self.style, self.anchor("a2dRightCenter")
        x = -0.06 - CARD_W
        label(right, s, "À LA UNE", (x, 0.76), scale=0.032, color="accent", font=s.bold)
        items = [
            ("thumb_a1", "thumb_a2", "NOUVEAU", "Crée ta famille",
             "Imagine jusqu'à 8 personnages uniques.", "Commencer", self._new),
            ("thumb_b1", "thumb_b2", "BIENTÔT", "Mode Construction",
             "Bâtis et décore la maison de tes rêves.", None, None),
            ("thumb_c1", "thumb_c2", "MISE À JOUR", f"Version {config.VERSION}",
             "Nouveau studio 3D et nouveau menu.", None, None),
        ]
        for i, item in enumerate(items):
            self._news_card(right, x, 0.71 - i * (CARD_H + CARD_GAP), *item)

    def _news_card(self, parent, x, y, c1, c2, tag, title, body, action, command):
        s = self.style
        card(parent, s, x + 0.008, y - 0.012, CARD_W, CARD_H, color="backdrop_top", alpha=0.5)  # ombre
        card(parent, s, x, y, CARD_W, CARD_H, color="card", alpha=1.0)
        card(parent, s, x, y, CARD_W, THUMB_H, color=c1, color_bottom=c2, alpha=1.0, corners=(1, 1, 0, 0))
        card(parent, s, x + 0.025, y - 0.025, 0.17, 0.045, color="backdrop_top", alpha=0.35, radius=0.0225)
        label(parent, s, tag, (x + 0.11, y - 0.056), scale=0.024, font=s.bold, align="center", shadow=False)
        label(parent, s, title, (x + 0.03, y - THUMB_H - 0.065), scale=0.045, color="card_text",
              font=s.bold, shadow=False)
        label(parent, s, body, (x + 0.03, y - THUMB_H - 0.12), scale=0.031, color="card_muted",
              wrap=19, shadow=False)
        if action:
            PillButton(parent, s, action, command, (x + CARD_W - 0.13, y - CARD_H + 0.06),
                       size=(0.2, 0.06), kind="primary", text_scale=0.028)

    # ---------- actions ----------
    def _continue(self):
        from afrilife.screens.play import Play
        self.app.show(Play, self.latest)

    def _load(self):
        from afrilife.screens.load_game import LoadGame
        self.app.show(LoadGame)

    def _new(self):
        from afrilife.screens.create_character import CreateCharacter
        self.app.show(CreateCharacter)
