// Tests du temps du jeu : horloge, vitesses, calendrier, événements programmés, travail et salaire, loyer,
// sauvegarde / rechargement. Le test décisif : un personnage commence à 9 h, sa journée est comptée à 17 h, à
// toutes les vitesses et après rechargement, une seule fois ; le salaire du mois tombe le dernier jour du mois.
#include "sim/Aging.hpp"
#include "sim/Careers.hpp"
#include "sim/GameClock.hpp"
#include "sim/Ledger.hpp"
#include "sim/Scheduler.hpp"
#include "sim/TimeSession.hpp"

#include <cstdio>
#include <random>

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

constexpr long long kPay = 275000;  // salaire mensuel
const AgingTuning kAging;

Careers office() {
    Careers c;
    Career job;
    job.id = "employe_bureau";
    job.name = "Employé de bureau";
    job.startHour = 9;
    job.endHour = 17;
    job.workdays = kWorkWeek;
    job.monthlyPay = kPay;
    c.list.push_back(job);
    return c;
}

nlohmann::json newSave() {
    return {{"money", 100000},
            {"sims", nlohmann::json::array({{{"first_name", "Awa"}, {"job", "employe_bureau"}},
                                            {{"first_name", "Moussa"}}})}};
}

long long hm(long long day, int h, int m = 0) {
    return (day - 1) * GameClock::kMinutesPerDay + h * 60 + m;
}

// Fait tourner la session en temps réel simulé (images de durée irrégulière) jusqu'à une minute de jeu.
void runUntil(TimeSession& session, long long minute, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> frame(1.0 / 144.0, 1.0 / 20.0);
    while (session.clock().totalMinutes() < minute) session.tick(frame(rng));
}

int workedDays(const nlohmann::json& save) {
    const auto worked = save["sims"][0].value("worked", nlohmann::json::object());
    return worked.value("days", 0);
}

int salaries(const nlohmann::json& save) {
    int n = 0;
    for (const auto& t : save.value("transactions", nlohmann::json::array())) n += t.value("kind", std::string()) == "salaire";
    return n;
}

void clockCountsMinutesHoursDays() {
    GameClock c(23 * 60 + 59);
    CHECK(c.hour() == 23 && c.minute() == 59 && c.day() == 1 && c.weekday() == 0);
    long long last = 0;
    int calls = 0;
    c.advance(1, [&](long long m) { last = m; ++calls; });
    CHECK(calls == 1 && last == 24 * 60);
    CHECK(c.hour() == 0 && c.minute() == 0 && c.day() == 2 && c.weekday() == 1);
    c.advance(5 * GameClock::kMinutesPerDay, {});
    CHECK(c.day() == 7 && c.weekday() == 6);  // dimanche
}

void speedsConvertRealTime() {
    for (const auto& [speed, expected] : {std::pair{GameSpeed::Pause, 0}, std::pair{GameSpeed::Normal, 10},
                                          std::pair{GameSpeed::Fast, 30}, std::pair{GameSpeed::Ultra, 80}}) {
        GameClock c(8 * 60);
        c.setSpeed(speed);
        int crossed = 0;
        for (int i = 0; i < 600; ++i) crossed += c.update(1.0 / 60.0, {});  // 10 secondes réelles en 600 images
        CHECK(crossed == expected);
        CHECK(c.totalMinutes() == 8 * 60 + expected);
    }
}

void longFrameIsCapped() {
    GameClock c(8 * 60);
    TimeTuning t;
    t.maxMinutesPerUpdate = 60;
    c.setTuning(t);
    c.setSpeed(GameSpeed::Ultra);
    CHECK(c.update(30.0, {}) == 60);  // une image de 30 s ne fait pas sauter 4 heures
}

