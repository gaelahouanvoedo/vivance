// Objets tenus : doigts qui s'arrêtent à la surface (afl::grip), gréement des objets (points d'attache, formes),
// placement dans la paume, conversion des unités, vrai data/tuning/props.xml.
#include "live/HeldProps.hpp"

#include <array>
#include <cmath>
#include <cstdio>

#include <glm/gtc/matrix_transform.hpp>

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::printf("ECHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)
bool near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) < eps; }
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) { return glm::length(a - b) < eps; }

afl::HandContact box(const glm::vec3& center, const glm::vec3& half) {
    afl::HandContact c;
    c.frame = glm::translate(glm::mat4(1.0f), center);
    c.half = half;
    c.palmSpace = false;
    return c;
}
}  // namespace

using namespace afl;
using namespace afl::game::live;

int main() {
    // --- Distances aux formes
    const HandContact slab = box({0.0f, 0.0f, 0.04f}, {0.05f, 0.05f, 0.015f});  // face du dessous à z = 0,025
    CHECK(near(grip::distance(slab, {0.0f, 0.0f, 0.0f}), 0.025f));
    CHECK(grip::distance(slab, {0.0f, 0.0f, 0.04f}) == 0.0f);  // dedans
    HandContact can;
    can.shape = HandContact::Shape::Cylinder;
    can.half = {0.03f, 0.05f, 0.03f};
    CHECK(near(grip::distance(can, {0.05f, 0.0f, 0.0f}), 0.02f));   // à 2 cm de la paroi
    CHECK(near(grip::distance(can, {0.0f, 0.08f, 0.0f}), 0.03f));   // au-dessus du couvercle
    CHECK(near(grip::distance(can, {0.03f, 0.0f, 0.03f}), std::sqrt(2.0f) * 0.03f - 0.03f));  // rond, pas carré

    // --- Doigt tendu le long de Y (3 phalanges de 3 cm, 1 cm de rayon) qui se plie vers +Z autour de X.
    const glm::vec3 axis{1.0f, 0.0f, 0.0f};
    const std::array<float, 3> radii{0.01f, 0.01f, 0.008f};
    const std::array<glm::vec3, 4> straight{glm::vec3(0, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0.06f, 0), glm::vec3(0, 0.09f, 0)};
    const std::array<float, 3> fist{55.0f, 70.0f, 45.0f};
    const auto gap = [&](const std::array<glm::vec3, 4>& finger, const HandContact& shape) {  // < 0 : dans l'objet
        float closest = 1.0f;
        for (size_t s = 0; s < 3; ++s) {
            for (int k = 0; k <= 20; ++k) {
                const glm::vec3 p = glm::mix(finger[s], finger[s + 1], static_cast<float>(k) / 20.0f);
                closest = std::min(closest, grip::distance(shape, p) - radii[s]);
            }
        }
        return closest;
    };
    {
        // Sans objet : la fermeture voulue, entière ; la pose suit les angles.
        CHECK(grip::close(straight, radii, axis, fist, {}) == fist);
        const auto bent = grip::pose(straight, axis, {90.0f, 0.0f, 0.0f});
        CHECK(near(bent[3], {0.0f, 0.0f, 0.09f}));
    }
    {
        // Une planche juste au-dessus du doigt (éponge tenue à plat) : il se ferme jusqu'à elle, sans la traverser.
        const std::array<HandContact, 1> shapes{slab};
        const auto a = grip::close(straight, radii, axis, fist, shapes);
        const auto finger = grip::pose(straight, axis, a);
        CHECK(a[0] > 1.0f && a[0] < fist[0]);
        CHECK(grip::touching(finger, radii, 0, shapes) < 0);
        // Au contact (à moins de 2 mm) : pas d'écart visible entre le doigt et l'objet, pas d'enfoncement.
        const float g = gap(finger, slab);
        CHECK(g > -0.001f && g < 0.002f);
    }
    {
        // Un manche fin en travers contre la base des doigts (poing sur une brosse) : la base s'arrête dessus, la suite
        // s'enroule autour et passe de l'autre côté.
        const HandContact handle = box({0.0f, 0.006f, 0.022f}, {0.06f, 0.006f, 0.006f});
        const std::array<HandContact, 1> shapes{handle};
        const auto a = grip::close(straight, radii, axis, {80.0f, 90.0f, 60.0f}, shapes);
        const auto finger = grip::pose(straight, axis, a);
        CHECK(grip::touching(finger, radii, 0, shapes) < 0);
        CHECK(gap(finger, handle) > -0.001f);
        CHECK(a[1] > 30.0f);           // enroulé
        CHECK(finger[3].z > 0.028f);   // le bout passe de l'autre côté du manche
    }
    {
        // Doigt posé un peu dans l'objet par l'animation (bout contre une planche) : il peut se fermer, sans s'enfoncer.
        const HandContact over = box({0.0f, 0.04f, 0.017f}, {0.05f, 0.05f, 0.008f});  // dessous à z = 0,009 < rayon
        const std::array<HandContact, 1> shapes{over};
        const float before = grip::clearance(straight, radii, 0, shapes, nullptr);
        CHECK(before < 0.0f);
        const auto a = grip::close(straight, radii, axis, fist, shapes);
        CHECK(grip::clearance(grip::pose(straight, axis, a), radii, 0, shapes, nullptr) >= before - 1e-4f);
        // Planche juste sous le doigt (côté opposé à la flexion) : rien ne l'empêche de se fermer entièrement.
        const HandContact under = box({0.0f, 0.04f, -0.0145f}, {0.05f, 0.05f, 0.005f});
        const std::array<HandContact, 1> below{under};
        const auto b = grip::close(straight, radii, axis, fist, below);
        CHECK(near(b[0], fist[0], 0.5f) && near(b[1], fist[1], 0.5f) && near(b[2], fist[2], 0.5f));
    }

    // --- Gréement : objet sans nœuds (ancienne convention) : paume à l'origine, X pouce, Y glTF = hors de la paume.
    {
        const PropRig rig = makeRig({}, {-0.03f, 0.0f, -0.03f}, {0.03f, 0.1f, 0.03f});
        CHECK(!rig.authored);
        CHECK(rig.shapes.size() == 1 && rig.shapes[0].shape == HandContact::Shape::Cylinder);  // verre : rond
        const glm::mat4 p = inPalm(rig, 'r');
        CHECK(near(glm::vec3(p * glm::vec4(1, 0, 0, 0)), {1, 0, 0}));   // X de l'objet -> pouce
        CHECK(near(glm::vec3(p * glm::vec4(0, 1, 0, 0)), {0, 0, 1}));   // Y glTF -> hors de la paume
        CHECK(near(glm::vec3(p * glm::vec4(0, 0, 1, 0)), {0, -1, 0}));  // Z glTF -> vers le poignet
        const PropRig flat = makeRig({}, {-0.1f, 0.0f, -0.02f}, {0.1f, 0.01f, 0.02f});
        CHECK(flat.shapes[0].shape == HandContact::Shape::Box);
    }
    // --- Gréement Blender : empty « grip » en (0 ; -0,012 ; -0,03) (Blender, Z en haut) -> glTF (0 ; -0,03 ; 0,012).
    {
        const glm::mat4 grip = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.03f, 0.012f));
        // Cube de contact 6 × 2 × 1 cm centré à l'origine (échelles Blender 0,03 / 0,01 / 0,005 -> glTF 0,03 / 0,005 / 0,01).
        const glm::mat4 contact = glm::scale(glm::mat4(1.0f), glm::vec3(0.03f, 0.005f, 0.01f));
        const PropRig rig = makeRig({{"grip", grip}, {"contact", contact}}, glm::vec3(-0.1f), glm::vec3(0.1f));
        CHECK(rig.authored);
        const glm::mat4 p = inPalm(rig, 'r');
        // Le point d'attache tombe sur l'origine de la paume ; l'objet est 3 cm plus loin hors de la paume, 1,2 cm vers
        // les doigts.
        CHECK(near(glm::vec3(p * glm::vec4(0.0f, -0.03f, 0.012f, 1.0f)), glm::vec3(0.0f)));
        CHECK(near(glm::vec3(p * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)), {0.0f, 0.012f, 0.03f}));
        CHECK(near(holdPoint(rig), glm::vec3(0.0f)));
        CHECK(near(rig.shapes[0].half, {0.03f, 0.005f, 0.01f}));
        // Main gauche : demi-tour dans le plan de la paume, toujours 3 cm hors de la paume.
        const glm::mat4 l = inPalm(rig, 'l');
        CHECK(near(glm::vec3(l * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)), {0.0f, -0.012f, 0.03f}));
        // Formes dans le repère de la paume d'un enfant (échelle 0,6 : 1 m = 1/0,6 unité du squelette).
        const auto c = contactsOf(rig, p, 1.0f / 0.6f, true);
        CHECK(c.size() == 1 && c[0].palmSpace);
        CHECK(near(glm::vec3(c[0].frame[3]), glm::vec3(0.0f, 0.012f, 0.03f) / 0.6f));
        CHECK(near(c[0].half, glm::vec3(0.03f, 0.005f, 0.01f) / 0.6f));
        // Cylindre : rayon = échelle X, demi-hauteur = échelle Y glTF (Z de l'empty).
        // Suffixe de Blender ignoré.
        CHECK(makeRig({{"grip.003", grip}}, glm::vec3(-0.1f), glm::vec3(0.1f)).authored);
        const PropRig cyl = makeRig({{"contact_cyl_corps", glm::scale(glm::mat4(1.0f), glm::vec3(0.04f, 0.1f, 0.04f))}}, glm::vec3(-1), glm::vec3(1));
        CHECK(cyl.shapes[0].shape == HandContact::Shape::Cylinder && near(cyl.shapes[0].half.x, 0.04f) && near(cyl.shapes[0].half.y, 0.1f));
    }

    // --- Vrai props.xml : chaque objet tenu par une interaction a sa prise ; l'arrosoir pend, la manette à deux mains.
    {
        const auto tuning = loadGripTuning(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "props.xml");
        for (const char* id : {"sponge", "toothbrush", "wooden_spoon", "knife", "fork", "phone", "controller", "baby", "barbell",
                               "glass", "plate", "snack", "watering_can"}) {
            if (!tuning.contains(id)) std::printf("ECHEC : prise « %s » absente de props.xml\n", id), ++failures;
        }
        if (tuning.contains("watering_can")) CHECK(tuning.at("watering_can").hold == Hold::Hang);
        if (tuning.contains("glass")) CHECK(tuning.at("glass").hold == Hold::Wrap);
        if (tuning.contains("controller")) CHECK(tuning.at("controller").hold == Hold::Both && tuning.at("controller").reach);
        if (tuning.contains("snack")) CHECK(tuning.at("snack").hold == Hold::Rim);
    }

    if (failures == 0) std::printf("Objets tenus : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
