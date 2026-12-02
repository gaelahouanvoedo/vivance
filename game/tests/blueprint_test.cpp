// Tests du plan de construction (build::Blueprint) : murs, pièces, ouvertures, meubles, sauvegarde.
#include "build/Blueprint.hpp"
#include "build/NavGrid.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "build/StarterHouse.hpp"

#include <map>

#include <cstdio>

using namespace afl::game::build;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

void fourWallsMakeARoom() {
    Blueprint b(10, 10);
    CHECK(b.addRoom(2, 2, 6, 7) == 18);  // 2 × 4 + 2 × 5 arêtes
    const auto rooms = b.rooms();
    CHECK(rooms.size() == 1);
    CHECK(rooms.size() == 1 && rooms[0].cells.size() == 20);  // 4 × 5 cases
    CHECK(b.roomMap()[0] == -1);                              // le coin du terrain est dehors
}

void anOpenWallIsNotARoom() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    CHECK(b.removeWall({3, 2, true}));
    CHECK(b.rooms().empty());
}

void aDoorKeepsTheRoom() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    CHECK(b.setOpening({3, 6, true}, Opening::Door));
    CHECK(b.rooms().size() == 1);
    CHECK(!b.setOpening({3, 6, true}, Opening::Window));  // déjà une porte
    CHECK(!b.setOpening({0, 0, true}, Opening::Door));    // pas de mur ici
}

void wallsSplitRooms() {
    Blueprint b(12, 10);
    b.addRoom(1, 1, 9, 7);
    b.addWallLine(5, 1, 5, 7);  // cloison
    CHECK(b.rooms().size() == 2);
}

void wallsAlongTheLotEdgeCloseRooms() {
    Blueprint b(6, 6);
    b.addRoom(0, 0, 6, 6);
    CHECK(b.rooms().size() == 1);
}

void furnitureRespectsWallsAndOthers() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    const Furniture bed{"bed_single", 3, 3, 0, 1, 2};
    CHECK(b.place(bed));
    CHECK(!b.place({"bed_single", 3, 4, 0, 1, 2}));  // chevauche le premier lit
    CHECK(!b.place({"bed_single", 5, 3, 1, 1, 2}));  // traverserait le mur x = 6
    CHECK(!b.place({"bed_single", 9, 9, 0, 1, 2}));  // hors du terrain
    CHECK(b.furnitureAt(3, 4) == 0);
    CHECK(b.removeFurniture(0) && b.furniture().empty());
}

void saveAndReloadAreIdentical() {
    Blueprint b(16, 20);
    b.addRoom(4, 6, 10, 12);
    b.setOpening({6, 12, true}, Opening::Door);
    b.setOpening({4, 8, false}, Opening::Window);
    b.place({"bed_single", 5, 7, 1, 1, 2});
    const Blueprint copy = Blueprint::fromJson(b.toJson());
    CHECK(copy.toJson() == b.toJson());
    CHECK(copy.rooms().size() == 1);
}

void housesStartWithTheirOuterWalls() {
    const Blueprint b = Blueprint::fromHouse(16, 20, 8, 7);
    CHECK(b.rooms().size() == 1);
    int doors = 0;
    for (const auto& w : b.walls()) doors += w.opening == Opening::Door;
    CHECK(doors == 1);
}

} // namespace

// --- revêtements et modèles d'ouvertures
void paintFloorsAndStylesAreSaved() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    CHECK(b.setOpening({3, 6, true}, Opening::Door, "door_lavender"));
    CHECK(b.paintWall({3, 2, true}, 1, "paint_mint"));    // face intérieure du mur du haut
    CHECK(!b.paintWall({3, 2, true}, 1, "paint_mint"));   // déjà peint : rien ne change
    const auto sides = b.roomWallSides(0);
    CHECK(sides.size() == 16);                             // 4 × 4 faces intérieures
    CHECK(b.setFloor(3, 3, "floor_oak"));
    const Blueprint copy = Blueprint::fromJson(nlohmann::json::parse(b.toJson().dump()));
    CHECK(copy.wall({3, 6, true}) && copy.wall({3, 6, true})->style == "door_lavender");
    CHECK(copy.wall({3, 2, true}) && copy.wall({3, 2, true})->paint[1] == "paint_mint");
    CHECK(copy.floor(3, 3) == "floor_oak");
    CHECK(copy.floor(4, 4).empty());
}

