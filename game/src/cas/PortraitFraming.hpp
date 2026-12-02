#pragma once

#include <map>
#include <string>

#include "Appearance.hpp"
#include "Catalog.hpp"
#include "Stage3D.hpp"

namespace afl::game::cas {

// Cadrage d'un portrait (visage et épaules) à partir de la taille réelle du personnage.
struct PortraitFraming {
    float eyeHeight = 1.5f;    // hauteur des yeux au-dessus du sol (m)
    float frameHeight = 0.4f;  // hauteur cadrée (m)
};

inline PortraitFraming portraitFraming(const Catalog& catalog, const Appearance& a) {
    const auto slider = a.sliders.find("height");
    const float heightM = catalog.heightCm(a.sex, a.age, slider != a.sliders.end() ? slider->second : 0.0f)
                              .value_or(a.age == "baby" ? 66.0f : a.age == "child" ? 110.0f : 160.0f) / 100.0f;
    // La tête d'un bébé est plus grande en proportion : yeux plus bas, cadre plus large.
    static const std::map<std::string, float> eyeRatio{
        {"baby", 0.80f}, {"child", 0.87f}, {"teen", 0.915f}, {"young_adult", 0.93f}, {"adult", 0.93f}, {"elder", 0.925f}};
    const auto ratio = eyeRatio.find(a.age);
    return {Stage3D::kStageTop + heightM * (ratio != eyeRatio.end() ? ratio->second : 0.93f), 0.17f + 0.15f * heightM};
}

} // namespace afl::game::cas
