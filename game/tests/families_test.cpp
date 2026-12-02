// Familles de la ville (data/tuning/families.xml) : installées une fois, avec leurs logements, leurs métiers, leurs goûts
// et leurs relations de départ (de vraies valeurs dans le graphe social).
#include <cstdio>
#include <filesystem>

#include "sim/Families.hpp"
#include "sim/Social.hpp"

using namespace afl::game::sim;

namespace {
int failures = 0;
void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("ÉCHEC ligne %d : %s\n", line, what);
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

const nlohmann::json* person(const nlohmann::json& save, const std::string& uid) {
    for (const auto& p : save["world"]["people"]) {
        if (p.value("uid", std::string()) == uid) return &p;
    }
    return nullptr;
}
} // namespace

int main() {
    const std::filesystem::path root(AFL_SOURCE_DIR);
    const WorldLifeTuning world = WorldLifeTuning::load(root / "data" / "tuning" / "world_life.xml");
    const auto file = root / "data" / "tuning" / "families.xml";

    // Une ancienne partie : 3 habitants tirés au hasard, un ancien serveur ; le joueur habite la Villa Azur.
    nlohmann::json save = {{"world", {{"people", nlohmann::json::array({{{"uid", "hab-1"}}, {{"uid", "hab-2"}}, {{"uid", "hab-3"}}})}}},
                           {"townies", nlohmann::json::array({{{"uid", "pnj-resto-plage/serveur-1"}, {"alive", true}}})},
                           {"stocks", {{"owner", {{"resto-plage", "hab-2"}}}}}};
    const FamilyCounts c = ensureFamilies(save, file, world, nullptr, {"azur"});
    CHECK(c.people == 44 && c.households == 17);
    CHECK(save["world"]["people"].size() == 44 && !person(save, "hab-1"));          // la ville repart de zéro
    CHECK(save["townies"][0].value("alive", true) == false);                         // l'ancien serveur est parti
    CHECK(!save["stocks"]["owner"].contains("resto-plage"));                         // la Bourse le donnera à Bruno

    // Logements, couples, parents, métiers, goûts.
    CHECK(save["world"]["households"].contains("lilas") && save["world"]["households"].contains("belvedere:e2"));
    const nlohmann::json* bruno = person(save, "fam-bruno");
    CHECK(bruno && bruno->value("home_lot", std::string()) == "pivoine" && bruno->value("profession", std::string()) == "restaurateur");
    CHECK(bruno && (*bruno)["couple"].value("partner", std::string()) == "fam-sandrine" && (*bruno)["owns"] == nlohmann::json::array({"resto-plage"}));
    CHECK(bruno && (*bruno)["children"].size() == 2 && (*bruno)["likes"].value("swim", 0.0f) > 30.0f);
    const nlohmann::json* marc = person(save, "fam-marc");
    CHECK(marc && (*marc)["parents"].size() == 1 && (*marc)["parents"][0] == "fam-jean");   // le grand-père Bonvivant
    const nlohmann::json* lina = person(save, "fam-lina");
    CHECK(lina && lina->value("profession", std::string()) == "child" && !lina->value("job", true));
    CHECK(person(save, "fam-max") && (*person(save, "fam-max"))["couple"].value("status", std::string()) == "couple");

    // Relations de départ : la famille, et les liens entre familles (rivaux, amoureux en secret, meilleurs amis).
    const SocialGraph g = SocialGraph::fromJson(save["social"]);
    const Bond* spouses = g.find("fam-bruno", "fam-sandrine");
    CHECK(spouses && spouses->romance > 80.0f && spouses->friendship > 70.0f);
    const Bond* rivals = g.find("fam-antoine", "fam-bruno");
    CHECK(rivals && rivals->friendship < -40.0f && rivals->respect < 0.0f);
    const Bond* crush = g.find("fam-camille", "fam-sacha");
    CHECK(crush && crush->romance > 30.0f);
    const Bond* friends = g.find("fam-theo", "fam-hugo");
    CHECK(friends && friends->friendship >= 80.0f);
    const Bond* grandpa = g.find("fam-jean", "fam-lea");
    CHECK(grandpa && grandpa->friendship > 60.0f);
    const Bond* siblings = g.find("fam-theo", "fam-lina");
    CHECK(siblings && siblings->friendship > 50.0f);
    CHECK(c.bonds > 40);

    // Une seule fois.
    CHECK(ensureFamilies(save, file, world, nullptr, {"azur"}).people == 0);

    if (failures == 0) std::printf("families : OK (%d habitants, %d foyers, %d relations)\n", c.people, c.households, c.bonds);
    return failures == 0 ? 0 : 1;
}
