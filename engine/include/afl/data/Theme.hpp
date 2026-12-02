#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace afl {

// Couleurs du tuning visuel (data/tuning/theme.xml), converties en espace linéaire pour le rendu.
class Theme {
public:
    static Theme load(const std::filesystem::path& file);

    // Couleur linéaire ; erreur explicite si la clé est absente du tuning.
    glm::vec3 color(const std::string& name) const;
    glm::vec4 color4(const std::string& name, float alpha = 1.0f) const { return {color(name), alpha}; }

private:
    std::unordered_map<std::string, glm::vec3> colors_;
};

} // namespace afl
