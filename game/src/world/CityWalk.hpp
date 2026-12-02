#pragma once

#include <optional>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include "world/Neighborhood.hpp"

namespace afl::game::world {

// Marche à pied dans la ville, hors des parcelles : trottoirs, allées entre les maisons, places, et la chaussée pour
// traverser (plus coûteuse : on longe les trottoirs et on traverse quand il le faut). Les parcelles sont fermées (on y
// entre par leur propre grille de navigation, ou en visitant le lieu), ainsi que la mer, les rivières hors des ponts,
// les étangs et le bord du monde. Grille de 50 cm dans le repère de la maquette (x, z), centrée sur le quartier.
class CityWalk {
public:
    static constexpr float kCell = 0.5f;

    explicit CityWalk(const Neighborhood& hood);

    // Point praticable (dans la ville, hors de toute parcelle, de l'eau et du bord).
    bool walkable(glm::vec2 p) const;
    // Un corps de ce rayon tient debout ici (centre et quatre côtés praticables).
    bool clear(glm::vec2 p, float radius) const;
    // Sur la chaussée (traversée).
    bool onRoad(glm::vec2 p) const;
    // Point praticable le plus proche (dans un rayon de 12 m), sinon rien.
    std::optional<glm::vec2> nearestWalkable(glm::vec2 p) const;
    // Chemin à pied de « from » à « to » (A* puis lissé en lignes droites qui ne coupent ni parcelle ni chaussée de
    // biais) ; le premier point est « from », le dernier « to ». Vide si l'un des deux n'est pas praticable ou s'ils
    // ne sont pas reliés.
    std::vector<glm::vec2> path(glm::vec2 from, glm::vec2 to) const;
    // Longueur d'un chemin (m).
    static float length(const std::vector<glm::vec2>& points);
    // Parcelle qui contient ce point (indice dans hood.lots), sinon -1.
    int lotAt(glm::vec2 p) const;
    // Seuil d'une parcelle côté rue : un point praticable devant son entrée principale (où l'on arrive à pied).
    std::optional<glm::vec2> doorstep(int lot) const;

    int columns() const { return columns_; }
    int rows() const { return rows_; }

private:
    enum : unsigned char { Free = 0, Road = 1, Blocked = 2 };
    int index(int x, int z) const { return z * columns_ + x; }
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < columns_ && z < rows_; }
    glm::ivec2 cellOf(glm::vec2 p) const;
    glm::vec2 centerOf(int x, int z) const;
    unsigned char at(glm::vec2 p) const;
    // Ligne droite praticable sans changer de nature (trottoir / chaussée), sauf aux extrémités.
    bool straight(glm::vec2 a, glm::vec2 b) const;

    const Neighborhood& hood_;
    glm::vec2 origin_{0.0f};  // coin (x min, z min) de la grille
    int columns_ = 0;
    int rows_ = 0;
    std::vector<unsigned char> cells_;
};

} // namespace afl::game::world