void schedulerFiresOncePerOccurrence() {
    Scheduler s;
    std::vector<std::string> fired;
    s.daily("ouverture", 9, 0, kWorkWeek, [&](long long, const std::string& id) { fired.push_back(id); });
    GameClock c(0);
    c.advance(7 * GameClock::kMinutesPerDay, [&](long long m) { s.run(m); });
    CHECK(fired.size() == 5);  // du lundi au vendredi, pas le week-end
    CHECK(!fired.empty() && fired.front() == "ouverture-j1");
}

void workdayCountsAtFiveAtEverySpeed() {
    for (const GameSpeed speed : {GameSpeed::Normal, GameSpeed::Fast, GameSpeed::Ultra}) {
        auto save = newSave();
        TimeTuning tuning;
        const Careers careers = office();
        TimeSession session(save, tuning, careers, kAging);
        session.setSpeed(speed);
        runUntil(session, hm(1, 9, 0), 7);
        CHECK(save["sims"][0].value("at_work", false));     // au travail à 9 h
        CHECK(!save["sims"][1].value("at_work", false));    // Moussa n'a pas d'emploi
        runUntil(session, hm(1, 16, 59), 8);
        CHECK(workedDays(save) == 0);                        // journée pas encore finie à 16 h 59
        runUntil(session, hm(1, 17, 1), 9);
        CHECK(workedDays(save) == 1);                        // journée comptée pour la paie du mois
        CHECK(salaries(save) == 0);                          // le salaire, lui, tombe en fin de mois
        CHECK(save["money"].get<long long>() == 100000);
        CHECK(!save["sims"][0].value("at_work", true));     // rentré du travail
    }
}

void sleepBoostRunsFasterButNotInPause() {
    GameClock c(0);
    TimeTuning tuning;
    tuning.sleepMultiplier = 25.0;
    c.setTuning(tuning);
    c.setSpeed(GameSpeed::Normal);
    c.setBoost(tuning.sleepMultiplier);
    CHECK(c.boosted());
    CHECK(c.update(1.0, nullptr) == 25);  // 1 s réelle : 25 minutes de jeu
    c.setSpeed(GameSpeed::Pause);
    CHECK(!c.boosted());
    CHECK(c.update(1.0, nullptr) == 0);   // la pause reste la pause
    c.setSpeed(GameSpeed::Normal);
    c.setBoost(0.0);
    CHECK(c.update(1.0, nullptr) == 1);   // réveillés : vitesse normale
}

void reloadMidDayKeepsEverything() {
    auto save = newSave();
    TimeTuning tuning;
    const Careers careers = office();
    {
        TimeSession session(save, tuning, careers, kAging);
        session.setSpeed(GameSpeed::Fast);
        runUntil(session, hm(1, 12, 0), 3);
    }
    // Sauvegarde sur disque puis rechargement : même heure, même vitesse, toujours au travail.
    nlohmann::json reloaded = nlohmann::json::parse(save.dump());
    TimeSession session(reloaded, tuning, careers, kAging);
    CHECK(session.clock().totalMinutes() == hm(1, 12, 0));
    CHECK(session.clock().speed() == GameSpeed::Fast);
    CHECK(reloaded["sims"][0].value("at_work", false));
    CHECK(reloaded["sims"][0].value("uid", std::string()) == save["sims"][0].value("uid", std::string("?")));
    runUntil(session, hm(1, 17, 0), 4);
    CHECK(workedDays(reloaded) == 1);
}

void replayingFiveOClockNeverCountsTwice() {
    auto save = newSave();
    TimeTuning tuning;
    const Careers careers = office();
    nlohmann::json before;
    {
        TimeSession session(save, tuning, careers, kAging);
        runUntil(session, hm(1, 16, 59), 1);
        before = save;  // copie prise juste avant 17 h
        runUntil(session, hm(1, 17, 0), 2);
    }
    // Une sauvegarde de 16 h 59 qui contiendrait déjà la journée comptée (écriture interrompue) : rejouer 17 h ne
    // la compte pas une seconde fois (la dernière journée comptée est mémorisée).
    before["sims"][0]["worked"] = save["sims"][0]["worked"];
    TimeSession replay(before, tuning, careers, kAging);
    runUntil(replay, hm(1, 17, 5), 5);
    CHECK(workedDays(before) == 1);
}

