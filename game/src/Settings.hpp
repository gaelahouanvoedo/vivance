#pragma once

#include <filesystem>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace afl::game {

// Options du joueur, enregistrées dans Documents/AfriLife/Réglages.json (fichier lisible et modifiable).
struct GameSettings {
    // --- Affichage
    bool fullscreen = false;
    int resolutionWidth = 1920;
    int resolutionHeight = 1080;
    int renderScale = 100;          // % de la résolution pour la scène 3D (l'interface reste nette)
    bool dynamicResolution = false; // baisse l'échelle quand les images ralentissent
    int maxFps = 60;                // 0 : illimité
    bool vsync = true;
    bool depthOfField = false;
    bool motionBlur = false;
    bool seeThrough = true;           // décor estompé en rond devant le personnage choisi (option Affichage)
    bool shadowsEnabled = true;       // ombres du soleil et des lampes (désactivées : plus de cartes d'ombre, image plus légère)
    std::string shadows = "high";     // qualité des ombres : low, medium, high, ultra (shadowMapSizes)
    bool ambientOcclusion = true;      // ombre douce des recoins (post-traitement)
    std::string antialiasing = "taa"; // taa (temporel, plus lisse) ou fxaa (plus léger)
    std::string quality = "medium";  // low, medium, high, very_high, custom

    // --- Audio (0..100)
    int masterVolume = 80;
    int musicVolume = 70;     // musique et ambiance d'arrière-plan
    int effectsVolume = 80;   // effets sonores du monde
    int uiVolume = 55;        // sons de l'interface
    int dialogueVolume = 80;  // voix des personnages
    int videoVolume = 80;     // cinématiques

    // --- Écran
    int fieldOfView = 100;  // % du champ de vision par défaut
    int brightness = 100;   // % de luminosité de la scène

    // --- Simulation
    bool autonomy = true;    // les personnages non dirigés agissent seuls
    std::string lifespan = "normal";  // durée de vie : very_short, short, normal, long, off (data/tuning/aging.xml)

    // --- Jeu
    std::string language = "fr";       // fr, en
    std::string freeWill = "normal";   // off, low, normal, high : initiative des personnages dirigés
    int maxFamilySize = 8;             // 4..8
    bool manualDriving = false;        // conduite des voitures par le joueur
    bool autosave = true;
    int autosaveMinutes = 10;
    std::string temperatureUnit = "c";  // c, f
    std::string heightUnit = "cm";      // cm, ft
    std::string weightUnit = "kg";      // kg, lb
    std::string nameOrder = "first_last";  // first_last : « Prénom Nom » ; last_first : « Nom Prénom »

    // Côté des cartes d'ombre (cascades du soleil, faces des lampes ; 0 : pas d'ombres de lampes) selon shadows.
    std::pair<unsigned, unsigned> shadowMapSizes() const;
    // Applique un préréglage graphique (échelle, résolution dynamique, ombres, occlusion, anti-crénelage, effets, images/s).
    void applyQuality(const std::string& preset);
    // Préréglage correspondant aux valeurs actuelles (« custom » si aucun ne correspond).
    std::string matchingQuality() const;
    // Préréglage conseillé pour la carte graphique détectée.
    static std::string recommendedQuality(const std::string& gpuName);
    // Corrige toute valeur hors limites (fichier modifié à la main, version plus ancienne).
    void clamp();

    nlohmann::json toJson() const;
    static GameSettings fromJson(const nlohmann::json& data);
    static GameSettings load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};

} // namespace afl::game
