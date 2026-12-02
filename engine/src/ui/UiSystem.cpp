#include "afl/ui/UiSystem.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/platform/Window.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/ui/UiRenderer.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include <SDL3/SDL.h>
#include <RmlUi/Core.h>
#include <RmlUi_Platform_SDL.h>
#include <pugixml.hpp>
#include <stb_image.h>

namespace afl {
namespace {

constexpr float kReferenceHeight = 720.0f;

Rml::Vector2i toRml(VkExtent2D extent) {
    return {static_cast<int>(extent.width), static_cast<int>(extent.height)};
}

// Interface système SDL + traduction des textes par le jeu.
class TranslatingSystemInterface final : public SystemInterface_SDL {
public:
    using SystemInterface_SDL::SystemInterface_SDL;

    int TranslateString(Rml::String& translated, const Rml::String& input) override {
        if (!translator) {
            translated = input;
            return 0;
        }
        translated = translator(input);
        return translated != input ? 1 : 0;  // nombre de remplacements (au moins un)
    }

    UiSystem::Translator translator;

    // Curseurs du jeu. RmlUi annonce le curseur de l'élément survolé (propriété CSS cursor, vide s'il n'en a pas) ;
    // sans curseur imposé par l'interface, c'est celui de la scène 3D (world) qui s'affiche. Sans curseurs chargés,
    // ceux du système (comportement d'origine de RmlUi).
    void SetMouseCursor(const Rml::String& name) override {
        ui = name;
        apply();
    }

    void apply() {
        if (cursors.empty()) {
            SystemInterface_SDL::SetMouseCursor(ui);
            return;
        }
        // « default » : l'élément ne demande rien de particulier (fond, carte 3D) : le curseur de la scène l'emporte.
        const std::string& wanted = (ui.empty() || ui == "auto" || ui == "default") && !world.empty() ? world : ui;
        SDL_Cursor* cursor = find(wanted);
        if (!cursor) cursor = find(fallback);
        if (cursor && cursor != shown) {
            SDL_SetCursor(cursor);
            shown = cursor;
        }
    }

    SDL_Cursor* find(const std::string& name) const {
        const auto it = byName.find(name.empty() ? fallback : name);
        return it != byName.end() ? it->second : nullptr;
    }

    ~TranslatingSystemInterface() override {
        for (SDL_Cursor* c : cursors) SDL_DestroyCursor(c);
    }

    std::vector<SDL_Cursor*> cursors;
    std::map<std::string, SDL_Cursor*> byName;  // nom CSS -> curseur
    std::string fallback = "default";
    std::string ui;
    std::string world;
    SDL_Cursor* shown = nullptr;
};

// Image PNG -> surface SDL (RGBA, possédée par la surface). nullptr si illisible.
SDL_Surface* loadSurface(const std::filesystem::path& file) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load(file.string().c_str(), &w, &h, &channels, 4);
    if (!pixels) return nullptr;
    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (surface) {
        for (int y = 0; y < h; ++y) {
            std::memcpy(static_cast<std::byte*>(surface->pixels) + static_cast<size_t>(y) * static_cast<size_t>(surface->pitch),
                        pixels + static_cast<size_t>(y) * static_cast<size_t>(w) * 4, static_cast<size_t>(w) * 4);
        }
    }
    stbi_image_free(pixels);
    return surface;
}

} // namespace

UiSystem::UiSystem(Window& window, Renderer& renderer, const std::filesystem::path& shaderDir)
    : window_(window), renderer_(renderer) {
    system_ = std::make_unique<TranslatingSystemInterface>(window.handle());
    renderInterface_ = std::make_unique<UiRenderer>(renderer, shaderDir);
    Rml::SetSystemInterface(system_.get());
    Rml::SetRenderInterface(renderInterface_.get());
    if (!Rml::Initialise()) {
        fail("Initialisation de l'interface (RmlUi) impossible");
    }
    context_ = Rml::CreateContext("main", toRml(window.pixelSize()));
    if (!context_) {
        fail("Création du contexte d'interface impossible");
    }
    context_->SetDensityIndependentPixelRatio(SDL_GetWindowDisplayScale(window.handle()));
}

UiSystem::~UiSystem() {
    Rml::Shutdown();  // libère documents, polices et textures avant le moteur de rendu
    renderInterface_.reset();
}

void UiSystem::loadFonts(const std::filesystem::path& directory, const std::string& family) {
    int loaded = 0;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto& path = entry.path();
        if (path.extension() != ".ttf" && path.extension() != ".otf") {
            continue;
        }
        const std::string stem = path.stem().string();
        int weight = 400;
        if (const auto dash = stem.rfind('-'); dash != std::string::npos) {
            try {
                weight = std::stoi(stem.substr(dash + 1));
            } catch (const std::exception&) {
                weight = 400;
            }
        }
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        std::vector<std::byte> data(static_cast<size_t>(file.tellg()));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        const Rml::Span<const Rml::byte> span(reinterpret_cast<const Rml::byte*>(data.data()), data.size());
        if (Rml::LoadFontFace(span, family, Rml::Style::FontStyle::Normal,
                              static_cast<Rml::Style::FontWeight>(weight))) {
            fontData_.push_back(std::move(data));
            ++loaded;
        } else {
            AFL_WARN("Police illisible : {}", path.string());
        }
    }
    if (loaded == 0) {
        fail("Aucune police d'interface trouvée dans " + directory.string());
    }
    AFL_INFO("{} graisses de la police « {} » chargées", loaded, family);
}

