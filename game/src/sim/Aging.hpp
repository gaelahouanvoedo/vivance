#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace afl::game::sim {

// Vieillissement (data/tuning/aging.xml) : journées de jeu passées dans chaque âge, selon la durée de vie
// choisie dans les options (courte, normale, longue, désactivée).
struct AgingTuning {
    std::vector<std::pair<std::string, int>> stages{{"baby", 4},  {"child", 14}, {"teen", 14},
                                                    {"young_adult", 25}, {"adult", 25}, {"elder", 0}};
    std::vector<std::pair<std::string, double>> lifespans{{"very_short", 0.25}, {"short", 0.5}, {"normal", 1.0}, {"long", 2.5}, {"off", 0.0}};

    // Journées dans cet âge avant le suivant (0 : on y reste : dernier âge ou vieillissement désactivé).
    int daysIn(const std::string& age, const std::string& lifespan) const;
    // Fin de vie : journées passées senior avant de mourir (habitants de la ville ; 0 : jamais), selon la durée de vie.
    int elderDays = 20;
    int deathAfter(const std::string& lifespan) const;
    // Âge suivant (vide : dernier âge).
    std::string next(const std::string& age) const;
    static AgingTuning load(const std::filesystem::path& file);
};

} // namespace afl::game::sim
