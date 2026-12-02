import pygame

from afrilife import config
from afrilife.tuning import load_theme
from afrilife.ui.background import SavannaBackground


class Game:
    """Boucle principale + gestion de la scène active."""

    def __init__(self):
        pygame.init()
        pygame.display.set_caption(config.TITLE)
        self.screen = pygame.display.set_mode((config.WIDTH, config.HEIGHT))
        self.clock = pygame.time.Clock()
        self.theme = load_theme()
        self.background = SavannaBackground(self.screen.get_size(), self.theme)
        self.running = True

        from afrilife.scenes.main_menu import MainMenuScene
        self.scene = MainMenuScene(self)

    def change_scene(self, scene) -> None:
        self.scene = scene

    def quit(self) -> None:
        self.running = False

    def run(self) -> None:
        while self.running:
            dt = self.clock.tick(config.FPS) / 1000
            for event in pygame.event.get():
                if event.type == pygame.QUIT:
                    self.quit()
                else:
                    self.scene.handle_event(event)
            self.background.update(dt)
            self.scene.update(dt)
            self.scene.draw(self.screen)
            pygame.display.flip()
        pygame.quit()
