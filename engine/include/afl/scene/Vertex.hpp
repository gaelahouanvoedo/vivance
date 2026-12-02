#pragma once

#include <cstdint>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/gtc/type_precision.hpp>

namespace afl {

// Sommet de personnage : 4 os d'influence maximum (format glTF standard).
struct SkinnedVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::u16vec4 joints{0};
    glm::vec4 weights{0.0f};
};

// Sommet de décor non éclairé (couleur linéaire, alpha non prémultiplié).
struct ColorVertex {
    glm::vec3 position{0.0f};
    glm::vec4 color{1.0f};
};

} // namespace afl
