#include "afl/data/Theme.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

#include <cmath>
#include <string_view>

#include <pugixml.hpp>

namespace afl {
namespace {

float srgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

glm::vec3 parseHex(std::string_view hex) {
    if (hex.starts_with('#')) {
        hex.remove_prefix(1);
    }
    if (hex.size() != 6) {
        fail("Couleur invalide dans le tuning : " + std::string(hex));
    }
    auto channel = [&](size_t i) {
        return srgbToLinear(static_cast<float>(std::stoi(std::string(hex.substr(i, 2)), nullptr, 16)) / 255.0f);
    };
    return {channel(0), channel(2), channel(4)};
}

} // namespace

Theme Theme::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Lecture du tuning impossible : " + file.string() + " (" + result.description() + ")");
    }
    Theme theme;
    for (auto node : doc.child("Tuning").children("Color")) {
        theme.colors_[node.attribute("name").as_string()] = parseHex(node.attribute("value").as_string());
    }
    AFL_INFO("Thème chargé : {} couleurs", theme.colors_.size());
    return theme;
}

glm::vec3 Theme::color(const std::string& name) const {
    auto it = colors_.find(name);
    if (it == colors_.end()) {
        fail("Couleur absente du tuning : " + name);
    }
    return it->second;
}

} // namespace afl
