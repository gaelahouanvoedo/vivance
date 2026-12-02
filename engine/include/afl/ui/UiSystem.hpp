#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

union SDL_Event;
class SystemInterface_SDL;

namespace Rml {
class Context;
}

namespace afl {

class Renderer;
class UiRenderer;
class Window;

// Interface du jeu (RmlUi) : initialisation, polices, contexte, entrées et rendu.
class UiSystem {
public:
    UiSystem(Window& window, Renderer& renderer, const std::filesystem::path& shaderDir);
    ~UiSystem();
    UiSystem(const UiSystem&) = delete;
    UiSystem& operator=(const UiSystem&) = delete;

    // Charge toutes les polices d'un dossier sous un nom de famille imposé. La graisse est lue
    // dans le nom du fichier (« Famille-700.ttf ») : fiable même si les métadonnées sont fausses.
    void loadFonts(const std::filesystem::path& directory, const std::string& family);

    // Charge un seul fichier de police sous un nom de famille (ex. police d'icônes « lucide »).
    void loadFont(const std::filesystem::path& file, const std::string& family, int weight = 400);

    void processEvent(SDL_Event& event);
    void update();
    // À appeler entre Renderer::beginMainPass() et endMainPass().
    void render();

    Rml::Context* context() const { return context_; }

    // Traduction des textes des documents (RmlUi appelle SystemInterface::TranslateString pour chaque
    // texte chargé ou mis à jour par une liaison de données). Le moteur ne connaît pas les langues :
    // le jeu fournit la fonction. Sans traducteur, les textes sont affichés tels quels.
    using Translator = std::function<std::string(const std::string&)>;
    void setTranslator(Translator translator);

    // Curseurs de souris dessinés pour le jeu (à la place de ceux du système) : description XML (images, point
    // actif, noms de la propriété CSS « cursor » servis ; voir data/ui/cursors.xml) et dossier des images.
    // Ensuite, chaque élément de l'interface montre le curseur de sa propriété cursor (pointer, text...).
    void loadCursors(const std::filesystem::path& description, const std::filesystem::path& imageDir);
    // Curseur au-dessus de la scène 3D (là où l'interface n'en impose aucun) : « pointer » sur un objet
    // cliquable, « grabbing » pendant qu'on tourne la caméra... Vide : la flèche.
    void setWorldCursor(const std::string& name);

private:
    Window& window_;
    Renderer& renderer_;
    std::unique_ptr<SystemInterface_SDL> system_;  // TranslatingSystemInterface (UiSystem.cpp)
    std::unique_ptr<UiRenderer> renderInterface_;
    Rml::Context* context_ = nullptr;
    std::vector<std::vector<std::byte>> fontData_;  // doit vivre aussi longtemps que RmlUi
};

} // namespace afl
