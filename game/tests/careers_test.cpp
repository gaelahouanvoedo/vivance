// Tests des carrières (appli Emploi) : échelons, embauche le lendemain, performance, promotion, avertissements,
// licenciement, congés payés et arrêts maladie, âges admis.
#include "sim/Careers.hpp"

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
} // namespace

int main() {
    const Careers careers = Careers::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "careers.xml");
    const WorkTuning& work = careers.work;
    CHECK(careers.list.size() >= 9);
    CHECK(work.efforts.size() == 3);
    const Career* office = careers.find("employe_bureau");
    CHECK(office != nullptr);
    CHECK(office->topLevel() == 4);
    CHECK(office->payAt(0) == 120000 && office->payAt(4) == 680000 && office->payAt(9) == 680000);
    CHECK(office->workdaysPerWeek() == 5);
    CHECK(office->admits("adult") && !office->admits("teen"));
    const Career* teen = careers.find("ado_rayons");
    CHECK(teen && teen->admits("teen") && !teen->admits("adult"));

    // Embauche le jour 3 : il commence le jour 4.
    nlohmann::json m = {{"uid", "sim-1"}, {"age", "adult"}};
    hire(m, *office, work, 3);
    CHECK(m["job"] == "employe_bureau");
    CHECK(!worksOn(m, 3) && worksOn(m, 4));
    CHECK(careerLevel(m) == 0);

    // Journées normales, humeur neutre : la performance monte jusqu'à la promotion.
    int days = 0;
    WorkdayResult r;
    do {
        r = endWorkday(m, *office, work);
        ++days;
    } while (r.outcome != WorkOutcome::Promoted && days < 50);
    CHECK(r.outcome == WorkOutcome::Promoted);
    CHECK(careerLevel(m) == 1);
    CHECK(r.performance == work.afterPromotion);
    CHECK(days == 8);   // (100 - 30) / 9 arrondi au-dessus

    // À fond et de bonne humeur : plus vite ; tranquille et triste : la performance baisse, avertissements, renvoi.
    m["career"]["effort"] = "hard";
    m["career"]["mood"] = 1.0;
    const float before = m["career"]["performance"].get<float>();
    endWorkday(m, *office, work);
    CHECK(m["career"]["performance"].get<float>() == before + 15.0f + work.mood);
    m["career"]["effort"] = "relax";
    m["career"]["mood"] = -1.0;
    m["career"]["performance"] = 10.0;
    CHECK(endWorkday(m, *office, work).outcome == WorkOutcome::Warned);
    CHECK(endWorkday(m, *office, work).outcome == WorkOutcome::Warned);
    CHECK(endWorkday(m, *office, work).outcome == WorkOutcome::Fired);
    CHECK(!m.contains("job") && !m.contains("career"));

    // Congés : leave_days jours payés par mois (careers.xml), pas un jour de repos, pas deux fois le même jour.
    nlohmann::json n = {{"uid", "sim-2"}};
    hire(n, *office, work, 1);
    CHECK(takeDayOff(n, *office, work, "leave", 2, 1) == DayOffResult::Done);   // jour 2 : mardi
    CHECK(dayOff(n, 2) == "leave" && !worksOn(n, 2));
    CHECK(takeDayOff(n, *office, work, "leave", 2, 1) == DayOffResult::AlreadyOff);
    CHECK(takeDayOff(n, *office, work, "leave", 6, 1) == DayOffResult::NotWorkday);  // samedi
    for (int day = 3; day < 3 + work.leaveDays - 1; ++day) CHECK(takeDayOff(n, *office, work, "leave", day, 1) == DayOffResult::Done);
    CHECK(leaveLeft(n, work, 1) == 0);
    CHECK(takeDayOff(n, *office, work, "leave", 4, 1) == DayOffResult::NoLeaveLeft);
    CHECK(takeDayOff(n, *office, work, "sick", 4, 1) == DayOffResult::Done);      // la maladie ne compte pas
    CHECK(leaveLeft(n, work, 2) == work.leaveDays);                                 // nouveau mois
    const float p = n["career"]["performance"].get<float>();
    sickDay(n, *office, work);
    CHECK(n["career"]["performance"].get<float>() == p - work.sickPenalty);

    // Humeur au départ.
    CHECK(workMood("happy", 80.0f) == 1.0f);
    CHECK(workMood("sad", 80.0f) == -1.0f);
    CHECK(workMood("fine", 10.0f) < 0.0f);

    if (failures == 0) std::printf("careers : OK\n");
    return failures == 0 ? 0 : 1;
}
