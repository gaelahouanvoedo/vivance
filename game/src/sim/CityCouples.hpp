#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Aging.hpp"

namespace afl::game::sim {

// Vie de couple des habitants de la ville (save["world"]["people"], situation person["couple"] posée par
// assignCouples) : jour après jour, des célibataires se rencontrent, des couples se marient, des femmes en couple
// attendent un enfant qui naît quelques jours plus tard (un vrai habitant de plus, avec ses parents), un homme
// infidèle peut être démasqué (séparation, divorce s'ils étaient mariés). Les enfants nés en ville grandissent selon
// aging.xml. Tout est déterministe (hachage de l'identifiant et du jour) : une partie rechargée vit la même chose.
// Tuning data/tuning/dating.xml <CoupleLife>.

struct CoupleLifeTuning {
    float date = 0.03f;          // chance par jour qu'un célibataire rencontre quelqu'un
    float marry = 0.05f;         // chance par jour qu'un couple se marie, après marry_after jours ensemble
    int marryAfter = 5;
    float pregnancy = 0.025f;    // chance par jour pour une femme en couple (jeune adulte, adulte)
    int pregnancyDays = 3;       // jours de grossesse
    int maxChildren = 3;
    float caught = 0.03f;        // chance par jour qu'un infidèle soit démasqué
    // Déménagements (dating.xml <Moves>), chances par jour : une famille quitte sa maison (elle reste en ville, la maison
    // redevient à vendre et à louer) ; un couple marié sans maison s'installe dans une maison libre ; une nouvelle famille
    // arrive en ville (couple marié, parfois un enfant), tant que la ville n'a pas dépassé max_growth fois sa population.
    float moveOut = 0.015f;
    float moveIn = 0.05f;
    float newcomers = 0.02f;
    float maxGrowth = 1.3f;
    static CoupleLifeTuning load(const std::filesystem::path& file);
};

struct CoupleEvent {
    std::string kind;            // met, married, pregnant, birth, breakup, divorce, grew_up ; moved_out, moved_in, arrived
    std::string a, b;            // identifiants (femme / homme ; naissance : mère, père ; grandir : l'enfant)
    std::string child;           // naissance : identifiant de l'enfant
    std::string detail;          // grandir : nouvel âge
};

// Une journée de vie de couple (à appeler une fois par jour ; au plus 7 jours rattrapés). make(seed, sexe, âge) : une
// fiche d'habitant (apparence, prénom, nom) pour un nouveau-né.
std::vector<CoupleEvent> coupleLife(nlohmann::json& save, const CoupleLifeTuning& tuning, const AgingTuning& aging, const std::string& lifespan,
                                    long long day, const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make);

// Familles d'habitants installées dans des maisons (save["world"]["households"][terrain] = {name, members}) : pour chaque
// terrain de lots pas encore attribué et pas dans taken (maison du joueur, ses biens), un couple marié sans maison et
// leurs enfants ; person["home_lot"] = terrain. Les enfants nés ensuite rejoignent la maison de leur mère (coupleLife).
void ensureHouseholds(nlohmann::json& save, const std::vector<std::string>& lots, const std::vector<std::string>& taken);
// Famille qui habite ce terrain (nom de famille), vide : aucune.
std::string householdName(const nlohmann::json& save, const std::string& lot);
std::vector<std::string> householdMembers(const nlohmann::json& save, const std::string& lot);

// Une journée de déménagements (une fois par jour). houses : maisons où une famille peut vivre (achetables, d'un seul
// tenant) ; taken : celles du joueur (logement, biens) ; population : population de départ (world_life.xml).
std::vector<CoupleEvent> moveLife(nlohmann::json& save, const CoupleLifeTuning& tuning, const std::vector<std::string>& houses,
                                  const std::vector<std::string>& taken, int population, long long day,
                                  const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make);

// Nom affiché d'un habitant (prénom nom).
std::string residentName(const nlohmann::json& save, const std::string& uid);

} // namespace afl::game::sim
