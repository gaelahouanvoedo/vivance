#include "afl/scene/HandGrip.hpp"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace afl::grip {

float distance(const HandContact& shape, const glm::vec3& point) {
    const glm::vec3 d = point - glm::vec3(shape.frame[3]);
    const glm::vec3 local{glm::dot(d, glm::vec3(shape.frame[0])), glm::dot(d, glm::vec3(shape.frame[1])),
                          glm::dot(d, glm::vec3(shape.frame[2]))};
    if (shape.shape == HandContact::Shape::Cylinder) {
        const float radial = std::max(std::sqrt(local.x * local.x + local.z * local.z) - shape.half.x, 0.0f);
        const float axial = std::max(std::abs(local.y) - shape.half.y, 0.0f);
        return std::sqrt(radial * radial + axial * axial);
    }
    const glm::vec3 outside = glm::max(glm::abs(local) - shape.half, glm::vec3(0.0f));
    return glm::length(outside);
}

float clearance(std::span<const glm::vec3> points, std::span<const float> radii, size_t first, std::span<const HandContact> shapes,
                int* segment) {
    // Chaque segment est échantillonné en sphères qui se chevauchent (pas de 0,75 rayon au plus) : test de capsule
    // suffisant pour des phalanges de 2 à 4 cm et des objets de quelques millimètres d'épaisseur au moins.
    float best = 1e9f;
    if (segment) *segment = -1;
    for (size_t s = first; s + 1 < points.size() && s < radii.size(); ++s) {
        const glm::vec3 a = points[s];
        const glm::vec3 b = points[s + 1];
        const float r = radii[s];
        const int steps = std::clamp(static_cast<int>(std::ceil(glm::length(b - a) / std::max(r * 0.75f, 1e-5f))), 1, 16);
        for (int k = 0; k <= steps; ++k) {
            const glm::vec3 p = glm::mix(a, b, static_cast<float>(k) / static_cast<float>(steps));
            for (const HandContact& shape : shapes) {
                if (const float c = distance(shape, p) - r; c < best) {
                    best = c;
                    if (segment) *segment = static_cast<int>(s);
                }
            }
        }
    }
    return best;
}

int touching(std::span<const glm::vec3> points, std::span<const float> radii, size_t first, std::span<const HandContact> shapes) {
    int segment = -1;
    return clearance(points, radii, first, shapes, &segment) < 0.0f ? segment : -1;
}

std::array<glm::vec3, 4> pose(const std::array<glm::vec3, 4>& rest, const glm::vec3& axis, const std::array<float, 3>& degrees) {
    std::array<glm::vec3, 4> out{};
    out[0] = rest[0];
    float total = 0.0f;
    for (size_t k = 0; k < 3; ++k) {
        total += degrees[k];
        out[k + 1] = out[k] + glm::angleAxis(glm::radians(total), axis) * (rest[k + 1] - rest[k]);
    }
    return out;
}

std::array<float, 3> close(const std::array<glm::vec3, 4>& rest, const std::array<float, 3>& radii, const glm::vec3& axis,
                           const std::array<float, 3>& maxDegrees, std::span<const HandContact> shapes) {
    if (shapes.empty()) return maxDegrees;
    std::array<float, 3> angle{};
    std::array<bool, 3> locked{};
    // Un pas est permis tant que le doigt ne touche pas l'objet, ou, s'il y est déjà un peu dans la pose de l'animation
    // (doigt posé contre un manche fin), tant qu'il ne s'y enfonce pas davantage.
    constexpr float kSlack = 1e-5f;
    constexpr int kSteps = 20;
    for (int step = 0; step < kSteps; ++step) {
        bool moved = false;
        for (size_t k = 0; k < 3; ++k) {
            if (locked[k] || maxDegrees[k] <= 0.0f) continue;
            const float now = clearance(pose(rest, axis, angle), radii, k, shapes, nullptr);
            const float floor = now < 0.0f ? now - kSlack : 0.0f;
            const float delta = maxDegrees[k] / kSteps;
            std::array<float, 3> trial = angle;
            trial[k] += delta;
            int segment = -1;
            if (clearance(pose(rest, axis, trial), radii, k, shapes, &segment) >= floor) {
                angle = trial;
                moved = true;
                continue;
            }
            // Contact pendant ce pas : la phalange avance jusqu'à la surface (dichotomie), puis elle et toutes celles
            // d'avant le segment touché s'arrêtent.
            float lo = 0.0f;
            float hi = delta;
            for (int i = 0; i < 6; ++i) {
                const float mid = 0.5f * (lo + hi);
                trial[k] = angle[k] + mid;
                (clearance(pose(rest, axis, trial), radii, k, shapes, nullptr) >= floor ? lo : hi) = mid;
            }
            angle[k] += lo;
            for (size_t j = 0; j <= static_cast<size_t>(segment) && j < 3; ++j) locked[j] = true;
            moved = true;
        }
        if (!moved) break;
    }
    return angle;
}

}  // namespace afl::grip
