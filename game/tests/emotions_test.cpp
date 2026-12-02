// Tests des émotions : modificateurs à durée (ajout, prolongation sans double compte, expiration), modificateurs
// conditionnels (besoins bas, tous les besoins hauts, temps qu'il fait), émotion dominante, sauvegarde, vrai tuning.
#include "sim/Emotions.hpp"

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

} // namespace

int main() {
    const auto root = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning";
    const EmotionsTuning tuning = EmotionsTuning::load(root / "emotions.xml");
    const NeedsTuning needsTuning = NeedsTuning::load(root / "needs.xml");
    CHECK(tuning.emotion("fine") && tuning.emotion("happy") && tuning.moodlet("good_meal"));

    // Un bon repas rend joyeux pendant sa durée ; le rejouer prolonge sans compter double.
    Needs needs(needsTuning);
    needs.set(needsTuning, "fun", 50.0f);  // pas « tout va bien » : seul le repas compte
    Mood mood;
    mood.add(tuning, "good_meal", 100);
    mood.update(tuning, 101, needsTuning, needs, "cloudy");
    CHECK(mood.dominant(tuning) == "happy");
    mood.add(tuning, "good_meal", 150);
    CHECK(mood.strength(tuning, "happy") == tuning.moodlet("good_meal")->weight);
    // Il expire.
    mood.update(tuning, 150 + tuning.moodlet("good_meal")->minutes + 1, needsTuning, needs, "cloudy");
    CHECK(!mood.has("good_meal"));
    CHECK(mood.dominant(tuning) == "fine");

    // Condition : la vessie au plus bas rend mal à l'aise ; dès qu'il va aux toilettes, c'est fini.
    needs.set(needsTuning, "bladder", 5.0f);
    mood.update(tuning, 2000, needsTuning, needs, "cloudy");
    CHECK(mood.has("bursting"));
    CHECK(mood.dominant(tuning) == "uncomfortable");
    needs.set(needsTuning, "bladder", 90.0f);
    mood.update(tuning, 2001, needsTuning, needs, "cloudy");
    CHECK(!mood.has("bursting"));

    // Orage : peur ; tous les besoins hauts : joie.
    mood.update(tuning, 2002, needsTuning, needs, "storm");
    CHECK(mood.has("storm_fear"));
    Needs great(needsTuning);
    for (const NeedType& n : needsTuning.needs) great.set(needsTuning, n.id, 95.0f);
    Mood calm;
    calm.update(tuning, 10, needsTuning, great, "cloudy");
    CHECK(calm.has("all_good") && calm.dominant(tuning) == "happy");

    // La plus forte l'emporte : un accident (gêne, 4) domine un bon repas (joie, 2).
    Mood mixed;
    mixed.add(tuning, "good_meal", 0);
    mixed.add(tuning, "accident", 0);
    mixed.update(tuning, 1, needsTuning, Needs(needsTuning), "cloudy");
    CHECK(mixed.dominant(tuning) == "embarrassed");

    // Sauvegarde : seuls les modificateurs à durée sont enregistrés (les autres se recalculent).
    const Mood back = Mood::fromJson(mixed.toJson());
    CHECK(back.has("good_meal") && back.has("accident"));

    if (failures == 0) std::printf("Émotions : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