// --- maisons livrées aménagées
glm::ivec2 furnitureSize(const std::string& id) {
    static const std::map<std::string, glm::ivec2> sizes{
        {"bed_single", {1, 2}}, {"bed_double", {2, 2}}, {"nightstand", {1, 1}}, {"wardrobe", {2, 1}}, {"dresser", {1, 1}},
        {"plant", {1, 1}}, {"toilet", {1, 1}}, {"shower", {1, 1}}, {"bathroom_sink", {1, 1}}, {"fridge", {1, 1}},
        {"stove", {1, 1}}, {"kitchen_sink", {1, 1}}, {"kitchen_counter", {1, 1}}, {"dining_table", {2, 1}},
        {"chair", {1, 1}}, {"sofa", {3, 1}}, {"coffee_table", {2, 1}}, {"tv_stand", {2, 1}}, {"armchair", {1, 1}},
        {"floor_lamp", {1, 1}}};
    const auto it = sizes.find(id);
    return it != sizes.end() ? it->second : glm::ivec2(0);
}

void starterHousesAreFurnishedAndWalkable() {
    // Les maisons de Lilas-sur-Mer : (largeur, profondeur, chambres, salles de bain).
    const int houses[][4] = {{8, 7, 1, 1}, {8, 8, 1, 1}, {9, 8, 2, 1}, {11, 8, 2, 1}, {12, 9, 3, 2}, {13, 10, 4, 3}, {13, 11, 5, 4}};
    for (const auto& h : houses) {
        const Blueprint b = furnishedHouse({16, 20, h[0], h[1], 0, 0, h[2], h[3]}, furnitureSize);
        const auto rooms = b.rooms();
        CHECK(rooms.size() >= 3);  // au moins une chambre, une salle de bain et la pièce de vie
        int beds = 0, toilets = 0, stoves = 0;
        for (const auto& f : b.furniture()) {
            beds += f.id.rfind("bed", 0) == 0;
            toilets += f.id == "toilet";
            stoves += f.id == "stove";
        }
        CHECK(beds >= 1);
        CHECK(toilets >= 1);
        CHECK(stoves == 1);
        // Tout est accessible depuis la porte d'entrée.
        const NavGrid nav(b);
        const Cell entrance{(16 - h[0]) / 2 + h[0] / 2, (20 - h[1]) / 2 + h[1], 0};
        for (size_t i = 0; i < b.furniture().size(); ++i) CHECK(nav.approach(static_cast<int>(i), entrance).has_value());
        CHECK(!b.floor((16 - h[0]) / 2 + 1, (20 - h[1]) / 2 + 1).empty());  // sols posés
    }
}

// --- navigation des personnages
void noDoorNoWayOut() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    const NavGrid nav(b);
    CHECK(!nav.path({3, 3}, {8, 8}).has_value());  // pièce fermée, sans porte
}

void doorsLetPeopleThroughWindowsDont() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    b.setOpening({3, 6, true}, Opening::Window);
    CHECK(!NavGrid(b).path({3, 3}, {3, 8}).has_value());
    b.setOpening({4, 6, true}, Opening::Door);
    const auto route = NavGrid(b).path({3, 3}, {3, 8});
    CHECK(route.has_value());
    bool throughDoor = false;
    for (size_t i = 0; route && i + 1 < route->size(); ++i) throughDoor |= (*route)[i] == Cell{4, 5, 0} && (*route)[i + 1].z == 6;
    CHECK(throughDoor);
}

void furnitureBlocksAndIsApproachedFromTheFront() {
    Blueprint b(10, 10);
    CHECK(b.place({"bed_single", 3, 3, 0, 1, 2}));  // dos vers -Z : on l'aborde par +Z
    const NavGrid nav(b);
    CHECK(!nav.walkable({3, 4}));
    const auto spot = nav.approach(0, {7, 7});
    CHECK((spot.has_value() && *spot == Cell{3, 5, 0}));
    CHECK(nav.path({7, 7}, {3, 4}, 0).has_value());  // le lit visé peut être atteint pour s'y coucher
    CHECK(!nav.path({7, 7}, {3, 4}).has_value());
}

// Cour commune : le studio d'un voisin est fermé (on n'y marche pas, ses meubles sont hors d'atteinte), le reste est ouvert.
void neighboursStudiosAreClosed() {
    Blueprint b(10, 10);
    b.addRoom(2, 2, 6, 6);
    b.setOpening({4, 6, true}, Opening::Door);
    b.place({"desk", 2, 2, 0, 2, 1, 0});
    NavGrid nav(b);
    CHECK(nav.path({4, 8}, {3, 4}).has_value());
    CHECK(nav.approach(0, {4, 8}).has_value());
    nav.close(2, 2, 6, 6);
    CHECK(nav.closed({3, 4, 0}) && !nav.walkable({3, 4, 0}));
    CHECK(!nav.path({4, 8}, {3, 4}).has_value());
    CHECK(!nav.approach(0, {4, 8}).has_value());
    CHECK(nav.path({0, 0}, {9, 9}).has_value());  // on contourne le studio par dehors
}

