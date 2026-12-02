import pygame

from afrilife import config, save_system
from afrilife.scenes.base import Scene
from afrilife.ui.fonts import draw_text
from afrilife.ui.widgets import Button, TextInput, draw_panel

PANEL = pygame.Rect(0, 0, 620, 360)
PANEL.center = (config.WIDTH // 2, config.HEIGHT // 2 - 10)


class NewGameScene(Scene):
    def __init__(self, game):
        super().__init__(game)
        self.input = TextInput((PANEL.x + 60, PANEL.y + 140, PANEL.w - 120, 60), self.theme,
                               placeholder="ex : Kouassi, Diallo, Mensah...")
        y = PANEL.bottom - 90
        self.start_btn = Button((PANEL.centerx + 10, y, 230, 56), "Commencer", self._start, self.theme)
        self.buttons = [
            Button((PANEL.centerx - 240, y, 230, 56), "Retour", self._back, self.theme),
            self.start_btn,
        ]

    @property
    def family_name(self) -> str:
        return self.input.text.strip()

    def _start(self):
        if not self.family_name:
            return
        from afrilife.scenes.play import PlayScene
        save = save_system.create_save(self.family_name)
        self.game.change_scene(PlayScene(self.game, save))

    def _back(self):
        from afrilife.scenes.main_menu import MainMenuScene
        self.game.change_scene(MainMenuScene(self.game))

    def handle_event(self, event):
        if event.type == pygame.KEYDOWN:
            if event.key == pygame.K_ESCAPE:
                return self._back()
            if event.key in (pygame.K_RETURN, pygame.K_KP_ENTER):
                return self._start()
        self.input.handle_event(event)
        for button in self.buttons:
            button.handle_event(event)

    def update(self, dt):
        self.input.update(dt)
        self.start_btn.enabled = bool(self.family_name)

    def draw(self, surface):
        self.game.background.draw(surface, dim=110)
        draw_panel(surface, PANEL, self.theme)
        draw_text(surface, "Nouvelle partie", 44, self.theme["accent"], bold=True, title=True,
                  center=(PANEL.centerx, PANEL.y + 55))
        draw_text(surface, "Comment s'appelle ta famille ?", 24, self.theme["text_muted"],
                  center=(PANEL.centerx, PANEL.y + 110))
        self.input.draw(surface)
        for button in self.buttons:
            button.draw(surface)
