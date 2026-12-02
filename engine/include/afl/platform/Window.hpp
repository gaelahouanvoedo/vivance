#pragma once

#include <functional>
#include <string>
#include <vector>

#include <volk.h>

struct SDL_Window;
union SDL_Event;

namespace afl {

class Window {
public:
    struct Desc {
        std::string title;
        int width = 1280;   // taille en mode fenêtré (réduite si l'écran est plus petit)
        int height = 720;
        bool maximized = true;  // agrandie au lancement : occupe l'écran sans passer sous la barre des tâches
    };

    explicit Window(const Desc& desc);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Traite les événements en attente et transmet chacun à onEvent (interface, jeu) ;
    // renvoie false quand l'utilisateur ferme la fenêtre.
    bool pollEvents(const std::function<void(SDL_Event&)>& onEvent = {});

    std::vector<const char*> requiredInstanceExtensions() const;
    VkSurfaceKHR createSurface(VkInstance instance) const;
    VkExtent2D pixelSize() const;
    // Plein écran ou fenêtre. En plein écran, width × height : mode vidéo choisi (le plus proche) ; 0 ou résolution du
    // bureau : plein écran sans bordure, à la résolution du bureau.
    void setFullscreen(bool fullscreen, int width = 0, int height = 0);
    // Taille de la fenêtre (mode fenêtré), centrée sur l'écran.
    void setSize(int width, int height);
    // Résolutions proposées : modes de l'écran principal (sans doublons, de la plus grande à la plus petite).
    std::vector<std::pair<int, int>> resolutions() const;

    bool minimized() const { return minimized_; }
    bool consumeResized();
    SDL_Window* handle() const { return window_; }

private:
    SDL_Window* window_ = nullptr;
    bool resized_ = false;
    bool minimized_ = false;
};

} // namespace afl
