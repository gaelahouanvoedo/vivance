// Tests de la marche en ville (world::CityWalk) : les parcelles, la mer et le bord du monde sont fermés, les trottoirs
// ouverts, la chaussée praticable mais évitée ; un chemin relie deux maisons voisines sans traverser aucune parcelle ;
// le seuil d'un lieu est devant son entrée, côté rue ; Lilas-sur-Mer : de chaque maison, on rejoint à pied chaque lieu.
#include "world/CityWalk.hpp"

#include <cstdio>

#include <glm/geometric.hpp>

using afl::game::world::CityWalk;
using afl::game::world::Lot;
using afl::game::world::Neighborhood;
using afl::game::world::Polyline;

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

Lot lotAt(const char* id, glm::vec2 center, glm::vec2 size, const char* kind = "home") {
    Lot l;
    l.id = id;
    l.kind = kind;
    l.center = center;
    l.size = size;
    return l;
}

// Aucun point du chemin, ni entre deux points, dans une parcelle.
bool avoidsLots(const std::vector<glm::vec2>& path, const Neighborhood& hood) {
    for (size_t i = 1; i < path.size(); ++i) {
        for (int s = 0; s <= 40; ++s) {
            const glm::vec2 p = glm::mix(path[i - 1], path[i], static_cast<float>(s) / 40.0f);
            for (const Lot& l : hood.lots) {
                const glm::vec2 lo = l.center - l.size * 0.5f + 0.05f, hi = l.center + l.size * 0.5f - 0.05f;
                if (p.x > lo.x && p.x < hi.x && p.y > lo.y && p.y < hi.y) return false;
            }
        }
    }
    return true;
}
} // namespace

int main() {
    // Petite ville : une rue horizontale (z = 0, 6 m de large), deux maisons au nord, un lieu au sud, la mer à l'ouest.
    Neighborhood hood;
    hood.size = {100.0f, 60.0f};
    hood.seaX = -40.0f;
    Polyline street;
    street.points = {{-50.0f, 0.0f}, {50.0f, 0.0f}};
    street.width = 6.0f;
    hood.roads.push_back(street);
    hood.lots.push_back(lotAt("a", {-10.0f, -12.0f}, {14.0f, 14.0f}));
    hood.lots.push_back(lotAt("b", {10.0f, -12.0f}, {14.0f, 14.0f}));
    hood.lots.push_back(lotAt("parc", {0.0f, 14.0f}, {20.0f, 14.0f}, "public"));
    const CityWalk walk(hood);

    CHECK(walk.columns() == 200 && walk.rows() == 120);
    CHECK(!walk.walkable({-10.0f, -12.0f}));      // dans une maison
    CHECK(!walk.walkable({-45.0f, -4.0f}));       // la mer
    CHECK(!walk.walkable({60.0f, 0.0f}));         // hors du monde
    CHECK(walk.walkable({0.0f, -4.0f}));          // trottoir, au nord de la rue
    CHECK(walk.walkable({0.0f, 0.0f}) && walk.onRoad({0.0f, 0.0f}));
    CHECK(!walk.onRoad({0.0f, -4.0f}));
    CHECK(walk.lotAt({10.0f, -10.0f}) == 1);
    CHECK(walk.lotAt({0.0f, -3.5f}) == -1);
    CHECK(walk.clear({0.0f, -4.0f}, 0.26f));
    CHECK(!walk.clear({-2.95f, -10.0f}, 0.26f));  // collé à la maison « a » (bord à x = -3)

    // Entre les deux maisons (allée de 6 m), d'un devant de porte à l'autre : par le trottoir, sans traverser la rue.
    const auto between = walk.path({-10.0f, -4.0f}, {10.0f, -4.0f});
    CHECK(between.size() >= 2);
    CHECK(glm::distance(between.front(), glm::vec2(-10.0f, -4.0f)) < 1e-3f);
    CHECK(glm::distance(between.back(), glm::vec2(10.0f, -4.0f)) < 1e-3f);
    CHECK(avoidsLots(between, hood));
    bool crossed = false;
    for (const glm::vec2 p : between) crossed = crossed || walk.onRoad(p);
    CHECK(!crossed);
    CHECK(CityWalk::length(between) < 22.0f);

    // Du nord au sud : on traverse la rue, et seulement le temps de la traverser.
    const auto across = walk.path({-20.0f, -4.0f}, {-20.0f, 4.0f});
    CHECK(!across.empty() && avoidsLots(across, hood));
    CHECK(CityWalk::length(across) < 12.0f);

    // Derrière une maison (nord) depuis le sud : on contourne, jamais à travers.
    const auto around = walk.path({-10.0f, 4.0f}, {-10.0f, -25.0f});
    CHECK(!around.empty() && avoidsLots(around, hood));
    CHECK(CityWalk::length(around) > 29.0f);

    // Pas de chemin vers l'eau ou une parcelle.
    CHECK(walk.path({0.0f, -4.0f}, {-45.0f, -4.0f}).empty());
    CHECK(walk.path({0.0f, -4.0f}, {10.0f, -12.0f}).empty());

    // Seuil du parc : devant son bord côté rue (nord), hors de la parcelle.
    const auto step = walk.doorstep(2);
    CHECK(step.has_value());
    if (step) {
        CHECK(step->y < 7.0f && step->y > 3.0f);
        CHECK(walk.walkable(*step));
    }

    // Lilas-sur-Mer : de chaque maison, son seuil mène à pied au seuil de chaque autre parcelle.
    const auto all = Neighborhood::loadAll(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "neighborhoods.xml");
    CHECK(!all.empty());
    if (!all.empty()) {
        const Neighborhood& city = all.front();
        const CityWalk town(city);
        int homes = 0, unreachable = 0;
        for (size_t i = 0; i < city.lots.size(); ++i) {
            if (city.lots[i].kind != "home") continue;
            ++homes;
            const auto from = town.doorstep(static_cast<int>(i));
            CHECK(from.has_value());
            if (!from) continue;
            for (size_t j = 0; j < city.lots.size(); ++j) {
                if (j == i) continue;
                const auto to = town.doorstep(static_cast<int>(j));
                if (!to || town.path(*from, *to).empty()) {
                    ++unreachable;
                    std::fprintf(stderr, "  %s -> %s : pas de chemin à pied\n", city.lots[i].id.c_str(), city.lots[j].id.c_str());
                }
            }
        }
        CHECK(homes > 0);
        CHECK(unreachable == 0);
    }

    if (failures == 0) std::puts("citywalk : tous les tests passent");
    return failures == 0 ? 0 : 1;
}
