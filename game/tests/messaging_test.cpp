// Tests des messages entre personnages (sim::Messaging) : tuning, relations, messages spontanés et d'événements,
// réponses à choix (relation qui bouge, réaction du contact quand il est en ligne), message ignoré, premières
// phrases selon la relation, non-lus, sauvegarde.
#include "sim/Messaging.hpp"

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
    const MessagingTuning t = MessagingTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "messages.xml");
    CHECK(!t.templates.empty());
    CHECK(t.find("love_miss") != nullptr);
    CHECK(t.replies.count("question") == 1 && t.replies.at("question").size() == 3);
    CHECK(!t.openers.empty());
    // Relations d'après le lien.
    Bond b;
    CHECK(relationOf(nullptr, false) == "acquaintance");
    b.friendship = 30.0f;
    CHECK(relationOf(&b, false) == "friend");
    b.friendship = 60.0f;
    CHECK(relationOf(&b, false) == "close");
    CHECK(relationOf(&b, true) == "family");
    b.romance = 40.0f;
    CHECK(relationOf(&b, true) == "romance");

    SocialGraph graph;
    std::mt19937 rng(7);
    Messenger m;
    const std::vector<Contact> contacts{{"partner", "Awa", "", "romance", true}, {"bar", "Karim", "owner", "acquaintance", true}};
    // Au fil d'une journée, les contacts écrivent (l'amoureuse surtout), jamais deux fois de suite sans réponse.
    long long minute = 8 * 60;
    int received = 0;
    for (; minute < 22 * 60; ++minute) received += static_cast<int>(m.tick(t, minute, static_cast<int>(minute / 60), "me", contacts, {}, graph, rng).size());
    CHECK(received > 0);
    const Thread* love = m.find("me", "partner");
    CHECK(love != nullptr && !love->messages.empty());
    CHECK(m.unread("me") > 0);
    // Répondre tendrement à l'amoureuse (tirage favorable) : romance et amitié montent, sa réaction arrive ensuite.
    Thread& th = m.thread("me", "partner");
    th.pending = "love_miss";
    th.pendingSince = minute;
    const float before = graph.bond("me", "partner").romance;
    CHECK(m.reply(t, "me", "partner", "tender", minute, graph, 0.0f, rng));
    CHECK(graph.bond("me", "partner").romance > before);
    CHECK(m.find("me", "partner")->pending.empty());
    CHECK(!m.find("me", "partner")->reactionKey.empty());
    const std::string reaction = m.find("me", "partner")->reactionKey;
    CHECK(reaction == "react.affection.tender.good");
    // Hors ligne, sa réponse attend ; en ligne, elle arrive.
    std::vector<Contact> away = contacts;
    away[0].online = false;
    m.tick(t, minute + 60, 21, "me", away, {}, graph, rng);
    CHECK(!m.find("me", "partner")->reactionKey.empty());
    m.tick(t, minute + 61, 21, "me", contacts, {}, graph, rng);
    CHECK(m.find("me", "partner")->reactionKey.empty());
    CHECK(m.find("me", "partner")->messages.back().key == reaction);
    // Un message laissé sans réponse plus d'un jour : un peu d'amitié en moins, et il le dit.
    Thread& bar = m.thread("me", "bar");
    bar.pending = "owner_party";
    bar.pendingSince = 0;
    bar.reactionKey.clear();
    const float friendship = graph.bond("me", "bar").friendship;
    m.tick(t, 3000, 12, "me", contacts, {}, graph, rng);
    CHECK(graph.bond("me", "bar").friendship < friendship);
    CHECK(m.find("me", "bar")->messages.back().key == "react.ignored");
    // Événement : la paie, la famille félicite tout de suite.
    Messenger m2;
    const std::vector<Contact> fam{{"mum", "Ama", "", "family", true}};
    const auto got = m2.tick(t, 600, 10, "me", fam, {"salary"}, graph, rng);
    CHECK(got.size() == 1);
    CHECK(m2.find("me", "mum")->messages.back().key == "msg.ev_salary");
    // Premières phrases : « tu me manques » seulement à l'amoureuse.
    const auto toBar = m.choices(t, "me", Contact{"bar", "Karim", "owner", "acquaintance", true});
    bool missBar = false;
    for (const auto& c : toBar) missBar = missBar || c.id == "miss_you";
    CHECK(!missBar);
    Messenger m3;
    const auto toLove = m3.choices(t, "me", contacts[0]);
    bool missLove = false;
    for (const auto& c : toLove) missLove = missLove || c.id == "miss_you";
    CHECK(missLove);
    CHECK(m3.write(t, "me", contacts[0], "hello", 100, graph, 0.0f, rng));
    CHECK(m3.find("me", "partner")->messages.back().mine);
    // Sauvegarde : tout revient à l'identique.
    const Messenger back = Messenger::fromJson(m.toJson());
    CHECK(back.unread("me") == m.unread("me"));
    CHECK(back.find("me", "partner")->messages.size() == m.find("me", "partner")->messages.size());
    m.markRead("me", "partner");
    CHECK(m.find("me", "partner")->unread == 0);
    if (failures == 0) std::printf("messaging : OK\n");
    return failures == 0 ? 0 : 1;
}
