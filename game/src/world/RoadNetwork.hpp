#pragma once

#include <vector>

#include <glm/vec2.hpp>

#include "Neighborhood.hpp"

namespace afl::game::world {

// Réseau routier d'une ville, construit à partir des routes du plan (data/tuning/neighborhoods.xml) :
// carrefours aux croisements, raccords en T quand une route s'arrête au bord d'une autre.
// Sert aux trajets (taxi, plus tard voitures et piétons) : plus court chemin par les routes.
// Coordonnées : mètres de la maquette (x, z).
class RoadNetwork {
public:
    explicit RoadNetwork(const std::vector<Polyline>& roads);

    struct Route {
        bool found = false;
        std::vector<glm::vec2> points;  // du point de départ au point d'arrivée, au bord des routes
        float length = 0.0f;            // mètres de maquette
    };
    // Plus court chemin entre les points de route les plus proches de from et de to.
    Route route(glm::vec2 from, glm::vec2 to) const;
    // Point de route le plus proche (sur l'axe de la chaussée).
    glm::vec2 nearestRoadPoint(glm::vec2 p) const;

    size_t nodeCount() const { return nodes_.size(); }
    size_t edgeCount() const { return edges_.size(); }

private:
    struct Edge {
        int a = 0;
        int b = 0;
        float length = 0.0f;
    };
    struct Projection {
        int edge = -1;
        glm::vec2 point{0.0f};
    };
    int node(glm::vec2 p);
    void connect(int a, int b);
    Projection project(glm::vec2 p) const;

    std::vector<glm::vec2> nodes_;
    std::vector<Edge> edges_;
    std::vector<std::vector<int>> adjacency_;  // arêtes touchant chaque nœud
};

} // namespace afl::game::world
