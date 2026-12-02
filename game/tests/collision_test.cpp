// Collisions du terrain (build/Collision) : murs, portes, meubles, glissement le long d'un mur, trajets en ligne droite.
#include "build/Collision.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::printf("ECHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)
}  // namespace

using namespace afl::game::build;

int main() {
    constexpr float r = 0.22f;
    // Une pièce de 4 × 4 avec une porte au milieu du mur du bas, un meuble de 2 × 1 dans un coin.
    Blueprint bp(8, 8);
    bp.addRoom(2, 2, 6, 6);
    CHECK(bp.setOpening(Edge{3, 6, true, 0}, Opening::Door));
    CHECK(bp.place(Furniture{"sofa", 2, 2, 0, 2, 1, 0}));
    const CollisionWorld world = CollisionWorld::fromBlueprint(bp, [](int) { return true; });

    // Au milieu d'une case libre : rien.
    CHECK(!world.overlaps({4.5f, 4.5f}, r, 0));
    // Collé au mur du haut (z = 2) : touché ; repoussé dans la pièce, au-delà de l'épaisseur du mur.
    CHECK(world.overlaps({4.5f, 2.1f}, r, 0));
    const glm::vec2 out = world.resolve({4.5f, 2.1f}, r, 0);
    CHECK(out.y >= 2.0f + CollisionWorld::kWallHalf + r - 1e-3f);
    CHECK(std::abs(out.x - 4.5f) < 1e-3f);  // glisse sans dévier le long du mur
    // Autre niveau : le mur n'existe pas.
    CHECK(!world.overlaps({4.5f, 2.1f}, r, 1));

    // La porte (arête 3..4 sur z = 6) laisse passer en ligne droite ; le mur à côté, non.
    CHECK(world.clearPath({3.5f, 5.5f}, {3.5f, 6.5f}, r, 0));
    CHECK(!world.clearPath({4.5f, 5.5f}, {4.5f, 6.5f}, r, 0));
    // Couper l'angle de la porte en diagonale touche le montant.
    CHECK(!world.clearPath({4.6f, 5.4f}, {3.0f, 6.9f}, r, 0));

    // Le canapé (cases 2..3 × 2) bloque ; on peut l'ignorer (celui qui va s'y asseoir).
    CHECK(world.overlaps({3.0f, 2.5f}, r, 0));
    CHECK(!world.overlaps({3.0f, 2.5f}, r, 0, 0));
    // À côté du canapé, dans la case juste en dessous : libre.
    CHECK(!world.overlaps({3.0f, 3.5f}, r, 0));

    // Boîte tournée (battant de porte ouvert à 45°) : touchée sur sa diagonale, pas à côté.
    CollisionWorld leaves;
    leaves.add({{0.0f, 0.0f}, {0.45f, 0.03f}, 0.785398f, 0, -1});
    CHECK(leaves.overlaps({0.2f, 0.2f}, 0.1f, 0));
    CHECK(!leaves.overlaps({0.3f, -0.3f}, 0.1f, 0));

    // Coin de la pièce : repoussé par les deux murs à la fois.
    const glm::vec2 corner = world.resolve({2.05f, 5.95f}, r, 0);
    CHECK(!world.overlaps(corner, r, 0));

    // Emprise d'après la géométrie : un mur vertical (triangle debout) bloque ; un sol (au ras du sol) et un plafond (au-
    // dessus de la tête), non.
    Occupancy g;
    g.cell = 0.1f;
    g.width = 40;
    g.depth = 40;
    g.blocked.assign(1600, 0);
    g.rasterize({1.0f, 0.0f, 2.0f}, {3.0f, 0.0f, 2.0f}, {1.0f, 2.5f, 2.0f}, 0.5f, 1.7f);  // mur fin le long de z = 2
    g.rasterize({0.0f, 0.0f, 0.0f}, {4.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 4.0f}, 0.5f, 1.7f);  // sol
    g.rasterize({0.0f, 2.6f, 0.0f}, {4.0f, 2.6f, 0.0f}, {0.0f, 2.6f, 4.0f}, 0.5f, 1.7f);  // plafond
    CollisionWorld deco;
    deco.add(g);
    CHECK(deco.overlaps({1.5f, 2.1f}, r, 0));   // contre le mur
    CHECK(!deco.overlaps({1.5f, 3.0f}, r, 0));  // sur le sol, loin du mur : libre (ni sol ni plafond ne bloquent)
    CHECK(!deco.overlaps({3.6f, 2.0f}, r, 0));  // au-delà du bout du mur
    const glm::vec2 pushed = deco.resolve({1.5f, 2.15f}, r, 0);
    CHECK(!deco.overlaps(pushed, r, 0) && pushed.y > 2.15f);
    g.clearRect({1.0f, 1.9f}, {2.0f, 2.1f});  // passage dégagé (porte, escalier)
    CollisionWorld opened;
    opened.add(g);
    CHECK(!opened.overlaps({1.5f, 2.0f}, 0.2f, 0));

    if (failures == 0) std::printf("collision : tous les tests passent\n");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
