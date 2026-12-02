#pragma once

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Tattoos.hpp"

namespace afl::game::cas {

struct Item {
    std::string id;
    std::string label;
    std::string sex;  // "F", "M" ou "FM"
    std::filesystem::path thumb;
    std::vector<std::string> ages;  // tranches d'âge où il existe (vide = toutes)
    // Tenue de circonstance (« swim » : maillot de bain) : mise par le mode vie, absente de la garde-robe du créateur.
    std::string occasion;
    // Retiré du créateur (data/tuning/cas_retired.xml) : plus proposé ni tiré au hasard, encore chargé pour ceux qui le
    // portent déjà.
    bool retired = false;
};

struct Swatch {
    std::string id;
    std::string color;  // #RRGGBB (pastille de l'interface)
    std::filesystem::path texture;
    std::string sex = "FM";
    std::string age;    // peaux : young / middleage / old
    float luminance = 0.0f;
};

// Tranches d'âge du créateur, de la plus jeune à la plus âgée (intitulés : clés age.<id> de data/lang).
struct AgeGroup {
    std::string id;     // baby, child, teen, young_adult, adult, elder
    std::string skinAge;
};
const std::vector<AgeGroup>& ageGroups();
const AgeGroup* ageGroup(const std::string& id);

struct Slider {
    std::string id;
    std::string label;
    std::string group;  // "body" ou "face"
    std::string down;   // forme appliquée vers -1
    std::string up;     // forme appliquée vers +1
    float scaleMin = 1.0f;  // curseurs d'échelle (taille) : sans formes
    float scaleMax = 1.0f;
    std::string sex;                // vide : les deux ; « F » / « M » : réservé à un sexe (poitrine, pectoraux)
    std::vector<std::string> ages;  // vide : tous les âges
    bool applies(const std::string& who, const std::string& age) const {
        return (sex.empty() || sex.find(who) != std::string::npos) &&
               (ages.empty() || std::find(ages.begin(), ages.end(), age) != ages.end());
    }
};

// Contenus du créateur de personnage, générés par tools/blender/build_cas_assets.py
// (data/tuning/cas_catalog.xml + assets/cas/...).
class Catalog {
public:
    static std::filesystem::path file(const std::filesystem::path& root);
    static bool exists(const std::filesystem::path& root) { return std::filesystem::exists(file(root)); }
    explicit Catalog(const std::filesystem::path& root);

    // Contenus d'une catégorie pour un sexe (et une tranche d'âge si précisée).
    std::vector<Item> items(const std::string& category, const std::string& sex, const std::string& age = {}) const;
    // Pièce de maillot de bain (occasion « swim ») : on n'y met pas de sous-vêtement.
    bool isSwimwear(const std::string& category, const std::string& id) const;
    // Style d'une coiffure (data/tuning/hair_styles.xml : short, medium, long, curly, tied) ; vide si non classée.
    std::string hairStyle(const std::string& id) const;
    // Styles de coiffure dans l'ordre des filtres.
    const std::vector<std::string>& hairStyles() const { return hairStyleOrder_; }
    // Styles d'un vêtement (data/tuning/clothing_styles.xml : streetwear, old_money, y2k, casual, evening, sport).
    bool clothingStyle(const std::string& id, const std::string& style) const;
    const std::vector<std::string>& clothingStyles() const { return clothingStyleOrder_; }
    bool available(const std::string& category, const std::string& id, const std::string& sex, const std::string& age) const;
    // Sommets du corps cachés par un vêtement (assets/cas/hide/<catégorie>_<id>.json, mis en cache).
    const std::vector<uint32_t>& hiddenBodyVertices(const std::string& category, const std::string& id) const;
    std::vector<Swatch> skins(const std::string& sex, const std::string& age) const;
    // Tranches d'âge disponibles (générées) pour un sexe.
    std::vector<std::string> ages(const std::string& sex) const;
    // Même teinte de peau dans la famille de textures d'un autre âge (young_x -> old_x).
    std::string skinForAge(const std::string& skinId, const std::string& sex, const std::string& age) const;
    const std::vector<Swatch>& eyes() const { return eyes_; }
    const std::vector<Slider>& sliders() const { return sliders_; }
    const Swatch* skin(const std::string& id) const;
    // Taille (cm) pour une valeur du curseur [-1, 1] : -1 = minimum de la tranche d'âge, 0 = modèle, +1 = maximum.
    // Vide si la tranche n'a pas de bornes (data/tuning/body_heights.xml).
    std::optional<float> heightCm(const std::string& sex, const std::string& age, float slider) const;
    // Échelle à appliquer au modèle pour atteindre cette taille.
    std::optional<float> heightScale(const std::string& sex, const std::string& age, float slider) const;
    const Swatch* eye(const std::string& id) const;
    // Tatouages (data/tuning/tattoos.xml) : motifs, zones, encres et composition dans la peau.
    const TattooCatalog& tattoos() const { return *tattoos_; }

    const std::filesystem::path& assets() const { return assets_; }   // dossier assets/ du jeu
    // Fichier 3D d'une pièce (tenue, coiffure...) pour un sexe donné.
    std::filesystem::path model(const std::string& sex, const std::string& age, const std::string& slot,
                                const std::string& item = {}) const;

private:
    std::filesystem::path assets_;
    mutable std::map<std::string, std::vector<uint32_t>> hidden_;
    std::map<std::string, std::filesystem::path> bodySets_;  // "sexe:âge" -> dossier
    std::map<std::string, std::vector<Item>> categories_;
    std::map<std::string, std::string> hairStyle_;  // coiffure -> style
    std::vector<std::string> hairStyleOrder_;
    std::multimap<std::string, std::string> clothingStyle_;  // vêtement -> styles
    std::vector<std::string> clothingStyleOrder_;
    std::vector<Swatch> skins_;
    std::vector<Swatch> eyes_;
    std::map<std::string, float> baseHeights_;                     // "sexe:âge" -> taille du modèle (cm)
    std::map<std::string, std::pair<float, float>> heightLimits_;  // "sexe:âge" -> taille mini / maxi (cm)
    std::vector<Slider> sliders_;
    std::unique_ptr<TattooCatalog> tattoos_;
};

} // namespace afl::game::cas
