"""Application Panda3D : fenêtre, scène 3D partagée et écran d'interface actif."""
from panda3d.core import loadPrcFileData

from afrilife import config

loadPrcFileData("", f"""
window-title {config.TITLE}
win-size {config.WIDTH} {config.HEIGHT}
framebuffer-multisample 1
multisamples 4
sync-video 1
vfs-case-sensitive 0
""")

from direct.showbase.ShowBase import ShowBase  # noqa: E402  (après la config Panda)

from afrilife.stage import Stage  # noqa: E402
from afrilife.tuning import load_theme  # noqa: E402
from afrilife.ui.style import Style  # noqa: E402


class AfriLifeApp(ShowBase):
    def __init__(self):
        super().__init__()
        self._enable_gltf()
        self.disableMouse()
        self.theme = load_theme()
        self.style = Style(self, self.theme)
        self.stage = Stage(self, self.theme)
        self.screen = None

        from afrilife.screens.main_menu import MainMenu
        self.show(MainMenu)

    def _enable_gltf(self):
        try:
            import gltf
            gltf.patch_loader(self.loader)
        except (ImportError, AttributeError):
            pass  # les versions récentes de panda3d-gltf s'enregistrent toutes seules

    def show(self, screen_cls, *args) -> None:
        """Remplace l'écran d'interface actif (menu, chargement, partie...)."""
        if self.screen:
            self.screen.destroy()
        self.screen = screen_cls(self, *args)

    def quit(self) -> None:
        self.userExit()
