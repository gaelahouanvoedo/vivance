// Vie de la ville hors de l'écran (sim/WorldLife) : vrai tuning, population, choix selon les besoins, l'heure, la météo
// et l'argent, trajets et paiements, travail des habitants, rattrapage, réputation, terrain où l'on joue intouché.
#include "sim/WorldLife.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "sim/Ledger.hpp"
#include "sim/School.hpp"
#include "sim/Transport.hpp"

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::printf("ECHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)
}  // namespace

using namespace afl::game::sim;

int main() {
    const std::filesystem::path root(AFL_SOURCE_DIR);
    const WorldLifeTuning tuning = WorldLifeTuning::load(root / "data" / "tuning" / "world_life.xml");
    const NeedsTuning needs = NeedsTuning::load(root / "data" / "tuning" / "needs.xml");
    const Transport transport = Transport::load(root / "data" / "tuning" / "transport.xml");
    CHECK(tuning.activities.size() >= 7);   // (courses, shopping, mairie, aire de jeux et bar retirés)
    const WorldActivity* club = tuning.find("clubbing");
    CHECK(club && club->openAt(23) && club->openAt(2) && !club->openAt(15));
    CHECK(club && !club->allows("child") && !club->allows("baby"));

    // Une ville sur une ligne : la maison, le parc (à côté), la plage (loin).
    WorldContext ctx;
    ctx.needs = &needs;
    ctx.transport = &transport;
    ctx.realScale = 20.0f;
    ctx.places = {{"pivoine", {0.0f, 0.0f}}, {"parc", {20.0f, 0.0f}}, {"plage", {150.0f, 0.0f}},
                  {"resto-plage", {140.0f, 10.0f}}, {"gym", {30.0f, 5.0f}}, {"musee", {25.0f, -10.0f}}};
    ctx.home = "pivoine";
    ctx.played = "pivoine";
    const auto fresh = [&](long long money) {
        nlohmann::json save;
        save["sims"] = nlohmann::json::array({{{"uid", "awa"}, {"first_name", "Awa"}, {"age", "adult"}, {"place", "parc"}},
                                              {{"uid", "kofi"}, {"first_name", "Kofi"}, {"age", "adult"}}});
        save["accounts"] = {{"awa", money}, {"kofi", 100000}};
        return save;
    };

    // --- Restée au marché pendant que l'on joue à la maison : elle vit sa journée, revient, dépense de son argent.
    {
        nlohmann::json save = fresh(200000);
        ctx.minute = 10 * 60;  // jour 1, 10 h
        tickWorld(save, tuning, ctx);  // première fois : la ville part d'ici
        int arrivals = 0;
        bool cameHome = false;
        bool kofiTouched = false;
        for (long long m = ctx.minute + 10; m <= 10 * 60 + 18 * 60; m += 10) {
            ctx.minute = m;
            for (const WorldEvent& e : tickWorld(save, tuning, ctx)) {
                if (e.kind == WorldEvent::Kind::Arrived) ++arrivals;
                if (e.kind == WorldEvent::Kind::Arrived && e.lot == "pivoine") cameHome = true;
                if (e.uid == "kofi") kofiTouched = true;
            }
            if (cameHome) break;
        }
        CHECK(arrivals > 0);         // elle est allée quelque part
        CHECK(cameHome);             // le soir venu au plus tard, elle rentre (c'est le terrain où l'on joue)
        CHECK(!kofiTouched);         // celui qui est avec le joueur n'est pas géré ici
        CHECK(balance(save, "awa") <= 200000);  // elle a pu dépenser, jamais plus que ce qu'elle a
        CHECK(balance(save, "awa") >= 0);
    }
    // --- Sans argent : aucune activité payante, pas de Tukki (elle marche).
    {
        nlohmann::json save = fresh(0);
        ctx.minute = 12 * 60;
        tickWorld(save, tuning, ctx);
        for (long long m = ctx.minute + 10; m <= 12 * 60 + 10 * 60; m += 10) {
            ctx.minute = m;
            tickWorld(save, tuning, ctx);
            const std::string act = activityOf(save["sims"][0]);
            CHECK(act != "eat_out" && act != "drinks" && act != "clubbing" && act != "pool");
        }
        CHECK(balance(save, "awa") == 0);
    }
    // --- Sous la pluie, même si elle adore la plage : pas d'activité en plein air.
    {
        nlohmann::json save = fresh(200000);
        save["sims"][0]["place"] = "plage";
        ctx.tastes["awa"] = {{"swim", 40.0f}, {"hiking", 40.0f}};
        ctx.raining = true;
        ctx.minute = 9 * 60;
        tickWorld(save, tuning, ctx);
        for (long long m = ctx.minute + 10; m <= 9 * 60 + 8 * 60; m += 10) {
            ctx.minute = m;
            tickWorld(save, tuning, ctx);
            const std::string act = activityOf(save["sims"][0]);
            CHECK(act != "beach" && act != "park");
        }
        ctx.raining = false;
        ctx.tastes.clear();
    }
    // --- Population : 250 habitants, déterministes ; ceux qui ont un emploi sont au travail un lundi à 10 h.
    {
        nlohmann::json save = fresh(1000);
        const auto make = [](uint32_t seed, const std::string& sex, const std::string& age) {
            return nlohmann::json{{"first_name", "H" + std::to_string(seed % 1000)}, {"sex", sex}, {"age", age}};
        };
        CHECK(ensurePopulation(save, tuning, make) == tuning.population);
        CHECK(ensurePopulation(save, tuning, make) == 0);  // déjà là
        nlohmann::json again = fresh(1000);
        ensurePopulation(again, tuning, make);
        CHECK(save["world"]["people"][7] == again["world"]["people"][7]);
        // Économie des habitants : un métier du tuning pour ceux qui travaillent, une épargne ; les plus riches très au-dessus.
        long long richest = 0, workersBefore = 0;
        for (const auto& p : save["world"]["people"]) {
            CHECK(p.contains("money") && p.contains("profession"));
            if (p.value("job", false)) {
                CHECK(tuning.job(p.value("profession", std::string())) != nullptr);
                workersBefore += p.value("money", 0LL);
            }
            richest = std::max(richest, p.value("money", 0LL));
        }
        CHECK(richest > 10'000'000);
        // Fortune nette (façon classement des grandes fortunes) : patrimoine moins dettes ; des propriétaires, des voitures.
        int owners = 0, cars = 0;
        for (const auto& p : save["world"]["people"]) {
            const auto assets = p.value("assets", nlohmann::json::object());
            owners += assets.contains("home") ? 1 : 0;
            cars += assets.contains("car") ? 1 : 0;
            CHECK(residentWorth(p) == p.value("money", 0LL) + assets.value("home", 0LL) + assets.value("car", 0LL) +
                                           assets.value("business", 0LL) + assets.value("stocks", 0LL) - assets.value("debt", 0LL));
            CHECK(assets.value("debt", 0LL) <= assets.value("home", 0LL));
        }
        CHECK(owners > 40);
        CHECK(cars > 40);
        nlohmann::json noAssets = again["world"]["people"][7];
        noAssets.erase("assets");
        endowResident(noAssets, tuning);   // partie plus ancienne : patrimoine ajouté, épargne gardée
        CHECK(noAssets == again["world"]["people"][7]);
        // Partie plus ancienne (habitants sans fortune) : métier et fortune donnés au premier pas, les mêmes qu'à la création.
        nlohmann::json old = again;
        for (auto& p : old["world"]["people"]) p.erase("money"), p.erase("profession");
        WorldContext oldCtx = ctx;
        oldCtx.minute = 1000;
        tickWorld(old, tuning, oldCtx);
        CHECK(old["world"]["people"][7].value("money", -1LL) == again["world"]["people"][7].value("money", -2LL));
        ctx.minute = 6 * 60;  // lundi (jour 1), 6 h
        tickWorld(save, tuning, ctx);
        for (long long m = ctx.minute + 10; m <= 10 * 60; m += 10) {
            ctx.minute = m;
            tickWorld(save, tuning, ctx);
        }
        int employed = 0, atWork = 0, somewhere = 0;
        for (const auto& p : save["world"]["people"]) {
            if (p.value("job", false)) {
                ++employed;
                atWork += activityOf(p) == "work" ? 1 : 0;
            } else if (p.value("place", std::string()) != "home") {
                ++somewhere;
            }
        }
        CHECK(employed > 50);
        long long workersAfter = 0;
        for (const auto& p : save["world"]["people"]) {
            if (p.value("job", false)) workersAfter += p.value("money", 0LL);
        }
        CHECK(workersAfter > workersBefore);   // la journée de travail est payée
        CHECK(atWork >= employed * 9 / 10);    // (quelques-uns encore en chemin)
        CHECK(somewhere > 0);                   // les autres sortent : marché, parc...
        const auto atPark = peopleAt(save, "parc");
        for (const auto* p : atPark) CHECK(p->value("place", std::string()) == "parc");
        // Une journée de la ville : le marché et les restaurants reçoivent du monde à leurs heures.
        int maxMarket = 0, maxRestaurants = 0;
        for (long long m = ctx.minute + 10; m <= 21 * 60; m += 10) {
            ctx.minute = m;
            tickWorld(save, tuning, ctx);
            maxMarket = std::max(maxMarket, static_cast<int>(peopleAt(save, "parc").size() + peopleAt(save, "gym").size()));
            maxRestaurants = std::max(maxRestaurants, static_cast<int>(peopleAt(save, "resto-plage").size()));
        }
        std::printf("Ville : jusqu'à %d personnes aux courses, %d au restaurant\n", maxMarket, maxRestaurants);
        CHECK(maxMarket >= 3);
        CHECK(maxRestaurants >= 1);
        // Longue absence (dix jours d'un coup) : rattrapage borné, la ville est à l'heure.
        ctx.minute += 10 * 24 * 60;
        tickWorld(save, tuning, ctx);
        CHECK(save["world"]["minute"].get<long long>() > ctx.minute - tuning.tick);
    }
    // --- École des enfants des habitants : en classe un jour d'école, jamais pendant les vacances (school.xml Holidays).
    {
        const SchoolTuning school = SchoolTuning::load(root);
        WorldContext sctx = ctx;
        sctx.school = &school;
        const auto family = [] {
            nlohmann::json save;
            save["world"]["people"] = nlohmann::json::array(
                {{{"uid", "hab-mere"}, {"first_name", "Léa"}, {"age", "adult"}, {"place", "home"}, {"money", 500000},
                  {"profession", "teacher"}, {"job", true}, {"children", {"hab-fils"}}},
                 {{"uid", "hab-fils"}, {"first_name", "Tom"}, {"age", "child"}, {"place", "home"}, {"money", 0},
                  {"profession", "child"}, {"parents", {"hab-mere"}}}});
            return save;
        };
        const auto kidAt = [](const nlohmann::json& save) {
            for (const auto& p : save["world"]["people"]) {
                if (p.value("uid", std::string()) == "hab-fils") return p.value("place", std::string());
            }
            return std::string();
        };
        // Un jour de classe (lundi à vendredi) hors vacances, puis un jour de vacances.
        long long classDay = -1, holidayDay = -1;
        for (long long d = 0; d < 400 && (classDay < 0 || holidayDay < 0); ++d) {
            const bool weekday = d % 7 < 5;
            if (!weekday) continue;
            if (school.holiday(d + 1)) {
                if (holidayDay < 0) holidayDay = d;
            } else if (classDay < 0) {
                classDay = d;
            }
        }
        CHECK(classDay >= 0 && holidayDay >= 0);
        for (const auto [day, expectSchool] : {std::pair{classDay, true}, std::pair{holidayDay, false}}) {
            nlohmann::json save = family();
            sctx.minute = day * 1440 + 6 * 60;
            tickWorld(save, tuning, sctx);
            bool atSchool = false;
            for (long long m = sctx.minute + 10; m <= day * 1440 + 12 * 60; m += 10) {
                sctx.minute = m;
                tickWorld(save, tuning, sctx);
                atSchool = atSchool || kidAt(save) == "school";
            }
            CHECK(atSchool == expectSchool);
        }
    }
    // --- Réputation : bornée.
    {
        nlohmann::json save;
        addReputation(save, "awa", 70.0f);
        addReputation(save, "awa", 70.0f);
        CHECK(reputation(save, "awa") == 100.0f);
        addReputation(save, "awa", -250.0f);
        CHECK(reputation(save, "awa") == -100.0f);
        CHECK(reputation(save, "kofi") == 0.0f);
    }
    if (failures == 0) std::printf("Vie de la ville : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
