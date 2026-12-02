// Tests du travail sur place (sim/Shift) : seuls les métiers dont le travail est fait à l'écran ont un poste ; prise de
// poste (retard), clients servis (pourboires) et perdus, performance de la journée comptée une seule fois par
// sim::endWorkday à la place de celle de l'effort.
#include "sim/Careers.hpp"
#include "sim/Shift.hpp"

#include <cmath>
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
    // Travail joué sur place annulé (décision du joueur) : aucun métier n'a de poste, la journée se passe hors de l'écran.
    for (const Career& c : careers.list) CHECK(!c.onSite);
    const Career* waiter = careers.find("serveur");
    CHECK(waiter != nullptr);
    if (!waiter) return 1;
    Career::OnSite site;
    site.slot = "resto-plage/serveur";
    const WorkTuning& work = careers.work;

    nlohmann::json m = {{"uid", "sim-1"}, {"age", "adult"}};
    hire(m, *waiter, work, 1);
    const float before = m["career"].value("performance", 0.0f);

    // Prise de poste le jour 2 avec 30 minutes de retard : base moins le retard.
    const long long t0 = 2 * 24 * 60 + 12 * 60 + 30;
    startShift(m, 2, "resto-plage", t0, 30, site);
    CHECK(onShift(m, 2, "resto-plage"));
    CHECK(!onShift(m, 3, "resto-plage") && !onShift(m, 2, "parc"));
    CHECK(shiftSummary(m).late == 30);
    CHECK(std::abs(shiftSummary(m).gain - (site.base - site.latePerHour * 0.5f)) < 1e-4f);

    // Deux clients servis (un pourboire), un client parti sans être servi.
    recordServed(m, site, 400);
    recordServed(m, site, 0);
    recordLost(m, site);
    const ShiftSummary s = shiftSummary(m);
    CHECK(s.served == 2 && s.lost == 1 && s.tips == 400);
    CHECK(std::abs(s.gain - (site.base - site.latePerHour * 0.5f + 2.0f * site.gain - site.miss)) < 1e-4f);

    // Fin de journée : la performance jouée remplace celle de l'effort, comptée une fois.
    m["career"]["mood"] = 0.0f;
    const WorkdayResult r = endWorkday(m, *waiter, work);
    CHECK(std::abs(r.performance - (before + s.gain)) < 1e-3f);
    CHECK(!onShift(m, 2, "resto-plage"));
    recordServed(m, site, 100);   // service déjà compté : plus rien ne s'ajoute
    CHECK(shiftSummary(m).served == 2);
    const WorkdayResult again = endWorkday(m, *waiter, work);   // journée suivante, sans service : l'effort
    const WorkEffort* normal = work.effort("normal");
    CHECK(normal && std::abs(again.performance - (r.performance + normal->gain)) < 1e-3f);

    if (failures == 0) std::printf("shift : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
