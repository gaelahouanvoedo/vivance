#pragma once

#include "sim/Aging.hpp"

#include <string>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>

namespace Rml {
class ElementDocument;
}

namespace afl::game {

class Game;

// Fenêtre des options, ouverte par-dessus n'importe quel écran (menu, créateur, ville, construction) :
// l'écran en cours reste intact derrière. Chaque changement est appliqué et enregistré aussitôt.
class SettingsPanel {
public:
    explicit SettingsPanel(Game& game);
    ~SettingsPanel();
    SettingsPanel(const SettingsPanel&) = delete;
    SettingsPanel& operator=(const SettingsPanel&) = delete;

    void open();
    void close();
    bool isOpen() const { return open_; }
    // Langue changée : libellés recalculés et document rechargé (onglet et défilement d'onglet conservés).
    void languageChanged();

private:
    void changed(bool graphicsDetail = false);
    // Curseur déplacé : sa valeur (portée par l'événement) rangée dans le réglage lié au champ (data-value).
    void takeSlider(const Rml::Event& event);
    void set(const std::string& key, const std::string& value);
    void refreshLabels();
    void loadDocument();

    Game& game_;
    Rml::DataModelHandle model_;
    Rml::ElementDocument* document_ = nullptr;
    bool open_ = false;
    std::string tab_ = "display";
    std::vector<std::string> resolutions_;
    std::string resolution_;      // « 1920 × 1080 »
    std::string recommended_;     // préréglage conseillé pour la carte graphique
    std::string gpu_;
    std::string fpsLabel_;
    std::string lifespanSummary_;  // « Bébé 4 j · Enfant 14 j · ... » selon la durée de vie choisie
    sim::AgingTuning aging_;
};

} // namespace afl::game
