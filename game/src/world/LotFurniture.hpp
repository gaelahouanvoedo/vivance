#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

namespace afl::game::world {

// Meubles d'un lieu de la ville (<lieu>.furniture.json, écrit par tools/blender/build_city.py) : comme dans les maisons,
// ce sont des meubles du catalogue (assets/furniture/<model>.glb), à part du bâtiment. Chacun : son fichier et sa
// transformation dans le repère du centre de la parcelle (position, rotation autour de la verticale, échelle largeur /
// hauteur / profondeur), à appliquer au modèle ramené pied au sol et centré sur son emprise.
// Le dossier des meubles est assets/furniture, à côté de assets/city/lieux/<lieu>.glb.
inline std::vector<std::pair<std::filesystem::path, glm::mat4>> readLotFurniture(const std::filesystem::path& lotModel) {
    const std::filesystem::path assets = lotModel.parent_path().parent_path().parent_path();
    std::vector<std::pair<std::filesystem::path, glm::mat4>> out;
    auto file = lotModel;
    file.replace_extension(".furniture.json");
    std::ifstream in(file);
    if (!in) return out;
    for (const auto& p : nlohmann::json::parse(in).value("props", nlohmann::json::array())) {
        const auto s = p.value("scale", nlohmann::json::array({1.0, 1.0, 1.0}));
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.value("x", 0.0f), p.value("y", 0.0f), p.value("z", 0.0f)));
        m = glm::rotate(m, p.value("yaw", 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(s[0].get<float>(), s[1].get<float>(), s[2].get<float>()));
        out.emplace_back(assets / "furniture" / (p.value("model", std::string()) + ".glb"), m);
    }
    return out;
}

// Ramène un modèle de meuble pied au sol et centré sur son emprise (bornes du modèle).
inline glm::mat4 furnitureBase(const glm::vec3& lo, const glm::vec3& hi) {
    return glm::translate(glm::mat4(1.0f), glm::vec3(-(lo.x + hi.x) * 0.5f, -lo.y, -(lo.z + hi.z) * 0.5f));
}

} // namespace afl::game::world
