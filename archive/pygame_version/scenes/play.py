import pygame

from afrilife import config, save_system
from afrilife.scenes.base import Scene
from afrilife.scenes.load_game import format_money
from afrilife.ui.fonts import draw_text
from afrilife.ui.widgets import draw_panel

PANEL = pygame.Rect(0, 0, 640, 280)
PANEL.center = (config.WIDTH // 2, config.HEIGHT // 2 - 20)


class PlayScene(Scene):
    """Écran de jeu provisoire : le monde d'AfriLife viendra ici."""

    def __init__(self, game, save: dict):
        super().__init__(game)
        self.save = save

    def handle_event(self, event):
        if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
            save_system.write_save(self.save)
            from afrilife.scenes.main_menu import MainMenuScene
            self.game.change_scene(MainMenuScene(self.game))

    def draw(self, surface):
        t = self.theme
        self.game.background.draw(surface, dim=60)
        draw_panel(surface, PANEL, t)
        draw_text(surface, f"Famille {self.save['family_name']}", 44, t["accent"],
                  bold=True, title=True, center=(PANEL.centerx, PANEL.y + 60))
        draw_text(surface, f"Jour {self.save['day']}  ·  {format_money(self.save['money'])}",
                  24, t["text"], center=(PANEL.centerx, PANEL.y + 120))
        draw_text(surface, "Le monde d'AfriLife arrive bientôt…", 22, t["text_muted"],
                  center=(PANEL.centerx, PANEL.y + 170))
        draw_text(surface, "Échap : sauvegarder et revenir au menu", 18, t["text_muted"],
                  center=(PANEL.centerx, PANEL.bottom - 35))
