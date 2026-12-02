#include "afl/platform/Window.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

#include <algorithm>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace afl {

Window::Window(const Desc& desc) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fail(std::string("SDL_Init : ") + SDL_GetError());
    }
    // La fenêtre doit tenir dans la zone utile de l'écran (hors barre des tâches), bords compris.
    int width = desc.width;
    int height = desc.height;
    SDL_Rect usable{};
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) {
        width = std::min(width, usable.w - 16);
        height = std::min(height, usable.h - 48);  // place pour la barre de titre
    }
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.maximized) flags |= SDL_WINDOW_MAXIMIZED;
    window_ = SDL_CreateWindow(desc.title.c_str(), width, height, flags);
    if (!window_) {
        fail(std::string("Création de la fenêtre : ") + SDL_GetError());
    }
    SDL_SetWindowMinimumSize(window_, 1024, 600);  // en dessous, l'interface ne tient plus
    AFL_INFO("Fenêtre {}x{} créée{}", width, height, desc.maximized ? " (agrandie)" : "");
}

Window::~Window() {
    if (window_) {
        SDL_DestroyWindow(window_);
    }
    SDL_Quit();
}

bool Window::pollEvents(const std::function<void(SDL_Event&)>& onEvent) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (onEvent) {
            onEvent(event);
        }
        switch (event.type) {
        case SDL_EVENT_QUIT:
            return false;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            resized_ = true;
            break;
        case SDL_EVENT_WINDOW_MINIMIZED:
            minimized_ = true;
            break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
            minimized_ = false;
            resized_ = true;
            break;
        default:
            break;
        }
    }
    return true;
}

std::vector<const char*> Window::requiredInstanceExtensions() const {
    Uint32 count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!names) {
        fail(std::string("Extensions Vulkan de la fenêtre : ") + SDL_GetError());
    }
    return {names, names + count};
}

VkSurfaceKHR Window::createSurface(VkInstance instance) const {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(window_, instance, nullptr, &surface)) {
        fail(std::string("Surface Vulkan : ") + SDL_GetError());
    }
    return surface;
}

void Window::setFullscreen(bool fullscreen, int width, int height) {
    // Plein écran à la résolution demandée : mode vidéo exclusif le plus proche (même fréquence que le bureau si
    // possible) ; résolution du bureau, ou aucune trouvée : plein écran « bureau », sans changement de mode.
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
    SDL_DisplayMode mode{};
    const bool native = !desktop || width <= 0 || height <= 0 || (desktop->w == width && desktop->h == height);
    if (fullscreen && !native && SDL_GetClosestFullscreenDisplayMode(display, width, height, desktop->refresh_rate, false, &mode)) {
        SDL_SetWindowFullscreenMode(window_, &mode);
    } else {
        SDL_SetWindowFullscreenMode(window_, nullptr);
    }
    SDL_SetWindowFullscreen(window_, fullscreen);
    resized_ = true;
}

void Window::setSize(int width, int height) {
    if (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) return;
    SDL_RestoreWindow(window_);
    SDL_SetWindowSize(window_, width, height);
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    resized_ = true;
}

std::vector<std::pair<int, int>> Window::resolutions() const {
    std::vector<std::pair<int, int>> result;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
    for (int i = 0; modes && i < count; ++i) {
        const std::pair<int, int> size{modes[i]->w, modes[i]->h};
        if (size.first >= 1024 && size.second >= 600 && std::ranges::find(result, size) == result.end()) result.push_back(size);
    }
    SDL_free(modes);
    if (result.empty()) result = {{1920, 1080}, {1600, 900}, {1280, 720}};
    std::ranges::sort(result, std::greater{});
    return result;
}

VkExtent2D Window::pixelSize() const {
    int w = 0;
    int h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    return {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
}

bool Window::consumeResized() {
    bool was = resized_;
    resized_ = false;
    return was;
}

} // namespace afl
