#include "Catalog.hpp"

#include <algorithm>

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>
#include <pugixml.hpp>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::cas {
namespace {

float luminance(const std::string& hex) {
    if (hex.size() != 7) return 0.0f;
    auto channel = [&](size_t i) { return static_cast<float>(std::stoi(hex.substr(i, 2), nullptr, 16)); };
    return 0.299f * channel(1) + 0.587f * channel(3) + 0.114f * channel(5);
}

} // namespace

const std::vector<AgeGroup>& ageGroups() {
    static const std::vector<AgeGroup> groups{
        {"baby", "young"},        {"child", "young"},     {"teen", "young"},
        {"young_adult", "young"}, {"adult", "middleage"}, {"elder", "old"}};
    return groups;
}

const AgeGroup* ageGroup(const std::string& id) {
    const auto& groups = ageGroups();
    const auto it = std::ranges::find(groups, id, &AgeGroup::id);
    return it != groups.end() ? &*it : nullptr;
}

std::filesystem::path Catalog::file(const std::filesystem::path& root) {
    return root / "data" / "tuning" / "cas_catalog.xml";
}

Catalog::Catalog(const std::filesystem::path& root) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file(root).c_str()); !result) {
        fail("Catalogue du créateur illisible : " + file(root).string());
    }
    const auto assets = root / "assets";
    assets_ = assets;
    const auto top = doc.child("CasCatalog");
    for (auto set : top.children("BodySet")) {
        // Anciens catalogues sans âge : corps de 25 ans = jeune adulte.
        const std::string key = std::string(set.attribute("sex").as_string()) + ":" +
                                set.attribute("age").as_string("young_adult");
        bodySets_[key] = assets / set.attribute("folder").as_string();
        if (const float height = set.attribute("height_cm").as_float(0.0f); height > 0.0f) baseHeights_[key] = height;
    }
    // Styles des coiffures (filtres du créateur), à part du catalogue réécrit par les outils Blender.
    pugi::xml_document styles;
    if (styles.load_file((root / "data" / "tuning" / "hair_styles.xml").c_str())) {
        for (auto s : styles.child("HairStyles").children("Style")) {
            const std::string style = s.attribute("id").as_string();
            if (style.empty()) continue;
            hairStyleOrder_.push_back(style);
            std::istringstream ids(s.attribute("ids").as_string());
            for (std::string id; ids >> id;) hairStyle_[id] = style;
        }
    }
    // Styles des vêtements (filtres du créateur) : un vêtement peut en avoir plusieurs.
    pugi::xml_document clothing;
    if (clothing.load_file((root / "data" / "tuning" / "clothing_styles.xml").c_str())) {
        for (auto s : clothing.child("ClothingStyles").children("Style")) {
            const std::string style = s.attribute("id").as_string();
            if (style.empty()) continue;
            clothingStyleOrder_.push_back(style);
            std::istringstream ids(s.attribute("ids").as_string());
            for (std::string id; ids >> id;) clothingStyle_.emplace(id, style);
        }
    }
    // Bornes de taille par âge (contenu de conception, indépendant des modèles générés).
    pugi::xml_document limits;
    const auto limitsFile = root / "data" / "tuning" / "body_heights.xml";
    if (limits.load_file(limitsFile.c_str())) {
        for (auto h : limits.child("BodyHeights").children("Height")) {
            const float lo = h.attribute("min").as_float();
            const float hi = h.attribute("max").as_float();
            if (lo <= 0.0f || hi < lo) {
                AFL_WARN("Bornes de taille invalides ({} / {})", h.attribute("sex").as_string(), h.attribute("age").as_string());
                continue;
            }
            heightLimits_[std::string(h.attribute("sex").as_string()) + ":" + h.attribute("age").as_string()] = {lo, hi};
        }
    } else {
        AFL_WARN("Bornes de taille absentes : {}", limitsFile.string());
    }
    for (auto category : top.children("Category")) {
        auto& list = categories_[category.attribute("id").as_string()];
        for (auto item : category.children("Item")) {
            Item entry{item.attribute("id").as_string(), item.attribute("label").as_string(),
                       item.attribute("sex").as_string(), assets / item.attribute("thumb").as_string(), {}};
            std::istringstream ages(item.attribute("ages").as_string());
            for (std::string age; ages >> age;) entry.ages.push_back(age);
            entry.occasion = item.attribute("occasion").as_string();
            list.push_back(std::move(entry));
        }
    }
    // Articles retirés (tri du catalogue) : cachés, pas supprimés.
    pugi::xml_document retiredDoc;
    if (retiredDoc.load_file((root / "data" / "tuning" / "cas_retired.xml").c_str())) {
        for (auto r : retiredDoc.child("Retired").children("Item")) {
            auto it = categories_.find(r.attribute("category").as_string());
            if (it == categories_.end()) continue;
            for (Item& item : it->second) {
                if (item.id == r.attribute("id").as_string()) item.retired = true;
            }
        }
    }
    for (auto skin : top.child("Skins").children("Skin")) {
        const std::string color = skin.attribute("swatch").as_string();
        const std::string id = skin.attribute("id").as_string();
        skins_.push_back({id, color, assets / skin.attribute("texture").as_string(), skin.attribute("sex").as_string("FM"),
                          skin.attribute("age").as_string(id.substr(0, id.find('_')).c_str()), luminance(color)});
    }
    // Teintes de la plus claire à la plus foncée : aucune étiquette d'origine, seulement la couleur.
    std::ranges::sort(skins_, std::ranges::greater{}, &Swatch::luminance);
    for (auto eye : top.child("EyeColors").children("Eye")) {
        eyes_.push_back({eye.attribute("id").as_string(), eye.attribute("swatch").as_string(),
                         assets / eye.attribute("texture").as_string()});
    }
    for (auto slider : top.child("Sliders").children("Slider")) {
        Slider entry{slider.attribute("id").as_string(), slider.attribute("label").as_string(),
                     slider.attribute("group").as_string("body"), slider.attribute("down").as_string(),
                     slider.attribute("up").as_string(), slider.attribute("scale_min").as_float(1.0f),
                     slider.attribute("scale_max").as_float(1.0f), slider.attribute("sex").as_string(), {}};
        std::istringstream ages(slider.attribute("ages").as_string());
        for (std::string age; ages >> age;) entry.ages.push_back(age);
        sliders_.push_back(std::move(entry));
    }
    tattoos_ = std::make_unique<TattooCatalog>(root);
    AFL_INFO("Catalogue du créateur : {} catégories, {} peaux, {} yeux, {} curseurs", categories_.size(),
             skins_.size(), eyes_.size(), sliders_.size());
}

