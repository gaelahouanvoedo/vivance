// Tests de l'autonomie par scores d'utilité (sim::Autonomy), avec les vrais réglages (data/tuning/needs.xml) :
// faim faible -> manger ; énergie faible -> le lit ; objet occupé -> une autre action ; action qui ne comble pas
// vraiment le besoin écartée ; personnalité ; répétition ; tirage pondéré ; paliers des besoins.
#include "sim/Autonomy.hpp"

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

Offer offer(const char* action, NeedRates effects, float hours, float distance = 2.0f) {
    Offer o;
    o.action = action;
    o.effects = std::move(effects);
    o.hours = hours;
    o.distance = distance;
    return o;
}
} // namespace

int main() {
    const NeedsTuning t = NeedsTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "needs.xml");
    // Les objets de la maison de test : toilettes, frigo, lit, canapé (sieste), télé, console.
    const std::vector<Offer> house = {
        offer("use_toilet", {{"bladder", 650.0f}}, 10.0f / 60.0f),
        offer("get_food", {{"hunger", 200.0f}, {"fun", 30.0f}}, 8.0f / 60.0f),
        offer("sleep", {{"energy", 15.0f}, {"hunger", 3.0f}, {"bladder", 6.0f}, {"fun", 6.0f}}, 7.0f),
        offer("doze", {{"energy", 14.0f}}, 1.0f),
        offer("watch_tv", {{"fun", 35.0f}, {"energy", 2.0f}}, 1.0f),
        offer("play_games", {{"fun", 40.0f}, {"energy", -3.0f}}, 1.0f),
    };

    // Faim faible : manger, et seulement ce qui nourrit vraiment.
    Needs hungry(t);
    hungry.set(t, "hunger", 22.0f);
    auto ranked = rankOffers(t, hungry, house, "hunger", false);
    CHECK(!ranked.empty() && ranked.front().offer->action == "get_food");
    CHECK(std::ranges::none_of(ranked, [](const ScoredOffer& s) { return s.offer->action == "sleep"; }));  // dormir ralentit la faim, ne la comble pas

    // Énergie faible : le lit l'emporte sur la sieste au canapé.
    Needs tired(t);
    tired.set(t, "energy", 15.0f);
    ranked = rankOffers(t, tired, house, "energy", false);
    CHECK(!ranked.empty() && ranked.front().offer->action == "sleep");

    // Divertissement : dormir n'est pas une distraction (+6 / h, à peine plus que la baisse).
    Needs bored(t);
    bored.set(t, "fun", 10.0f);
    ranked = rankOffers(t, bored, house, "fun", false);
    CHECK(std::ranges::none_of(ranked, [](const ScoredOffer& s) { return s.offer->action == "sleep"; }));

    // Télé occupée : elle n'est plus classée, une autre distraction est choisie.
    std::vector<Offer> busyTv = house;
    for (Offer& o : busyTv) {
        if (o.action == "watch_tv" || o.action == "play_games") o.blocked = o.action == "watch_tv" ? "occupé" : "";
    }
    ranked = rankOffers(t, bored, busyTv, "fun", false);
    CHECK(!ranked.empty() && std::ranges::none_of(ranked, [](const ScoredOffer& s) { return s.offer->action == "watch_tv"; }));

    // Personnalité : à besoins égaux, celui qui aime les jeux vidéo préfère la console à la télé.
    std::vector<Offer> twoFun = {offer("watch_tv", {{"fun", 40.0f}}, 1.0f), offer("play_games", {{"fun", 40.0f}}, 1.0f)};
    twoFun[1].personality = t.likeBonus;
    ranked = rankOffers(t, bored, twoFun, "fun", false);
    CHECK(ranked.size() == 2 && ranked.front().offer->action == "play_games");

    // Répétition : ce qu'il vient de faire perd une part de son score.
    Offer again = offer("watch_tv", {{"fun", 40.0f}}, 1.0f);
    const float fresh = scoreOffer(t, bored, again, false);
    again.repeated = true;
    CHECK(scoreOffer(t, bored, again, false) < fresh);

    // Plus c'est loin, moins c'est tentant (et la distance compte moins en urgence).
    Offer near = offer("use_toilet", {{"bladder", 650.0f}}, 0.2f, 2.0f);
    Offer far = offer("use_toilet", {{"bladder", 650.0f}}, 0.2f, 20.0f);
    Needs bursting(t);
    bursting.set(t, "bladder", 8.0f);
    CHECK(scoreOffer(t, bursting, near, false) > scoreOffer(t, bursting, far, false));
    CHECK(scoreOffer(t, bursting, far, true) > scoreOffer(t, bursting, far, false));

    // Tirage pondéré : jamais en dehors des top_n ; la meilleure sort pour un tirage bas.
    ranked = rankOffers(t, bored, house, "fun", false);
    CHECK(pickOffer(ranked, 3, 0.0f) == ranked.front().offer);
    for (float roll : {0.1f, 0.5f, 0.9f, 0.999f}) {
        const Offer* pick = pickOffer(ranked, 2, roll);
        CHECK(pick == ranked[0].offer || (ranked.size() > 1 && pick == ranked[1].offer));
    }
    CHECK(pickOffer({}, 3, 0.5f) == nullptr);

    // Paliers.
    CHECK(needBand(t, 90.0f) == "comfortable");
    CHECK(needBand(t, 60.0f) == "normal");
    CHECK(needBand(t, t.actBelow + 1.0f) == "low");
    CHECK(needBand(t, t.actBelow - 1.0f) == "urgent");
    CHECK(needBand(t, t.interruptBelow - 1.0f) == "critical");

    if (failures == 0) std::printf("autonomie : tout est bon\n");
    return failures == 0 ? 0 : 1;
}
