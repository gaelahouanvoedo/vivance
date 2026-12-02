#pragma once

#include <filesystem>
#include <vector>

#include <glm/vec3.hpp>

#include "afl/renderer/SkyPass.hpp"

namespace afl::game::world {

// Ciel de la ville (data/tuning/sky.xml) : couleurs heure par heure, course du soleil à la latitude de la ville,
// lune et ses phases, étoiles, nuages. Sert au dessin du ciel (SkyPass) et à la direction de la lumière du jour.
struct SkyTuning {
    struct Key {
        float hour = 0.0f;
        glm::vec3 skyTop{0.5f, 0.7f, 0.9f};   // linéaire
        glm::vec3 horizon{0.8f, 0.9f, 1.0f};  // linéaire
    };
    float latitude = 14.7f;      // degrés
    float axialTilt = 23.44f;    // degrés
    float sunDisc = 2.2f;        // diamètre apparent dessiné (degrés, agrandi pour la lisibilité)
    float moonCycleDays = 29.53f;
    float starsFadeIn = 19.5f;   // heure où les étoiles apparaissent
    float starsFadeOut = 5.8f;   // heure où elles disparaissent
    float cloudCoverage = 0.25f; // couverture par beau temps
    float cloudSpeed = 2.0f;     // vent (m/s)
    glm::vec3 cloudColor{1.0f};
    std::vector<Key> keys;       // triés par heure

    static SkyTuning load(const std::filesystem::path& file);

    // Ciel à un instant : heure du jour (0 – 24), jour de l'année (0 – 365), jour de jeu (phases de la lune).
    struct Look {
        glm::vec3 skyTop{0.5f, 0.7f, 0.9f};
        glm::vec3 horizon{0.8f, 0.9f, 1.0f};
        glm::vec3 sunDirection{0.0f, 1.0f, 0.0f};   // vers le soleil (X est, Y haut, Z sud)
        glm::vec3 moonDirection{0.0f, -1.0f, 0.0f}; // vers la lune
        float moonPhase = 0.5f;                     // 0 nouvelle lune, 0,5 pleine lune
        float stars = 0.0f;                         // 0 de jour, 1 en pleine nuit
        float coverage = 0.25f;
        glm::vec3 cloudColor{1.0f};
        // Direction d'où vient la lumière principale (soleil le jour, lune la nuit), jamais trop rasante.
        glm::vec3 lightDirection{0.4f, 0.6f, 0.7f};
    };
    Look at(double hour, float dayOfYear, double gameDay) const;

    // Constantes du ciel dessiné (SkyPass, sans le repère de la caméra que Stage3D ajoute). Météo : nuages (0 à 1),
    // ciel de pluie (0 à 1), poussière de l'harmattan (0 à 1), vent (facteur) ; day : 0 la nuit, 1 en plein jour ;
    // golden : lumière dorée du matin et du soir ; flash : éclair d'orage (0 à 1).
    struct Weather {
        float clouds = 0.0f;
        float overcast = 0.0f;
        float haze = 0.0f;
        float wind = 1.0f;
        float day = 1.0f;
        float golden = 0.0f;
        float flash = 0.0f;
    };
    SkyPass::State state(const Look& look, const Weather& weather) const;
};

} // namespace afl::game::world
