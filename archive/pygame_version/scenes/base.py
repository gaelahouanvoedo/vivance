class Scene:
    """Classe de base : chaque écran du jeu (menu, chargement, partie...) en hérite."""

    def __init__(self, game):
        self.game = game
        self.theme = game.theme

    def handle_event(self, event) -> None:
        pass

    def update(self, dt) -> None:
        pass

    def draw(self, surface) -> None:
        pass
