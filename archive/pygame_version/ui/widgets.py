import pygame

from afrilife.ui.fonts import draw_text

RADIUS = 12


def draw_panel(surface, rect, theme, alpha=210, border=True):
    panel = pygame.Surface(rect.size, pygame.SRCALPHA)
    pygame.draw.rect(panel, (*theme["panel"], alpha), panel.get_rect(), border_radius=RADIUS)
    surface.blit(panel, rect.topleft)
    if border:
        pygame.draw.rect(surface, theme["accent"], rect, width=2, border_radius=RADIUS)


class Button:
    def __init__(self, rect, text, on_click, theme, enabled=True, danger=False,
                 primary=False, subtitle=""):
        self.rect = pygame.Rect(rect)
        self.text = text
        self.on_click = on_click
        self.theme = theme
        self.enabled = enabled
        self.danger = danger
        self.primary = primary
        self.subtitle = subtitle

    @property
    def hovered(self) -> bool:
        return self.enabled and self.rect.collidepoint(pygame.mouse.get_pos())

    def handle_event(self, event) -> None:
        if (self.enabled and event.type == pygame.MOUSEBUTTONDOWN
                and event.button == 1 and self.rect.collidepoint(event.pos)):
            self.on_click()

    def draw(self, surface) -> None:
        t = self.theme
        if not self.enabled:
            bg, fg, edge = t["button"], t["disabled"], t["disabled"]
        elif self.primary:
            bg = t["primary_hover"] if self.hovered else t["primary"]
            fg, edge = t["text"], t["accent"]
        elif self.hovered:
            bg, fg, edge = (t["danger"] if self.danger else t["button_hover"]), t["text"], t["accent"]
        else:
            bg, fg, edge = t["button"], t["text"], (t["danger"] if self.danger else t["accent"])

        body = pygame.Surface(self.rect.size, pygame.SRCALPHA)
        pygame.draw.rect(body, (*bg, 245 if self.primary else 225), body.get_rect(), border_radius=RADIUS)
        surface.blit(body, self.rect.topleft)
        pygame.draw.rect(surface, edge, self.rect, width=2, border_radius=RADIUS)
        if self.subtitle:
            cx, cy = self.rect.center
            draw_text(surface, self.text, 26, fg, center=(cx, cy - 12), bold=True)
            draw_text(surface, self.subtitle, 17, fg, center=(cx, cy + 16))
        else:
            draw_text(surface, self.text, 24, fg, center=self.rect.center, bold=True)


class TextInput:
    def __init__(self, rect, theme, placeholder="", max_len=24):
        self.rect = pygame.Rect(rect)
        self.theme = theme
        self.placeholder = placeholder
        self.max_len = max_len
        self.text = ""
        self._blink = 0.0

    def handle_event(self, event) -> None:
        if event.type == pygame.KEYDOWN and event.key == pygame.K_BACKSPACE:
            self.text = self.text[:-1]
        elif event.type == pygame.TEXTINPUT:
            self.text = (self.text + event.text)[: self.max_len]

    def update(self, dt) -> None:
        self._blink = (self._blink + dt) % 1.0

    def draw(self, surface) -> None:
        t = self.theme
        draw_panel(surface, self.rect, t, alpha=240)
        pad = self.rect.move(18, 0)
        shown = self.text or self.placeholder
        color = t["text"] if self.text else t["disabled"]
        img_rect = draw_text(surface, shown, 28, color,
                             topleft=(pad.x, self.rect.centery - 19))
        if self._blink < 0.5:
            x = img_rect.right + 2 if self.text else pad.x
            pygame.draw.line(surface, t["accent"], (x, self.rect.centery - 15),
                             (x, self.rect.centery + 15), 2)
