// Tests de l'économie des habitants et du personnel (sim/CityEconomy) : salaire du personnel, vie courante,
// déterminisme, crédit immobilier (mensualités, retard, saisie), achats (logement, voiture), placements en vraies
// actions, reprise des anciens placements, reventes quand l'argent manque, faillite.
#include "sim/CityEconomy.hpp"
#include "sim/StockMarket.hpp"
#include "sim/WorldLife.hpp"

#include <cstdio>

using namespace afl::game::sim;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

bool has(const std::vector<CityEconomyEvent>& events, const char* kind, const char* uid) {
    for (const auto& e : events) {
        if (e.kind == kind && e.uid == uid) return true;
    }
    return false;
}

constexpr int kDays = 7;

// Une ville d'une personne : save["world"]["people"] = [person], aucun personnel.
nlohmann::json cityOf(const nlohmann::json& person) {
    return {{"world", {{"people", nlohmann::json::array({person})}}}, {"townies", nlohmann::json::array()}};
}

// Fait vivre la ville du jour 1 au jour last (le premier appel part du jour donné, sans rattrapage).
std::vector<CityEconomyEvent> run(nlohmann::json& save, const WorldLifeTuning& w, const CityEconomyTuning& t, const StockTuning& s,
                                  long long last) {
    std::vector<CityEconomyEvent> all;
    for (long long day = 1; day <= last; ++day) {
        auto events = cityEconomy(save, w, t, s, day, kDays);
        all.insert(all.end(), events.begin(), events.end());
    }
    return all;
}

} // namespace

