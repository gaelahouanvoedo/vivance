#include "Food.hpp"

#include <algorithm>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Log.hpp"
#include "world/Neighborhood.hpp"

namespace afl::game::live {

const FoodItem* FoodCatalog::find(const std::string& id) const {
    const auto it = std::ranges::find(items, id, &FoodItem::id);
    if (it != items.end()) return &*it;
    const auto alias = renamed.find(id);
    return alias != renamed.end() && alias->second != id ? find(alias->second) : nullptr;
}

std::vector<const FoodItem*> FoodCatalog::menu(const std::string& menu) const {
    std::vector<const FoodItem*> out;
    for (const FoodItem& item : items) {
        if (item.menu == menu) out.push_back(&item);
    }
    return out;
}

FoodCatalog FoodCatalog::load(const std::filesystem::path& root) {
    FoodCatalog out;
    const auto file = root / "data" / "tuning" / "food.xml";
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        AFL_WARN("Plats et boissons illisibles ({}) : {}", file.string(), result.description());
        return out;
    }
    for (auto n : doc.child("Food").children("Item")) {
        FoodItem item;
        item.id = n.attribute("id").as_string();
        item.menu = n.attribute("menu").as_string();
        item.minutes = std::max(1, n.attribute("minutes").as_int(10));
        item.price = std::max(0LL, n.attribute("price").as_llong(0));
        item.hex = n.attribute("color").as_string("#F4EBD0");
        item.color = world::colorFromHex(item.hex);
        item.look = n.attribute("look").as_string(item.id.c_str());        // modèle et image (plat du buffet...)
        item.model = root / "assets" / "food" / (item.look + ".glb");
        std::istringstream effects(n.attribute("needs").as_string());
        for (std::string pair; effects >> pair;) {
            const auto colon = pair.find(':');
            if (colon == std::string::npos) continue;
            try {
                item.needs[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
            } catch (const std::exception&) {
                AFL_WARN("Plat {} : effet illisible « {} »", item.id, pair);
            }
        }
        if (!item.id.empty() && !item.menu.empty()) out.items.push_back(std::move(item));
    }
    for (auto n : doc.child("Food").children("Renamed")) {
        const std::string from = n.attribute("old").as_string(), to = n.attribute("to").as_string();
        if (!from.empty() && !to.empty()) out.renamed[from] = to;
    }
    return out;
}

} // namespace afl::game::live
