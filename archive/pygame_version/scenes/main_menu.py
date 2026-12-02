import pygame

from afrilife import config, save_system
from afrilife.scenes.base import Scene
from afrilife.ui.fonts import draw_text, get_font
from afrilife.ui.widgets import Button, draw_panel

PANEL = pygame.Rect(48, 48, 400, config.HEIGHT - 116)
TIP_BOX = pygame.Rect(config.WIDTH - 600, 40, 560, 54)
BTN_W, BTN_H, BTN_GAP = 320, 58, 16
TIP_DURATION = 6.0

TIPS = [
    "Partage le repas avec tes voisins pour renforcer vos liens.",
    "Le marché ouvre tôt : les meilleurs prix sont pour les lève-tôt.",
    "Économise tes cauris pour agrandir ta concession.",
    "Un bon thé à l'ombre du baobab remonte le moral.",
    "Les fêtes du village sont l'occasion de se faire des amis.",
]


class MainMenuScene(Scene):
    def __init__(self, game):
        super().__init__(game)
        saves = save_system.list_saves()
        self.latest = saves[0] if saves else None
        self.tip_time = 0.0
        self.buttons = self._build_buttons()

    def _build_buttons(self) -> list[Button]:
        x, y = PANEL.centerx - BTN_W // 2, PANEL.y + 230
        buttons = []
        if self.latest:
            sub = f"Famille {self.latest.get('family_name', '?')} · Jour {self.latest.get('day', 1)}"
            buttons.append(Button((x, y, BTN_W, 76), "Continuer", self._continue, self.theme,
                                  primary=True, subtitle=sub))
            y += 76 + BTN_GAP
        buttons += [
            Button((x, y, BTN_W, BTN_H), "Nouvelle partie", self._new_game, self.theme,
                   primary=self.latest is None),
            Button((x, y + BTN_H + BTN_GAP, BTN_W, BTN_H), "Charger une partie",
                   self._load_game, self.theme, enabled=self.latest is not None),
            Button((x, y + 2 * (BTN_H + BTN_GAP), BTN_W, BTN_H), "Quitter",
                   self.game.quit, self.theme),
        ]
        return buttons

    # ---------- actions ----------
    def _continue(self):
        from afrilife.scenes.play import PlayScene
        self.game.change_scene(PlayScene(self.game, self.latest))

    def _new_game(self):
        from afrilife.scenes.new_game import NewGameScene
        self.game.change_scene(NewGameScene(self.game))

    def _load_game(self):
        from afrilife.scenes.load_game import LoadGameScene
        self.game.change_scene(LoadGameScene(self.game))

    # ---------- boucle ----------
    def handle_event(self, event):
        if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
            self.game.quit()
        for button in self.buttons:
            button.handle_event(event)

    def update(self, dt):
        self.tip_time += dt

    def draw(self, surface):
        t = self.theme
        self.game.background.draw(surface)
        draw_panel(surface, PANEL, t, alpha=228)
        self._draw_logo(surface, (PANEL.centerx, PANEL.y + 95))
        self._draw_mini_kente(surface, PANEL.centerx, PANEL.y + 150)
        draw_text(surface, "Vis ta vie, à l'africaine", 22, t["text_muted"],
                  center=(PANEL.centerx, PANEL.y + 185))
        for button in self.buttons:
            button.draw(surface)
        draw_text(surface, f"v{config.VERSION}", 16, t["text_muted"],
                  center=(PANEL.centerx, PANEL.bottom - 24))
        self._draw_tip(surface)

    def _draw_logo(self, surface, center):
        """« Afri » en or, « Life » en crème, centrés ensemble."""
        size = 80
        font = get_font(size, bold=True, title=True)
        afri_w, total_w = font.size("Afri")[0], font.size("AfriLife")[0]
        left = center[0] - total_w // 2
        draw_text(surface, "Afri", size, self.theme["accent"], bold=True, title=True,
                  center=(left + afri_w // 2, center[1]), shadow=True)
        draw_text(surface, "Life", size, self.theme["text"], bold=True, title=True,
                  center=(left + afri_w + (total_w - afri_w) // 2, center[1]), shadow=True)

    def _draw_mini_kente(self, surface, cx, y):
        colors = [self.theme[f"kente_{i}"] for i in range(1, 5)]
        x = cx - 120
        for i in range(12):
            pygame.draw.rect(surface, colors[i % 4], (x + i * 20, y, 18, 8))

    def _draw_tip(self, surface):
        index = int(self.tip_time // TIP_DURATION) % len(TIPS)
        phase = self.tip_time % TIP_DURATION
        alpha = int(255 * min(1.0, phase / 0.5, (TIP_DURATION - phase) / 0.5))
        draw_panel(surface, TIP_BOX, self.theme, alpha=170, border=False)
        layer = pygame.Surface(TIP_BOX.size, pygame.SRCALPHA)
        draw_text(layer, "Astuce", 18, self.theme["accent"], bold=True, topleft=(18, 14))
        draw_text(layer, TIPS[index], 18, self.theme["text"], topleft=(92, 14))
        layer.set_alpha(alpha)
        surface.blit(layer, TIP_BOX.topleft)
