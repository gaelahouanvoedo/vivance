#pragma once

#include <array>
#include <span>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace afl {

// Forme de contact d'un objet tenu : les doigts se referment jusqu'à sa surface, sans la traverser.
// Boîte orientée, ou cylindre dont l'axe est l'axe Y du repère (rayon half.x, demi-hauteur half.y).
// Le repère (centre et axes orthonormés) est exprimé dans le repère de la paume (palmSpace : il suit la main, voir
// SkinnedModel::palmFrame) ou dans celui du modèle (objet posé indépendamment de la main : bébé, manette, assiette).
struct HandContact {
    enum class Shape { Box, Cylinder };
    Shape shape = Shape::Box;
    glm::mat4 frame{1.0f};
    glm::vec3 half{0.0f};
    bool palmSpace = true;
};

namespace grip {

// Distance d'un point à la surface d'une forme (0 à l'intérieur), dans les unités du repère de la forme.
float distance(const HandContact& shape, const glm::vec3& point);

// Jeu entre le doigt (segments de first à la fin : points[i] -> points[i+1], de rayon radii[i]) et les formes : la plus
// petite distance entre sa surface et un objet, négative s'il y entre ; segment : celui où elle est atteinte.
float clearance(std::span<const glm::vec3> points, std::span<const float> radii, size_t first, std::span<const HandContact> shapes,
                int* segment);
// Segment (de first à la fin du doigt) qui touche une des formes ; -1 si aucun.
int touching(std::span<const glm::vec3> points, std::span<const float> radii, size_t first, std::span<const HandContact> shapes);

// Doigt (ou pouce) qui se referme sur un objet : rest = articulations _01 _02 _03 et bout, dans la pose de l'animation ;
// chaque phalange tourne autour de axis (passant par son articulation) jusqu'à maxDegrees, toutes ensemble, comme une
// vraie main qui se ferme. Quand une phalange touche l'objet, elle et celles d'avant s'arrêtent ; les suivantes
// continuent de s'enrouler autour (manche, bord d'une éponge) jusqu'à le toucher à leur tour. Un doigt déjà un peu
// dans l'objet dans la pose de l'animation peut encore se fermer tant qu'il ne s'y enfonce pas davantage.
// Renvoie l'angle de chaque phalange (degrés).
std::array<float, 3> close(const std::array<glm::vec3, 4>& rest, const std::array<float, 3>& radii, const glm::vec3& axis,
                           const std::array<float, 3>& maxDegrees, std::span<const HandContact> shapes);

// Position du doigt pour ces angles (même convention que close).
std::array<glm::vec3, 4> pose(const std::array<glm::vec3, 4>& rest, const glm::vec3& axis, const std::array<float, 3>& degrees);

}  // namespace grip
}  // namespace afl
