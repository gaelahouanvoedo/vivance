#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::cas {

// Tatouage porté : données pures, sauvegardées avec l'apparence. Position et taille en centimètres sur la surface de
// la zone (voir tools/cas/build_tattoos.py) : x vers la droite de qui regarde la zone, y vers le haut ; angle en degrés
// (sens inverse des aiguilles d'une montre).
struct Tattoo {
    std::string design;
    std::string zone;
    std::string ink;
    float size = 8.0f;      // largeur du motif (bracelets : largeur d'un motif répété)
    float x = 0.0f;
    float y = 0.0f;
    float angle = 0.0f;
    float opacity = 0.85f;  // 0 à 1 : encre plus ou moins marquée
    bool flip = false;      // motif retourné (miroir)

    nlohmann::json toJson() const;
    static std::optional<Tattoo> fromJson(const nlohmann::json& data);
    bool operator==(const Tattoo&) const = default;
};

struct TattooInk {
    std::string id;
    std::string color;  // #RRGGBB
};

struct TattooZone {
    std::string id;
    bool cylinder = false;  // tour d'un membre (bras, jambe) ; sinon surface plane (torse, dos, nuque)
    std::string map;        // carte relative à assets/, « {sex} » remplacé par F ou M
    float view = 0.0f;      // rotation du personnage (degrés) qui montre la zone
    float height = 0.5f;    // hauteur de la zone, en part de la taille du personnage
    float size = 8.0f;      // taille conseillée d'un motif (cm)
};

struct TattooDesign {
    std::string id;
    std::filesystem::path image;
    std::filesystem::path thumb;
    float size = 8.0f;  // taille par défaut (cm)
    bool wrap = false;  // bracelet : se répète tout autour d'un membre (zones « cylindre » seulement)
};

// Carte d'une zone : pour chaque case de la texture de peau couverte, coordonnées de surface (cm) et poids d'encre.
struct ZoneMap {
    struct Texel {
        int16_t s = 0;  // quarts de millimètre
        int16_t t = 0;
        uint8_t weight = 0;  // 0 : hors zone
        uint8_t reserved = 0;
    };
    int skinWidth = 0;
    int skinHeight = 0;
    int x0 = 0;
    int y0 = 0;
    int width = 0;
    int height = 0;
    bool cylinder = false;
    float circumference = 0.0f;  // cm
    float sMin = 0.0f, sMax = 0.0f, tMin = 0.0f, tMax = 0.0f;  // étendue de la zone (cm)
    std::vector<Texel> texels;

    static constexpr float kUnitsPerCm = 40.0f;
    // Fichier .atz ; vide s'il est illisible.
    static std::optional<ZoneMap> parse(std::span<const std::byte> bytes);
};

// Couverture d'encre d'un motif (0 à 255), lue bilinéairement.
struct DesignImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> alpha;
    // u, v dans [0, 1] (v vers le bas) ; repeatU : se répète horizontalement ; 0 hors de l'image.
    float sample(float u, float v, bool repeatU) const;
};

// Contenus : data/tuning/tattoos.xml (généré par tools/cas/build_tattoos.py) et assets/cas/tattoos/.
class TattooCatalog {
public:
    explicit TattooCatalog(const std::filesystem::path& root);
    TattooCatalog() = default;

    bool empty() const { return designs_.empty() || zones_.empty() || inks_.empty(); }
    bool allowed(const std::string& age) const;  // cette tranche d'âge peut-elle en porter ?
    int maxPerSim() const { return maxPerSim_; }

    const std::vector<TattooInk>& inks() const { return inks_; }
    const std::vector<TattooZone>& zones() const { return zones_; }
    const std::vector<TattooDesign>& designs() const { return designs_; }
    const TattooInk* ink(const std::string& id) const;
    const TattooZone* zone(const std::string& id) const;
    const TattooDesign* design(const std::string& id) const;
    // Motif posable sur cette zone (un bracelet ne va que sur un membre).
    bool fits(const TattooDesign& design, const TattooZone& zone) const { return !design.wrap || zone.cylinder; }

    // Chargés à la demande puis gardés : cartes (par sexe) et images des motifs. nullptr si absents.
    const ZoneMap* map(const std::string& zone, const std::string& sex) const;
    const DesignImage* image(const std::string& design) const;

    // Nouveau tatouage : motif à sa taille par défaut, au centre de la face avant de la zone.
    Tattoo make(const std::string& design, const std::string& zone, const std::string& sex) const;
    // Garde le tatouage dans sa zone (taille et position bornées).
    Tattoo clamp(Tattoo tattoo, const std::string& sex) const;
    // Bornes de la position du centre et de la taille pour cette zone (cm).
    struct Range {
        float xMin = 0.0f, xMax = 0.0f, yMin = 0.0f, yMax = 0.0f, sizeMin = 2.0f, sizeMax = 30.0f;
    };
    Range range(const std::string& zone, const std::string& sex) const;
    // Tatouage tiré au hasard (personnages créés au hasard) ; vide selon random_chance ou si l'âge l'interdit.
    std::vector<Tattoo> random(const std::string& sex, const std::string& age, std::mt19937& rng) const;

    // Ajoute les tatouages à une texture de peau RGBA (sRGB, même dépliage que les corps). Les tatouages inconnus ou
    // dont la carte manque sont ignorés.
    void composite(std::span<uint8_t> rgba, int width, int height, const std::vector<Tattoo>& tattoos,
                   const std::string& sex) const;

private:
    std::filesystem::path assets_;
    std::vector<std::string> ages_;
    int maxPerSim_ = 12;
    float randomChance_ = 0.0f;
    std::vector<TattooInk> inks_;
    std::vector<TattooZone> zones_;
    std::vector<TattooDesign> designs_;
    mutable std::map<std::string, std::unique_ptr<ZoneMap>> maps_;  // « zone:sexe » ; nullptr si absent
    mutable std::map<std::string, std::unique_ptr<DesignImage>> images_;
};

// Encre d'un tatouage posée sur une texture RGBA sRGB (fonction pure, testée seule).
// inkLinear : couleur de l'encre en linéaire ; l'encre se mélange à la peau par multiplication (encre sous la peau :
// discrète sur peau foncée, comme en vrai).
void inkTattoo(std::span<uint8_t> rgba, int width, int height, const ZoneMap& map, const DesignImage& design, bool wrap,
               const std::array<float, 3>& inkLinear, const Tattoo& tattoo);

// Empreinte d'une liste de tatouages (cache des textures composées).
std::string signature(const std::vector<Tattoo>& tattoos);

} // namespace afl::game::cas
