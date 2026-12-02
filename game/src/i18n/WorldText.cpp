#include "i18n/WorldText.hpp"
#include "i18n/Localization.hpp"
#include "world/Neighborhood.hpp"

namespace afl::game::i18n {

std::string placeText(const world::Lot& lot, std::string_view field) {
    const std::string* source = nullptr;
    if (field == "name") source = &lot.name;
    else if (field == "description") source = &lot.description;
    else if (field == "hours") source = &lot.hours;
    else if (field == "entry") source = &lot.entry;
    else if (field == "activities") source = &lot.activities;
    if (!source) return {};
    if (source->empty()) return {};  // champ absent du tuning (logement sans horaires...) : rien à traduire
    return trData("place." + lot.id + "." + std::string(field), *source);
}

std::string neighborhoodText(const world::Neighborhood& neighborhood, std::string_view field) {
    const std::string* source = field == "name" ? &neighborhood.name : field == "description" ? &neighborhood.description : nullptr;
    if (!source || source->empty()) return {};
    return trData("neighborhood." + neighborhood.id + "." + std::string(field), *source);
}

} // namespace afl::game::i18n
