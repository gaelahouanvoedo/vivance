#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "SaveSystem.hpp"
#include "Settings.hpp"
#include "i18n/Localization.hpp"
#include "sim/Economy.hpp"

namespace Rml {
class Context;
}

union SDL_Event;

namespace afl {
class AudioSystem;
class SceneRenderer;
class UiSystem;
}

namespace afl::game {

class Screen;
class SettingsPanel;
class Stage3D;
namespace world {
struct Neighborhood;
class NeighborhoodView;
}

// État global du jeu : écran actif, sauvegardes, demande de fermeture.
// Les changements d'écran sont différés à update() : jamais pendant un événement de l'interface.
class Game {
public:
    Game(UiSystem& ui, SaveSystem& saves, Stage3D& stage, SceneRenderer& scene, AudioSystem& audio,
         std::filesystem::path root, std::string version);
    ~Game();

    template <typename T, typename... Args>
    void show(Args... args) {
        pending_ = [this, args...]() -> std::unique_ptr<Screen> { return std::make_unique<T>(*this, args...); };
    }

    // Écran lourd à construire (maison : personnages, animations, meubles) : un écran de chargement s'affiche
    // d'abord (message, astuce), puis l'écran demandé est construit derrière lui.
    template <typename T, typename... Args>
    void showLoading(std::string messageKey, Args... args) {
        std::function<std::unique_ptr<Screen>()> next = [this, args...]() -> std::unique_ptr<Screen> {
            return std::make_unique<T>(*this, args...);
        };
        showLoadingFactory(std::move(messageKey), std::move(next));
    }
    void showLoadingFactory(std::string messageKey, std::function<std::unique_ptr<Screen>()> next);
    // D'un terrain à l'autre pendant la partie (monde réel, docs/plan-streaming.md étape D) : la ville est déjà chargée
    // (cityView), le terrain d'arrivée est construit sans écran de chargement et la caméra reste exactement où elle était
    // (même point visé, même recul, même angle) ; au premier terrain de la partie, l'écran de chargement habituel.
    template <typename T, typename... Args>
    void showSeamless(std::string messageKey, Args... args) {
        if (!cityView_) {
            showLoading<T>(std::move(messageKey), args...);
            return;
        }
        keepLotView_ = true;
        show<T>(args...);
    }
    // Lu (et remis à faux) par le terrain qui arrive : garder la vue de la caméra.
    bool takeKeepLotView() { return std::exchange(keepLotView_, false); }
    void showFactory(std::function<std::unique_ptr<Screen>()> factory) { pending_ = std::move(factory); }

    void update();
    void onEscape();
    // Événement brut (souris...) proposé à l'écran avant l'interface ; true s'il est consommé.
    bool onEvent(SDL_Event& event);
    void requestQuit() { running_ = false; }
    bool running() const { return running_; }

    Rml::Context* context() const;
    UiSystem& ui() { return ui_; }
    SaveSystem& saves() { return saves_; }
    const std::string& version() const { return version_; }
    std::filesystem::path document(const std::string& name) const { return root_ / "data" / "ui" / name; }
    const std::filesystem::path& root() const { return root_; }
    // Dossier du joueur (Documents/AfriLife) : sauvegardes, Editor Data...
    const std::filesystem::path& userDirectory() const { return userDirectory_; }
    void setUserDirectory(std::filesystem::path dir) { userDirectory_ = std::move(dir); }
    // Monnaie et fonds de départ (data/tuning/economy.xml).
    const sim::Economy& economy() const { return economy_; }
    void setEconomy(sim::Economy economy) { economy_ = std::move(economy); }
    Stage3D& stage() { return stage_; }
    SceneRenderer& scene() { return scene_; }
    // Vue de la ville gardée d'un écran à l'autre (docs/plan-streaming.md, étape 1) : chargée une fois par partie,
    // puis seulement la parcelle active change (NeighborhoodView::setActiveLot) ; plus de rechargement de tous les lieux
    // et décors à chaque terrain. Rendue au menu principal (releaseCityView).
    std::shared_ptr<world::NeighborhoodView> cityView(const world::Neighborhood& neighborhood, int hiddenLot = -1, int animatedLot = -1);
    void releaseCityView();
    // Son de clic de l'interface (légère variation de hauteur à chaque clic), au volume des options.
    void playClick();

    // --- Options du joueur (Documents/AfriLife/Réglages.json)
    const GameSettings& settings() const { return settings_; }
    GameSettings& settingsForEdit() { return settings_; }
    // Branché par main : fenêtre, rendu, caméra (ce que Game ne possède pas).
    void setSettings(GameSettings settings, std::filesystem::path file,
                     std::function<void(const GameSettings&)> applier);
    void applySettings();  // applique et enregistre
    void openSettings();
    bool settingsOpen() const;
    // Informations matérielles affichées dans les options.
    void setHardware(std::string gpuName, std::vector<std::pair<int, int>> resolutions) {
        gpuName_ = std::move(gpuName);
        resolutions_ = std::move(resolutions);
    }
    const std::string& gpuName() const { return gpuName_; }

    // --- Langue (data/lang) : changée depuis les options, appliquée à l'image suivante sans redémarrer.
    // L'écran en cours et la fenêtre des options sont retraduits sur place (état du joueur conservé).
    const i18n::Localization& localization() const { return localization_; }
    const std::vector<std::pair<int, int>>& resolutions() const { return resolutions_; }

private:
    void applyLanguage();

    UiSystem& ui_;
    SaveSystem& saves_;
    Stage3D& stage_;
    SceneRenderer& scene_;
    AudioSystem& audio_;
    int clickSound_ = -1;
    std::filesystem::path root_;
    std::filesystem::path userDirectory_;
    sim::Economy economy_;
    std::string version_;
    std::unique_ptr<Screen> screen_;
    GameSettings settings_;
    std::filesystem::path settingsFile_;
    std::function<void(const GameSettings&)> applier_;
    std::unique_ptr<SettingsPanel> settingsPanel_;
    std::string gpuName_;
    std::vector<std::pair<int, int>> resolutions_;
    std::function<std::unique_ptr<Screen>()> pending_;
    i18n::Localization localization_;
    std::string appliedLanguage_;  // langue chargée (celle des options une fois appliquée)
    bool languagePending_ = false;
    bool running_ = true;
    std::shared_ptr<world::NeighborhoodView> cityView_;
    bool keepLotView_ = false;   // détruite en premier (avant la scène)
};

} // namespace afl::game
