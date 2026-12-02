// Tests des relations vivantes (sim/Relations) : souvenirs (limite, poids), brouilles et excuses (et leur effet sur la
// réussite des discussions), paliers remarqués une seule fois, invitations, réponses et rendez-vous tenus ou manqués.
#include "sim/Relations.hpp"
#include "sim/Social.hpp"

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

bool hasEvent(const std::vector<RelationEvent>& events, const char* kind) {
    for (const auto& e : events) {
        if (e.kind == kind || e.memory == kind) return true;
    }
    return false;
}
} // namespace

int main() {
    const auto root = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning";
    const RelationsTuning tuning = RelationsTuning::load(root / "relations.xml");
    const SocialTuning social = SocialTuning::load(root / "social.xml");
    CHECK(tuning.memory("outing") && tuning.memory("fight") && !tuning.activities.empty());

    // Souvenirs : symétriques, limités, et leur poids (borné) pèse sur la réussite des discussions.
    {
        nlohmann::json save = nlohmann::json::object();
        Relations r(save);
        r.remember(tuning, "sim-1", "hab-1", "outing", 3, {{"place", "parc"}});
        CHECK(r.memories("hab-1", "sim-1").size() == 1 && r.memories("sim-1", "hab-1")[0].params.at("place") == "parc");
        CHECK(r.regard(tuning, "sim-1", "hab-1") == tuning.memory("outing")->weight);
        for (int i = 0; i < 40; ++i) r.remember(tuning, "sim-1", "hab-1", "outing", 4 + i);
        CHECK(static_cast<int>(r.memories("sim-1", "hab-1").size()) == tuning.maxMemories);
        CHECK(r.regard(tuning, "sim-1", "hab-1") == tuning.regardCap);
        CHECK(r.regards(tuning, "hab-1").at("sim-1") == tuning.regardCap);

        SocialGraph graph;
        const SocialInteraction* chat = social.find("small_talk");
        SocialPerson actor{"sim-1", "F", "adult", "fine"};
        SocialPerson target{"hab-1", "M", "adult", "fine"};
        const float plain = graph.chance(social, *chat, actor, target);
        target.regard["sim-1"] = 10.0f;
        CHECK(graph.chance(social, *chat, actor, target) > plain);
    }

    // Brouille : l'autre en veut ; ses discussions sont bien plus dures ; seules des excuses sont proposées en plus.
    {
        nlohmann::json save = nlohmann::json::object();
        Relations r(save);
        r.holdGrudge("hab-1", "sim-1", 5);
        CHECK(r.grudge("hab-1", "sim-1", 5) && !r.grudge("hab-1", "sim-1", 6) && !r.grudge("sim-1", "hab-1", 5));
        CHECK(r.grudgesOf("hab-1", 4) == std::vector<std::string>{"sim-1"});
        SocialGraph graph;
        SocialPerson actor{"sim-1", "F", "adult", "fine"};
        SocialPerson target{"hab-1", "M", "adult", "fine"};
        const SocialInteraction* chat = social.find("small_talk");
        const SocialInteraction* sorry = social.find("apologize");
        CHECK(sorry != nullptr);
        CHECK(!graph.available(social, *sorry, actor, target, "").shown);   // pas fâché : pas d'excuses
        const float calm = graph.chance(social, *chat, actor, target);
        target.flags.push_back("grudge:sim-1");
        CHECK(graph.available(social, *sorry, actor, target, "").shown);
        CHECK(graph.chance(social, *chat, actor, target) < calm);   // fâché : bien plus difficile
        CHECK(graph.chance(social, *sorry, actor, target) > 5.0f);  // les excuses, elles, restent possibles
        r.forgive("hab-1", "sim-1");
        CHECK(!r.grudge("hab-1", "sim-1", 5));
    }

    // Paliers : le premier relevé ne fait pas de souvenir ; devenir meilleurs amis, si (une fois).
    {
        nlohmann::json save = nlohmann::json::object();
        Relations r(save);
        SocialGraph graph;
        graph.bond("sim-1", "hab-1").friendship = 50.0f;
        CHECK(r.noticeLevels(tuning, social, graph, {{"sim-1", "hab-1"}}, 1).empty());
        graph.bond("sim-1", "hab-1").friendship = 95.0f;
        const auto events = r.noticeLevels(tuning, social, graph, {{"sim-1", "hab-1"}}, 2);
        CHECK(hasEvent(events, "best_friends") && r.has("sim-1", "hab-1", "best_friends"));
        CHECK(r.noticeLevels(tuning, social, graph, {{"sim-1", "hab-1"}}, 3).empty());
    }

    // Invitation : un ami propose une sortie (lieu ouvert, heure du soir), une à la fois ; acceptée puis tenue.
    {
        RelationsTuning always = tuning;
        always.inviteChance = 1.0f;
        nlohmann::json save = nlohmann::json::object();
        Relations r(save);
        SocialGraph graph;
        std::mt19937 rng(7);
        const long long ten = 10 * 60;   // jour 1, 10 h
        const std::vector<Relations::Place> places{{"eat_out", "resto-jardin", 11, 23}};
        CHECK(!r.maybeInvite(always, "sim-1", {{"hab-1", 10.0f}}, places, ten, rng));   // pas assez ami
        const auto invite = r.maybeInvite(always, "sim-1", {{"hab-1", 60.0f}}, places, ten, rng);
        CHECK(invite && invite->lot == "resto-jardin" && invite->hour >= always.meetFrom && invite->hour <= always.meetTo);
        CHECK(!r.maybeInvite(always, "sim-1", {{"hab-1", 60.0f}}, places, ten + 60, rng));   // déjà invité aujourd'hui
        CHECK(r.pendingFrom("sim-1", "hab-1").has_value() && r.answer(invite->id, true));
        CHECK(r.appointments("sim-1").size() == 1);
        const auto there = [](const std::string&, const std::string& lot) { return lot == "resto-jardin"; };
        CHECK(r.settle(always, graph, invite->start() - 5, there).empty());   // pas encore l'heure
        const auto kept = r.settle(always, graph, invite->start() + 10, there);
        CHECK(hasEvent(kept, "kept") && r.has("sim-1", "hab-1", "outing"));
        CHECK(graph.find("sim-1", "hab-1")->friendship == always.keptFriendship);
        CHECK(r.appointments("sim-1").empty());
    }

    // Rendez-vous manqué : souvenir « lapin », amitié perdue ; invitation sans réponse : expirée, sans souvenir.
    {
        RelationsTuning always = tuning;
        always.inviteChance = 1.0f;
        nlohmann::json save = nlohmann::json::object();
        Relations r(save);
        SocialGraph graph;
        std::mt19937 rng(3);
        const std::vector<Relations::Place> places{{"park", "parc", 6, 23}};
        const auto a = r.maybeInvite(always, "sim-1", {{"hab-2", 70.0f}}, places, 10 * 60, rng);
        CHECK(a && r.answer(a->id, true));
        const auto nowhere = [](const std::string&, const std::string&) { return false; };
        const auto missed = r.settle(always, graph, a->start() + always.window + 1, nowhere);
        CHECK(hasEvent(missed, "missed") && r.has("sim-1", "hab-2", "stood_up"));
        CHECK(graph.find("sim-1", "hab-2")->friendship == always.missedFriendship);
        const auto b = r.maybeInvite(always, "sim-1", {{"hab-2", 70.0f}}, places, 1440 + 10 * 60, rng);   // jour 2
        CHECK(b.has_value());
        const auto expired = r.settle(always, graph, b->start(), nowhere);
        CHECK(hasEvent(expired, "expired") && !r.pendingFrom("sim-1", "hab-2"));
    }

    if (failures == 0) std::printf("Relations : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
