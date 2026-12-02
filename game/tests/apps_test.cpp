// Tests des applis du téléphone (suite) : Bourse (cours déterministes, achat par montant, vente, dividendes),
// foyer (personnel et paie du samedi, voitures et revente, livraison), entreprise (création, journée, faillite),
// formations (quiz, leçons, certificat, limite du jour), fortunes (niveaux, classement).
#include "sim/Blink.hpp"
#include "sim/EGov.hpp"
#include "sim/Household.hpp"
#include "sim/LifeApps.hpp"
#include "sim/Ledger.hpp"
#include "sim/News.hpp"
#include "sim/CityCouples.hpp"
#include "sim/StockMarket.hpp"
#include "sim/Ventures.hpp"

#include <cstdio>
#include <filesystem>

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
const std::filesystem::path kTuning = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning";

nlohmann::json family(long long money) {
    nlohmann::json save = {{"money", money}, {"day", 1}, {"sims", nlohmann::json::array({{{"first_name", "Awa"}, {"age", "adult"}, {"uid", "sim-1"}}})}};
    ensureAccounts(save);
    return save;
}
} // namespace

int main() {
    // ---------------------------------------------------------------- Bourse
    {
        const StockTuning t = StockTuning::load(kTuning / "stocks.xml");
        // Les entreprises cotées sont celles du jeu, chacune reliée à ses ventes (lieux ou genres de dépenses).
        CHECK(t.companies.size() >= 7 && t.find("resto-plage") && t.find("cab") && t.find("dlivr"));
        CHECK(t.companyOf("gym", "x") == "gym" && t.companyOf("maison", "construction").empty());   // commerces retirés de la ville
        CHECK(t.companyOf("resto-plage", "loisirs") == "resto-plage" && t.companyOf("maison", "taxi") == "cab");
        CHECK(t.companyOf("maison", "livraison") == "dlivr" && t.companyOf("maison", "loyer").empty());
        CHECK(t.bonds.size() >= 4 && t.bond("ville-6"));
        auto a = family(1000000);
        const int dpm = 7;
        updatePrices(a, t, 0, dpm);   // introduction : jour 1
        const double intro = price(a, t, "resto-plage");
        // Valeur de départ (docs/fortunes-depart.md) : ses actions existent dès l'introduction.
        CHECK(std::abs(intro - t.find("resto-plage")->price) < 1e-6 && calibrated(a, "resto-plage"));
        CHECK(std::abs(marketCap(a, t, "resto-plage") - t.find("resto-plage")->value) <= 1);
        // Deux jours de ventes réelles (dépenses notées) : calibrage, nombre d'actions.
        for (int d = 0; d < 2; ++d) {
            noteSpending(a, "resto-plage", "restaurant", 100000);
            updatePrices(a, t, d * 24 + 12, dpm);
            updatePrices(a, t, d * 24 + 23, dpm);
        }
        CHECK(calibrated(a, "resto-plage") && salesOver(a, "resto-plage", 2, 2) == 200000);
        CHECK(companyCash(a, "resto-plage") == t.find("resto-plage")->value / 50 + 36000);   // trésorerie de départ + 18 % de marge
        // Les ventes triplent : le cours monte ; elles s'arrêtent : il redescend.
        for (int d = 2; d < 6; ++d) {
            noteSpending(a, "resto-plage", "restaurant", 300000);
            updatePrices(a, t, d * 24 + 23, dpm);
        }
        const double high = price(a, t, "resto-plage");
        CHECK(high > intro * 1.8);
        for (int d = 6; d < 12; ++d) updatePrices(a, t, d * 24 + 23, dpm);
        CHECK(price(a, t, "resto-plage") < high * 0.5);
        // Achat de 10 000 : 100 de frais, des fractions d'action ; vente de la moitié.
        const double p = price(a, t, "cab");
        CHECK(buy(a, t, "sim-1", "cab", 10000, "b1") == TradeResult::Done);
        CHECK(balance(a, "sim-1") == 990000);
        CHECK(std::abs(holdings(a, "sim-1")[0].shares - 9900.0 / p) < 1e-9);
        CHECK(buy(a, t, "sim-1", "cab", 5000000, "b2") == TradeResult::InsufficientFunds);
        CHECK(sell(a, t, "sim-1", "cab", 0.5, "s1") == TradeResult::Done && portfolioCost(a, "sim-1") == 5000);
        // Dividendes : sur le bénéfice réel, au mois 3 seulement, une fois ; rien pour une entreprise sans ventes.
        CHECK(buy(a, t, "sim-1", "resto-plage", 20000, "b3") == TradeResult::Done);
        CHECK(payDividends(a, t, 2, 12, dpm) == 0);
        const long long d = payDividends(a, t, 3, 12, dpm);
        CHECK(d > 0 && payDividends(a, t, 3, 12, dpm) == 0);
        CHECK(quarterDividend(a, t, "cab", 12, dpm) == 0.0);
        // Obligations : achat au nominal (l'entreprise reçoit l'argent), coupon chaque mois, remboursement à l'échéance.
        const long long before = balance(a, "sim-1");
        CHECK(buyBond(a, t, "sim-1", "ville-6", 1, 1, "o1") == TradeResult::Done && balance(a, "sim-1") == before - 100000);
        CHECK(payBonds(a, t, 1).empty());                       // le mois de l'achat : rien
        const auto e2 = payBonds(a, t, 2);
        CHECK(e2.size() == 1 && e2[0].kind == "coupon" && e2[0].amount == 333);
        for (long long m = 3; m <= 7; ++m) payBonds(a, t, m);
        CHECK(bondHoldings(a, "sim-1").empty());               // remboursée au mois 7
        CHECK(balance(a, "sim-1") == before + 6 * 333);
        // Une entreprise sans trésorerie ne paie pas son coupon : défaut.
        auto c = family(1000000);
        updatePrices(c, t, 0, dpm);
        CHECK(buyBond(c, t, "sim-1", "cab-12", 1, 1, "o2") == TradeResult::Done && companyCash(c, "cab") == t.find("cab")->value / 50 + 100000);
        c["stocks"]["cash"]["cab"] = 0;
        const auto e = payBonds(c, t, 2);
        CHECK(e.size() == 1 && e[0].kind == "default" && bondHoldings(c, "sim-1")[0].defaulted);
        CHECK(sellBond(c, t, "sim-1", 0, "v1") == TradeResult::Done && bondHoldings(c, "sim-1").empty());
        // Anciennes actions d'entreprises inventées : revendues au dernier cours.
        auto old = family(0);
        old["stocks"] = {{"price", {{"soleil", 2000.0}}}};
        old["portfolio"]["sim-1"]["soleil"] = {{"shares", 3.0}, {"cost", 5000}};
        updatePrices(old, t, 0, dpm);
        CHECK(holdings(old, "sim-1").empty() && balance(old, "sim-1") == 6000);
    }
    // ---------------------------------------------------------------- Foyer
    {
        const HouseholdTuning t = HouseholdTuning::load(kTuning / "household.xml");
        CHECK(t.staff.size() == 5 && t.cars.size() >= 6 && t.menu.size() >= 10);
        auto s = family(200000);
        CHECK(hireStaff(s, t, "menage", "Aïcha", "sim-1", false, 1) == StaffResult::NoHome);
        CHECK(hireStaff(s, t, "menage", "Aïcha", "sim-1", true, 1) == StaffResult::Hired);
        CHECK(balance(s, "sim-1") == 185000 && hasStaff(s, "clean", t));
        CHECK(hireStaff(s, t, "menage", "Aïcha", "sim-1", true, 1) == StaffResult::AlreadyHired);
        CHECK(payStaffWeek(s, t, 0, "sim-1").empty() && balance(s, "sim-1") == 185000);   // semaine déjà payée
        CHECK(payStaffWeek(s, t, 1, "sim-1").empty() && balance(s, "sim-1") == 170000);
        s["accounts"]["sim-1"] = 0;
        CHECK(payStaffWeek(s, t, 2, "sim-1").size() == 1 && !hasStaff(s, "clean", t));   // impayée : elle s'en va
        // Voiture : achat, assurance du mois suivant, revente avec décote.
        auto c = family(10000000);
        CHECK(buyCar(c, t, "corail", "#8C1A1F", "sim-1", 1, "car1") == CarResult::Done);
        CHECK(balance(c, "sim-1") == 7300000);
        CHECK(payInsurance(c, t, 1, "sim-1") == 0 && payInsurance(c, t, 2, "sim-1") == 9000);
        CHECK(carValue(t, c["cars"][0], 1) == 2160000);
        CHECK(carValue(t, c["cars"][0], 13) < 2160000);
        CHECK(fuelCost(t, c["cars"][0], 10.0) == 100);   // au moins 1 ₳
        // Où est la voiture : devant le logement tant qu'elle n'a pas bougé ; garée au parc, elle n'est plus à la
        // maison ; en route, nulle part ; garée au travail de quelqu'un, elle repart avec lui.
        c["home"] = {{"lot", "lavande"}};
        CHECK(carLocation(c, 0) == "lavande" && carParkedAt(c, "lavande") == 0);
        moveCar(c, 0, "parc");
        CHECK(carParkedAt(c, "lavande") == -1 && carParkedAt(c, "parc") == 0);
        moveCar(c, 0, "road");
        CHECK(carParkedAt(c, "parc") == -1 && carParkedAt(c, "lavande") == -1 && carWithDriver(c, "sim-1") == -1);
        moveCar(c, 0, "work:sim-1");
        CHECK(carWithDriver(c, "sim-1") == 0 && carWithDriver(c, "sim-2") == -1);
        CHECK(sellCar(c, t, 0, "sim-1", 1, "sell1") && c["cars"].empty());
        // Livraison : payée avec les frais, en route, livrée une seule fois.
        auto o = family(50000);
        CHECK(placeOrder(o, t, "mafe", "sim-1", 600, "o1") == OrderResult::Ordered);
        CHECK(balance(o, "sim-1") == 50000 - 1800 - t.deliveryFee);
        CHECK(orderStatus(o["orders"][0], 610) == "preparing" && orderStatus(o["orders"][0], 630) == "on_the_way");
        // Commandé à 7 h, restaurant fermé : la cuisine attend 10 h ; le plat va au restaurant, les frais à Dlivr.
        {
            auto q = o;
            CHECK(placeOrder(q, t, "mafe", "sim-1", 7 * 60, "o2") == OrderResult::Ordered);
            CHECK(orderStatus(q["orders"][1], 9 * 60) == "waiting_open" && q["orders"][1].value("arrives", 0LL) == 10 * 60 + t.item("mafe")->minutes);
            CHECK(hasTransaction(q, "o2") && hasTransaction(q, "o2-frais"));
        }
        CHECK(takeArrived(o, 630).empty());
        const auto arrived = takeArrived(o, 640);
        CHECK(arrived.size() == 1 && arrived[0]["dish"] == "mafe" && arrived[0]["portions"] == 2);
        CHECK(takeArrived(o, 700).empty());
    }
    // ---------------------------------------------------------------- Entreprise
    {
        const BusinessTuning t = BusinessTuning::load(kTuning / "business.xml");
        CHECK(t.sectors.size() >= 5);
        auto s = family(1000000);
        CHECK(foundCompany(s, t, "sim-1", "Chez Awa", "boutique", 1, "f1") == BizResult::Done);
        CHECK(balance(s, "sim-1") == 1000000 - 50000 - 300000);
        CHECK(s["companies"][0]["cash"] == 60000);
        std::mt19937 rng(3);
        workedToday(s, 0, 2);
        const auto r = businessDay(s, t, 2, false, false, rng);
        CHECK(r.size() == 1 && r[0].revenue > 0);
        CHECK(businessDay(s, t, 2, false, false, rng).empty());          // une seule fois par jour
        CHECK(s["companies"][0]["history"].size() == 1);
        CHECK(restock(s, t, 0) == BizResult::Limit || restock(s, t, 0) == BizResult::Done || restock(s, t, 0) == BizResult::InsufficientFunds);
        CHECK(hireEmployee(s, t, 0, 1) == BizResult::Done && hireEmployee(s, t, 0, -2) == BizResult::Limit);
        const long long cash = s["companies"][0]["cash"].get<long long>();
        if (cash > 10000) {
            CHECK(moveMoney(s, 0, 10000, "m1") == BizResult::Done);
            CHECK(s["companies"][0]["cash"] == cash - 10000);
        }
        CHECK(companyValue(s["companies"][0], t) > 0);
        // Faillite : caisse négative 5 jours de suite.
        s["companies"][0]["cash"] = -5000000;
        for (long long d = 3; d <= 8; ++d) businessDay(s, t, d, false, false, rng);
        CHECK(s["companies"][0].value("closed", false));
        CHECK(companyValue(s["companies"][0], t) == 0);
    }
    // ---------------------------------------------------------------- Formations
    {
        const CourseTuning t = CourseTuning::load(kTuning / "courses.xml");
        CHECK(t.courses.size() >= 7 && t.quiz == 7 && t.pass == 5);
        const Course* c = t.find("cuisine");
        std::mt19937 rng(4);
        CHECK(lessonQuiz(t, *c, rng).size() == 7);
        nlohmann::json m = {{"uid", "sim-1"}};
        CHECK(finishLesson(m, t, *c, 4, 1) == LessonResult::Failed);
        CHECK(finishLesson(m, t, *c, 6, 1) == LessonResult::Passed);
        CHECK(finishLesson(m, t, *c, 7, 1) == LessonResult::DailyLimit);   // deux leçons par jour
        CHECK(lessonsDone(m, "cuisine") == 1 && skill(m, "cooking") == 0);   // une demi-compétence par leçon
        for (long long d = 2; d <= 5; ++d) finishLesson(m, t, *c, 7, d);
        CHECK(certified(m, "cuisine") && skill(m, "cooking") == 2);          // 5 leçons : 2,5
        CHECK(finishLesson(m, t, *c, 7, 6) == LessonResult::AlreadyCertified);
    }
    // ---------------------------------------------------------------- Fortunes
    {
        CHECK(fortuneLevel(50000) == 1 && fortuneLevel(10000000) > fortuneLevel(1000000));
        const auto rows = rankFortunes({{"a", "A", "", "", 100, 0, true}, {"b", "B", "", "", 5000000, 0, false}, {"c", "C", "", "", 30000, 0, false}});
        CHECK(rows[0].uid == "b" && rows[2].uid == "a" && rows[0].level > 1);
    }
    // ---------------------------------------------------------------- Santé
    {
        const HealthTuning t = HealthTuning::load(kTuning / "health.xml");
        auto s = family(100000);
        logActivity(s, "sim-1", "treadmill", 1);
        logActivity(s, "sim-1", "swim", 3);
        logActivity(s, "sim-1", "cook", 3);
        logActivity(s, "sim-1", "push_ups", 9);              // semaine suivante
        CHECK(sportMinutes(s, t, "sim-1", 0) == 60 && sportMinutes(s, t, "sim-1", 1) == 20);
        CHECK(recordIncident(s, "sim-1", "fainted", 2) && !recordIncident(s, "sim-1", "fainted", 2));
        CHECK(openIncidents(s, "sim-1").size() == 1);
        CHECK(consultFee(s, t, "sim-1") == t.consult);
        CHECK(setInsurance(s, t, "sim-1", true, 1, "i1") == HealthResult::Done && balance(s, "sim-1") == 95000);
        CHECK(consultFee(s, t, "sim-1") == t.consultInsured);
        CHECK(consult(s, t, "sim-1", 2, "c1") == HealthResult::Done && openIncidents(s, "sim-1").empty());
        CHECK(consult(s, t, "sim-1", 2, "c2") == HealthResult::Already);
        CHECK(payHealthInsurance(s, t, 1).empty() && balance(s, "sim-1") == 93000);   // mois déjà payé
        s["accounts"]["sim-1"] = 0;
        CHECK(payHealthInsurance(s, t, 2).size() == 1 && !insured(s, "sim-1"));
        CHECK(healthAdvice({{"energy", 10.0f}, {"hunger", 80.0f}}, 0)[0] == "sleep");
        CHECK(healthAdvice({{"energy", 90.0f}}, 0)[0] == "great" && healthAdvice({{"energy", 90.0f}}, 1)[0] == "doctor");
        CHECK(healthScore({{"a", 80.0f}, {"b", 60.0f}}, 1) == 55);
    }
    // ---------------------------------------------------------------- Rencontres
    {
        const DatingTuning t = DatingTuning::load(kTuning / "dating.xml");
        CHECK(t.places.size() >= 5 && t.place("plage") != nullptr);
        nlohmann::json a = {{"uid", "sim-1"}, {"traits", {"cheerful", "creative"}}, {"aspiration", "chef"}};
        nlohmann::json b = {{"uid", "t-1"}, {"traits", {"cheerful"}}, {"aspiration", "chef"}};
        CHECK(compatibility(a, b) == compatibility(a, b) && compatibility(a, b) > 40);
        auto s = family(200000);
        CHECK(!proposeDate(s, "sim-1", "t-1", "plage", 2, 18, 0.0f, 0.0f, 50, 0.99f));   // refusé
        CHECK(proposeDate(s, "sim-1", "t-1", "plage", 2, 18, 20.0f, 0.0f, 60, 0.1f));
        CHECK(romanceStage(s, "sim-1") == "first_date" && romancePartner(s, "sim-1") == "t-1");   // d'abord un premier rendez-vous
        CHECK(takenBySomeoneElse(s, "sim-2", "t-1") && !takenBySomeoneElse(s, "sim-1", "t-1"));
        CHECK(dateHere(s, "sim-1", "parc", 2, 19).is_null());
        CHECK(dateHere(s, "sim-1", "plage", 2, 17).is_null());               // trop tôt
        CHECK(!dateHere(s, "sim-1", "plage", 2, 19).is_null());
        CHECK(dateHere(s, "sim-1", "plage", 2, 20).is_null());                // une seule fois
        CHECK(updateStage(s, t, "sim-1", 40.0f, 2).empty());   // premier rendez-vous : pas encore « on se fréquente »
        s["romance"]["sim-1"]["stage"] = "dating";             // il a plu (LotScreen : firstDateWorks)
        CHECK(updateStage(s, t, "sim-1", 20.0f, 2).empty() && updateStage(s, t, "sim-1", 40.0f, 3) == "couple");
        // Demande en mariage : une réponse raisonnée (romance, compatibilité), jamais un tirage au sort.
        CHECK(proposeMarriage(s, t, "sim-1", 50.0f, 80, nullptr) == ProposalAnswer::NotYet);
        CHECK(proposeMarriage(s, t, "sim-1", 80.0f, 20, nullptr) == ProposalAnswer::LowCompat);
        const nlohmann::json married = {{"uid", "t-1"}, {"couple", {{"status", "married"}, {"partner", "hab-9"}, {"unfaithful", true}}}};
        CHECK(proposeMarriage(s, t, "sim-1", 90.0f, 80, &married) == ProposalAnswer::AlreadyMarried);
        CHECK(proposeMarriage(s, t, "sim-1", 80.0f, 60, nullptr) == ProposalAnswer::Yes && romanceStage(s, "sim-1") == "engaged");
        CHECK(wedding(s, t, "sim-1", false, 10, "w0") == WeddingResult::NotAtTownHall);
        CHECK(wedding(s, t, "sim-1", true, 10, "w1") == WeddingResult::Done && romanceStage(s, "sim-1") == "married");
        CHECK(anniversary(s, t, "sim-1", 20) == 0 && anniversary(s, t, "sim-1", 33) == 1 && anniversary(s, t, "sim-1", 34) == 0);
    }
    // ---------------------------------------------------------------- Crushy : j'aime, match, premier rendez-vous
    {
        const DatingTuning t = DatingTuning::load(kTuning / "dating.xml");
        CHECK(t.answerMin > 0 && t.answerMax >= t.answerMin);
        nlohmann::json s = nlohmann::json::object();
        CHECK(like(s, t, "sim-1", "t-1", 99, 0.0f, 100));                  // très compatible, pas difficile
        CHECK(!like(s, t, "sim-1", "t-1", 99, 0.0f, 101));                 // une seule fois
        CHECK(likeState(s, "sim-1", "t-1") == "pending" && matchedAt(s, "sim-1", "t-1") == -1);
        CHECK(dueAnswers(s, "sim-1", 100 + t.answerMin - 1).empty());     // la réponse n'est pas encore là
        const auto due = dueAnswers(s, "sim-1", 100 + t.answerMax);
        CHECK(due.size() == 1 && due[0] == "t-1" && likeState(s, "sim-1", "t-1") == "match");
        CHECK(matchedAt(s, "sim-1", "t-1") >= 100 + t.answerMin);
        CHECK(like(s, t, "sim-1", "t-2", 5, 1.0f, 100));                   // incompatible et très difficile : pas de match
        CHECK(dueAnswers(s, "sim-1", 100 + t.answerMax).empty() && likeState(s, "sim-1", "t-2") == "no");
        pass(s, "sim-1", "t-3", 100);
        CHECK(likeState(s, "sim-1", "t-3") == "passed" && !like(s, t, "sim-1", "t-3", 90, 0.0f, 102));
        endMatch(s, "sim-1", "t-1");
        CHECK(likeState(s, "sim-1", "t-1") == "ended");
        CHECK(firstDateWorks(90, 20.0f, 0.5f) && !firstDateWorks(10, 0.0f, 0.5f));
        const nlohmann::json open = {{"uid", "x"}, {"traits", {"outgoing", "passionate"}}};
        const nlohmann::json picky = {{"uid", "x"}, {"traits", {"serious", "ambitious"}}};
        CHECK(selectivity(t, open) < selectivity(t, picky));
    }
    // ---------------------------------------------------------------- Couples des habitants (Crushy)
    {
        const DatingTuning t = DatingTuning::load(kTuning / "dating.xml");
        nlohmann::json s = {{"world", {{"people", nlohmann::json::array()}}}};
        for (int i = 0; i < 200; ++i) {
            s["world"]["people"].push_back({{"uid", "hab-" + std::to_string(i)}, {"sex", i % 2 ? "F" : "M"},
                                            {"age", i % 7 == 0 ? "elder" : i % 5 == 0 ? "teen" : i % 3 ? "adult" : "young_adult"}});
        }
        assignCouples(s, t);
        int single = 0, married = 0, together = 0, cheaters = 0, onApp = 0;
        for (const auto& p : s["world"]["people"]) {
            if (p.value("age", std::string()) == "teen") {
                CHECK(!p.contains("couple") && !onCrushy(p));   // pas d'ados sur Crushy
                continue;
            }
            const std::string st = coupleStatus(p);
            single += st == "single";
            married += st == "married";
            together += st == "couple";
            cheaters += unfaithful(p);
            onApp += onCrushy(p);
            if (st != "single") {   // un vrai couple : réciproque, un homme et une femme
                const nlohmann::json* other = worldPerson(s, p["couple"].value("partner", std::string()));
                CHECK(other && (*other)["couple"].value("partner", std::string()) == p.value("uid", std::string()) &&
                      other->value("sex", std::string()) != p.value("sex", std::string()) && coupleStatus(*other) == st);
            }
            if (unfaithful(p)) CHECK(p.value("sex", std::string()) == "M" && st != "single" && onCrushy(p));
        }
        CHECK(single > 20 && married > 20 && together > 5 && cheaters > 0 && onApp == single + cheaters);
        const auto before = s;
        assignCouples(s, t);
        CHECK(s == before);   // une seule fois : les situations ne bougent plus
    }
    // ---------------------------------------------------------------- Immobilier
    {
        const RealtyTuning t = RealtyTuning::load(kTuning / "realty.xml");
        CHECK(t.offers.size() == 4 && t.years.size() == 3);
        CHECK(mortgagePayment(1200000, 12, 0.0) == 100000);
        CHECK(mortgagePayment(10000000, 120, 0.008) > 10000000 / 120);
        auto s = family(5000000);
        // L'offre : acceptée si elle atteint le prix plancher du vendeur de la semaine, sinon refusée ; une par jour.
        const int floor3 = sellerFloor("villa", 3);
        CHECK(floor3 >= 85 && floor3 <= 100);
        CHECK(makeOffer(s, t, "villa", floor3, 3, 0.0f) && !makeOffer(s, t, "villa", 100, 3, 0.0f));
        CHECK(acceptedOffer(s, "villa", 3) == floor3);
        if (floor3 > 85) CHECK(!makeOffer(s, t, "villa", floor3 - 5, 4, 0.0f) || sellerFloor("villa", 4) <= floor3 - 5);
        CHECK(makeOffer(s, t, "villa", 100, 5, 0.0f) && acceptedOffer(s, "villa", 5) == 100);
        CHECK(buyProperty(s, t, "villa", 20000000, "sim-1", 2, true, 10, "b1") == BuyResult::Done);
        CHECK(balance(s, "sim-1") == 1000000 && owns(s, "villa"));
        CHECK(buyProperty(s, t, "villa", 1, "sim-1", 2, false, 0, "b2") == BuyResult::Owned);
        CHECK(mortgageLeft(s, "sim-1") > 16000000);
        CHECK(setRented(s, "villa", true));
        // Pas d'habitant : pas de locataire, pas de loyer. Un habitant locataire paie de ses économies.
        CHECK(realtyMonth(s, 3, {{"villa", 250000}}).rents == 0);
        s["world"]["people"] = nlohmann::json::array({{{"uid", "hab-1"}, {"age", "adult"}, {"money", 600000}, {"assets", nlohmann::json::object()}}});
        const auto m3 = realtyMonth(s, 3, {{"villa", 250000}});
        CHECK(m3.rents == 250000 && m3.late.empty() && tenantOf(s, "villa") == "hab-1" && s["world"]["people"][0]["money"] == 350000);
        CHECK(realtyMonth(s, 3, {{"villa", 250000}}).rents == 0);            // une fois par mois
        CHECK(realtyMonth(s, 4, {{"villa", 250000}}).rents == 250000);
        const auto m5 = realtyMonth(s, 5, {{"villa", 250000}});               // il n'a plus de quoi payer : il s'en va
        CHECK(m5.rents == 0 && m5.leftTenants.size() == 1 && tenantOf(s, "villa").empty());
    }

    // ---------------------------------------------------------------- Store et Blink (néobanque)
    {
        const BlinkTuning t = BlinkTuning::load(kTuning / "blink.xml");
        CHECK(t.cryptos.size() == 3 && t.crypto("lilacoin"));
        auto a = family(1000000);
        const long long start = balance(a, "sim-1");
        CHECK(!installed(a, "blink"));
        install(a, "blink");
        install(a, "blink");
        CHECK(installed(a, "blink") && a["phone"]["installed"].size() == 1);
        CHECK(blinkDeposit(a, "sim-1", 1000) == BlinkResult::NoAccount);
        CHECK(openBlinkAccount(a, "sim-1", 1) == BlinkResult::Done && openBlinkAccount(a, "sim-1", 1) == BlinkResult::AlreadyOpen);
        // Monéo -> Blink gratuit : l'argent quitte vraiment le compte Monéo.
        CHECK(blinkDeposit(a, "sim-1", 500000) == BlinkResult::Done);
        CHECK(balance(a, "sim-1") == start - 500000 && blinkBalance(a, "sim-1") == 500000);
        CHECK(blinkDeposit(a, "sim-1", start) == BlinkResult::InsufficientFunds);
        // Intérêts : un jour de plus, le solde grandit (taux annuel sur une année de 12 x 7 jours).
        updateBlink(a, t, 0, 7);
        updateBlink(a, t, 24, 7);
        const long long expected = static_cast<long long>(std::llround(500000.0 * (1.0 + t.interest / 84.0)));
        CHECK(blinkBalance(a, "sim-1") == expected);
        // Crypto : achat (frais), cours qui bougent, vente de tout.
        CHECK(buyCrypto(a, t, "sim-1", "lilacoin", 100000) == BlinkResult::Done);
        CHECK(cryptoUnits(a, "sim-1", "lilacoin") > 0.0 && blinkBalance(a, "sim-1") == expected - 100000);
        const double before = cryptoPrice(a, t, "ecume");
        updateBlink(a, t, 24 * 5, 7);
        CHECK(cryptoPrice(a, t, "ecume") != before && cryptoCloses(a, "ecume").size() == 5);
        CHECK(sellCrypto(a, t, "sim-1", "lilacoin", 1.0) == BlinkResult::Done && cryptoUnits(a, "sim-1", "lilacoin") == 0.0);
        // Retour vers Monéo : frais de 0,5 %.
        const long long moneo = balance(a, "sim-1");
        CHECK(blinkWithdraw(a, t, "sim-1", 200000) == BlinkResult::Done);
        CHECK(balance(a, "sim-1") == moneo + 200000 - 1000);
        // Même heure rejouée : rien ne bouge (rechargement).
        const auto snapshot = a["blink"];
        updateBlink(a, t, 24 * 5, 7);
        CHECK(a["blink"] == snapshot);
    }

    // ---------------------------------------------------------------- eGov (démarches)
    {
        const EGovTuning t = EGovTuning::load(kTuning / "egov.xml");
        CHECK(t.procedure("carte_identite") && t.forDocument("id_card"));
        auto a = family(1000000);
        const Applicant awa{"sim-1", "adult", true, false};
        const long long start = balance(a, "sim-1");
        // Carte d'identité : il faut d'abord l'acte de naissance.
        CHECK(submitRequest(a, t, awa, "carte_identite", 600) == RequestResult::NeedsDocument);
        CHECK(submitRequest(a, t, awa, "acte_mariage", 600) == RequestResult::NotMarried);
        CHECK(submitRequest(a, t, awa, "acte_naissance", 600) == RequestResult::Submitted);
        CHECK(submitRequest(a, t, awa, "acte_naissance", 610) == RequestResult::AlreadyPending);
        CHECK(balance(a, "sim-1") == start - t.procedure("acte_naissance")->fee);   // frais payés au dépôt
        CHECK(a["egov"]["requests"][0]["no"] == "LSM-000001" && requestState(a["egov"]["requests"][0], 620) == "submitted");
        CHECK(requestState(a["egov"]["requests"][0], 700) == "processing");
        CHECK(processRequests(a, t, 700).empty());                                  // pas encore (6 h de délai)
        CHECK(processRequests(a, t, 600 + 6 * 60).size() == 1 && hasDocument(a, "sim-1", "birth_certificate", 1));
        CHECK(processRequests(a, t, 2000).empty());                                 // une seule fois
        // Puis la carte d'identité (48 h), valable 70 jours, inscrite pour Monéo (crédit).
        CHECK(submitRequest(a, t, awa, "carte_identite", 1000) == RequestResult::Submitted);
        processRequests(a, t, 1000 + 48 * 60);
        CHECK(hasDocument(a, "sim-1", "id_card", 3) && !hasDocument(a, "sim-1", "id_card", 3 + 71));
        CHECK(a["bank"]["sim-1"]["docs"].contains("id_card"));
        CHECK(submitRequest(a, t, awa, "carte_identite", 5000) == RequestResult::AlreadyValid);
        // Un enfant : un adulte paie pour lui.
        a["sims"].push_back({{"first_name", "Kofi"}, {"age", "child"}, {"uid", "sim-2"}});
        const long long before = balance(a, "sim-1");
        CHECK(submitRequest(a, t, {"sim-2", "child", true, false}, "acte_naissance", 6000, "sim-1") == RequestResult::Submitted);
        CHECK(balance(a, "sim-1") == before - t.procedure("acte_naissance")->fee);
        CHECK(submitRequest(a, t, {"sim-2", "child", true, false}, "casier_judiciaire", 6000, "sim-1") == RequestResult::WrongAge);
        // Papiers demandés autrefois dans Monéo : repris avec un numéro.
        auto old = family(1000);
        old["bank"]["sim-1"]["docs"]["residence"] = {{"requested_day", 2}, {"ready_day", 3}};
        importBankDocuments(old, t);
        CHECK(hasDocument(old, "sim-1", "residence", 4) && documentOf(old, "sim-1", "residence").value("no", std::string()) == "LSM-000001");
    }
    // ---------------------------------------------------------------- Agora (journal)
    {
        const NewsTuning t = NewsTuning::load(kTuning / "news.xml");
        CHECK(t.find("economy_bankrupt") && t.find("daily_weather") && t.sections.size() == 4);
        nlohmann::json save = nlohmann::json::object();
        reportNews(save, t, "inconnu", {{"id", "x"}}, 10);                       // genre inconnu : rien
        CHECK(newsItems(save).empty());
        reportNews(save, t, "obituary", {{"id", "u1"}, {"name", "Paul"}}, 100);
        reportNews(save, t, "obituary", {{"id", "u1"}, {"name", "Paul"}}, 200);  // même événement : une fois
        reportNews(save, t, "daily_weather", {{"id", "1"}}, 400);
        reportNews(save, t, "economy_bankrupt", {{"id", "b"}}, 300);
        const auto items = newsItems(save);
        CHECK(items.size() == 3 && items.front().value("kind", std::string()) == "daily_weather");   // plus récent d'abord
        const auto front = frontPage(save, t, 500, 10);
        CHECK(front.size() == 3 && front.front().value("kind", std::string()) == "economy_bankrupt");  // le plus important
        CHECK(!takeEdition(save, t, 5 * 60) && takeEdition(save, t, 6 * 60) && !takeEdition(save, t, 7 * 60));
        CHECK(takeEdition(save, t, 24 * 60 + 6 * 60));                            // lendemain
    }
    // ---------------------------------------------------------------- Couples des habitants
    {
        CoupleLifeTuning t;
        t.date = 1.0f;          // tout arrive à coup sûr : on suit le fil
        t.marry = 1.0f;
        t.marryAfter = 1;
        t.pregnancy = 1.0f;
        t.pregnancyDays = 2;
        t.caught = 0.0f;
        const AgingTuning aging;
        nlohmann::json save = {{"world", {{"couples_day", 0}, {"people", nlohmann::json::array({
            {{"uid", "h1"}, {"sex", "M"}, {"age", "adult"}, {"last_name", "Martin"}, {"couple", {{"status", "single"}}}},
            {{"uid", "f1"}, {"sex", "F"}, {"age", "adult"}, {"last_name", "Durand"}, {"couple", {{"status", "single"}}}}})}}}};
        std::vector<std::string> kinds;
        for (long long day = 1; day <= 6; ++day) {
            for (const auto& e : coupleLife(save, t, aging, "normal", day, nullptr)) kinds.push_back(e.kind);
        }
        const auto has = [&](const char* k) { return std::ranges::find(kinds, k) != kinds.end(); };
        CHECK(has("met") && has("married") && has("pregnant") && has("birth"));
        const auto& people = save["world"]["people"];
        CHECK(people.size() >= 3 && people[2].value("age", std::string()) == "baby" && people[2].value("last_name", std::string()) == "Martin");
        CHECK(people[2]["parents"].size() == 2 && people[0]["couple"].value("status", std::string()) == "married");
        // Rejouer les mêmes jours ne change rien (déterministe, jour déjà vécu).
        const auto again = coupleLife(save, t, aging, "normal", 6, nullptr);
        CHECK(again.empty());
        // Infidèle démasqué : divorce.
        t.caught = 1.0f;
        save["world"]["people"][0]["couple"]["unfaithful"] = true;
        bool divorced = false;
        for (const auto& e : coupleLife(save, t, aging, "normal", 7, nullptr)) divorced |= e.kind == "divorce";
        CHECK(divorced && save["world"]["people"][1]["couple"].value("status", std::string()) == "single");
    }
    // ---------------------------------------------------------------- Déménagements
    {
        CoupleLifeTuning t;
        t.moveOut = 0.0f;
        t.moveIn = 1.0f;
        t.newcomers = 1.0f;
        nlohmann::json save = {{"world", {{"moves_day", 0}, {"people", nlohmann::json::array({
            {{"uid", "h1"}, {"sex", "M"}, {"age", "adult"}, {"last_name", "Martin"}, {"couple", {{"status", "married"}, {"partner", "f1"}}}},
            {{"uid", "f1"}, {"sex", "F"}, {"age", "adult"}, {"last_name", "Martin"}, {"couple", {{"status", "married"}, {"partner", "h1"}}}}})}}}};
        const auto e1 = moveLife(save, t, {"a", "b", "c"}, {"c"}, 2, 1, nullptr);
        // Jour 1 : une famille arrive (maison libre a ou b), le couple Martin s'installe dans l'autre ; jamais « c » (au joueur).
        CHECK(e1.size() == 2 && save["world"]["households"].size() == 2 && !save["world"]["households"].contains("c"));
        CHECK(save["world"]["people"][0].contains("home_lot"));
        t.newcomers = 0.0f;
        t.moveOut = 1.0f;
        const auto e2 = moveLife(save, t, {"a", "b", "c"}, {"c"}, 2, 2, nullptr);
        CHECK(e2.size() >= 2 && e2[0].kind == "moved_out");   // tout le monde part ; un couple sans maison peut revenir s'installer
        CHECK(!save["world"]["people"][0].contains("home_lot") || save["world"]["households"].size() == 1);
    }
    // ---------------------------------------------------------------- Faillite d'une entreprise cotée
    {
        const StockTuning t = StockTuning::load(kTuning / "stocks.xml");
        nlohmann::json save = nlohmann::json::object();
        updatePrices(save, t, 0, 7);                       // introduction en Bourse
        save["stocks"]["base"]["cab"] = 1000.0;            // calibrée
        save["stocks"]["shares"]["cab"] = 100.0;
        save["stocks"]["cash"]["cab"] = -5000;             // dans le rouge
        save["stocks"]["owner"]["cab"] = "hab-1";
        save["portfolio"]["sim-1"]["cab"] = {{"shares", 10.0}, {"cost", 1000}};
        updatePrices(save, t, 24 * (t.bankruptDays - 1), 7);
        CHECK(!save["stocks"].contains("failures"));        // pas encore
        updatePrices(save, t, 24 * (t.bankruptDays + 1), 7);
        CHECK(save["stocks"].contains("failures") && save["stocks"]["failures"].size() == 1);
        CHECK(!save["portfolio"]["sim-1"].contains("cab") && !save["stocks"]["owner"].contains("cab") && save["stocks"]["cash"]["cab"] == 0);
        CHECK(save["stocks"]["failures"][0]["lost"].contains("sim-1"));
    }
    if (failures == 0) std::printf("apps : OK\n");
    return failures == 0 ? 0 : 1;
}