std::vector<Item> Catalog::items(const std::string& category, const std::string& sex, const std::string& age) const {
    std::vector<Item> result;
    if (auto it = categories_.find(category); it != categories_.end()) {
        std::ranges::copy_if(it->second, std::back_inserter(result), [&](const Item& i) {
            return i.occasion.empty() && !i.retired && i.sex.find(sex) != std::string::npos &&
                   (age.empty() || i.ages.empty() || std::ranges::find(i.ages, age) != i.ages.end());
        });
    }
    return result;
}

bool Catalog::available(const std::string& category, const std::string& id, const std::string& sex,
                        const std::string& age) const {
    // Toutes les tenues, y compris celles de circonstance (maillots de bain), qui ne sont pas dans la garde-robe.
    const auto it = categories_.find(category);
    if (it == categories_.end()) return false;
    return std::ranges::any_of(it->second, [&](const Item& i) {
        return i.id == id && i.sex.find(sex) != std::string::npos &&
               (age.empty() || i.ages.empty() || std::ranges::find(i.ages, age) != i.ages.end());
    });
}

const std::vector<uint32_t>& Catalog::hiddenBodyVertices(const std::string& category, const std::string& id) const {
    const std::string key = category + "_" + id;
    if (const auto it = hidden_.find(key); it != hidden_.end()) return it->second;
    std::vector<uint32_t>& list = hidden_[key];
    const auto file = assets_ / "cas" / "hide" / (key + ".json");
    if (std::ifstream in(file, std::ios::binary); in) {
        try {
            const nlohmann::json data = nlohmann::json::parse(in);
            list = data.value("vertices", std::vector<uint32_t>{});
        } catch (const std::exception& e) {
            AFL_WARN("Masque de vêtement illisible ({}) : {}", file.string(), e.what());
        }
    }
    return list;
}

