#pragma once

#include <memory>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <volk.h>

#include "Neighborhood.hpp"

namespace afl {
class ColorMesh;
class SceneRenderer;
class SkinnedModel;
}

namespace afl::game::world {

// Maquette 3D d'un quartier vue de haut : sol, rivière, routes, parc, arbres, maisons en volumes
// et contours des parcelles (mis en valeur au survol, à la sélection, pour la maison de la famille).
class NeighborhoodView {
public:
    // Lampes modélisées des lieux et des maisons (globes « LAMPE_lumiere » : lampadaires, appliques, guirlandes),
    // position dans le monde : le terrain allume les plus proches la nuit (vraies lumières).
    // Globes des lampes des lieux et des maisons (sauf la parcelle active, dessinée par la vue du terrain).
    std::vector<glm::vec3> lamps() const;
    // Éclat de ces globes (0 : éteints le jour ; la nuit, ils brillent).
    void setLampGlow(float glow) { lampGlow_ = glow; }
    // hiddenLot : parcelle non dessinée (le terrain en construction est rendu par son plan).
    NeighborhoodView(SceneRenderer& scene, const Neighborhood& neighborhood, int hiddenLot = -1, int animatedLot = -1);
    ~NeighborhoodView();
    NeighborhoodView(const NeighborhoodView&) = delete;
    NeighborhoodView& operator=(const NeighborhoodView&) = delete;

    void draw(VkCommandBuffer cmd) const;
    // Parcelle active (la vue est gardée d'un terrain à l'autre : Game::cityView) : hiddenLot n'est pas dessinée (la vue
    // du terrain la remplace), animatedLot n'a que son bâtiment (battants, meubles, éléments fixes : vue du terrain).
    // Les sols procéduraux sont refaits ; les modèles restent chargés.
    void setActiveLot(int hiddenLot, int animatedLot);

    const Neighborhood& neighborhood() const { return neighborhood_; }
    // Places de stationnement dans une parcelle (x, z, cap ; monde) : rectangles libres de la taille d'une voiture, juste
    // derrière la clôture, où elle entre tout droit depuis la rue par une ouverture assez large (portail coulissant ou à
    // battants : ouvert pour elle). Trouvées d'après la géométrie modélisée (murs, jardin, arbres, bassins), une fois.
    // Plus jamais de voiture garée sur la chaussée (décision du joueur, 2 décembre 2026).
    const std::vector<glm::vec3>& parking(int lot) const;
    // Sous la dalle d'une place (x, z, cap) : le point p (x, z) ? Dalle pavée de 2,7 x 5,4 m, marquée au sol.
    static bool underParkingPad(const glm::vec3& spot, glm::vec2 p);
    // États des parcelles (index dans neighborhood().lots, -1 : aucune).
    void setHovered(int lot) { hovered_ = lot; }
    void setSelected(int lot) { selected_ = lot; }
    void setOwned(int lot) { owned_ = lot; }
    // Trajet en cours : itinéraire surligné sur les routes (vide : aucun).
    void setRoute(const std::vector<glm::vec2>& points);
    // Véhicule qui roule sur la carte (taxi) ; nullptr : aucun.
    void setVehicle(const SkinnedModel* model, const glm::mat4& transform) {
        vehicle_ = model;
        vehicleTransform_ = transform;
    }
    int lotAt(float x, float z) const;  // parcelle sous un point du sol, -1 sinon
    // Hauteur du point le plus haut d'une parcelle (étiquette de prix posée au-dessus).
    float lotTop(int lot) const;

private:
    SceneRenderer& scene_;
    Neighborhood neighborhood_;
    std::unique_ptr<ColorMesh> world_;                // eau, routes, arbres, maisons
    std::unique_ptr<ColorMesh> ground_;               // sols en herbe (ville, forêt, parcs, parcelles)
    struct Decor {
        std::unique_ptr<SkinnedModel> model;
        bool outline = true;
    };
    std::vector<Decor> decors_;
    struct Place {
        std::unique_ptr<SkinnedModel> model;
        glm::mat4 transform{1.0f};
        int lot = -1;
        bool detail = false;   // battant, meuble ou élément fixe : dessiné par la vue du terrain quand on visite ce lieu
        bool gate = false;     // portail (coulissant, à battants) : ouvert pour laisser passer, ne ferme pas une place
    };
    void computeParking();
    std::vector<std::vector<glm::vec3>> parking_;
    std::unique_ptr<ColorMesh> parkingPads_;    // enrobé des places (genre 16)
    std::unique_ptr<ColorMesh> parkingLines_;   // lignes blanches (genre 19)
    void buildGround();   // sols, routes, bâtiments simples, contours (selon la parcelle cachée)
    std::vector<std::string> replaced_;   // éléments simples remplacés par un décor modélisé (mer, forêt, routes)
    std::vector<bool> modelled_;          // parcelles dont le bâtiment est modélisé
    std::vector<Place> places_;  // lieux modélisés posés sur leur parcelle
    std::vector<std::pair<int, glm::vec3>> lamps_;  // globes des lampes de ces lieux et maisons (parcelle, monde)
    float lampGlow_ = 0.0f;
    std::unique_ptr<ColorMesh> route_;
    const SkinnedModel* vehicle_ = nullptr;
    glm::mat4 vehicleTransform_{1.0f};                        // décors modélisés dans Blender (mer, forêt, routes...)
    std::vector<std::unique_ptr<ColorMesh>> borders_;  // contour de chaque parcelle (teinté selon l'état)
    int hovered_ = -1;
    int selected_ = -1;
    int owned_ = -1;
    int hiddenLot_ = -1;
    int animatedLot_ = -1;
};

} // namespace afl::game::world
