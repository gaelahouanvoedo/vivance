#include "FamilyShowcase.hpp"
#include "Game.hpp"
#include "Stage3D.hpp"
#include "cas/Appearance.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"

#include "afl/core/Log.hpp"

namespace afl::game {

FamilyShowcase::FamilyShowcase(Game& game, const nlohmann::json& members) : game_(game) {
    if (!members.is_array() || members.empty() || !cas::Catalog::exists(game_.root())) return;
    try {
        catalog_ = std::make_unique<cas::Catalog>(game_.root());
        std::vector<cas::CharacterAssembly*> group;
        for (const auto& data : members) {
            if (members_.size() >= kMaxShown) break;
            auto assembly = std::make_unique<cas::CharacterAssembly>(game_.scene(), *catalog_);
            assembly->apply(cas::Appearance::fromJson(data));
            group.push_back(assembly.get());
            members_.push_back(std::move(assembly));
        }
        game_.stage().showGroup(std::move(group));
    } catch (const std::exception& e) {
        // Une famille illisible ne doit pas empêcher d'afficher le menu : le héros par défaut reste.
        AFL_WARN("Famille du menu non affichée : {}", e.what());
        members_.clear();
        game_.stage().showGroup({});
    }
}

FamilyShowcase::~FamilyShowcase() {
    game_.stage().showGroup({});
}

} // namespace afl::game
