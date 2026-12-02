from datetime import datetime

import pygame

from afrilife import config, save_system
from afrilife.scenes.base import Scene
from afrilife.ui.fonts import draw_text
from afrilife.ui.widgets import RADIUS, Button, draw_panel

PANEL = pygame.Rect(0, 0, 760, 560)
PANEL.center = (config.WIDTH // 2, config.HEIGHT // 2 - 10)
LIST_AREA = pygame.Rect(PANEL.x + 40, PANEL.y + 100, PANEL.w - 80, 340)
CARD_H, CARD_GAP = 76, 10


def format_money(amount: int) -> str:
    return f"{amount:,}".replace(",", " ") + " cauris"


def format_date(iso: str) -> str:
    try:
        return datetime.fromisoformat(iso).strftime("%d/%m/%Y à %H:%M")
    except (TypeError, ValueError):
        return "date inconnue"


class LoadGameScene(Scene):
    def __init__(self, game):
        super().__init__(game)
        self.saves = save_system.list_saves()
        self.selected = 0 if self.saves else None
        self.scroll = 0
        self.confirm_delete = False

        y, w = PANEL.bottom - 86, 210
        self.load_btn = Button((PANEL.centerx + 115, y, w, 56), "Charger", self._load, self.theme)
        self.delete_btn = Button((PANEL.centerx - w // 2, y, w, 56), "Supprimer", self._delete,
                                 self.theme, danger=True)
        self.buttons = [
            Button((PANEL.centerx - 115 - w, y, w, 56), "Retour", self._back, self.theme),
            self.delete_btn,
            self.load_btn,
        ]

    # ---------- actions ----------
    def _back(self):
        from afrilife.scenes.main_menu import MainMenuScene
        self.game.change_scene(MainMenuScene(self.game))

    def _load(self):
        if self.selected is None:
            return
        from afrilife.scenes.play import PlayScene
        self.game.change_scene(PlayScene(self.game, self.saves[self.selected]))

    def _delete(self):
        if self.selected is None:
            return
        if not self.confirm_delete:  # 1er clic : demande de confirmation
            self.confirm_delete = True
            return
        save_system.delete_save(self.saves.pop(self.selected))
        self.confirm_delete = False
        self.selected = min(self.selected, len(self.saves) - 1) if self.saves else None
        self._clamp_scroll()

    def _select(self, index):
        if index != self.selected:
            self.confirm_delete = False
        self.selected = index
        self._ensure_visible(index)

    # ---------- défilement ----------
    def _max_scroll(self) -> int:
        content = len(self.saves) * (CARD_H + CARD_GAP) - CARD_GAP
        return max(0, content - LIST_AREA.h)

    def _clamp_scroll(self):
        self.scroll = max(0, min(self.scroll, self._max_scroll()))

    def _ensure_visible(self, index):
        top = index * (CARD_H + CARD_GAP)
        if top < self.scroll:
            self.scroll = top
        elif top + CARD_H > self.scroll + LIST_AREA.h:
            self.scroll = top + CARD_H - LIST_AREA.h

    def _card_rect(self, index) -> pygame.Rect:
        return pygame.Rect(LIST_AREA.x, LIST_AREA.y + index * (CARD_H + CARD_GAP) - self.scroll,
                           LIST_AREA.w, CARD_H)

    # ---------- boucle ----------
    def handle_event(self, event):
        if event.type == pygame.KEYDOWN:
            if event.key == pygame.K_ESCAPE:
                return self._back()
            if event.key in (pygame.K_RETURN, pygame.K_KP_ENTER):
                return self._load()
            if self.saves and event.key in (pygame.K_UP, pygame.K_DOWN):
                step = -1 if event.key == pygame.K_UP else 1
                self._select(max(0, min(len(self.saves) - 1, (self.selected or 0) + step)))
        elif event.type == pygame.MOUSEWHEEL:
            self.scroll -= event.y * 40
            self._clamp_scroll()
        elif (event.type == pygame.MOUSEBUTTONDOWN and event.button == 1
              and LIST_AREA.collidepoint(event.pos)):
            for i in range(len(self.saves)):
                if self._card_rect(i).collidepoint(event.pos):
                    self._select(i)
        for button in self.buttons:
            button.handle_event(event)

    def update(self, dt):
        has_sel = self.selected is not None
        self.load_btn.enabled = has_sel
        self.delete_btn.enabled = has_sel
        self.delete_btn.text = "Confirmer ?" if self.confirm_delete else "Supprimer"

    def draw(self, surface):
        t = self.theme
        self.game.background.draw(surface, dim=110)
        draw_panel(surface, PANEL, t)
        draw_text(surface, "Charger une partie", 44, t["accent"], bold=True, title=True,
                  center=(PANEL.centerx, PANEL.y + 52))

        if not self.saves:
            draw_text(surface, "Aucune partie sauvegardée pour l'instant.", 24, t["text_muted"],
                      center=LIST_AREA.center)
        else:
            surface.set_clip(LIST_AREA)
            for i, save in enumerate(self.saves):
                rect = self._card_rect(i)
                if rect.colliderect(LIST_AREA):
                    self._draw_card(surface, rect, save, i == self.selected)
            surface.set_clip(None)

        for button in self.buttons:
            button.draw(surface)

    def _draw_card(self, surface, rect, save, selected):
        t = self.theme
        hovered = rect.collidepoint(pygame.mouse.get_pos())
        bg = t["button_hover"] if selected else t["button"]
        card = pygame.Surface(rect.size, pygame.SRCALPHA)
        pygame.draw.rect(card, (*bg, 235 if hovered or selected else 200),
                         card.get_rect(), border_radius=RADIUS)
        surface.blit(card, rect.topleft)
        if selected:
            pygame.draw.rect(surface, t["accent"], rect, width=2, border_radius=RADIUS)

        name = save.get("family_name", "Famille sans nom")
        draw_text(surface, f"Famille {name}", 26, t["text"], bold=True,
                  topleft=(rect.x + 22, rect.y + 8))
        info = f"Jour {save.get('day', 1)}  ·  {format_money(save.get('money', 0))}"
        draw_text(surface, info, 19, t["text_muted"], topleft=(rect.x + 22, rect.y + 44))
        date = "Modifiée le " + format_date(save.get("updated_at"))
        draw_text(surface, date, 17, t["text_muted"],
                  topleft=(rect.right - 260, rect.y + 46))
