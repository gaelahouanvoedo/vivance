// Tests des sorties en ville : réseau routier (plus court chemin), tarifs du taxi, registre des transactions.
#include "sim/Ledger.hpp"
#include "sim/Transport.hpp"
#include "world/RoadNetwork.hpp"

#include <cmath>
#include <cstdio>

using namespace afl::game;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

bool near(float a, float b, float tolerance = 0.05f) {
    return std::abs(a - b) <= tolerance;
}

world::Polyline road(std::vector<glm::vec2> points, float width = 6.0f) {
    world::Polyline p;
    p.points = std::move(points);
    p.width = width;
    return p;
}

// Un quadrillage : deux avenues nord-sud, deux rues est-ouest.
std::vector<world::Polyline> grid() {
    return {road({{0, 0}, {0, 100}}), road({{100, 0}, {100, 100}}), road({{0, 0}, {100, 0}}), road({{0, 100}, {100, 100}})};
}

void crossingsBecomeNodes() {
    const world::RoadNetwork net(grid());
    CHECK(net.nodeCount() == 4);  // les quatre coins
    CHECK(net.edgeCount() == 4);
}

void shortestPathFollowsRoads() {
    const world::RoadNetwork net(grid());
    // D'un point près du coin sud-ouest au coin opposé : 200 m par les routes (pas 141 en diagonale).
    const auto r = net.route({-5, 2}, {105, 98});
    CHECK(r.found);
    CHECK(near(r.length, 2.0f + 100.0f + 98.0f));
    CHECK(r.points.size() >= 3);
}

void sameRoadGoesStraight() {
    const world::RoadNetwork net(grid());
    const auto r = net.route({-4, 20}, {3, 70});
    CHECK(r.found);
    CHECK(near(r.length, 50.0f));
}

void tJunctionIsConnected() {
    // Une rue qui s'arrête au bord d'une avenue (pas sur son axe) y est quand même raccordée.
    const world::RoadNetwork net({road({{0, -50}, {0, 50}}, 6.0f), road({{3, 0}, {80, 0}}, 8.0f)});
    const auto r = net.route({80, 2}, {0, -40});
    CHECK(r.found);
    CHECK(near(r.length, 80.0f + 40.0f, 0.5f));
}

void disconnectedRoadsHaveNoRoute() {
    const world::RoadNetwork net({road({{0, 0}, {0, 50}}), road({{100, 0}, {100, 50}})});
    CHECK(!net.route({0, 10}, {100, 10}).found);
}

sim::RideClass eco() {
    sim::RideClass c;
    c.id = "eco";
    c.base = 500;
    c.perKm = 200;
    c.perMinute = 20;
    c.minimum = 1000;
    c.seats = 4;
    c.speedKmh = 24.0f;
    return c;
}

void fareGrowsWithDistance() {
    sim::Transport t;
    const auto q = t.quote(eco(), 6.0, 2);
    CHECK(q.minutes == 15);  // 6 km à 24 km/h
    CHECK(q.price == 500 + 1200 + 300);
    CHECK(q.vehicles == 1);
    CHECK(t.quote(eco(), 10.0, 2).price > q.price);
}

void shortRideCostsTheMinimum() {
    sim::Transport t;
    CHECK(t.quote(eco(), 0.3, 1).price == 1000);
}

void priceIsRoundedUp() {
    sim::Transport t;
    t.rounding = 50;
    const auto q = t.quote(eco(), 3.33, 1);  // 500 + 666 + 9 × 20 = 1 346 -> 1 350
    CHECK(q.price == 1350);
}

void bigFamiliesNeedSeveralCars() {
    sim::Transport t;
    const auto q = t.quote(eco(), 6.0, 7);
    CHECK(q.vehicles == 2);
    CHECK(q.price == 2 * t.quote(eco(), 6.0, 4).price);
}

void pickupWaitStaysInRange() {
    sim::Transport t;
    t.pickupMinMinutes = 2;
    t.pickupMaxMinutes = 8;
    for (unsigned seed = 0; seed < 200; ++seed) {
        const int m = t.pickupMinutes(seed);
        CHECK(m >= 2 && m <= 8);
    }
}

void ledgerNeverChargesTwice() {
    nlohmann::json save = {{"money", 5000}};
    const sim::Transaction ride{"taxi-1", "taxi", "Taxi", "plage", -1500};
    CHECK(sim::applyTransaction(save, ride) == sim::LedgerResult::Applied);
    CHECK(sim::applyTransaction(save, ride) == sim::LedgerResult::Duplicate);
    CHECK(save["money"].get<long long>() == 3500);
    CHECK(save["transactions"].size() == 1);
}

void ledgerRefusesOverdraft() {
    nlohmann::json save = {{"money", 1000}};
    CHECK(sim::applyTransaction(save, {"taxi-2", "taxi", "Taxi", "plage", -1500}) == sim::LedgerResult::InsufficientFunds);
    CHECK(save["money"].get<long long>() == 1000);
    CHECK(!sim::hasTransaction(save, "taxi-2"));
    CHECK(sim::applyTransaction(save, {"vente-1", "revente", "Revente", "citron", 20000}) == sim::LedgerResult::Applied);
    CHECK(save["money"].get<long long>() == 21000);
}

void transactionIdsAreUnique() {
    CHECK(sim::newTransactionId("taxi") != sim::newTransactionId("taxi"));
}

} // namespace

int main() {
    crossingsBecomeNodes();
    shortestPathFollowsRoads();
    sameRoadGoesStraight();
    tJunctionIsConnected();
    disconnectedRoadsHaveNoRoute();
    fareGrowsWithDistance();
    shortRideCostsTheMinimum();
    priceIsRoundedUp();
    bigFamiliesNeedSeveralCars();
    pickupWaitStaysInRange();
    ledgerNeverChargesTwice();
    ledgerRefusesOverdraft();
    transactionIdsAreUnique();
    if (failures == 0) std::printf("Sorties en ville : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
