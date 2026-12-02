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
    const std::vector<glm::vec3>& lamps() const { return lamps_; }
    // Éclat de ces globes (0 : éteints le jour ; la nuit, ils brillent).
    void setLampGlow(float glow) { lampGlow_ = glow; }
    // hiddenLot : parcelle non dessinée (le terrain en construction est rendu par son plan).
    NeighborhoodView(SceneRenderer& scene, const Neighborhood& neighborhood, int hiddenLot = -1, int animatedLot = -1);
    ~NeighborhoodView();
    NeighborhoodView(const NeighborhoodView&) = delete;
    NeighborhoodView& operator=(const NeighborhoodView&) = delete;

    void draw(VkCommandBuffer cmd) const;

    const Neighborhood& neighborhood() const { return neighborhood_; }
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
    };
    std::vector<Place> places_;  // lieux modélisés posés sur leur parcelle
    std::vector<glm::vec3> lamps_;  // globes des lampes de ces lieux et maisons (monde)
    float lampGlow_ = 0.0f;
    std::unique_ptr<ColorMesh> route_;
    const SkinnedModel* vehicle_ = nullptr;
    glm::mat4 vehicleTransform_{1.0f};                        // décors modélisés dans Blender (mer, forêt, routes...)
    std::vector<std::unique_ptr<ColorMesh>> borders_;  // contour de chaque parcelle (teinté selon l'état)
    int hovered_ = -1;
    int selected_ = -1;
    int owned_ = -1;
    int hiddenLot_ = -1;
};

} // namespace afl::game::world
