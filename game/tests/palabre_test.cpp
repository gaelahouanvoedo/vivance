// Tests de Palabre (sim/SocialFeed) : modèles par rôle et par événement, réactions des habitants et amitié, fil
// classé et filtré (amis, public, groupes), j'aime et commentaires du joueur, suivis, groupes, événements,
// sauvegarde, marché d'occasion déterministe.
#include "sim/SocialFeed.hpp"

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
    const FeedTuning t = FeedTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "posts.xml");
    CHECK(t.templates.size() >= 30);
    CHECK(t.groups.size() >= 5 && t.events.size() >= 4 && t.topics.size() >= 6);
    CHECK(t.event("concert") && t.event("concert")->lot == "boite-de-nuit");

    SocialFeed f;
    SocialGraph g;
    std::mt19937 rng(4);
    const FeedPerson awa{"sim-1", "Awa", "", true};
    const FeedPerson dj{"t-1", "Kwame", "dj", false};
    const FeedPerson pilot{"t-2", "Zola", "pilot_f", false};
    std::vector<FeedPerson> people{awa, dj, pilot};
    for (int i = 0; i < 6; ++i) people.push_back({"t-x" + std::to_string(i), "Hab" + std::to_string(i), "cashier", false});

    // Modèles : la famille poste sur son salaire, un DJ parle de sa soirée ; pas de modèle « salaire » pour un habitant.
    const std::string s = f.autoPost(t, "salary", awa, 600, {{"amount", "120 000 FCFA"}}, rng);
    CHECK(!s.empty() && f.find(s)->key.rfind("post.salary", 0) == 0);
    CHECK(f.autoPost(t, "salary", dj, 600, {}, rng).empty());
    const std::string d = f.autoPost(t, "idle", dj, 610, {}, rng);
    CHECK(!d.empty());
    const auto* dp = f.find(d);
    CHECK(dp->key == "post.soiree" || dp->key == "post.g_musique1" || dp->key.rfind("post.", 0) == 0);

    // Le joueur aime une publication (une fois, bascule) : l'amitié monte.
    CHECK(f.like(t, d, "sim-1", g));
    CHECK(f.liked(d, "sim-1"));
    CHECK(g.find("sim-1", "t-1")->friendship == t.likeFriendship);
    CHECK(!f.like(t, d, "sim-1", g) && !f.liked(d, "sim-1"));
    // Commentaire gentil : +amitié ; taquinerie avec un inconnu (tirage haut) : vexe.
    CHECK(f.comment(t, d, awa, "kind", 620, g, 0.5f));
    CHECK(f.find(d)->comments.size() == 1);
    CHECK(!f.comment(t, d, awa, "tease", 621, g, 0.9f));
    CHECK(g.find("sim-1", "t-1")->friendship < t.commentFriendship);

    // Une journée : les habitants réagissent à la publication de la famille (j'aime, commentaires), notices.
    int likes = 0, comments = 0;
    for (int h = 0; h < 24; ++h) {
        for (const FeedNotice& n : f.hour(t, 600 + h * 60, people, {"sim-1"}, g, rng)) {
            CHECK(n.owner == "sim-1");
            likes += n.kind == "like";
            comments += n.kind == "comment" || n.kind == "tease";
        }
    }
    CHECK(likes + comments > 0);
    CHECK(f.reputation("sim-1") == static_cast<int>(f.find(s)->likes.size() + 2 * f.find(s)->comments.size()));

    // Fil : « Amis » ne montre pas un habitant inconnu ; le suivre le fait apparaître.
    const auto inFriends = [&](const std::string& id) {
        for (const FeedPost* p : f.feed("sim-1", "friends", "", g, 2000)) {
            if (p->id == id) return true;
        }
        return false;
    };
    const std::string zp = f.autoPost(t, "idle", pilot, 700, {}, rng);
    if (f.find(zp)->group.empty()) {
        CHECK(!inFriends(zp));
        f.follow("sim-1", "t-2", true);
        CHECK(f.follows("sim-1", "t-2") && inFriends(zp));
    }
    CHECK(inFriends(s));
    // Groupes et événements.
    f.join("sim-1", "cuisine", true);
    CHECK(f.member("sim-1", "cuisine") && !f.member("sim-1", "sport"));
    const auto days = SocialFeed::nextDays(*t.event("concert"), 1, 3);   // vendredi 5, samedi 6, vendredi 12
    CHECK(days.size() == 3 && days[0] == 5 && days[1] == 6 && days[2] == 12);
    f.attend("sim-1", "concert", 5, true);
    CHECK(f.attending("sim-1", "concert", 5) && !f.attending("sim-1", "concert", 6));
    CHECK(f.markDone("sim-1", "concert", 5, "remind") && !f.markDone("sim-1", "concert", 5, "remind"));

    // Sauvegarde.
    const SocialFeed back = SocialFeed::fromJson(f.toJson());
    CHECK(back.find(s) && back.find(s)->likes == f.find(s)->likes);
    CHECK(back.member("sim-1", "cuisine") && back.attending("sim-1", "concert", 5));

    // Marché : mêmes annonces pendant la période, prix entre 55 et 80 % du neuf, une annonce vendue disparaît.
    const std::vector<std::pair<std::string, long long>> furniture{{"lit", 100000}, {"chaise", 20000}, {"table", 60000}, {"canape", 200000},
                                                                   {"lampe", 15000}, {"frigo", 300000}, {"tele", 250000}};
    const auto a = marketListings(t, 1, furniture, people, nlohmann::json::array());
    const auto b = marketListings(t, 3, furniture, people, nlohmann::json::array());
    CHECK(a.size() == 6 && b.size() == 6 && a[0].id == b[0].id && a[0].price == b[0].price);
    for (const auto& l : a) {
        long long neuf = 0;
        for (const auto& [id, p] : furniture) {
            if (id == l.furniture) neuf = p;
        }
        CHECK(l.price >= neuf * 0.5 && l.price <= neuf * 0.85 && !l.sellerName.empty());
    }
    const auto c = marketListings(t, 1, furniture, people, nlohmann::json::array({a[0].id}));
    CHECK(c.size() == 5);
    CHECK(marketListings(t, 4, furniture, people, nlohmann::json::array())[0].id != a[0].id);

    if (failures == 0) std::printf("palabre : OK\n");
    return failures == 0 ? 0 : 1;
}
