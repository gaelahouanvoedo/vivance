#include "Game.hpp"

#include <glm/glm.hpp>

#include "world/NeighborhoodView.hpp"
#include "LoadingPulse.hpp"

#include <chrono>
#include "Screens.hpp"
#include "SettingsPanel.hpp"

#include <random>

#include "afl/audio/AudioSystem.hpp"
#include "afl/core/Log.hpp"
#include "afl/ui/UiSystem.hpp"

#include <RmlUi/Core/ElementDocument.h>

namespace afl::game {

Game::Game(UiSystem& ui, SaveSystem& saves, Stage3D& stage, SceneRenderer& scene, AudioSystem& audio,
           std::filesystem::path root, std::string version)
    : ui_(ui), saves_(saves), stage_(stage), scene_(scene), audio_(audio), root_(std::move(root)),
      version_(std::move(version)) {
    clickSound_ = audio_.load(root_ / "assets" / "sounds" / "ui_click.wav");
    // Textes du jeu : français tant que les options ne sont pas chargées (setSettings).
    localization_.load(root_ / "data" / "lang", std::string(i18n::Localization::kReference));
    appliedLanguage_ = localization_.language();
    i18n::install(&localization_);
    // Les documents RML portent des jetons [[clé]] remplacés au chargement par la langue active.
    ui_.setTranslator([this](const std::string& text) { return localization_.translateMarkup(text); });
    show<MainMenuScreen>();
}

Game::~Game() {
    settingsPanel_.reset();
    screen_.reset();  // ferme le document avant l'arrêt de l'interface
    ui_.setTranslator(nullptr);
    i18n::install(nullptr);
}

namespace {
std::function<void()> g_pulseDraw;
bool g_pulseOn = false;
std::chrono::steady_clock::time_point g_pulseLast{};
} // namespace

void setLoadingPulse(std::function<void()> draw) { g_pulseDraw = std::move(draw); }

void enableLoadingPulse(bool on) {
    g_pulseOn = on;
    g_pulseLast = std::chrono::steady_clock::now();
}

void loadingPulse() {
    if (!g_pulseOn || !g_pulseDraw) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - g_pulseLast < std::chrono::milliseconds(33)) return;
    g_pulseLast = now;
    g_pulseOn = false;  // pas de rappel imbriqué
    g_pulseDraw();
    g_pulseOn = true;
}

void Game::update() {
    if (languagePending_) applyLanguage();
    if (pending_) {
        auto factory = std::move(pending_);
        pending_ = nullptr;
        if (screen_ && screen_->staysDuringNext()) {
            // Écran de chargement : il reste à l'écran pendant la construction du suivant (images dessinées par
            // loadingPulse, document ramené au premier plan), puis il est fermé.
            if (auto* doc = screen_->document()) doc->PullToFront();
            enableLoadingPulse(true);
            std::unique_ptr<Screen> next;
            try {
                next = factory();
            } catch (...) {
                enableLoadingPulse(false);
                throw;
            }
            enableLoadingPulse(false);
            screen_->close();
            screen_ = std::move(next);
        } else {
            if (screen_) screen_->close();  // l'ancien écran ferme son document et retire son modèle, encore entier
            screen_.reset();
            screen_ = factory();
        }
    }
    if (screen_) screen_->tick();
}

void Game::onEscape() {
    if (settingsOpen()) {  // Échap ferme d'abord les options
        settingsPanel_->close();
        return;
    }
    if (screen_ && !pending_) {
        screen_->onEscape();
    }
}

bool Game::onEvent(SDL_Event& event) {
    if (settingsOpen()) return false;  // les options captent la souris et le clavier
    return screen_ && !pending_ && screen_->onEvent(event);
}

void Game::playClick() {
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> pitch(0.96f, 1.07f);
    const float gain = static_cast<float>(settings_.masterVolume) / 100.0f * static_cast<float>(settings_.uiVolume) / 100.0f;
    if (gain > 0.0f) audio_.play(clickSound_, gain, pitch(rng));
}

Rml::Context* Game::context() const {
    return ui_.context();
}

void Game::setSettings(GameSettings settings, std::filesystem::path file,
                       std::function<void(const GameSettings&)> applier) {
    settings_ = std::move(settings);
    settingsFile_ = std::move(file);
    applier_ = std::move(applier);
    if (applier_) applier_(settings_);
    if (settings_.language != appliedLanguage_) applyLanguage();  // avant le premier écran : rien à retraduire
}

void Game::applySettings() {
    settings_.clamp();
    if (applier_) applier_(settings_);
    settings_.save(settingsFile_);
    // Jamais pendant un événement de l'interface (les documents vont être rechargés) : à l'image suivante.
    if (settings_.language != appliedLanguage_) languagePending_ = true;
}

void Game::applyLanguage() {
    languagePending_ = false;
    appliedLanguage_ = settings_.language;
    // Tables relues depuis le disque : une traduction corrigée s'applique aussi en changeant de langue.
    localization_.load(root_ / "data" / "lang", settings_.language);
    if (screen_ && !pending_) screen_->languageChanged();  // un écran en attente naîtra dans la nouvelle langue
    if (settingsPanel_) settingsPanel_->languageChanged();
}

void Game::openSettings() {
    if (!settingsPanel_) settingsPanel_ = std::make_unique<SettingsPanel>(*this);
    settingsPanel_->open();
}

bool Game::settingsOpen() const {
    return settingsPanel_ && settingsPanel_->isOpen();
}

} // namespace afl::game

namespace afl::game {

std::shared_ptr<world::NeighborhoodView> Game::cityView(const world::Neighborhood& neighborhood, int hiddenLot, int animatedLot) {
    if (cityView_ && cityView_->neighborhood().id == neighborhood.id) {
        // Déjà chargée : on remet son état d'écran à zéro (carte : survol, sélection, trajet) et on change la parcelle active.
        cityView_->setHovered(-1);
        cityView_->setSelected(-1);
        cityView_->setOwned(-1);
        cityView_->setRoute({});
        cityView_->setVehicle(nullptr, glm::mat4(1.0f));
        cityView_->setActiveLot(hiddenLot, animatedLot);
        return cityView_;
    }
    cityView_.reset();   // une autre ville (ou aucune) : l'ancienne vue est rendue d'abord (mémoire)
    cityView_ = std::make_shared<world::NeighborhoodView>(scene_, neighborhood, hiddenLot, animatedLot);
    return cityView_;
}

void Game::releaseCityView() { cityView_.reset(); }

} // namespace afl::game
