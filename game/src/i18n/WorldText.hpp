#pragma once

#include <string>
#include <string_view>

namespace afl::game::world {
struct Lot;
struct Neighborhood;
}

namespace afl::game::i18n {

// Textes des villes (data/tuning/neighborhoods.xml) dans la langue du jeu. Le français vient du tuning ;
// les autres langues de data/lang :
//   neighborhood.<id>.name | description
//   place.<lotId>.name | description | hours | entry | activities
std::string placeText(const world::Lot& lot, std::string_view field);
std::string neighborhoodText(const world::Neighborhood& neighborhood, std::string_view field);

} // namespace afl::game::i18n