void noWorkOnWeekends() {
    auto save = newSave();
    TimeTuning tuning;
    const Careers careers = office();
    TimeSession session(save, tuning, careers, kAging);
    session.advanceTo(hm(8, 0, 0));  // une semaine complète (jours 1 à 7)
    CHECK(workedDays(save) == 5);
    CHECK(salaries(save) == 0);
}

void taxiJumpCrossesFiveOClock() {
    auto save = newSave();
    TimeTuning tuning;
    const Careers careers = office();
    TimeSession session(save, tuning, careers, kAging);
    runUntil(session, hm(1, 16, 50), 6);
    session.advanceTo(hm(1, 17, 20));  // course de 30 minutes : les minutes franchies déclenchent leurs événements
    CHECK(workedDays(save) == 1);
}

void salaryIsPaidAtTheEndOfTheMonthOnce() {
    auto save = newSave();
    TimeTuning tuning;
    tuning.daysPerMonth = 30;
    const Careers careers = office();
    TimeSession session(save, tuning, careers, kAging);
    session.advanceTo(hm(30, 17, 59));
    CHECK(salaries(save) == 0);  // pas avant le dernier jour à 18 h
    session.advanceTo(hm(30, 18, 1));
    CHECK(salaries(save) == 1);
    // Tous les jours de travail du mois faits : le salaire entier.
    CHECK(workedDays(save) == careers.list.front().workdaysIn(1, 30));
    CHECK(save["money"].get<long long>() == 100000 + kPay);
    bool notified = false;
    for (const auto& n : session.takeNotices()) notified |= n.kind == "salary" && n.who == "Awa" && n.amount == kPay;
    CHECK(notified);
    // Rechargement juste après : la paie n'est pas versée une seconde fois.
    nlohmann::json reloaded = nlohmann::json::parse(save.dump());
    TimeSession again(reloaded, tuning, careers, kAging);
    again.advanceTo(hm(30, 18, 30));
    CHECK(salaries(reloaded) == 1);
}

void partMonthIsProrated() {
    auto save = newSave();
    save["sims"][0].erase("job");  // embauchée seulement le 16
    TimeTuning tuning;
    tuning.daysPerMonth = 30;
    const Careers careers = office();
    TimeSession session(save, tuning, careers, kAging);
    session.advanceTo(hm(16, 0, 0));
    save["sims"][0]["job"] = "employe_bureau";
    session.advanceTo(hm(30, 18, 1));
    const int worked = workedDays(save);
    const int planned = careers.list.front().workdaysIn(1, 30);
    CHECK(worked > 0 && worked < planned);
    CHECK(save["money"].get<long long>() == 100000 + worked * kPay / planned / 100 * 100);
}

void rentIsChargedMonthlyOnce() {
    auto save = newSave();
    save["home"] = {{"lot", "citron"}, {"tenure", "tenant"}, {"rent", 30000}, {"paid_through_month", 1}};
    TimeTuning tuning;
    tuning.daysPerMonth = 30;
    const Careers none;
    TimeSession session(save, tuning, none, kAging);
    session.advanceTo(hm(30, 23, 59));
    CHECK(save["money"].get<long long>() == 100000);             // mois 1 déjà payé à l'entrée
    session.advanceTo(hm(31, 0, 1));
    CHECK(save["money"].get<long long>() == 70000);              // 1er du mois 2, minuit : payé d'avance
    CHECK(save["home"].value("paid_through_month", 0) == 2);
    // Chacun son compte : les 100 000 du foyer ont été partagés (50 000 chacun) ; le loyer est payé par le payeur des
    // factures (Awa, le premier adulte), jamais avec l'argent de Moussa.
    CHECK(billPayer(save) == save["sims"][0]["uid"].get<std::string>());
    CHECK(balance(save, billPayer(save)) == 20000);
    session.advanceTo(hm(61, 9, 0));                              // mois 3 : 20 000 ne couvrent pas le loyer
    CHECK(save["money"].get<long long>() == 70000);
    CHECK(save["home"].value("rent_overdue", false));
    // Moussa devient le payeur des factures : le mois suivant est payé avec son argent.
    CHECK(setBillPayer(save, save["sims"][1]["uid"].get<std::string>()));
    session.advanceTo(hm(91, 9, 0));
    CHECK(balance(save, save["sims"][1]["uid"].get<std::string>()) == 20000);
    CHECK(!save["home"].value("rent_overdue", true));
}

