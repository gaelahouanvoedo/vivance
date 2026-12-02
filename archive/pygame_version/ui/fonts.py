import pygame

_cache: dict[tuple, pygame.font.Font] = {}


def get_font(size: int, bold: bool = False, title: bool = False) -> pygame.font.Font:
    key = (size, bold, title)
    if key not in _cache:
        names = "georgia,timesnewroman,serif" if title else "segoeui,arial,sans"
        _cache[key] = pygame.font.SysFont(names, size, bold=bold)
    return _cache[key]


def draw_text(surface, text, size, color, center=None, topleft=None,
              bold=False, title=False, shadow=False):
    font = get_font(size, bold, title)
    img = font.render(text, True, color)
    rect = img.get_rect(center=center) if center else img.get_rect(topleft=topleft)
    if shadow:
        shade = font.render(text, True, (0, 0, 0))
        shade.set_alpha(140)
        surface.blit(shade, rect.move(3, 4))
    surface.blit(img, rect)
    return rect
