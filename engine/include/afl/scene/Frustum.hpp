#pragma once

#include <array>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace afl {

// Volume de vue d'une matrice vue × projection (convention Vulkan : profondeur de 0 à w) : six plans tournés vers
// l'intérieur. Sert à ne pas dessiner ce qui est hors champ (caméra, cascade d'ombre, face d'ombre de lampe).
class Frustum {
public:
    Frustum() = default;

    // withNear = false : le plan proche est ignoré (cartes d'ombre : un objet entre la lumière et la zone projette
    // quand même son ombre dedans).
    explicit Frustum(const glm::mat4& viewProj, bool withNear = true) {
        const auto row = [&](int i) { return glm::vec4(viewProj[0][i], viewProj[1][i], viewProj[2][i], viewProj[3][i]); };
        const glm::vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
        planes_ = {r3 + r0, r3 - r0, r3 + r1, r3 - r1, r3 - r2, withNear ? r2 : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)};
    }

    // La boîte (repère du modèle) placée par model touche-t-elle le volume ? Test prudent : boîte du monde qui
    // contient les huit coins, plan par plan (jamais faux négatif, parfois faux positif près des coins).
    bool intersects(const glm::vec3& min, const glm::vec3& max, const glm::mat4& model) const {
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c((i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y, (i & 4) ? max.z : min.z);
            const glm::vec3 w(model * glm::vec4(c, 1.0f));
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
        }
        for (const glm::vec4& p : planes_) {
            const glm::vec3 far(p.x >= 0.0f ? hi.x : lo.x, p.y >= 0.0f ? hi.y : lo.y, p.z >= 0.0f ? hi.z : lo.z);
            if (p.x * far.x + p.y * far.y + p.z * far.z + p.w < 0.0f) return false;
        }
        return true;
    }

private:
    std::array<glm::vec4, 6> planes_{};
};

} // namespace afl
