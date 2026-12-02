#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sim/Needs.hpp"

namespace afl::game::sim {

struct EmotionType {
    std::string id;
    std::string color;  // « #F2B84B »
    // Visage (emotions.xml face) : dosages 0 à 1 des expressions animées des personnages.
    struct Face {
        float smile = 0.0f;
        float sad = 0.0f;
        float angry = 0.0f;
        float surprise = 0.0f;
        float droop = 0.0f;  // paupières tombantes
    } face;
};

// Modificateur d'humeur (data/tuning/emotions.xml).
struct MoodletType {
    std::string id;
    std::string emotion;
    float weight = 1.0f;
    int minutes = 0;       // durée (minutes de jeu) ; 0 : tant que la condition « when » est vraie
    std::string when;      // need_below:<besoin>:<seuil>, needs_above:<seuil>, weather:<temps> (vide : donné par le jeu)
};

struct EmotionsTuning {
    std::vector<EmotionType> emotions;
    std::vector<MoodletType> moodlets;
    float threshold = 2.0f;
    const MoodletType* moodlet(const std::string& id) const;
    const EmotionType* emotion(const std::string& id) const;
    static EmotionsTuning load(const std::filesystem::path& file);
};

// Humeur d'un personnage : ses modificateurs actifs, cumulés en une émotion dominante. Mise à jour par l'horloge
// unique (minute du jeu) ; enregistrée avec le personnage. Logique pure.
class Mood {
public:
    struct Active {
        std::string id;
        long long until = 0;  // minute de fin (0 : tant que sa condition est vraie)
    };

    // Ajoute (ou prolonge) un modificateur à durée, à cette minute de jeu.
    void add(const EmotionsTuning& tuning, const std::string& id, long long minute);
    // Retire ceux qui ont expiré et recalcule ceux qui dépendent d'une condition (besoins, temps qu'il fait).
    void update(const EmotionsTuning& tuning, long long minute, const NeedsTuning& needsTuning, const Needs& needs,
                const std::string& weather);
    // Émotion dominante (« fine » si aucune n'atteint le seuil) et sa force.
    std::string dominant(const EmotionsTuning& tuning) const;
    float strength(const EmotionsTuning& tuning, const std::string& emotion) const;
    const std::vector<Active>& active() const { return active_; }
    bool has(const std::string& id) const;

    nlohmann::json toJson() const;
    static Mood fromJson(const nlohmann::json& data);

private:
    std::vector<Active> active_;
};

} // namespace afl::game::sim
