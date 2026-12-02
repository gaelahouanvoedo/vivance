#include "Appearance.hpp"
#include "Catalog.hpp"
#include "NameBank.hpp"

#include <algorithm>

namespace afl::game::cas {
namespace {

template <typename T>
const T& pick(const std::vector<T>& list, std::mt19937& rng) {
    return list[std::uniform_int_distribution<size_t>(0, list.size() - 1)(rng)];
}

} // namespace

nlohmann::json Appearance::toJson() const {
    auto optional = [](const std::string& v) { return v.empty() ? nlohmann::json(nullptr) : nlohmann::json(v); };
    nlohmann::json inked = nlohmann::json::array();
    for (const Tattoo& t : tattoos) inked.push_back(t.toJson());
    return {{"first_name", firstName}, {"sex", sex}, {"age", age}, {"skin", skin},          {"eyes", eyes},
            {"hair", optional(hair)},  {"brows", brows}, {"outfit", optional(outfit)}, {"top", optional(top)}, {"bottom", optional(bottom)},
            {"shoes", optional(shoes)},
            {"hat", optional(hat)},    {"accessories", accessories}, {"sliders", sliders},
            {"aspiration", optional(aspiration)}, {"diploma", optional(diploma)},
            {"school_class", optional(schoolClass)}, {"school_series", optional(schoolSeries)}, {"colors", colors}, {"preferences", preferences}, {"traits", traits}, {"tattoos", std::move(inked)}};
}

Appearance Appearance::fromJson(const nlohmann::json& data) {
    auto text = [&](const char* key) {
        const auto it = data.find(key);
        return it != data.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    Appearance a;
    a.firstName = text("first_name");
    a.sex = text("sex").empty() ? "F" : text("sex");
    a.age = text("age").empty() ? "young_adult" : text("age");
    a.skin = text("skin");
    a.eyes = text("eyes");
    a.hair = text("hair");
    a.brows = text("brows");
    a.outfit = text("outfit");
    a.top = text("top");
    a.bottom = text("bottom");
    a.shoes = text("shoes");
    a.hat = text("hat");
    if (const auto it = data.find("accessories"); it != data.end() && it->is_object()) {
        for (const auto& [zone, id] : it->items()) {
            if (id.is_string() && !id.get<std::string>().empty()) a.accessories[zone] = id.get<std::string>();
        }
    }
    a.aspiration = text("aspiration");
    a.diploma = text("diploma");
    a.schoolClass = text("school_class");
    a.schoolSeries = text("school_series");
    if (const auto it = data.find("colors"); it != data.end() && it->is_object()) {
        for (const auto& [slot, hex] : it->items()) {
            if (hex.is_string() && !hex.get<std::string>().empty()) a.colors[slot] = hex.get<std::string>();
        }
    }
    if (const auto it = data.find("traits"); it != data.end() && it->is_array()) {
        for (const auto& t : *it) {
            if (t.is_string()) a.traits.push_back(t.get<std::string>());
        }
    }
    if (const auto it = data.find("preferences"); it != data.end() && it->is_object()) {
        for (const auto& [key, value] : it->items()) {
            if (value.is_number_integer() && value.get<int>() != 0) a.preferences[key] = value.get<int>() > 0 ? 1 : -1;
        }
    }
    if (const auto it = data.find("tattoos"); it != data.end() && it->is_array()) {
        for (const auto& t : *it) {
            if (auto tattoo = Tattoo::fromJson(t)) a.tattoos.push_back(std::move(*tattoo));
        }
    }
    if (const auto it = data.find("sliders"); it != data.end() && it->is_object()) {
        for (const auto& [key, value] : it->items()) {
            if (value.is_number()) a.sliders[key] = value.get<float>();
        }
    }
    return a;
}

Appearance Appearance::random(const Catalog& catalog, const NameBank& names, std::mt19937& rng,
                              const std::string& sex, const std::string& age) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    Appearance a;
    a.sex = !sex.empty() ? sex : (unit(rng) < 0.5f ? "F" : "M");
    a.firstName = names.firstName(a.sex, rng);
    if (!age.empty()) {
        a.age = age;
    } else if (auto ages = catalog.ages(a.sex); !ages.empty()) {
        a.age = pick(ages, rng);
    }
    if (auto skins = catalog.skins(a.sex, a.age); !skins.empty()) a.skin = pick(skins, rng).id;
    if (!catalog.eyes().empty()) a.eyes = pick(catalog.eyes(), rng).id;
    auto item = [&](const char* category, float noneChance) -> std::string {
        auto items = catalog.items(category, a.sex, a.age);
        if (items.empty() || unit(rng) < noneChance) return {};
        return pick(items, rng).id;
    };
    // Haut + bas le plus souvent, sinon tenue complète (robe, costume...).
    const bool separates = !catalog.items("top", a.sex, a.age).empty() && !catalog.items("bottom", a.sex, a.age).empty();
    if (separates && unit(rng) < 0.65f) {
        a.top = item("top", 0.0f);
        a.bottom = item("bottom", 0.0f);
    } else {
        a.outfit = item("outfit", 0.0f);
    }
    a.hair = item("hair", a.sex == "M" ? 0.15f : 0.0f);
    // Couleur naturelle des cheveux selon le teint (peaux foncées : noir et bruns ; claires : toutes les nuances) et
    // l'âge (gris puis blanc chez les seniors).
    {
        float luminance = 0.3f;
        for (const Swatch& s : catalog.skins(a.sex, a.age)) {
            if (s.id == a.skin) luminance = s.luminance;
        }
        const float u = unit(rng);
        int index = 0;
        if (a.age == "elder" && u < 0.7f) {
            index = u < 0.35f ? 9 : 10;
        } else if (luminance < 0.3f) {
            index = u < 0.6f ? 0 : u < 0.9f ? 1 : 2;
        } else if (luminance < 0.55f) {
            index = u < 0.3f ? 0 : u < 0.6f ? 1 : u < 0.85f ? 2 : 3;
        } else {
            const int light[] = {1, 2, 3, 3, 4, 5, 6, 7, 7, 8};
            index = light[std::min(9, static_cast<int>(u * 10.0f))];
        }
        a.colors["hair"] = kHairColors[index];
    }
    a.brows = item("brows", 0.0f);
    a.shoes = item("shoes", 0.0f);
    a.hat = item("hat", 0.9f);
    // Accessoires : quelques-uns seulement (lunettes une fois sur cinq, bijoux plus souvent pour les femmes, un homme
    // adulte sur trois barbu).
    for (const char* zone : kAccessoryZones) {
        const std::string z(zone);
        const float none = z == "beard" ? 0.67f : z == "glasses" ? 0.8f : a.sex == "F" ? (z == "earrings" ? 0.4f : 0.75f) : 0.92f;
        if (std::string id = item(("acc_" + z).c_str(), none); !id.empty()) a.accessories[z] = id;
    }
    std::normal_distribution<float> variation(0.0f, 0.35f);
    for (const Slider& slider : catalog.sliders()) {
        a.sliders[slider.id] = std::clamp(variation(rng), -1.0f, 1.0f);
    }
    a.tattoos = catalog.tattoos().random(a.sex, a.age, rng);
    return a;
}

} // namespace afl::game::cas
