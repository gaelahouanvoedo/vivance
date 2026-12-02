#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "WorldLife.hpp"

namespace afl::game::sim {

// Familles de Lilas-sur-Mer (data/tuning/families.xml, docs/familles.md) : les habitants de la ville ne sont plus tirés
// au hasard, ce sont ces personnes écrites à la main, avec leur histoire, installées au début de la partie.
//
// ensureFamilies, une fois par version du fichier (world["families_version"]) :
// - remplace save["world"]["people"] par les membres des familles (apparence tirée par make, déterministe) : prénom,
//   nom, âge, métier (<Job> de world_life.xml), traits, aspiration, goûts découvrables (preferences), goûts de sorties
//   (likes : la ville les fait nager, danser, lire... selon eux), couple, parents et enfants, épargne et patrimoine ;
// - les installe dans leur logement (save["world"]["households"], clé « parcelle » ou « parcelle:logement »), sauf
//   dans celui du joueur (taken) ;
// - pose leurs relations de départ dans le graphe social (save["social"]) : liens de famille (FamilyBonds) et liens
//   entre familles (Bond) — de vraies valeurs, pas seulement une histoire ;
// - donne à chaque patron son entreprise cotée (person["owns"], save["stocks"]["owner"]).
// Renvoie le nombre de personnes installées (0 : déjà fait).

struct FamilyCounts {
    int people = 0;
    int households = 0;
    int bonds = 0;
};

FamilyCounts ensureFamilies(nlohmann::json& save, const std::filesystem::path& file, const WorldLifeTuning& tuning,
                            const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make,
                            const std::vector<std::string>& taken);

} // namespace afl::game::sim
