// Tests des discussions et relations (sim::Social) : chargement du tuning, paliers, règles de la romance,
// verrouillages, chances (relation, humeur, points communs, trop tôt), faits appris, sauvegarde.
#include "sim/Social.hpp"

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
    const auto file = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "social.xml";
    const SocialTuning t = SocialTuning::load(file);
    CHECK(!t.interactions.empty());
    CHECK(t.categories.size() == 6);
    CHECK(t.friendshipLevel(0.0f) == "stranger");
    CHECK(t.friendshipLevel(40.0f) == "friend");
    CHECK(t.friendshipLevel(-80.0f) == "enemy");
    CHECK(t.romanceLevel(5.0f).empty());
    CHECK(t.romanceLevel(50.0f) == "in_love");

    SocialPerson ama{"a", "F", "young_adult", "happy", {"cheerful", "creative"}, "chef", {{"cooking", 1}, {"football", -1}}};
    SocialPerson kofi{"k", "M", "adult", "fine", {"cheerful"}, "athlete", {{"reading", 1}}};
    SocialPerson child{"c", "M", "child", "fine", {}, "", {}};

    // Romance : homme et femme adultes, pas entre parents et enfants ni frères et sœurs.
    CHECK(SocialGraph::romanceAllowed(ama, kofi, ""));
    CHECK(SocialGraph::romanceAllowed(ama, kofi, "spouse"));
    CHECK(!SocialGraph::romanceAllowed(ama, kofi, "sibling"));
    CHECK(!SocialGraph::romanceAllowed(ama, child, ""));
    SocialPerson ada = ama;
    ada.uid = "d";
    CHECK(!SocialGraph::romanceAllowed(ama, ada, ""));

    SocialGraph g;
    const SocialInteraction* flirt = t.find("flirt");
    CHECK(flirt != nullptr);
    CHECK(!g.available(t, *flirt, ama, child, "").shown);       // pas proposée du tout
    const auto locked = g.available(t, *flirt, ama, kofi, "");  // proposée, mais il faut d'abord être amis
    CHECK(locked.shown && !locked.usable && locked.reason == "friendship");

    // Chances : de bonne humeur avec un trait commun, plus de chances que de base ; en colère, beaucoup moins.
    const SocialInteraction* talk = t.find("small_talk");
    CHECK(talk != nullptr);
    const float good = g.chance(t, *talk, ama, kofi);
    CHECK(good > talk->success);
    SocialPerson angry = kofi;
    angry.emotion = "angry";
    CHECK(g.chance(t, *talk, ama, angry) < good - 10.0f);

    // Trop tôt : parler de ses rêves à un inconnu tombe à plat.
    const SocialInteraction* dreams = t.find("talk_dreams");
    CHECK(dreams != nullptr);
    CHECK(g.chance(t, *dreams, ama, kofi) < dreams->success - 10.0f);

    // Réussite (tirage bas) : l'amitié monte, un trait est appris ; échec (tirage haut) : elle baisse.
    const SocialInteraction* know = t.find("get_to_know");
    const SocialOutcome ok = g.resolve(t, *know, ama, kofi, 0.0f);
    CHECK(ok.success);
    CHECK(ok.fact == "trait:cheerful");
    CHECK(g.find("a", "k") && g.find("k", "a")->friendship > 0.0f);  // lien symétrique
    // Tout ce qu'on pouvait apprendre de ce côté est su : la question est verrouillée.
    CHECK(g.available(t, *know, ama, kofi, "").reason == "known");
    const float before = g.find("a", "k")->friendship;
    const SocialOutcome bad = g.resolve(t, *talk, ama, kofi, 0.99f);
    CHECK(!bad.success);
    CHECK(g.find("a", "k")->friendship < before);

    // Sauvegarde : même relation, mêmes faits connus.
    const SocialGraph back = SocialGraph::fromJson(g.toJson());
    CHECK(back.find("k", "a") && back.find("k", "a")->friendship == g.find("a", "k")->friendship);
    CHECK(back.find("a", "k")->known.at("a").size() == 1);

    // Relations à plusieurs dimensions : discussion amicale réussie -> confiance et familiarité ; insulte -> respect
    // en baisse ; sauvegardées.
    {
        SocialGraph h;
        const float trust0 = 0.0f;
        CHECK(h.resolve(t, *t.find("small_talk"), ama, kofi, 0.0f).success);
        CHECK(h.find("a", "k")->trust > trust0 && h.find("a", "k")->familiarity > 0.0f);
        h.resolve(t, *t.find("insult"), ama, kofi, 0.0f);
        CHECK(h.find("a", "k")->respect < 0.0f && h.find("a", "k")->trust < 0.0f);
        const SocialGraph again = SocialGraph::fromJson(h.toJson());
        CHECK(again.find("a", "k")->respect == h.find("a", "k")->respect && again.find("a", "k")->familiarity == h.find("a", "k")->familiarity);
        // Jalousie : un témoin sans romance avec lui ne l'est pas ; avec une romance, oui, et elle retombe jour après jour.
        CHECK(!h.witnessRomance(t, "w", "a"));
        h.bond("w", "a").romance = 50.0f;
        const float trustBefore = h.find("w", "a")->trust;
        CHECK(h.witnessRomance(t, "w", "a"));
        CHECK(h.find("w", "a")->jealousy == t.jealousyGain && h.find("w", "a")->trust < trustBefore);
        h.fade(t, 3, [](const std::string&) { return false; });
        CHECK(h.find("w", "a")->jealousy == t.jealousyGain - t.jealousyDecay);
    }

    if (failures == 0) std::printf("social : tout est bon\n");
    return failures == 0 ? 0 : 1;
}
