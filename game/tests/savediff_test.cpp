// Tests du comparateur de sauvegardes (contrôle « sauvegarder puis recharger = identique »).
#include "SaveDiff.hpp"

#include <cstdio>

using afl::game::diffSaves;

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

bool mentions(const std::vector<std::string>& lines, const std::string& text) {
    for (const auto& l : lines) {
        if (l.find(text) != std::string::npos) return true;
    }
    return false;
}
} // namespace

int main() {
    const nlohmann::json a = {{"updated_at", "x"}, {"money", 100}, {"sims", {{{"name", "Ama"}, {"needs", {{"hunger", 62.4}}}}}},
                              {"queue", {1, 2, 3}}, {"gone", true}};
    // Identique (la date d'écriture ignorée ; 100 et 100.0 égaux ; écart d'arrondi toléré).
    nlohmann::json same = a;
    same["updated_at"] = "y";
    same["money"] = 100.0;
    same["sims"][0]["needs"]["hunger"] = 62.4 + 1e-9;
    CHECK(diffSaves(a, same, {"updated_at"}).empty());
    // Une valeur changée, une clé disparue, une apparue, un tableau raccourci : chaque différence avec son chemin.
    nlohmann::json b = a;
    b["sims"][0]["needs"]["hunger"] = 61.0;
    b.erase("gone");
    b["extra"] = 1;
    b["queue"] = {1, 2};
    const auto d = diffSaves(a, b, {"updated_at"});
    CHECK(mentions(d, "sims[0].needs.hunger : 62.4 -> 61"));
    CHECK(mentions(d, "gone : disparu"));
    CHECK(mentions(d, "extra : apparu"));
    CHECK(mentions(d, "queue : taille 3 -> 2"));
    CHECK(d.size() == 4);
    // Limite du rapport.
    CHECK(diffSaves(a, b, {"updated_at"}, 1e-6, 2).size() == 2);
    if (failures == 0) std::printf("Comparateur de sauvegardes : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