void diagonalsNeverCutWallCorners() {
    Blueprint b(10, 10);
    b.addWallLine(5, 0, 5, 5);  // mur vertical x = 5, de z = 0 à 5
    const NavGrid nav(b);
    CHECK(!nav.canStep({4, 4}, {5, 5}));   // couperait le bout du mur
    CHECK(nav.canStep({4, 5}, {5, 6}));
    const auto route = nav.path({4, 2}, {6, 2});
    CHECK(route.has_value() && route->size() >= 7);  // contourne le mur par le bas
}

void stairsLinkTwoLevels() {
    Blueprint b(12, 12);
    b.setLevels(2);
    b.addRoom(1, 1, 9, 9);  // rez-de-chaussée
    // Étage : mêmes murs, au niveau 1.
    Blueprint copy = Blueprint::fromJson([&] {
        auto j = b.toJson();
        auto walls = j["walls"];
        for (auto w : walls) {
            w["l"] = 1;
            j["walls"].push_back(w);
        }
        return j;
    }());
    b = copy;
    CHECK(b.levels() == 2);
    CHECK(b.rooms(1).size() == 1);
    CHECK(b.addStair({2, 6, 0, 0, 4}));       // marches (2, 6) (2, 5) (2, 4) (2, 3) ; sortie (2, 2) à l'étage
    CHECK(!b.addStair({2, 6, 0, 1, 4}));      // pas de niveau 2 au-dessus
    CHECK(b.stairAt(2, 4, 0) == 0 && b.stairAt(2, 4, 1) == 0 && b.stairAt(3, 4, 0) < 0);
    CHECK(!b.hasFloor(2, 4, 1));              // trémie
    CHECK(b.hasFloor(5, 5, 1) && !b.hasFloor(10, 10, 1));  // plancher dans la maison, pas dehors à l'étage
    CHECK(!b.canPlace({"chair", 2, 5, 0, 1, 1, 0}));       // pas de meuble sur l'escalier
    CHECK(!b.canPlace({"chair", 2, 5, 0, 1, 1, 1}));       // ni dans la trémie
    CHECK(b.canPlace({"bed_single", 6, 3, 0, 1, 2, 1}));   // un lit à l'étage
    CHECK(!b.canPlace({"chair", 10, 10, 0, 1, 1, 1}));     // pas dans le vide
    const Stair& st = b.stairs()[0];
    CHECK(std::abs(st.rise(2.5f, 7.0f) - 0.0f) < 1e-4f && std::abs(st.rise(2.5f, 3.0f) - 1.0f) < 1e-4f);
    CHECK(std::abs(st.rise(2.5f, 5.0f) - 0.5f) < 1e-4f);
    // Girons sous les pieds : 3 m d'étage -> 18 marches ; marche par marche, jamais sous la rampe.
    CHECK(Stair::stepCount(3.0f) == 18 && Stair::stepCount(0.3f) == 4);
    CHECK(st.treadRise(2.5f, 7.2f, 3.0f) == 0.0f);                                 // avant la première marche
    CHECK(std::abs(st.treadRise(2.5f, 6.95f, 3.0f) - 1.0f / 18.0f) < 1e-4f);       // sur la première
    CHECK(std::abs(st.treadRise(2.5f, 3.0f, 3.0f) - 1.0f) < 1e-4f);                // en haut
    for (float z = 6.99f; z > 3.0f; z -= 0.05f) {
        const float ramp = st.rise(2.5f, z), tread = st.treadRise(2.5f, z, 3.0f);
        CHECK(tread >= ramp - 1e-4f && tread - ramp <= 1.0f / 18.0f + 1e-4f);
    }

    const NavGrid nav(b);
    const auto up = nav.path({5, 7, 0}, {6, 5, 1});
    CHECK(up.has_value());
    bool climbed = false;  // passe par la dernière marche puis la sortie, au niveau du dessus
    for (size_t i = 0; up && i + 1 < up->size(); ++i) {
        climbed |= (*up)[i] == Cell{2, 3, 0} && (*up)[i + 1] == Cell{2, 2, 1};
    }
    CHECK(climbed);
    const auto down = nav.path({6, 5, 1}, {5, 7, 0});
    CHECK((down.has_value() && down->back() == Cell{5, 7, 0}));
    CHECK(!nav.canStep({3, 4, 0}, {2, 4, 0}));   // pas d'entrée par le côté de l'escalier
    CHECK(!nav.canStep({3, 7, 0}, {2, 6, 0}));   // ni en diagonale
    CHECK(nav.canStep({2, 7, 0}, {2, 6, 0}));    // par l'entrée, dans l'axe
    CHECK(!nav.walkable({2, 4, 1}));             // la trémie
    CHECK(!nav.walkable({10, 10, 1}));           // dehors, à l'étage
    // Sauvegarde : niveaux, escalier, murs et meubles de l'étage relus à l'identique.
    b.place({"bed_single", 6, 3, 0, 1, 2, 1});
    b.setFloor(6, 6, "wood", 1);
    const Blueprint again = Blueprint::fromJson(b.toJson());
    CHECK(again.toJson() == b.toJson());
    CHECK(again.levels() == 2 && again.stairs().size() == 1 && again.furniture().back().level == 1);
    CHECK(again.floor(6, 6, 1) == "wood" && again.floor(6, 6, 0).empty());
}

