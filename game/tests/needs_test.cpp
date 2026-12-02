// Tests des besoins : baisse avec le temps de jeu, effets d'une action, bornes 0-100, autonomie (l'action la plus
// utile est celle qui comble le besoin le plus urgent), sauvegarde / rechargement, et le vrai fichier de tuning.
#include "sim/Needs.hpp"

#include <cmath>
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

bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

NeedsTuning tuning() {
    NeedsTuning t;
    t.needs = {{"hunger", 6.0f, 1.4f, 80.0f}, {"energy", 5.0f, 1.2f, 80.0f}, {"fun", 7.0f, 0.8f, 80.0f}};
    return t;
}

} // namespace

int main() {
    const NeedsTuning t = tuning();

    // Baisse naturelle : 6 points par heure pendant 5 h.
    Needs n(t);
    CHECK(near(n.value(t, "hunger"), 80.0f));
    n.advance(t, 5.0, {});
    CHECK(near(n.value(t, "hunger"), 50.0f));
    CHECK(near(n.value(t, "energy"), 55.0f));

    // Une action comble pendant qu'elle dure (dormir : +15 / h d'énergie, la baisse continue de s'appliquer).
    n.advance(t, 2.0, {{"energy", 15.0f}});
    CHECK(near(n.value(t, "energy"), 75.0f));
    CHECK(near(n.trend(t, "energy", {{"energy", 15.0f}}), 10.0f));

    // Bornes : jamais au-delà de 100 ni en dessous de 0.
    n.advance(t, 40.0, {{"fun", 50.0f}});
    CHECK(near(n.value(t, "fun"), 100.0f));
    CHECK(near(n.value(t, "hunger"), 0.0f));
    CHECK(n.mostUrgent(t) == "hunger");

    // Autonomie : affamé et reposé, manger vaut mieux que dormir ; l'inverse quand il est épuisé et rassasié.
    Needs hungry(t);
    hungry.set(t, "hunger", 15.0f);
    hungry.set(t, "energy", 90.0f);
    const NeedRates eat{{"hunger", 120.0f}};
    const NeedRates sleep{{"energy", 14.0f}};
    CHECK(hungry.utility(t, eat, 0.5f) > hungry.utility(t, sleep, 8.0f));
    Needs tired(t);
    tired.set(t, "hunger", 90.0f);
    tired.set(t, "energy", 10.0f);
    CHECK(tired.utility(t, sleep, 8.0f) > tired.utility(t, eat, 0.5f));
    // Comblé : manger ne rapporte presque rien (pas plus de 100).
    Needs full(t);
    full.set(t, "hunger", 98.0f);
    CHECK(full.utility(t, eat, 0.5f) < 0.1f);

    // Sauvegarde / rechargement identiques ; besoin manquant dans une ancienne sauvegarde : valeur de départ.
    const Needs back = Needs::fromJson(t, hungry.toJson(t));
    CHECK(near(back.value(t, "hunger"), 15.0f) && near(back.value(t, "energy"), 90.0f));
    const Needs old = Needs::fromJson(t, nlohmann::json{{"hunger", 30.0}});
    CHECK(near(old.value(t, "hunger"), 30.0f) && near(old.value(t, "fun"), 80.0f));

    // Le vrai fichier de tuning : six besoins, réglages valides.
    const NeedsTuning real = NeedsTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "needs.xml");
    CHECK(real.needs.size() == 6);
    for (const char* id : {"hunger", "energy", "bladder", "hygiene", "fun", "social"}) CHECK(real.index(id) >= 0);
    for (const NeedType& need : real.needs) CHECK(need.decay > 0.0f && need.weight > 0.0f);

    // Priorités : six besoins au plus bas -> vessie, faim, énergie, hygiène, social, divertissement (dans cet ordre).
    const auto all = afl::game::sim::pressingNeeds(
        real, Needs::fromJson(real, nlohmann::json{{"hunger", 3.0}, {"energy", 3.0}, {"bladder", 3.0}, {"hygiene", 3.0}, {"fun", 3.0}, {"social", 3.0}}),
        false);
    CHECK((all == std::vector<std::string>{"bladder", "hunger", "energy", "hygiene", "social", "fun"}));
    // Le divertissement à zéro ne passe pas devant une faim basse.
    const auto hungerFirst = afl::game::sim::pressingNeeds(
        real, Needs::fromJson(real, nlohmann::json{{"hunger", 8.0}, {"energy", 90.0}, {"bladder", 90.0}, {"hygiene", 90.0}, {"fun", 0.0}, {"social", 90.0}}),
        false);
    CHECK(!hungerFirst.empty() && hungerFirst.front() == "hunger");
    // L'énergie à 50 : rien le jour ; la nuit, c'est l'heure de se coucher.
    const Needs sleepy = Needs::fromJson(real, nlohmann::json{{"hunger", 90.0}, {"energy", 50.0}, {"bladder", 90.0}, {"hygiene", 90.0}, {"fun", 90.0}, {"social", 90.0}});
    CHECK(afl::game::sim::pressingNeeds(real, sleepy, false).empty());
    CHECK((afl::game::sim::pressingNeeds(real, sleepy, true) == std::vector<std::string>{"energy"}));

    if (failures == 0) std::printf("Besoins : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