int main() {
    const auto root = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning";
    const WorldLifeTuning world = WorldLifeTuning::load(root / "world_life.xml");
    const CityEconomyTuning tuning = CityEconomyTuning::load(root / "world_life.xml");
    const StockTuning stocks = StockTuning::load(root / "stocks.xml");
    CHECK(!tuning.staff.empty());

    // Personnel : épargne et patrimoine de départ, salaire du poste versé chaque jour, moins la vie courante.
    {
        nlohmann::json save = {{"townies", nlohmann::json::array({{{"uid", "pnj-mairie/maire-1"}, {"slot", "mairie/maire"}, {"role", "mayor"},
                                                                   {"age", "adult"}, {"first_name", "Léa"}, {"alive", true}}})}};
        cityEconomy(save, world, tuning, stocks, 1, kDays);
        const auto& mayor = save["townies"][0];
        CHECK(mayor.contains("money") && mayor.contains("assets"));
        CHECK(monthlyIncome(mayor, world, tuning) == tuning.staff.at("mayor"));
        const long long before = mayor.value("money", 0LL);
        cityEconomy(save, world, tuning, stocks, 2, kDays);
        const long long income = tuning.staff.at("mayor");
        const double share = save["townies"][0]["assets"].value("home", 0LL) > 0 ? tuning.livingOwner : tuning.living;
        const long long expected = before + income / kDays - static_cast<long long>(share * static_cast<double>(income) / kDays + 0.5);
        const long long after = save["townies"][0].value("money", 0LL);
        CHECK(after >= expected - 2 && after <= expected + 2);
        // Une seule fois par jour, même si le jour est rejoué.
        cityEconomy(save, world, tuning, stocks, 2, kDays);
        CHECK(save["townies"][0].value("money", 0LL) == after);
    }

    // Vie courante d'un habitant locataire : elle baisse son argent (son salaire vient de ses journées, sim/WorldLife) ;
    // sans argent, il réduit son train de vie (jamais en dessous de zéro). Même ville, même résultat.
    {
        const nlohmann::json renter = {{"uid", "hab-1"}, {"age", "adult"}, {"profession", "teacher"}, {"money", 1000000},
                                       {"assets", nlohmann::json::object()}};
        nlohmann::json a = cityOf(renter), b = cityOf(renter);
        run(a, world, tuning, stocks, 20);
        run(b, world, tuning, stocks, 20);
        CHECK(a == b);
        CHECK(a["world"]["people"][0].value("money", 0LL) < 1000000);
        nlohmann::json broke = cityOf({{"uid", "hab-2"}, {"age", "adult"}, {"profession", "teacher"}, {"money", 100}});
        run(broke, world, tuning, stocks, 10);
        CHECK(broke["world"]["people"][0].value("money", -1LL) >= 0);
    }

    // Crédit immobilier : la mensualité est payée le 1er du mois et le reste dû baisse.
    {
        nlohmann::json save = cityOf({{"uid", "hab-3"}, {"age", "adult"}, {"profession", "engineer"}, {"money", 50000000},
                                      {"assets", {{"home", 40000000}, {"debt", 20000000}, {"mortgage", 300000}}}});
        run(save, world, tuning, stocks, kDays + 1);
        const auto& a = save["world"]["people"][0]["assets"];
        CHECK(a.value("debt", 0LL) < 20000000 && a.value("debt", 0LL) > 0);
        CHECK(a.value("home", 0LL) > 40000000);  // le logement a pris de la valeur
    }
    // Sans argent : retards, puis vente forcée ; le reste du prix lui revient.
    {
        nlohmann::json save = cityOf({{"uid", "hab-4"}, {"age", "adult"}, {"profession", "cook"}, {"money", 0},
                                      {"assets", {{"home", 30000000}, {"debt", 20000000}, {"mortgage", 900000}}}});
        const auto events = run(save, world, tuning, stocks, tuning.foreclose * kDays + 1);
        const auto& p = save["world"]["people"][0];
        CHECK(has(events, "foreclosed", "hab-4"));
        CHECK(!p["assets"].contains("home") && !p["assets"].contains("debt"));
        CHECK(p.value("money", 0LL) > 0);
    }

    // Achats : un locataire aisé finit par acheter logement et voiture (apport + crédit) ; l'argent qui dort va en Bourse.
    {
        CityEconomyTuning eager = tuning;
        eager.buyHome = 1.0f;
        eager.buyCar = 1.0f;
        nlohmann::json save = cityOf({{"uid", "hab-5"}, {"age", "adult"}, {"profession", "doctor"}, {"money", 2000000000},
                                      {"assets", nlohmann::json::object()}});
        const auto events = run(save, world, eager, stocks, kDays + 1);
        const auto& p = save["world"]["people"][0];
        CHECK(has(events, "bought_home", "hab-5") && has(events, "bought_car", "hab-5"));
        CHECK(p["assets"].value("debt", 0LL) > 0 && p["assets"].value("mortgage", 0LL) > 0);
        CHECK(!p["portfolio"].empty() && p["assets"].value("stocks", 0LL) > 0);
    }

    // Anciennes parties : une valeur de placements devient de vraies actions, à peu près au même montant.
    {
        nlohmann::json save = cityOf({{"uid", "hab-6"}, {"age", "adult"}, {"profession", "banker"}, {"money", 10000000},
                                      {"assets", {{"stocks", 4000000}}}});
        cityEconomy(save, world, tuning, stocks, 1, kDays);
        const auto& p = save["world"]["people"][0];
        CHECK(!p["portfolio"].empty());
        const long long value = p["assets"].value("stocks", 0LL);
        CHECK(value > 3900000 && value < 4100000);
    }

    // Plus assez pour vivre : il revend ses actions, puis sa voiture.
    {
        nlohmann::json save = cityOf({{"uid", "hab-7"}, {"age", "adult"}, {"profession", "driver"}, {"money", 0},
                                      {"assets", {{"stocks", 20000}, {"car", 3000000}}}});
        const auto events = run(save, world, tuning, stocks, kDays + 1);
        const auto& p = save["world"]["people"][0];
        CHECK(p["portfolio"].empty() && !p["assets"].contains("stocks"));
        CHECK(has(events, "sold_car", "hab-7") && !p["assets"].contains("car"));
        CHECK(p.value("money", 0LL) > 0);
    }

    // Faillite : un mois de lourdes pertes (résultat -80 %), l'entreprise disparaît du patrimoine.
    {
        CityEconomyTuning risky = tuning;
        risky.businessDrift = -0.8f;
        risky.businessVolatility = 0.0f;
        nlohmann::json save = cityOf({{"uid", "hab-8"}, {"age", "adult"}, {"profession", "entrepreneur"}, {"money", 1000000},
                                      {"assets", {{"business", 50000000}}}});
        const auto events = run(save, world, risky, stocks, kDays + 1);
        CHECK(has(events, "bankrupt", "hab-8"));
        CHECK(!save["world"]["people"][0]["assets"].contains("business"));
    }
    // Résultats : un bon mois, la moitié du bénéfice va au propriétaire, le reste grossit l'entreprise.
    {
        CityEconomyTuning steady = tuning;
        steady.businessDrift = 0.1f;
        steady.businessVolatility = 0.0f;
        nlohmann::json save = cityOf({{"uid", "hab-9"}, {"age", "adult"}, {"profession", "entrepreneur"}, {"money", 0},
                                      {"assets", {{"business", 10000000}, {"home", 1}}}});
        run(save, world, steady, stocks, kDays + 1);
        const auto& a = save["world"]["people"][0]["assets"];
        CHECK(a.value("business_result", 0LL) == 1000000 && a.value("business", 0LL) == 10500000);
    }

    // Équilibre sur un an de jeu (12 mois de 7 jours) avec la vraie population : salaires des journées de travail
    // (sim/WorldLife, un mois de salaire par mois), vie courante, achats, crédits. Ni ruine générale, ni fortunes
    // qui s'envolent.
    {
        nlohmann::json save = {{"townies", nlohmann::json::array()}};
        ensurePopulation(save, world, nullptr);
        auto& people = save["world"]["people"];
        const auto census = [&] {
            struct { long long worth = 0; int owners = 0, broke = 0; } c;
            for (const auto& p : people) {
                c.worth += residentWorth(p);
                c.owners += p["assets"].value("home", 0LL) > 0 ? 1 : 0;
                c.broke += p.value("money", 0LL) == 0 && p.value("age", std::string()) != "teen" ? 1 : 0;
            }
            return c;
        };
        const auto start = census();
        int bought = 0, foreclosed = 0, bankrupt = 0;
        for (long long day = 1; day <= 12 * kDays; ++day) {
            for (auto& p : people) {   // salaire du jour (un mois par mois de jeu), pension et argent de poche
                if (const WorldJob* j = world.job(p.value("profession", std::string()))) p["money"] = p.value("money", 0LL) + j->monthly / kDays;
                if (p.value("profession", std::string()) == "retired") p["money"] = p.value("money", 0LL) + world.pension / kDays;
            }
            for (const auto& e : cityEconomy(save, world, tuning, stocks, day, kDays)) {
                bought += e.kind == "bought_home";
                foreclosed += e.kind == "foreclosed";
                bankrupt += e.kind == "bankrupt";
            }
        }
        const auto end = census();
        const double growth = static_cast<double>(end.worth) / static_cast<double>(std::max(1LL, start.worth));
        std::printf("Un an : fortune totale x%.2f, propriétaires %d -> %d (achats %d, saisies %d), faillites %d, sans argent %d -> %d\n",
                    growth, start.owners, end.owners, bought, foreclosed, bankrupt, start.broke, end.broke);
        CHECK(growth > 0.8 && growth < 2.5);
        CHECK(end.owners >= start.owners);
        CHECK(foreclosed <= static_cast<int>(people.size()) / 10);
        CHECK(end.broke <= static_cast<int>(people.size()) / 4);
    }

    // Propriétaires : une entreprise cotée (actions connues) appartient au plus fortuné des habitants adultes qui n'en
    // possèdent pas encore ; il reçoit sa part d'actions. (Les commerces et le groupe RedBird ont été retirés de la ville.)
    {
        const Company* redbird = stocks.find("gym");
        CHECK(redbird && redbird->lots.size() == 1 && !stocks.find("musee") && !stocks.find("piscine") && !stocks.find("redbird"));
        nlohmann::json save = {{"world", {{"people", nlohmann::json::array({
                                   {{"uid", "h-1"}, {"age", "adult"}, {"first_name", "Paul"}, {"money", 900000}, {"assets", nlohmann::json::object()}},
                                   {{"uid", "h-2"}, {"age", "adult"}, {"first_name", "Inès"}, {"money", 5000000}, {"assets", nlohmann::json::object()}},
                                   {{"uid", "h-3"}, {"age", "child"}, {"first_name", "Tom"}, {"money", 9000000}, {"assets", nlohmann::json::object()}}})}}},
                               {"stocks", {{"shares", {{"gym", 1000.0}}}, {"price", {{"gym", 24000.0}}}}}};
        cityEconomy(save, world, tuning, stocks, 1, kDays);
        CHECK(companyOwner(save, "gym") == "h-2");   // le plus riche des adultes (l'enfant ne possède rien)
        CHECK(std::abs(save["world"]["people"][1]["portfolio"].value("gym", 0.0) - 1000.0 * redbird->ownerShare) < 1e-6);
        cityEconomy(save, world, tuning, stocks, 2, kDays);
        CHECK(std::abs(save["world"]["people"][1]["portfolio"].value("gym", 0.0) - 1000.0 * redbird->ownerShare) < 1e-6);  // une fois
        CHECK(companyOwner(save, "cab").empty());        // pas encore d'actions : pas de propriétaire
    }

    if (failures == 0) std::printf("Économie des habitants : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
