#pragma once

#include <memory>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game {

class Game;
namespace cas {
class Catalog;
class CharacterAssembly;
}

// La famille de la dernière partie, posée sur l'estrade du menu principal (à la place du héros par défaut).
// Construite à partir des apparences enregistrées ; retirée de la scène à la destruction.
class FamilyShowcase {
public:
    static constexpr size_t kMaxShown = 6;  // au-delà, l'estrade serait trop chargée

    FamilyShowcase(Game& game, const nlohmann::json& members);
    ~FamilyShowcase();
    FamilyShowcase(const FamilyShowcase&) = delete;
    FamilyShowcase& operator=(const FamilyShowcase&) = delete;

    bool empty() const { return members_.empty(); }

private:
    Game& game_;
    std::unique_ptr<cas::Catalog> catalog_;
    std::vector<std::unique_ptr<cas::CharacterAssembly>> members_;
};

} // namespace afl::game
