#include "Personality.hpp"
#include <cstdlib>
#include <sstream>

#include <algorithm>
#include <array>

#include <pugixml.hpp>

#include "i18n/Localization.hpp"

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::sim {
namespace {

// Texte d'une donnée : français du tuning, autres langues dans data/lang (clé « <type>.<id>.<champ> »).
std::string localized(const pugi::xml_node& node, const std::string& type, const char* field, const char* attribute = nullptr) {
    return i18n::trData(type + "." + node.attribute("id").as_string() + "." + field,
                        node.attribute(attribute ? attribute : field).as_string());
}

pugi::xml_node loadRoot(pugi::xml_document& doc, const std::filesystem::path& file, const char* name) {
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    return doc.child(name);
}

} // namespace

int ageRank(const std::string& age) {
    static constexpr std::array kAges{"baby", "child", "teen", "young_adult", "adult", "elder"};
    const auto it = std::ranges::find(kAges, age);
    return it != kAges.end() ? static_cast<int>(it - kAges.begin()) : 3;
}

Personality::Personality(const std::filesystem::path& root) {
    const auto tuning = root / "data" / "tuning";
    {
        pugi::xml_document doc;
        const auto top = loadRoot(doc, tuning / "aspirations.xml", "Aspirations");
        for (auto t : top.children("Trait")) {
            traits_[t.attribute("id").as_string()] = {t.attribute("id").as_string(), localized(t, "aspiration_trait", "name"),
                                                      localized(t, "aspiration_trait", "description")};
        }
        for (auto a : top.children("Aspiration")) {
            Aspiration asp{a.attribute("id").as_string(),      localized(a, "aspiration", "name"),
                           localized(a, "aspiration", "description"), a.attribute("color").as_string("#10B981"),
                           a.attribute("icon").as_string(),    a.attribute("min_age").as_string("teen"),
                           a.attribute("bonus").as_string(),   a.attribute("reward").as_string(), {}, {}};
            for (auto s : a.children("Step")) {
                AspirationStep step{s.attribute("name").as_string(), {}};
                for (auto g : s.children("Goal")) {
                    Goal goal{g.attribute("type").as_string(), {}, g.attribute("text").as_string(),
                              g.attribute("points").as_int()};
                    for (auto attr : g.attributes()) {
                        const std::string key = attr.name();
                        if (key != "type" && key != "text" && key != "points") goal.params[key] = attr.as_string();
                    }
                    step.goals.push_back(std::move(goal));
                }
                asp.steps.push_back(std::move(step));
            }
            for (auto f : a.children("Affinity")) asp.affinities[f.attribute("action").as_string()] = f.attribute("bonus").as_float();
            for (const auto& traitId : {asp.bonusTrait, asp.rewardTrait}) {
                if (!traits_.contains(traitId)) fail("Aspiration « " + asp.id + " » : trait inconnu « " + traitId + " »");
            }
            aspirations_.push_back(std::move(asp));
        }
    }
    {
        pugi::xml_document doc;
        const auto top = loadRoot(doc, tuning / "preferences.xml", "Preferences");
        moodBonus_ = top.attribute("mood").as_float(15.0f);
        autonomyBonus_ = top.attribute("autonomy").as_float(20.0f);
        maxLikes_ = top.attribute("max_likes").as_int(10);
        maxDislikes_ = top.attribute("max_dislikes").as_int(5);
        for (auto c : top.children("Category")) {
            for (auto p : c.children("Preference")) {
                preferences_.push_back({p.attribute("id").as_string(), localized(p, "preference", "name"),
                                        c.attribute("id").as_string(), localized(c, "preference_category", "name"),
                                        p.attribute("action").as_string()});
            }
        }
    }
    {
        pugi::xml_document doc;
        const auto top = loadRoot(doc, tuning / "traits.xml", "Traits");
        for (auto attr : top.child("Limits").attributes()) traitLimits_[attr.name()] = attr.as_int();
        for (auto c : top.children("Category")) {
            for (auto t : c.children("Trait")) {
                CharacterTrait trait{t.attribute("id").as_string(), localized(t, "trait", "name"),
                                     localized(t, "trait", "description"), c.attribute("id").as_string(),
                                     localized(c, "trait_category", "name"), {}, {}, {}, {}};
                std::string conflicts = t.attribute("conflicts").as_string();
                for (size_t start = 0; start < conflicts.size();) {
                    const size_t comma = std::min(conflicts.find(',', start), conflicts.size());
                    trait.conflicts.push_back(conflicts.substr(start, comma - start));
                    start = comma + 1;
                }
                for (auto a : t.children("Affinity")) trait.affinities[a.attribute("action").as_string()] = a.attribute("bonus").as_float();
                {
                    std::istringstream effects(t.attribute("needs").as_string(""));
                    for (std::string e; effects >> e;) {
                        if (const auto colon = e.find(':'); colon != std::string::npos) {
                            trait.needs[e.substr(0, colon)] = std::strtof(e.c_str() + colon + 1, nullptr);
                        }
                    }
                }
                for (auto e : t.children("Emotion")) trait.emotions[e.attribute("id").as_string()] = e.attribute("bias").as_float();
                for (auto k : t.children("Skill")) trait.skills[k.attribute("id").as_string()] = k.attribute("factor").as_float(1.0f);
                characterTraits_.push_back(std::move(trait));
            }
        }
        // Les incompatibilités sont symétriques : si A exclut B, B exclut A.
        for (auto& trait : characterTraits_) {
            for (const auto& other : trait.conflicts) {
                if (!characterTrait(other)) fail("Trait « " + trait.id + " » : incompatibilité inconnue « " + other + " »");
            }
        }
    }
    AFL_INFO("Personnalité : {} aspirations, {} traits de caractère, {} préférences", aspirations_.size(),
             characterTraits_.size(), preferences_.size());
}

const Aspiration* Personality::aspiration(const std::string& id) const {
    const auto it = std::ranges::find(aspirations_, id, &Aspiration::id);
    return it != aspirations_.end() ? &*it : nullptr;
}

const Trait* Personality::trait(const std::string& id) const {
    const auto it = traits_.find(id);
    return it != traits_.end() ? &it->second : nullptr;
}

bool Personality::allowed(const Aspiration& asp, const std::string& age) const {
    return ageRank(age) >= ageRank(asp.minAge);
}

std::string Personality::randomAspiration(const std::string& age, std::mt19937& rng) const {
    std::vector<const Aspiration*> options;
    for (const auto& a : aspirations_) {
        if (allowed(a, age)) options.push_back(&a);
    }
    if (options.empty()) return {};
    return options[std::uniform_int_distribution<size_t>(0, options.size() - 1)(rng)]->id;
}

std::map<std::string, int> Personality::randomPreferences(std::mt19937& rng) const {
    std::vector<const Preference*> shuffled;
    for (const auto& p : preferences_) shuffled.push_back(&p);
    std::ranges::shuffle(shuffled, rng);
    // Personnage aléatoire : la moitié des maximums (ex. 5 aimés, 2 détestés), le joueur complète s'il veut.
    const size_t likes = static_cast<size_t>(std::max(1, maxLikes_ / 2));
    const size_t dislikes = static_cast<size_t>(std::max(1, maxDislikes_ / 2));
    std::map<std::string, int> result;
    for (size_t i = 0; i < shuffled.size() && i < likes + dislikes; ++i) result[shuffled[i]->id] = i < likes ? 1 : -1;
    return result;
}

const CharacterTrait* Personality::characterTrait(const std::string& id) const {
    const auto it = std::ranges::find(characterTraits_, id, &CharacterTrait::id);
    return it != characterTraits_.end() ? &*it : nullptr;
}

int Personality::maxTraits(const std::string& age) const {
    const auto it = traitLimits_.find(age);
    return it != traitLimits_.end() ? it->second : 6;
}

bool Personality::conflicts(const std::string& candidate, const std::vector<std::string>& chosen) const {
    const auto* trait = characterTrait(candidate);
    for (const auto& id : chosen) {
        if (id == candidate) continue;
        const auto* other = characterTrait(id);
        if ((trait && std::ranges::find(trait->conflicts, id) != trait->conflicts.end()) ||
            (other && std::ranges::find(other->conflicts, candidate) != other->conflicts.end())) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> Personality::randomTraits(const std::string& age, std::mt19937& rng) const {
    std::vector<const CharacterTrait*> shuffled;
    for (const auto& t : characterTraits_) shuffled.push_back(&t);
    std::ranges::shuffle(shuffled, rng);
    std::vector<std::string> chosen;
    for (const auto* t : shuffled) {
        if (static_cast<int>(chosen.size()) >= maxTraits(age)) break;
        if (!conflicts(t->id, chosen)) chosen.push_back(t->id);
    }
    return chosen;
}

} // namespace afl::game::sim
