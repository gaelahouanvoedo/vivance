#pragma once

#include <filesystem>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace afl::game::sim {

// ------------------------------------------------------------------ aspirations (buts de vie)
struct Trait {
    std::string id;
    std::string name;
    std::string description;
};

struct Goal {
    std::string type;  // skill, money, career, relationship, action, household, friends, visit
    std::map<std::string, std::string> params;
    std::string text;
    int points = 0;
};

struct AspirationStep {
    std::string name;
    std::vector<Goal> goals;
};

struct Aspiration {
    std::string id;
    std::string name;
    std::string description;
    std::string color;
    std::string icon;
    std::string minAge;
    std::string bonusTrait;
    std::string rewardTrait;
    std::vector<AspirationStep> steps;
    std::map<std::string, float> affinities;  // action -> bonus de priorité pour l'IA
};

// ------------------------------------------------------------------ goûts (aime / neutre / déteste)
struct Preference {
    std::string id;
    std::string name;
    std::string category;
    std::string categoryName;
    std::string action;  // vide si la préférence ne concerne pas une action (couleurs)
};

// ------------------------------------------------------------------ traits de caractère
struct CharacterTrait {
    std::string id;
    std::string name;
    std::string description;
    std::string category;
    std::string categoryName;
    std::vector<std::string> conflicts;
    std::map<std::string, float> affinities;  // action -> bonus de priorité (IA)
    std::map<std::string, float> needs;       // besoin -> effet permanent (points par heure ; Sociable : le social baisse plus vite)
    std::map<std::string, float> emotions;    // émotion -> tendance
    std::map<std::string, float> skills;      // compétence -> multiplicateur d'apprentissage
};

// Données de personnalité du jeu : data/tuning/aspirations.xml, preferences.xml et traits.xml.
// Les noms et descriptions sont traduits au chargement (data/lang, clés trait.<id>.name...) :
// après un changement de langue, recharger ces données (elles ne sont référencées que par identifiant).
class Personality {
public:
    explicit Personality(const std::filesystem::path& root);

    const std::vector<Aspiration>& aspirations() const { return aspirations_; }
    const Aspiration* aspiration(const std::string& id) const;
    const Trait* trait(const std::string& id) const;
    // Une aspiration est-elle accessible à cet âge (ordre bébé -> senior) ?
    bool allowed(const Aspiration& aspiration, const std::string& age) const;
    std::string randomAspiration(const std::string& age, std::mt19937& rng) const;

    const std::vector<Preference>& preferences() const { return preferences_; }
    int maxLikes() const { return maxLikes_; }
    int maxDislikes() const { return maxDislikes_; }
    float moodBonus() const { return moodBonus_; }
    float autonomyBonus() const { return autonomyBonus_; }
    std::map<std::string, int> randomPreferences(std::mt19937& rng) const;

    const std::vector<CharacterTrait>& traits() const { return characterTraits_; }
    const CharacterTrait* characterTrait(const std::string& id) const;
    int maxTraits(const std::string& age) const;
    // Le trait candidat est-il incompatible avec l'un de ceux déjà choisis ?
    bool conflicts(const std::string& candidate, const std::vector<std::string>& chosen) const;
    std::vector<std::string> randomTraits(const std::string& age, std::mt19937& rng) const;

private:
    std::vector<Aspiration> aspirations_;
    std::map<std::string, Trait> traits_;
    std::vector<Preference> preferences_;
    std::vector<CharacterTrait> characterTraits_;
    std::map<std::string, int> traitLimits_;
    int maxLikes_ = 5;
    int maxDislikes_ = 3;
    float moodBonus_ = 15.0f;
    float autonomyBonus_ = 20.0f;
};

int ageRank(const std::string& age);  // baby = 0 ... elder = 5

} // namespace afl::game::sim