// Maisons modélisées (data/houses/*.json : villa, duplex...) : chaque meuble se pose là où il est, chaque porte a ses
// deux côtés libres, et tout s'atteint à pied depuis la rue, y compris à l'étage (par l'escalier).
void modelledHousesAreFurnishedAndWalkable() {
    const std::filesystem::path folder = std::filesystem::path(AFL_SOURCE_DIR) / "data" / "houses";
    int houses = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".json") continue;
        ++houses;
        const std::string name = entry.path().stem().string();
        std::ifstream in(entry.path());
        const Blueprint house = Blueprint::fromJson(nlohmann::json::parse(in));
        CHECK(house.levels() >= 1);
        Blueprint empty = house;  // même plan, meubles reposés un à un
        while (!empty.furniture().empty()) empty.removeFurniture(0);
        for (const Furniture& f : house.furniture()) {
            const bool placed = empty.place(f);
            if (!placed) std::printf("  %s : meuble impossible a poser : %s (%d, %d) niveau %d\n", name.c_str(), f.id.c_str(), f.x, f.z, f.level);
            CHECK(placed);
        }
        const NavGrid nav(house);
        for (const WallSegment& w : house.walls()) {
            if (w.opening != Opening::Door) continue;
            const Edge& e = w.edge;
            const Cell a{e.x, e.z, e.level};
            const Cell b = e.horizontal ? Cell{e.x, e.z - 1, e.level} : Cell{e.x - 1, e.z, e.level};
            for (const Cell& c : {a, b}) {
                const bool free = !nav.inside(c) || (nav.walkable(c) && nav.stairOf(c) < 0);
                if (!free) std::printf("  %s : porte bouchee (%d, %d) niveau %d, case (%d, %d)\n", name.c_str(), e.x, e.z, e.level, c.x, c.z);
                CHECK(free);
            }
        }
        // Depuis la rue : le portail (parcelle clôturée), sinon le coin de la parcelle côté rue.
        const Cell street = nav.exitToward({0.0f, static_cast<float>(house.depth())});
        if (house.fenced()) {
            CHECK(!nav.walkable({0, house.depth() - 1, 0}) || street.x == 0);  // la clôture ne se traverse pas
            CHECK(nav.walkable(street));
        }
        // Dehors, toute case où l'on peut marcher (terrasses, balcons, cour) se rejoint depuis la rue (dans les pièces,
        // un recoin vide entre deux meubles est permis).
        for (int lv = 0; lv < house.levels(); ++lv) {
            const auto rooms = house.roomMap(lv);
            for (int z = 0; z < house.depth(); ++z) {
                for (int x = 0; x < house.width(); ++x) {
                    const Cell c{x, z, lv};
                    if (!nav.walkable(c) || c == street || rooms[static_cast<size_t>(z * house.width() + x)] >= 0) continue;
                    const bool ok = nav.path(street, c).has_value();
                    if (!ok) std::printf("  %s : case inaccessible (%d, %d) niveau %d\n", name.c_str(), x, z, lv);
                    CHECK(ok);
                }
            }
        }
        for (size_t i = 0; i < house.furniture().size(); ++i) {
            const bool reachable = nav.approach(static_cast<int>(i), street).has_value();
            if (!reachable) {
                const Furniture& f = house.furniture()[i];
                std::printf("  %s : meuble inaccessible : %s (%d, %d) niveau %d\n", name.c_str(), f.id.c_str(), f.x, f.z, f.level);
            }
            CHECK(reachable);
        }
    }
    CHECK(houses >= 3);
}

int main() {
    fourWallsMakeARoom();
    anOpenWallIsNotARoom();
    aDoorKeepsTheRoom();
    wallsSplitRooms();
    wallsAlongTheLotEdgeCloseRooms();
    furnitureRespectsWallsAndOthers();
    saveAndReloadAreIdentical();
    housesStartWithTheirOuterWalls();
    paintFloorsAndStylesAreSaved();
    starterHousesAreFurnishedAndWalkable();
    noDoorNoWayOut();
    doorsLetPeopleThroughWindowsDont();
    furnitureBlocksAndIsApproachedFromTheFront();
    diagonalsNeverCutWallCorners();
    neighboursStudiosAreClosed();
    stairsLinkTwoLevels();
    modelledHousesAreFurnishedAndWalkable();
    if (failures == 0) std::puts("Plan de construction : tous les tests passent");
    return failures == 0 ? 0 : 1;
}
