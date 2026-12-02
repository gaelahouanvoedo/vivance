#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace afl::game::world {

// Bâtiment en volume simple (maison, commerce, équipement), en attendant le mode construction.
struct HouseShape {
    float width = 8.0f;
    float depth = 8.0f;
    int floors = 1;
    glm::vec4 wall{1.0f};  // couleurs linéaires
    glm::vec4 roof{1.0f};
    bool gable = true;     // toit à deux pans (sinon plat)
    glm::vec2 offset{0.0f};  // décalage dans la parcelle (x, z)
    float height() const { return 3.0f * static_cast<float>(floors); }
};

// Aménagement dessiné sur une parcelle (statue, piscine, terrain de foot, piste d'aéroport...).
struct Feature {
    std::string type;
    int count = 0;
};

// Parcelle : maison (achat ou location), terrain à bâtir, ou lieu de la ville.
// Logement loué à part dans une maison partagée (cour commune : chaque pièce est un mini-studio) : sa zone de cases
// du plan ; le reste du terrain hors de tout logement est commun (cour, salles d'eau, cuisine).
struct RentalUnit {
    std::string id;
    std::string name;
    int level = 0;                  // niveau du logement (appartement d'un immeuble)
    std::vector<glm::ivec4> rects;  // ses zones de cases [x0, x1) × [z0, z1) (un appartement entoure la cage d'escalier)
    long long rent = 0;
    bool taken = false;  // déjà loué par un autre locataire
    bool contains(int x, int z, int l = 0) const {
        if (l != level) return false;
        for (const glm::ivec4& r : rects) {
            if (x >= r.x && x < r.z && z >= r.y && z < r.w) return true;
        }
        return false;
    }
};

struct Lot {
    std::string id;
    std::string kind = "home";  // home, land, public, shop, leisure, education
    std::string icon;           // code de l'icône Phosphor (ex. « e2c2 »)
    std::string name;
    std::string description;
    std::string hours;
    std::string entry;
    std::string activities;
    std::vector<Feature> features;
    bool residential() const { return kind == "home" || kind == "land"; }
    bool investment = false;  // terrain nu à acheter pour le revendre plus tard (pas pour y habiter)
    glm::vec2 center{0.0f};  // x, z
    glm::vec2 size{16.0f};   // largeur (X), profondeur (Z)
    long long price = 0;
    long long rent = 0;  // loyer par mois (0 : ne se loue pas ; maison partagée : le moins cher des logements)
    std::vector<RentalUnit> units;  // maison partagée : on loue un de ces logements, pas tout le terrain
    int bedrooms = 0;
    int bathrooms = 0;
    int area = 0;  // m² (habitables pour une maison, du terrain sinon)
    // Maison modélisée (d'après photos) : son plan pour le moteur, à étages éventuellement (data/houses/<id>.json,
    // tools/houses/) ; vide : maison générée (build/StarterHouse).
    std::filesystem::path plan;
    // Morceaux Blender de cette maison (assets/houses/<id>, parts.json) : la carte du quartier montre son extérieur.
    std::filesystem::path houseModel;
    // Garage ou abri à voiture (garage="x,z,cap" : centre en m depuis le centre de la parcelle, cap en degrés, 0 : capot
    // vers -Z) : la première voiture de la maison s'y range, les autres se garent devant.
    std::optional<glm::vec3> garage;
    std::optional<HouseShape> house;  // bâtiment principal de la parcelle (maison ou équipement)
    std::vector<HouseShape> annexes;  // bâtiments supplémentaires (socle d'une tour, préau...)
    // Lieu modélisé dans Blender (tools/blender/city/lieux.py), repère local de la parcelle : s'il existe,
    // il remplace les aménagements simples (<Feature>) de la parcelle.
    std::filesystem::path model;
    bool contains(glm::vec2 p) const {
        return p.x >= center.x - size.x * 0.5f && p.x <= center.x + size.x * 0.5f && p.y >= center.y - size.y * 0.5f &&
               p.y <= center.y + size.y * 0.5f;
    }
};

struct Polyline {
    std::vector<glm::vec2> points;
    float width = 6.0f;
    glm::vec4 color{1.0f};
    glm::vec4 edge{1.0f};
};

// Côté rue d'une parcelle (comme tools/blender/city/batiments.street_side) : celui dont le bord, 2 m dehors, est le
// plus près d'une chaussée. Les lieux modélisés y ouvrent leur entrée principale (façade, grand portail) : le taxi
// y dépose. Renvoie (dx, dz) unitaire sur l'axe X ou Z.
glm::vec2 streetSide(const Lot& lot, const std::vector<Polyline>& roads);
// Point d'entrée d'une parcelle : le milieu de son bord côté rue (repère de la maquette).
glm::vec2 frontEntrance(const Lot& lot, const std::vector<Polyline>& roads);

struct Area {
    glm::vec2 center{0.0f};
    glm::vec2 size{1.0f};
    glm::vec4 color{1.0f};
};

struct TreeArea {
    glm::vec2 origin{0.0f};  // coin (x, z)
    glm::vec2 size{1.0f};
    int count = 0;
};

// Un quartier : sol, décor et parcelles (data/tuning/neighborhoods.xml).
struct Neighborhood {
    std::string id;
    std::string name;
    std::string description;
    glm::vec2 size{150.0f, 110.0f};
    glm::vec4 ground{1.0f};
    glm::vec4 groundEdge{1.0f};
    std::vector<Polyline> roads;
    std::vector<Polyline> rivers;
    std::vector<Area> bridges;
    std::vector<Area> parks;
    struct Pond {
        glm::vec2 center{0.0f};
        float radius = 0.0f;
        glm::vec4 color{1.0f};
    };
    std::vector<Pond> ponds;
    std::vector<TreeArea> trees;
    // Forêt tout autour du quartier jouable : le monde continue jusqu'à l'horizon.
    float forestMargin = 0.0f;
    int forestCount = 0;
    glm::vec4 forestGround{1.0f};
    unsigned seed = 1;
    // Échelle : 1 m de maquette = realScale mètres réels (distances des trajets, prix des taxis).
    float realScale = 20.0f;
    // Plan isométrique fixe propre à chaque ville.
    struct Camera {
        float distance = 150.0f;
        float pitch = 50.0f;  // degrés
        float yaw = -14.0f;   // degrés
        glm::vec2 target{0.0f, 4.0f};
    } camera;
    // Mer à l'ouest de la côte (x < seaX) ; désactivée si seaX est vide.
    std::optional<float> seaX;
    glm::vec4 sea{0.56f, 0.79f, 0.91f, 1.0f};
    std::vector<Lot> lots;
    // Décors modélisés dans Blender (tools/blender/build_city.py), chargés s'ils existent.
    // replaces : élément procédural qu'ils remplacent (« sea », « forest », « roads ») ;
    // outline : contour dessiné (oui pour les volumes, non pour les sols plats).
    struct DecorModel {
        std::filesystem::path file;
        std::string replaces;
        bool outline = true;
    };
    std::vector<DecorModel> decorModels;

    const Lot* lot(const std::string& lotId) const;
    static std::vector<Neighborhood> loadAll(const std::filesystem::path& file);
};

glm::vec4 colorFromHex(const std::string& hex);  // sRGB « #RRGGBB » -> linéaire

} // namespace afl::game::world