void UiSystem::loadFont(const std::filesystem::path& file, const std::string& family, int weight) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) {
        fail("Police introuvable : " + file.string());
    }
    std::vector<std::byte> data(static_cast<size_t>(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    const Rml::Span<const Rml::byte> span(reinterpret_cast<const Rml::byte*>(data.data()), data.size());
    if (!Rml::LoadFontFace(span, family, Rml::Style::FontStyle::Normal, static_cast<Rml::Style::FontWeight>(weight))) {
        fail("Police illisible : " + file.string());
    }
    fontData_.push_back(std::move(data));
}

void UiSystem::setTranslator(Translator translator) {
    static_cast<TranslatingSystemInterface&>(*system_).translator = std::move(translator);
}

void UiSystem::loadCursors(const std::filesystem::path& description, const std::filesystem::path& imageDir) {
    pugi::xml_document doc;
    if (const auto result = doc.load_file(description.c_str()); !result) {
        AFL_WARN("Curseurs illisibles : {} ({}) : curseurs du système", description.string(), result.description());
        return;
    }
    auto& system = static_cast<TranslatingSystemInterface&>(*system_);
    // Écrans à 150 % / 200 % : SDL choisit l'image de la bonne taille parmi celles fournies.
    SDL_SetHint(SDL_HINT_MOUSE_DPI_SCALE_CURSORS, "1");
    const auto root = doc.child("Cursors");
    const std::string fallbackId = root.attribute("fallback").as_string("arrow");
    for (const auto node : root.children("Cursor")) {
        const std::string id = node.attribute("id").as_string();
        const std::string file = node.attribute("file").as_string(id.c_str());
        std::istringstream sizes(node.attribute("sizes").as_string("32"));
        SDL_Surface* base = nullptr;
        for (int size = 0; sizes >> size;) {
            SDL_Surface* image = loadSurface(imageDir / (file + "_" + std::to_string(size) + ".png"));
            if (!image) {
                AFL_WARN("Curseur {} : image {} px introuvable", id, size);
                continue;
            }
            if (!base) {
                base = image;  // la première : échelle 100 %
            } else {
                SDL_AddSurfaceAlternateImage(base, image);  // garde sa propre référence
                SDL_DestroySurface(image);
            }
        }
        if (!base) continue;
        SDL_Cursor* cursor = SDL_CreateColorCursor(base, static_cast<int>(node.attribute("hot_x").as_float(0.0f) + 0.5f),
                                                   static_cast<int>(node.attribute("hot_y").as_float(0.0f) + 0.5f));
        SDL_DestroySurface(base);
        if (!cursor) {
            AFL_WARN("Curseur {} : création impossible ({})", id, SDL_GetError());
            continue;
        }
        system.cursors.push_back(cursor);
        std::istringstream names(node.attribute("names").as_string());
        for (std::string name; names >> name;) system.byName[name] = cursor;
        if (id == fallbackId) {
            system.byName[""] = cursor;
            system.fallback = names.str().empty() ? id : names.str().substr(0, names.str().find(' '));
        }
    }
    AFL_INFO("{} curseurs de souris chargés", system.cursors.size());
    system.shown = nullptr;
    system.apply();
}

void UiSystem::setWorldCursor(const std::string& name) {
    auto& system = static_cast<TranslatingSystemInterface&>(*system_);
    if (system.world == name) return;
    system.world = name;
    system.apply();
}

void UiSystem::processEvent(SDL_Event& event) {
    RmlSDL::InputEventHandler(context_, window_.handle(), event);
}

void UiSystem::update() {
    const auto size = toRml(renderer_.extent());
    if (context_->GetDimensions() != size) {
        context_->SetDimensions(size);
    }
    // L'interface est conçue sur une hauteur de référence de 720 px : 1 dp = 1 px en 1280×720,
    // 1,5 px en 1920×1080, 2 px en 2560×1440. La mise à l'échelle Windows est déjà incluse dans
    // la taille en pixels de la fenêtre : mêmes proportions partout, sans positions à recalculer.
    const float ratio = std::clamp(static_cast<float>(size.y) / kReferenceHeight, 0.6f, 4.0f);
    if (context_->GetDensityIndependentPixelRatio() != ratio) {
        context_->SetDensityIndependentPixelRatio(ratio);
    }
    context_->Update();
}

void UiSystem::render() {
    renderInterface_->beginFrame(renderer_.commandBuffer(), renderer_.extent());
    context_->Render();
}

} // namespace afl