void oldSavesStartInTheMorningOfTheirDay() {
    nlohmann::json save = {{"money", 0}, {"day", 3}};
    TimeTuning tuning;
    const Careers none;
    TimeSession session(save, tuning, none, kAging);
    CHECK(session.clock().day() == 3 && session.clock().hour() == 8);
    CHECK(save["time"]["minutes"].get<long long>() == hm(3, 8));
}

void childrenGrowUpAfterTheirDays() {
    nlohmann::json save = {{"money", 0},
                           {"sims", nlohmann::json::array({{{"first_name", "Bébé"}, {"age", "baby"}},
                                                           {{"first_name", "Ado"}, {"age", "teen"}},
                                                           {{"first_name", "Mamie"}, {"age", "elder"}}})}};
    TimeTuning tuning;
    const Careers none;
    TimeSession session(save, tuning, none, kAging);  // jour 1, 8 h
    session.advanceTo(hm(5, 0, 0) - 1);               // fin du jour 4 : encore bébé
    CHECK(save["sims"][0]["age"] == "baby");
    session.advanceTo(hm(5, 0, 1));                   // minuit du jour 5 : 4 journées passées
    CHECK(save["sims"][0]["age"] == "child");
    CHECK(save["sims"][0]["age_since_day"].get<long long>() == 5);
    session.advanceTo(hm(15, 0, 1));                  // 14 journées d'ado : jeune adulte
    CHECK(save["sims"][1]["age"] == "young_adult");
    CHECK(save["sims"][2]["age"] == "elder");         // dernier âge
    bool notified = false;
    for (const auto& n : session.takeNotices()) notified |= n.kind == "grew_up" && n.who == "Bébé" && n.detail == "child";
    CHECK(notified);
}

void lifespanChangesTheDuration() {
    CHECK(kAging.daysIn("baby", "short") == 2);
    CHECK(kAging.daysIn("adult", "long") == 63);
    CHECK(kAging.daysIn("child", "off") == 0);
    nlohmann::json save = {{"money", 0}, {"sims", nlohmann::json::array({{{"first_name", "Bébé"}, {"age", "baby"}}})}};
    TimeTuning tuning;
    const Careers none;
    TimeSession session(save, tuning, none, kAging);
    session.setLifespan("off");
    session.advanceTo(hm(60, 9, 0));
    CHECK(save["sims"][0]["age"] == "baby");          // vieillissement désactivé
    session.setLifespan("short");
    session.advanceTo(hm(61, 0, 1));
    CHECK(save["sims"][0]["age"] == "child");
}

} // namespace

int main() {
    clockCountsMinutesHoursDays();
    speedsConvertRealTime();
    longFrameIsCapped();
    schedulerFiresOncePerOccurrence();
    workdayCountsAtFiveAtEverySpeed();
    sleepBoostRunsFasterButNotInPause();
    reloadMidDayKeepsEverything();
    replayingFiveOClockNeverCountsTwice();
    noWorkOnWeekends();
    taxiJumpCrossesFiveOClock();
    salaryIsPaidAtTheEndOfTheMonthOnce();
    partMonthIsProrated();
    rentIsChargedMonthlyOnce();
    oldSavesStartInTheMorningOfTheirDay();
    childrenGrowUpAfterTheirDays();
    lifespanChangesTheDuration();
    if (failures == 0) std::printf("Temps du jeu : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
