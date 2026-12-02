from direct.gui.DirectGui import DirectFrame


class Screen:
    """Écran d'interface : tout ce qu'il crée est détruit proprement à la sortie."""

    def __init__(self, app):
        self.app = app
        self.style = app.style
        self._anchors = []
        self._events = []
        self._tasks = []
        self.build()

    def build(self) -> None:
        raise NotImplementedError

    def anchor(self, name: str = "aspect2d") -> DirectFrame:
        """Conteneur accroché à un bord de l'écran (a2dTopLeft, a2dRightCenter...)."""
        frame = DirectFrame(parent=getattr(self.app, name), frameColor=(0, 0, 0, 0))
        self._anchors.append(frame)
        return frame

    def accept(self, event, handler) -> None:
        self.app.accept(event, handler)
        self._events.append(event)

    def add_task(self, handler, name) -> None:
        self.app.taskMgr.add(handler, name)
        self._tasks.append(name)

    def destroy(self) -> None:
        for event in self._events:
            self.app.ignore(event)
        for name in self._tasks:
            self.app.taskMgr.remove(name)
        for frame in self._anchors:
            frame.destroy()
