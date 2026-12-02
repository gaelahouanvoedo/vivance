#pragma once

#include <memory>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <volk.h>

#include "afl/renderer/SceneRenderer.hpp"
#include "afl/scene/Vertex.hpp"

namespace afl {

// Construction de géométrie de décor procédurale (axe vertical Y).
class ColorMeshBuilder {
public:
    // Lumière « cuite » dans la couleur des faces (décor dessiné sans éclairage) : à couper pour un maillage dessiné
    // éclairé (draw(..., lit = true)), sinon chaque face garde une teinte figée en plus de la vraie lumière (rendu
    // « dessiné » : faces qui ne suivent pas le soleil).
    void setBakedLight(bool bake) { bake_ = bake; }

    // Anneau horizontal (disque si inner = 0), dégradé de couleur de l'intérieur vers l'extérieur.
    void ring(float inner, float outer, float y, const glm::vec4& innerColor, const glm::vec4& outerColor,
              int segments = 128);
    // Paroi cylindrique verticale, dégradé du bas vers le haut.
    void wall(float radius, float bottom, float top, const glm::vec4& bottomColor, const glm::vec4& topColor,
              int segments = 128);
    // Anneau vertical face à +Z (halo derrière le personnage).
    void verticalRing(const glm::vec3& center, float inner, float outer, const glm::vec4& color, int segments = 128);

    // --- Volumes de décor (quartier, maquettes) : éclairage doux « cuit » dans la couleur des faces
    //     (le shader de décor n'est pas éclairé). Lumière venant d'en haut, à gauche, vers le spectateur.
    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec4& color);
    void box(const glm::vec3& min, const glm::vec3& max, const glm::vec4& color);
    // Toit à deux pans posé sur un rectangle (faîtage selon le côté le plus long).
    void gableRoof(const glm::vec3& min, const glm::vec3& max, float ridgeHeight, const glm::vec4& color);
    void cylinder(const glm::vec3& base, float radius, float height, const glm::vec4& color, int segments = 12);
    // Sphère à facettes plates (feuillages stylisés).
    void sphere(const glm::vec3& center, float radius, const glm::vec4& color, int rings = 6, int segments = 10);
    // Ruban plat au sol le long d'une ligne brisée (x, z) : routes, rivières.
    void ribbon(const std::vector<glm::vec2>& points, float width, float y, const glm::vec4& color);

    const std::vector<ColorVertex>& vertices() const { return vertices_; }
    const std::vector<uint32_t>& indices() const { return indices_; }

private:
    void strip(int segments, const std::vector<std::pair<glm::vec3, glm::vec4>>& ringA,
               const std::vector<std::pair<glm::vec3, glm::vec4>>& ringB);

    glm::vec4 tone(const glm::vec4& color, const glm::vec3& normal) const;

    bool bake_ = true;
    std::vector<ColorVertex> vertices_;
    std::vector<uint32_t> indices_;
};

class ColorMesh {
public:
    ColorMesh(SceneRenderer& scene, const ColorMeshBuilder& builder);
    ~ColorMesh();
    ColorMesh(const ColorMesh&) = delete;
    ColorMesh& operator=(const ColorMesh&) = delete;

    // lit : soumis à la lumière du jour et aux lampes (murs, sols) ; sinon couleur telle quelle (écran allumé, halos).
    // surface : genre de surface détaillé par color.frag (15 gazon, 16 enrobé... : shaders/surface.glsl), 0 = aucun.
    void draw(VkCommandBuffer cmd, const glm::mat4& model, const glm::vec4& tint = glm::vec4(1.0f), bool lit = false,
              float surface = 0.0f) const;

private:
    struct Gpu {
        Buffer vertices;
        Buffer indices;
    };
    SceneRenderer& scene_;
    std::shared_ptr<Gpu> gpu_;
    uint32_t indexCount_ = 0;
};

} // namespace afl