std::vector<Swatch> Catalog::skins(const std::string& sex, const std::string& age) const {
    const AgeGroup* group = ageGroup(age);
    std::vector<Swatch> result;
    std::ranges::copy_if(skins_, std::back_inserter(result), [&](const Swatch& s) {
        return s.sex.find(sex) != std::string::npos && (!group || s.age == group->skinAge);
    });
    return result;
}

std::vector<std::string> Catalog::ages(const std::string& sex) const {
    std::vector<std::string> result;
    for (const AgeGroup& group : ageGroups()) {
        if (bodySets_.contains(sex + ":" + group.id)) result.push_back(group.id);
    }
    return result;
}

std::string Catalog::skinForAge(const std::string& skinId, const std::string& sex, const std::string& age) const {
    const AgeGroup* group = ageGroup(age);
    const auto underscore = skinId.find('_');
    if (group && underscore != std::string::npos) {
        const std::string candidate = group->skinAge + skinId.substr(underscore);
        if (skin(candidate)) return candidate;
    }
    const auto available = skins(sex, age);
    return available.empty() ? skinId : available.front().id;
}

const Swatch* Catalog::skin(const std::string& id) const {
    const auto it = std::ranges::find(skins_, id, &Swatch::id);
    return it != skins_.end() ? &*it : nullptr;
}

std::optional<float> Catalog::heightCm(const std::string& sex, const std::string& age, float slider) const {
    const std::string key = sex + ":" + age;
    const auto base = baseHeights_.find(key);
    const auto limit = heightLimits_.find(key);
    if (base == baseHeights_.end() || limit == heightLimits_.end()) return std::nullopt;
    const auto [lo, hi] = limit->second;
    const float mid = std::clamp(base->second, lo, hi);  // modèle hors bornes : ramené dans la tranche
    const float t = std::clamp(slider, -1.0f, 1.0f);
    return t < 0.0f ? mid + (mid - lo) * t : mid + (hi - mid) * t;
}

std::optional<float> Catalog::heightScale(const std::string& sex, const std::string& age, float slider) const {
    const auto height = heightCm(sex, age, slider);
    if (!height) return std::nullopt;
    return *height / baseHeights_.at(sex + ":" + age);
}

const Swatch* Catalog::eye(const std::string& id) const {
    const auto it = std::ranges::find(eyes_, id, &Swatch::id);
    return it != eyes_.end() ? &*it : nullptr;
}

bool Catalog::clothingStyle(const std::string& id, const std::string& style) const {
    const auto [a, b] = clothingStyle_.equal_range(id);
    return std::any_of(a, b, [&](const auto& kv) { return kv.second == style; });
}

std::string Catalog::hairStyle(const std::string& id) const {
    const auto it = hairStyle_.find(id);
    return it != hairStyle_.end() ? it->second : std::string();
}

bool Catalog::isSwimwear(const std::string& category, const std::string& id) const {
    if (id.empty()) return false;
    const auto it = categories_.find(category);
    if (it == categories_.end()) return false;
    return std::ranges::any_of(it->second, [&](const Item& item) { return item.id == id && item.occasion == "swim"; });
}

std::filesystem::path Catalog::model(const std::string& sex, const std::string& age, const std::string& slot,
                                     const std::string& item) const {
    const auto it = bodySets_.find(sex + ":" + age);
    if (it == bodySets_.end()) {
        fail("Aucun corps « " + sex + " / " + age + " » dans le catalogue du créateur");
    }
    return it->second / (item.empty() ? slot + ".glb" : slot + "_" + item + ".glb");
}

} // namespace afl::game::cas
