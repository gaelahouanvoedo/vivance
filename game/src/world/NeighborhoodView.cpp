#include "NeighborhoodView.hpp"
#include "LoadingPulse.hpp"
#include "LotFurniture.hpp"
#include "afl/renderer/Renderer.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <cmath>
#include <random>
#include <tuple>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <nlohmann/json.hpp>

#include "afl/core/Log.hpp"
#include "afl/renderer/SceneRenderer.hpp"
#include "afl/scene/ColorMesh.hpp"
#include "afl/scene/SkinnedModel.hpp"

namespace afl::game::world {
namespace {

// Distance d'un point à une ligne brisée.
float distanceToPolyline(glm::vec2 p, const std::vector<glm::vec2>& points) {
    float best = 1e9f;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const glm::vec2 a = points[i];
        const glm::vec2 ab = points[i + 1] - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - (a + ab * t)));
    }
    return best;
}

constexpr glm::vec4 kWhite{0.97f, 0.97f, 0.95f, 1.0f};
constexpr glm::vec4 kSand{0.95f, 0.88f, 0.70f, 1.0f};
constexpr glm::vec4 kPaving{0.91f, 0.88f, 0.83f, 1.0f};
constexpr glm::vec4 kWater{0.50f, 0.78f, 0.92f, 1.0f};

void flat(ColorMeshBuilder& b, glm::vec2 center, glm::vec2 size, float y, const glm::vec4& color) {
    const glm::vec2 lo = center - size * 0.5f;
    const glm::vec2 hi = center + size * 0.5f;
    b.quad({lo.x, y, lo.y}, {hi.x, y, lo.y}, {hi.x, y, hi.y}, {lo.x, y, hi.y}, color);
}

// Statue monumentale (repère de la ville) : socle à gradins, piédestal, deux silhouettes stylisées
// — un adulte qui montre l'horizon et un enfant à ses côtés.
void addStatue(ColorMeshBuilder& b, glm::vec2 c) {
    const glm::vec4 stone{0.90f, 0.86f, 0.78f, 1.0f};
    const glm::vec4 bronze{0.78f, 0.62f, 0.45f, 1.0f};
    b.cylinder({c.x, 0.0f, c.y}, 9.0f, 0.4f, kPaving, 24);  // esplanade
    b.box({c.x - 4.0f, 0.4f, c.y - 4.0f}, {c.x + 4.0f, 1.4f, c.y + 4.0f}, stone);
    b.box({c.x - 2.6f, 1.4f, c.y - 2.6f}, {c.x + 2.6f, 2.4f, c.y + 2.6f}, stone * glm::vec4(0.95f, 0.95f, 0.95f, 1.0f));
    b.box({c.x - 1.6f, 2.4f, c.y - 1.6f}, {c.x + 1.6f, 6.4f, c.y + 1.6f}, stone);
    // adulte
    b.box({c.x - 0.9f, 6.4f, c.y - 0.6f}, {c.x + 0.3f, 12.6f, c.y + 0.6f}, bronze);
    b.sphere({c.x - 0.3f, 13.5f, c.y}, 0.9f, bronze, 5, 8);
    b.box({c.x + 0.3f, 11.2f, c.y - 0.35f}, {c.x + 3.4f, 11.9f, c.y + 0.35f}, bronze);  // bras tendu vers l'horizon
    // enfant
    b.box({c.x + 0.6f, 6.4f, c.y + 0.6f}, {c.x + 1.5f, 9.6f, c.y + 1.4f}, bronze);
    b.sphere({c.x + 1.05f, 10.2f, c.y + 1.0f}, 0.62f, bronze, 5, 8);
}

void addPool(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec2 c = lot.center + glm::vec2(0.0f, 3.0f);
    const glm::vec2 size{lot.size.x - 3.0f, lot.size.y - 11.0f};
    flat(b, c, size + glm::vec2(1.6f), 0.04f, kPaving);
    flat(b, c + glm::vec2(0.0f, -size.y * 0.18f), {size.x, size.y * 0.62f}, 0.06f, kWater);           // grand bassin
    flat(b, c + glm::vec2(0.0f, size.y * 0.36f), {size.x * 0.6f, size.y * 0.2f}, 0.06f,
         kWater * glm::vec4(1.08f, 1.06f, 1.0f, 1.0f));                                                   // pataugeoire
    for (int lane = 1; lane < 4; ++lane) {  // lignes d'eau
        const float x = c.x - size.x * 0.5f + size.x * static_cast<float>(lane) / 4.0f;
        flat(b, {x, c.y - size.y * 0.18f}, {0.12f, size.y * 0.58f}, 0.07f, kWhite);
    }
}

void addPitch(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec2 c = lot.center;
    const glm::vec2 size = lot.size - glm::vec2(5.0f);
    flat(b, c, size, 0.04f, {0.42f, 0.70f, 0.38f, 1.0f});
    for (int stripe = 0; stripe < 8; stripe += 2) {  // tonte en bandes
        const float z = c.y - size.y * 0.5f + size.y * (static_cast<float>(stripe) + 0.5f) / 8.0f;
        flat(b, {c.x, z}, {size.x, size.y / 8.0f}, 0.045f, {0.46f, 0.75f, 0.41f, 1.0f});
    }
    const float t = 0.25f;
    const glm::vec2 lo = c - size * 0.5f + glm::vec2(1.0f);
    const glm::vec2 hi = c + size * 0.5f - glm::vec2(1.0f);
    b.box({lo.x, 0.05f, lo.y}, {hi.x, 0.1f, lo.y + t}, kWhite);
    b.box({lo.x, 0.05f, hi.y - t}, {hi.x, 0.1f, hi.y}, kWhite);
    b.box({lo.x, 0.05f, lo.y}, {lo.x + t, 0.1f, hi.y}, kWhite);
    b.box({hi.x - t, 0.05f, lo.y}, {hi.x, 0.1f, hi.y}, kWhite);
    b.box({lo.x, 0.05f, c.y - t * 0.5f}, {hi.x, 0.1f, c.y + t * 0.5f}, kWhite);  // ligne médiane
    b.cylinder({c.x, 0.0f, c.y}, 3.85f, 0.08f, kWhite, 28);  // rond central
    b.cylinder({c.x, 0.0f, c.y}, 3.6f, 0.09f, {0.44f, 0.72f, 0.40f, 1.0f}, 28);
    for (const float z : {lo.y, hi.y}) {  // buts
        const float dir = z < c.y ? -1.0f : 1.0f;
        b.box({c.x - 3.6f, 0.0f, z}, {c.x - 3.4f, 2.4f, z + dir * 0.2f}, kWhite);
        b.box({c.x + 3.4f, 0.0f, z}, {c.x + 3.6f, 2.4f, z + dir * 0.2f}, kWhite);
        b.box({c.x - 3.6f, 2.2f, z}, {c.x + 3.6f, 2.4f, z + dir * 0.2f}, kWhite);
    }
}

void addPlayground(ColorMeshBuilder& b, glm::vec2 c, float width) {
    const glm::vec4 red{0.93f, 0.48f, 0.45f, 1.0f};
    const glm::vec4 yellow{0.98f, 0.82f, 0.38f, 1.0f};
    const glm::vec4 blue{0.48f, 0.66f, 0.90f, 1.0f};
    flat(b, c, {width, width * 0.8f}, 0.04f, kSand);
    // toboggan : tour et rampe
    b.box({c.x - width * 0.35f, 0.0f, c.y - 1.0f}, {c.x - width * 0.35f + 1.6f, 2.4f, c.y + 0.6f}, red);
    b.quad({c.x - width * 0.35f + 1.6f, 2.3f, c.y - 0.8f}, {c.x - width * 0.35f + 1.6f, 2.3f, c.y + 0.4f},
           {c.x - width * 0.35f + 4.4f, 0.1f, c.y + 0.4f}, {c.x - width * 0.35f + 4.4f, 0.1f, c.y - 0.8f}, yellow);
    // balançoires
    const float sx = c.x + width * 0.12f;
    for (const float x : {sx, sx + 3.2f}) b.box({x, 0.0f, c.y - 1.6f}, {x + 0.2f, 2.6f, c.y - 1.4f}, blue);
    b.box({sx, 2.5f, c.y - 1.6f}, {sx + 3.4f, 2.7f, c.y - 1.4f}, blue);
    b.box({sx + 0.9f, 0.6f, c.y - 1.8f}, {sx + 1.5f, 0.7f, c.y - 1.2f}, red);
    b.box({sx + 2.0f, 0.6f, c.y - 1.8f}, {sx + 2.6f, 0.7f, c.y - 1.2f}, yellow);
    // tourniquet
    b.cylinder({c.x + width * 0.2f, 0.0f, c.y + width * 0.22f}, 1.2f, 0.35f, yellow, 12);
}

void addEnclosures(ColorMeshBuilder& b, const Lot& lot, std::mt19937& rng) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const glm::vec4 fence{0.72f, 0.56f, 0.40f, 1.0f};
    const glm::vec4 grounds[] = {{0.56f, 0.76f, 0.44f, 1.0f}, kSand, {0.62f, 0.79f, 0.46f, 1.0f}, {0.86f, 0.80f, 0.62f, 1.0f}};
    const glm::vec2 lo = lot.center - lot.size * 0.5f + glm::vec2(2.0f);
    const glm::vec2 hi = lot.center + lot.size * 0.5f - glm::vec2(2.0f, 7.0f);  // devant : l'entrée
    const int pens = 4;
    const float w = (hi.x - lo.x) / static_cast<float>(pens);
    for (int i = 0; i < pens; ++i) {
        const glm::vec2 a{lo.x + w * static_cast<float>(i) + 0.6f, lo.y};
        const glm::vec2 z{lo.x + w * static_cast<float>(i + 1) - 0.6f, hi.y};
        flat(b, (a + z) * 0.5f, z - a, 0.04f, grounds[i % 4]);
        b.box({a.x, 0.0f, a.y}, {z.x, 1.1f, a.y + 0.2f}, fence);
        b.box({a.x, 0.0f, z.y - 0.2f}, {z.x, 1.1f, z.y}, fence);
        b.box({a.x, 0.0f, a.y}, {a.x + 0.2f, 1.1f, z.y}, fence);
        b.box({z.x - 0.2f, 0.0f, a.y}, {z.x, 1.1f, z.y}, fence);
        if (i == 1) b.cylinder({(a.x + z.x) * 0.5f, 0.0f, (a.y + z.y) * 0.5f}, 2.6f, 0.06f, kWater, 18);  // bassin
        for (int t = 0; t < 2; ++t) {  // quelques arbres dans les enclos
            const glm::vec2 p{a.x + 1.5f + unit(rng) * (z.x - a.x - 3.0f), a.y + 1.5f + unit(rng) * (z.y - a.y - 3.0f)};
            b.cylinder({p.x, 0.0f, p.y}, 0.25f, 1.4f, {0.42f, 0.27f, 0.18f, 1.0f}, 6);
            b.sphere({p.x, 2.4f, p.y}, 1.3f, {0.33f, 0.58f, 0.26f, 1.0f}, 4, 7);
        }
    }
    // entrée et guichet
    const glm::vec2 gate{lot.center.x, lot.center.y + lot.size.y * 0.5f - 3.5f};
    flat(b, gate, {lot.size.x - 4.0f, 5.0f}, 0.04f, kPaving);
    b.box({gate.x - 3.0f, 0.0f, gate.y - 1.5f}, {gate.x + 3.0f, 3.0f, gate.y + 1.5f}, {0.98f, 0.86f, 0.60f, 1.0f});
    b.gableRoof({gate.x - 3.4f, 3.0f, gate.y - 1.9f}, {gate.x + 3.4f, 3.0f, gate.y + 1.9f}, 1.4f, {0.55f, 0.72f, 0.42f, 1.0f});
}

void addBeach(ColorMeshBuilder& b, const Lot& lot, std::mt19937& rng) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    flat(b, lot.center, lot.size, 0.04f, kSand);
    const glm::vec4 colors[] = {{0.95f, 0.55f, 0.52f, 1.0f}, {0.98f, 0.82f, 0.38f, 1.0f}, {0.55f, 0.72f, 0.95f, 1.0f},
                                {0.72f, 0.55f, 0.90f, 1.0f}};
    const float top = lot.center.y - lot.size.y * 0.5f + 6.0f;
    for (int i = 0; top + static_cast<float>(i) * 9.0f < lot.center.y + lot.size.y * 0.5f - 4.0f; ++i) {
        const glm::vec2 p{lot.center.x - 1.5f + unit(rng) * 4.0f, top + static_cast<float>(i) * 9.0f + unit(rng) * 3.0f};
        const glm::vec4 color = colors[i % 4];
        b.cylinder({p.x, 0.0f, p.y}, 0.1f, 2.4f, kWhite, 6);                                // mât du parasol
        b.cylinder({p.x, 2.2f, p.y}, 1.7f, 0.25f, color, 10);                               // toile
        flat(b, p + glm::vec2(1.6f, 0.6f), {1.0f, 2.0f}, 0.05f, colors[(i + 2) % 4]);       // serviette
    }
}

void addRunway(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec2 c{lot.center.x + 8.0f, lot.center.y};
    const glm::vec2 size{14.0f, lot.size.y - 10.0f};
    flat(b, c, size + glm::vec2(2.0f, 2.0f), 0.04f, {0.80f, 0.80f, 0.78f, 1.0f});
    flat(b, c, size, 0.05f, {0.52f, 0.53f, 0.57f, 1.0f});
    for (float z = c.y - size.y * 0.5f + 6.0f; z < c.y + size.y * 0.5f - 6.0f; z += 9.0f) {  // axe en pointillés
        flat(b, {c.x, z}, {0.5f, 4.5f}, 0.06f, kWhite);
    }
    for (const float z : {c.y - size.y * 0.5f + 2.0f, c.y + size.y * 0.5f - 2.0f}) {  // seuils
        for (int i = -2; i <= 2; ++i) flat(b, {c.x + static_cast<float>(i) * 2.4f, z}, {1.2f, 3.0f}, 0.06f, kWhite);
    }
    // voie de circulation jusqu'à l'aérogare
    flat(b, {lot.center.x - 1.0f, lot.center.y + 22.0f}, {6.0f, 30.0f}, 0.045f, {0.60f, 0.61f, 0.64f, 1.0f});
}

void addPlane(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec2 c{lot.center.x + 8.0f, lot.center.y - 48.0f};  // en bout de piste, prêt au départ
    const glm::vec4 body{0.96f, 0.97f, 0.99f, 1.0f};
    const glm::vec4 accent{0.64f, 0.48f, 0.82f, 1.0f};  // couleurs de la compagnie : lavande
    b.box({c.x - 1.1f, 1.0f, c.y - 9.0f}, {c.x + 1.1f, 3.2f, c.y + 9.0f}, body);                  // fuselage
    b.box({c.x - 1.0f, 1.2f, c.y - 10.2f}, {c.x + 1.0f, 3.0f, c.y - 9.0f}, body);                  // nez
    b.box({c.x - 8.5f, 1.8f, c.y - 1.5f}, {c.x + 8.5f, 2.2f, c.y + 1.5f}, body);                   // ailes
    b.box({c.x - 3.2f, 2.8f, c.y + 7.4f}, {c.x + 3.2f, 3.1f, c.y + 9.0f}, body);                   // empennage
    b.box({c.x - 0.15f, 3.2f, c.y + 6.6f}, {c.x + 0.15f, 6.0f, c.y + 9.0f}, accent);              // dérive
    b.box({c.x - 1.12f, 2.4f, c.y - 8.0f}, {c.x + 1.12f, 2.7f, c.y + 6.0f}, accent);              // bandeau
    for (const float x : {c.x - 4.5f, c.x + 4.5f}) b.cylinder({x, 1.0f, c.y - 1.0f}, 0.55f, 0.9f, accent, 8);  // réacteurs
}

// Marché : allées pavées bordées d'étals sous des auvents colorés.
void addMarket(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec4 awnings[] = {{0.95f, 0.55f, 0.52f, 1.0f}, {0.98f, 0.82f, 0.38f, 1.0f}, {0.55f, 0.78f, 0.62f, 1.0f},
                                 {0.62f, 0.72f, 0.95f, 1.0f}, {0.82f, 0.62f, 0.92f, 1.0f}};
    const glm::vec4 wood{0.76f, 0.60f, 0.44f, 1.0f};
    flat(b, lot.center, lot.size - glm::vec2(1.0f), 0.03f, kPaving);
    int index = 0;
    for (float z = lot.center.y - lot.size.y * 0.5f + 3.0f; z < lot.center.y + lot.size.y * 0.5f - 3.0f; z += 4.2f) {
        for (const float side : {-1.0f, 1.0f}) {  // deux rangées d'étals, allée au milieu
            const float x = lot.center.x + side * (lot.size.x * 0.25f + 0.3f);
            const glm::vec4 color = awnings[index++ % 5];
            b.box({x - 1.4f, 0.0f, z - 1.4f}, {x + 1.4f, 0.9f, z + 1.4f}, wood);                       // comptoir
            for (const float px : {x - 1.3f, x + 1.3f}) b.box({px - 0.08f, 0.0f, z - 0.08f}, {px + 0.08f, 2.3f, z + 0.08f}, wood);
            b.gableRoof({x - 1.7f, 2.3f, z - 1.7f}, {x + 1.7f, 2.3f, z + 1.7f}, 0.8f, color);            // auvent
            b.box({x - 1.0f, 0.9f, z - 1.0f}, {x + 1.0f, 1.2f, z + 1.0f}, awnings[(index + 2) % 5]);   // marchandises
        }
    }
}

// Terrain de basket : revêtement en dur, lignes, raquettes et deux paniers.
void addCourt(ColorMeshBuilder& b, const Lot& lot) {
    const glm::vec2 c = lot.center;
    const glm::vec2 size{std::min(lot.size.x - 2.0f, 28.0f), std::min(lot.size.y - 1.5f, 15.0f)};
    const glm::vec4 surface{0.86f, 0.55f, 0.42f, 1.0f};
    const glm::vec4 key{0.55f, 0.66f, 0.86f, 1.0f};
    flat(b, c, size + glm::vec2(1.2f), 0.04f, {0.78f, 0.78f, 0.76f, 1.0f});
    flat(b, c, size, 0.05f, surface);
    const float t = 0.18f;
    const glm::vec2 lo = c - size * 0.5f + glm::vec2(0.6f);
    const glm::vec2 hi = c + size * 0.5f - glm::vec2(0.6f);
    b.box({lo.x, 0.05f, lo.y}, {hi.x, 0.09f, lo.y + t}, kWhite);
    b.box({lo.x, 0.05f, hi.y - t}, {hi.x, 0.09f, hi.y}, kWhite);
    b.box({lo.x, 0.05f, lo.y}, {lo.x + t, 0.09f, hi.y}, kWhite);
    b.box({hi.x - t, 0.05f, lo.y}, {hi.x, 0.09f, hi.y}, kWhite);
    b.box({c.x - t * 0.5f, 0.05f, lo.y}, {c.x + t * 0.5f, 0.09f, hi.y}, kWhite);  // ligne médiane
    b.cylinder({c.x, 0.0f, c.y}, 1.9f, 0.08f, kWhite, 24);
    b.cylinder({c.x, 0.0f, c.y}, 1.7f, 0.09f, key, 24);
    for (const float side : {-1.0f, 1.0f}) {  // raquettes et paniers aux deux bouts (axe X)
        const float edge = side < 0.0f ? lo.x : hi.x;
        flat(b, {edge - side * 2.9f, c.y}, {5.8f, 4.9f}, 0.07f, key);
        b.box({edge - side * 0.2f - 0.15f, 0.0f, c.y - 0.15f}, {edge - side * 0.2f + 0.15f, 3.4f, c.y + 0.15f}, kWhite);
        b.box({edge - side * 1.2f - 0.08f, 2.9f, c.y - 0.9f}, {edge - side * 1.2f + 0.08f, 3.9f, c.y + 0.9f}, kWhite);  // planche
        b.cylinder({edge - side * 1.65f, 3.05f, c.y}, 0.42f, 0.06f, {0.95f, 0.45f, 0.25f, 1.0f}, 10);                 // cercle
    }
}

void addLotTrees(ColorMeshBuilder& b, const Lot& lot, int count, std::mt19937& rng) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const bool statue = std::ranges::any_of(lot.features, [](const Feature& f) { return f.type == "statue"; });
    int placed = 0;
    for (int attempt = 0; attempt < count * 20 && placed < count; ++attempt) {
        const glm::vec2 p = lot.center + (glm::vec2(unit(rng), unit(rng)) - 0.5f) * (lot.size - glm::vec2(5.0f));
        if (statue && glm::length(p - lot.center) < 11.0f) continue;  // dégagement autour de la statue
        const float scale = 0.9f + 0.5f * unit(rng);
        b.cylinder({p.x, 0.0f, p.y}, 0.28f * scale, 1.6f * scale, {0.42f, 0.27f, 0.18f, 1.0f}, 6);
        const bool blossom = unit(rng) < 0.25f;
        b.sphere({p.x, 2.7f * scale, p.y}, 1.6f * scale,
                 blossom ? glm::vec4(0.86f, 0.55f, 0.72f, 1.0f) : glm::vec4(0.33f, 0.58f, 0.26f, 1.0f), 4, 7);
        ++placed;
    }
    // allées en croix jusqu'à la statue
    if (statue) {
        flat(b, lot.center, {2.4f, lot.size.y - 2.0f}, 0.035f, kPaving);
        flat(b, lot.center, {lot.size.x - 2.0f, 2.4f}, 0.035f, kPaving);
    }
}

void addFeatures(ColorMeshBuilder& b, const Lot& lot, std::mt19937& rng) {
    for (const Feature& f : lot.features) {
        if (f.type == "plaza") flat(b, lot.center, lot.size - glm::vec2(1.0f), 0.03f, kPaving);
    }
    for (const Feature& f : lot.features) {
        if (f.type == "trees") addLotTrees(b, lot, f.count, rng);
        else if (f.type == "statue") addStatue(b, lot.center);
        else if (f.type == "pool") addPool(b, lot);
        else if (f.type == "pitch") addPitch(b, lot);
        else if (f.type == "playground") {
            // à l'avant de la parcelle si un bâtiment occupe l'arrière
            const glm::vec2 c = lot.house ? lot.center + glm::vec2(0.0f, lot.size.y * 0.25f) : lot.center;
            addPlayground(b, c, std::min(lot.size.x - 3.0f, 12.0f));
        } else if (f.type == "enclosures") addEnclosures(b, lot, rng);
        else if (f.type == "beach") addBeach(b, lot, rng);
        else if (f.type == "runway") addRunway(b, lot);
        else if (f.type == "plane") addPlane(b, lot);
        else if (f.type == "market") addMarket(b, lot);
        else if (f.type == "court") addCourt(b, lot);
    }
}

// Bâtiment simple d'une parcelle pas encore modélisée : volume, fenêtres encadrées, porte et auvent, gouttières,
// climatiseurs, câbles, balcons (parfois du linge), réservoir et parabole sur les toits-terrasses, bandeau d'enseigne
// pour les commerces et lieux (sans texte). Les variations sont tirées de la position : chaque bâtiment est différent,
// et toujours le même d'une partie à l'autre.
void addBuilding(ColorMeshBuilder& b, glm::vec2 lotCenter, const HouseShape& h, bool shop) {
    const glm::vec2 center = lotCenter + h.offset;
    const glm::vec3 lo{center.x - h.width * 0.5f, 0.0f, center.y - h.depth * 0.5f};
    const glm::vec3 hi{center.x + h.width * 0.5f, h.height(), center.y + h.depth * 0.5f};
    uint32_t seed = static_cast<uint32_t>(std::lround(center.x * 13.0f) * 73856093) ^ static_cast<uint32_t>(std::lround(center.y * 7.0f) * 19349663);
    auto random = [&] {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return static_cast<float>(seed & 0xFFFFFF) / 16777216.0f;
    };
    const glm::vec4 trim = glm::mix(h.wall, glm::vec4(1.0f), 0.55f);       // encadrements, appuis, auvent
    const glm::vec4 metal{0.42f, 0.42f, 0.46f, 1.0f};                     // gouttières, garde-corps
    const glm::vec4 dark{0.16f, 0.16f, 0.18f, 1.0f};                      // câbles, grilles
    const glm::vec4 white{0.92f, 0.92f, 0.9f, 1.0f};                      // climatiseurs, parabole
    b.box({lo.x, 0.0f, lo.z}, {hi.x, 0.35f, hi.z}, h.wall * glm::vec4(0.82f, 0.80f, 0.84f, 1.0f));  // soubassement
    b.box({lo.x + 0.15f, 0.35f, lo.z + 0.15f}, {hi.x - 0.15f, hi.y, hi.z - 0.15f}, h.wall);
    // Fenêtres et porte sur la façade avant (face à la rue ou à la caméra) : vitre, encadrement, appui.
    const glm::vec4 glass{0.55f, 0.66f, 0.80f, 1.0f};
    const float front = hi.z - 0.1f;
    const int windows = std::max(2, static_cast<int>(h.width / 3.2f));
    for (int floor = 0; floor < h.floors; ++floor) {
        const float y = 1.2f + 3.0f * static_cast<float>(floor);
        for (int w = 0; w < windows; ++w) {
            const float x = lo.x + h.width * (static_cast<float>(w) + 0.5f) / static_cast<float>(windows);
            if (floor == 0 && w == windows / 2) {
                b.box({x - 0.6f, 0.35f, front}, {x + 0.6f, 2.3f, front + 0.12f}, h.roof * glm::vec4(0.8f, 0.8f, 0.8f, 1.0f));
                b.box({x - 0.85f, 2.4f, front}, {x + 0.85f, 2.5f, front + 0.9f}, trim);  // auvent
                if (shop) {  // bandeau d'enseigne coloré (commerce, lieu), sans texte
                    const glm::vec4 sign = glm::mix(h.roof, glm::vec4(0.95f, 0.75f, 0.35f, 1.0f), 0.35f + 0.4f * random());
                    b.box({x - std::min(h.width * 0.35f, 3.0f), 2.65f, front}, {x + std::min(h.width * 0.35f, 3.0f), 3.15f, front + 0.18f}, sign);
                }
                continue;
            }
            b.box({x - 0.65f, y - 0.1f, front}, {x + 0.65f, y + 1.2f, front + 0.1f}, trim);       // encadrement
            b.box({x - 0.55f, y, front + 0.05f}, {x + 0.55f, y + 1.1f, front + 0.13f}, glass);
            b.box({x - 0.7f, y - 0.16f, front}, {x + 0.7f, y - 0.06f, front + 0.25f}, trim);      // appui
            // Climatiseur sous certaines fenêtres.
            if (random() < 0.22f) {
                const float cy = floor == 0 ? 2.5f : y - 0.75f;
                b.box({x + 0.35f, cy, front}, {x + 1.15f, cy + 0.55f, front + 0.32f}, white);
                b.box({x + 0.42f, cy + 0.08f, front + 0.32f}, {x + 1.08f, cy + 0.47f, front + 0.34f}, dark);
            }
        }
        // Balcon d'étage avec garde-corps ; parfois du linge qui sèche.
        if (floor > 0 && random() < 0.45f) {
            const float x0 = lo.x + h.width * 0.15f, x1 = lo.x + h.width * 0.55f;
            const float by = 3.0f * static_cast<float>(floor);
            b.box({x0, by, front}, {x1, by + 0.12f, front + 1.0f}, trim);
            b.box({x0, by + 0.12f, front + 0.95f}, {x1, by + 1.0f, front + 1.0f}, metal);
            if (random() < 0.5f) {
                const glm::vec4 cloths[] = {{0.91f, 0.66f, 0.63f, 1.0f}, {0.61f, 0.76f, 0.88f, 1.0f}, {0.95f, 0.89f, 0.65f, 1.0f},
                                            {0.73f, 0.84f, 0.66f, 1.0f}};
                b.box({x0 + 0.1f, by + 1.65f, front + 0.7f}, {x1 - 0.1f, by + 1.68f, front + 0.72f}, dark);  // fil
                for (int k = 0; k < 4; ++k) {
                    const float cx = x0 + 0.3f + (x1 - x0 - 0.6f) * static_cast<float>(k) / 3.0f;
                    b.box({cx - 0.22f, by + 1.05f + 0.15f * random(), front + 0.69f}, {cx + 0.22f, by + 1.65f, front + 0.73f},
                          cloths[static_cast<size_t>(k + static_cast<int>(random() * 4.0f)) % 4]);
                }
            }
        }
    }
    // Gouttières : descentes aux deux angles avant, chéneau sous le bord du toit.
    for (const float x : {lo.x + 0.25f, hi.x - 0.25f}) b.box({x - 0.06f, 0.0f, front}, {x + 0.06f, hi.y, front + 0.14f}, metal);
    b.box({lo.x, hi.y - 0.15f, front + 0.05f}, {hi.x, hi.y - 0.02f, front + 0.25f}, metal);
    // Câbles électriques : de l'angle du toit vers la rue, légèrement pendants.
    if (random() < 0.7f) {
        const glm::vec3 a{hi.x - 0.4f, hi.y - 0.3f, front + 0.2f};
        const glm::vec3 c{hi.x + 1.5f, hi.y + 0.6f, front + 4.0f};
        for (int k = 0; k < 6; ++k) {
            const float t0 = static_cast<float>(k) / 6.0f, t1 = static_cast<float>(k + 1) / 6.0f;
            const glm::vec3 p0 = glm::mix(a, c, t0) - glm::vec3(0.0f, 0.5f * std::sin(3.14159f * t0), 0.0f);
            const glm::vec3 p1 = glm::mix(a, c, t1) - glm::vec3(0.0f, 0.5f * std::sin(3.14159f * t1), 0.0f);
            b.box(glm::min(p0, p1) - glm::vec3(0.015f), glm::max(p0, p1) + glm::vec3(0.015f), dark);
        }
    }
    if (h.gable) {
        b.gableRoof({lo.x - 0.5f, hi.y, lo.z - 0.5f}, {hi.x + 0.5f, hi.y, hi.z + 0.5f}, std::min(h.width, h.depth) * 0.38f,
                    h.roof);
    } else {
        b.box({lo.x - 0.2f, hi.y, lo.z - 0.2f}, {hi.x + 0.2f, hi.y + 0.45f, hi.z + 0.2f}, h.roof);
        b.box({lo.x + h.width * 0.55f, hi.y + 0.45f, lo.z + 0.8f}, {hi.x - 0.8f, hi.y + 2.2f, lo.z + h.depth * 0.5f},
              h.wall);  // petite pièce sur le toit-terrasse
        // Réservoir d'eau sur son socle, parabole.
        const float tx = lo.x + 1.4f + random() * std::max(h.width * 0.3f, 0.5f);
        const float tz = lo.z + 1.4f + random() * std::max(h.depth * 0.3f, 0.5f);
        b.box({tx - 0.7f, hi.y + 0.45f, tz - 0.7f}, {tx + 0.7f, hi.y + 0.75f, tz + 0.7f}, metal);
        b.cylinder({tx, hi.y + 0.75f, tz}, 0.6f, 1.2f, glm::vec4(0.12f, 0.13f, 0.15f, 1.0f), 12);
        if (random() < 0.6f) {
            const glm::vec3 dish{hi.x - 1.2f, hi.y + 0.45f, hi.z - 1.0f};
            b.box(dish, dish + glm::vec3(0.06f, 0.9f, 0.06f), metal);
            b.cylinder(dish + glm::vec3(0.03f, 0.9f, 0.25f), 0.42f, 0.08f, white, 12);
        }
    }
}

void addTree(ColorMeshBuilder& b, glm::vec2 p, float scale, int variant) {
    static const glm::vec4 trunk{0.42f, 0.27f, 0.18f, 1.0f};
    static const glm::vec4 leaves[] = {{0.30f, 0.55f, 0.24f, 1.0f}, {0.38f, 0.62f, 0.28f, 1.0f},
                                       {0.24f, 0.47f, 0.25f, 1.0f}, {0.86f, 0.55f, 0.72f, 1.0f}};  // dont un arbre en fleurs
    b.cylinder({p.x, 0.0f, p.y}, 0.28f * scale, 1.6f * scale, trunk, 6);
    const glm::vec4 leaf = leaves[variant % 4];
    b.sphere({p.x, 2.7f * scale, p.y}, 1.55f * scale, leaf, 4, 7);
    b.sphere({p.x + 0.6f * scale, 3.4f * scale, p.y - 0.3f * scale}, 1.0f * scale, leaf * glm::vec4(1.08f, 1.08f, 1.08f, 1.0f), 4, 7);
}

std::unique_ptr<ColorMesh> lotBorder(SceneRenderer& scene, const Lot& lot) {
    ColorMeshBuilder b;
    const float t = 0.35f;  // épaisseur du liseré
    const float y0 = 0.03f;
    const float y1 = 0.18f;
    const glm::vec2 lo = lot.center - lot.size * 0.5f;
    const glm::vec2 hi = lot.center + lot.size * 0.5f;
    const glm::vec4 white{1.0f};
    b.box({lo.x, y0, lo.y}, {hi.x, y1, lo.y + t}, white);
    b.box({lo.x, y0, hi.y - t}, {hi.x, y1, hi.y}, white);
    b.box({lo.x, y0, lo.y}, {lo.x + t, y1, hi.y}, white);
    b.box({hi.x - t, y0, lo.y}, {hi.x, y1, hi.y}, white);
    return std::make_unique<ColorMesh>(scene, b);
}

} // namespace

NeighborhoodView::NeighborhoodView(SceneRenderer& scene, const Neighborhood& neighborhood, int hiddenLot, int animatedLot)
    : scene_(scene), neighborhood_(neighborhood), hiddenLot_(hiddenLot), animatedLot_(animatedLot) {
    const Neighborhood& n = neighborhood_;
    // Décors modélisés : chacun remplace l'élément simple correspondant quand son fichier est présent.
    std::vector<std::string>& replaced = replaced_;
    for (const Neighborhood::DecorModel& decor : n.decorModels) {
        std::error_code ec;
        if (!std::filesystem::exists(decor.file, ec)) continue;
        try {
            decors_.push_back({std::make_unique<SkinnedModel>(scene, decor.file), decor.outline});
            loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
            if (!decor.replaces.empty()) replaced.push_back(decor.replaces);
        } catch (const std::exception& e) {
            AFL_WARN("Décor de la ville non chargé ({}) : {}", decor.file.string(), e.what());
        }
    }
    // Toutes les parcelles sont chargées (la vue sert à toute la partie) ; la parcelle active est choisie au dessin.
    modelled_.assign(n.lots.size(), false);
    std::vector<bool>& modelled = modelled_;
    for (size_t i = 0; i < n.lots.size(); ++i) {
        const Lot& lot = n.lots[i];
        std::error_code ec;
        if (lot.model.empty() || !std::filesystem::exists(lot.model, ec)) continue;
        try {
            const glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(lot.center.x, 0.0f, lot.center.y));
            places_.push_back({std::make_unique<SkinnedModel>(scene, lot.model), at, static_cast<int>(i)});
            loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
            modelled[i] = true;
            // Battants du portail (fermés) ; pour le lieu visité, la vue du terrain les anime (detail).
            auto partsFile = lot.model;
            partsFile.replace_extension(".parts.json");
            if (std::filesystem::exists(partsFile, ec)) {
                std::ifstream in(partsFile);
                for (const auto& p : nlohmann::json::parse(in).value("parts", nlohmann::json::array())) {
                    places_.push_back({std::make_unique<SkinnedModel>(scene, partsFile.parent_path() / p.value("file", std::string())), at,
                                       static_cast<int>(i), true, p.contains("slide") || p.contains("hinge") || p.contains("swing")});
                }
            }
            // Meubles du lieu (catalogue, à part du bâtiment, comme dans les maisons) : la vue du terrain les dessine en visite.
            for (auto& [file, m] : readLotFurniture(lot.model)) {
                if (!std::filesystem::exists(file, ec)) continue;
                auto model = std::make_unique<SkinnedModel>(scene, file);
                const glm::mat4 placed = at * m * furnitureBase(model->boundsMin(), model->boundsMax());
                places_.push_back({std::move(model), placed, static_cast<int>(i), true});
            }
            // Éléments fixes exportés à part (enclos, appareils, étagères) : dessinés par la vue du terrain en visite.
            auto fixturesFile = lot.model;
            fixturesFile.replace_extension(".fixtures.json");
            if (std::filesystem::exists(fixturesFile, ec)) {
                std::ifstream in(fixturesFile);
                for (const auto& fx : nlohmann::json::parse(in).value("fixtures", nlohmann::json::array())) {
                    const std::string m = fx.value("model", std::string());
                    if (m.empty()) continue;
                    places_.push_back({std::make_unique<SkinnedModel>(scene, fixturesFile.parent_path() / m), at, static_cast<int>(i), true});
                }
            }
        } catch (const std::exception& e) {
            AFL_WARN("Lieu {} non chargé ({}) : {}", lot.id, lot.model.string(), e.what());
        }
    }
    // Maisons modélisées d'après photos : leur extérieur (façades, toit, porche, jardin) remplace le volume simple.
    for (size_t i = 0; i < n.lots.size(); ++i) {
        const Lot& lot = n.lots[i];
        std::error_code ec;
        if (lot.houseModel.empty() || !std::filesystem::exists(lot.houseModel / "parts.json", ec)) continue;
        try {
            std::ifstream in(lot.houseModel / "parts.json");
            const auto manifest = nlohmann::json::parse(in);
            const glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(lot.center.x, 0.0f, lot.center.y));
            for (const auto& p : manifest.value("parts", nlohmann::json::array())) {
                if (p.value("side", std::string()) == "interior") continue;  // vu du ciel : l'extérieur seulement
                places_.push_back({std::make_unique<SkinnedModel>(scene, lot.houseModel / p.value("file", std::string())), at, static_cast<int>(i),
                                   false, p.contains("slide") || p.contains("hinge") || p.contains("swing")});
            }
            modelled[i] = true;
        } catch (const std::exception& e) {
            AFL_WARN("Maison {} non chargée sur la carte ({}) : {}", lot.id, lot.houseModel.string(), e.what());
        }
    }
    // Lampes des lieux et des maisons : triangles des globes regroupés par case de 0,8 m (un globe = un point lumineux).
    {
        std::map<std::tuple<int, int, int>, std::tuple<glm::vec3, int, int>> globes;   // case -> somme, nombre, parcelle
        for (const Place& place : places_) {
            place.model->forEachTriangle([&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
                const glm::vec3 m = glm::vec3(place.transform * glm::vec4((a + b + c) / 3.0f, 1.0f));
                auto& g = globes[{static_cast<int>(std::floor(m.x / 0.8f)), static_cast<int>(std::floor(m.y / 0.8f)),
                                  static_cast<int>(std::floor(m.z / 0.8f))}];
                std::get<0>(g) += m;
                ++std::get<1>(g);
                std::get<2>(g) = place.lot;
            }, "LAMPE_lumiere");
        }
        // Un globe à cheval sur plusieurs cases : ses morceaux proches (moins de 0,9 m) ne font qu'une lampe.
        for (const auto& [cell, g] : globes) {
            const glm::vec3 p = std::get<0>(g) / static_cast<float>(std::get<1>(g));
            if (std::ranges::none_of(lamps_, [&](const auto& q) { return glm::distance(p, q.second) < 0.9f; })) lamps_.emplace_back(std::get<2>(g), p);
        }
        AFL_INFO("Ville : {} lampes de lieux et de maisons", lamps_.size());
    }
    computeParking();
    buildGround();
}

const std::vector<glm::vec3>& NeighborhoodView::parking(int lot) const {
    static const std::vector<glm::vec3> kNone;
    return lot >= 0 && static_cast<size_t>(lot) < parking_.size() ? parking_[static_cast<size_t>(lot)] : kNone;
}

void NeighborhoodView::computeParking() {
    const Neighborhood& n = neighborhood_;
    parking_.assign(n.lots.size(), {});
    constexpr float kCell = 0.25f;     // grille d'occupation (m)
    constexpr float kCarWidth = 2.3f;  // place : largeur d une voiture (1,9 m) et une marge
    constexpr float kCarLength = 4.7f;
    constexpr float kInset = 0.3f;     // derrière la clôture
    constexpr float kLow = 0.15f;      // plus bas : sol, gazon, allée (on y roule)
    // Plus haut : branches, toit (on passe dessous) ; dans une maison, l'auvent de l'abri à voiture (2,1 m) ; dans un
    // lieu public, rien de plus bas que 3 m (parasols, tonnelles, stores : une voiture ne s'y gare pas).
    const auto highOf = [&](int lot) { return n.lots[static_cast<size_t>(lot)].kind == "home" ? 2.1f : 3.0f; };
    struct Grid {
        glm::vec2 lo{0.0f};
        int nx = 0, nz = 0;
        std::vector<uint8_t> blocked;
        float ground = 0.0f;   // haut du sol modélisé (gazon, dallage, sable) : la dalle des places est posée dessus
    };
    std::vector<Grid> grids(n.lots.size());
    for (size_t i = 0; i < n.lots.size(); ++i) {
        const Lot& lot = n.lots[i];
        if (lot.kind == "land") continue;   // terrain nu : rien n'y est garé
        Grid& g = grids[i];
        g.lo = lot.center - lot.size * 0.5f;
        g.nx = static_cast<int>(std::ceil(lot.size.x / kCell));
        g.nz = static_cast<int>(std::ceil(lot.size.y / kCell));
        g.blocked.assign(static_cast<size_t>(g.nx) * static_cast<size_t>(g.nz), 0);
    }
    // Cases touchées par un triangle (projeté au sol, avec une marge d'une demi-case : les murs verticaux comptent).
    const auto mark = [&](Grid& g, glm::vec2 a, glm::vec2 b, glm::vec2 c) {
        const glm::vec2 lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const int x0 = std::max(0, static_cast<int>(std::floor((lo.x - g.lo.x) / kCell - 0.5f)));
        const int x1 = std::min(g.nx - 1, static_cast<int>(std::floor((hi.x - g.lo.x) / kCell + 0.5f)));
        const int z0 = std::max(0, static_cast<int>(std::floor((lo.y - g.lo.y) / kCell - 0.5f)));
        const int z1 = std::min(g.nz - 1, static_cast<int>(std::floor((hi.y - g.lo.y) / kCell + 0.5f)));
        if (x0 > x1 || z0 > z1) return;
        const auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
        const auto segDist = [](glm::vec2 p, glm::vec2 s0, glm::vec2 s1) {
            const glm::vec2 d = s1 - s0;
            const float t = std::clamp(glm::dot(p - s0, d) / std::max(glm::dot(d, d), 1e-8f), 0.0f, 1.0f);
            return glm::distance(p, s0 + d * t);
        };
        const float area = cross(b - a, c - a);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                uint8_t& cell = g.blocked[static_cast<size_t>(z) * static_cast<size_t>(g.nx) + static_cast<size_t>(x)];
                if (cell) continue;
                const glm::vec2 p = g.lo + (glm::vec2(static_cast<float>(x), static_cast<float>(z)) + 0.5f) * kCell;
                bool hit = false;
                if (std::abs(area) > 1e-6f) {
                    const float w0 = cross(b - p, c - p) / area, w1 = cross(c - p, a - p) / area;
                    hit = w0 >= 0.0f && w1 >= 0.0f && w0 + w1 <= 1.0f;
                }
                if (!hit) hit = std::min({segDist(p, a, b), segDist(p, b, c), segDist(p, c, a)}) < kCell * 0.6f;
                if (hit) cell = 1;
            }
        }
    };
    for (const Place& place : places_) {
        if (place.gate || place.lot < 0 || grids[static_cast<size_t>(place.lot)].blocked.empty()) continue;
        Grid& g = grids[static_cast<size_t>(place.lot)];
        const float kHigh = highOf(place.lot);
        const auto world = [&](const glm::vec3& v) { return glm::vec3(place.transform * glm::vec4(v, 1.0f)); };
        place.model->forEachTriangle([&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
            const glm::vec3 wa = world(a), wb = world(b), wc = world(c);
            const float lo = std::min({wa.y, wb.y, wc.y}), hi = std::max({wa.y, wb.y, wc.y});
            if (hi < kLow) g.ground = std::max(g.ground, hi);
            if (hi < kLow || lo > kHigh) return;
            mark(g, {wa.x, wa.z}, {wb.x, wb.z}, {wc.x, wc.z});
        }, {}, "PLANTE_gazon");   // brins de gazon : on roule dessus (l'allée est posée par-dessus)
        place.model->forEachTriangle([&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {   // bassins, mer
            const glm::vec3 wa = world(a), wb = world(b), wc = world(c);
            mark(g, {wa.x, wa.z}, {wb.x, wb.z}, {wc.x, wc.z});
        }, "EAU_");
    }
    size_t total = 0;
    std::string summary;
    for (size_t i = 0; i < n.lots.size(); ++i) {
        const Lot& lot = n.lots[i];
        const Grid& g = grids[i];
        if (g.blocked.empty()) continue;
        const auto blocked = [&](glm::vec2 p) {
            const int x = static_cast<int>(std::floor((p.x - g.lo.x) / kCell)), z = static_cast<int>(std::floor((p.y - g.lo.y) / kCell));
            if (x < 0 || z < 0 || x >= g.nx || z >= g.nz) return true;
            return g.blocked[static_cast<size_t>(z) * static_cast<size_t>(g.nx) + static_cast<size_t>(x)] != 0;
        };
        // Développement : VIVANCE_PARKING_DEBUG=1 écrit la grille d'occupation de chaque parcelle (build/parking/<id>.pgm).
        if (std::getenv("VIVANCE_PARKING_DEBUG")) {
            std::filesystem::create_directories("parking");
            std::ofstream img("parking/" + lot.id + ".pgm", std::ios::binary);
            img << "P5\n" << g.nx << " " << g.nz << "\n255\n";
            for (uint8_t b : g.blocked) img.put(static_cast<char>(b ? 0 : 255));
        }
        // Côtés de la parcelle bordés par une rue (une route à moins de 6 m de la clôture : trottoir et accotement).
        std::vector<glm::vec2> sides;
        for (const glm::vec2 d : {glm::vec2(0.0f, 1.0f), glm::vec2(0.0f, -1.0f), glm::vec2(1.0f, 0.0f), glm::vec2(-1.0f, 0.0f)}) {
            const float half = std::abs(glm::dot(d, lot.size)) * 0.5f, across = std::abs(glm::dot(glm::vec2(-d.y, d.x), lot.size)) * 0.5f;
            bool street = false;
            for (float t = -across + 1.0f; t <= across - 1.0f && !street; t += 2.0f) {
                const glm::vec2 p = lot.center + d * (half + 1.5f) + glm::vec2(-d.y, d.x) * t;
                for (const Polyline& r : n.roads) {
                    for (size_t k = 0; k + 1 < r.points.size() && !street; ++k) {
                        const glm::vec2 s = r.points[k + 1] - r.points[k];
                        const float u = std::clamp(glm::dot(p - r.points[k], s) / std::max(glm::dot(s, s), 1e-6f), 0.0f, 1.0f);
                        street = glm::distance(p, r.points[k] + s * u) < r.width * 0.5f + 5.0f;
                    }
                }
            }
            if (street) sides.push_back(d);
        }
        if (sides.empty()) sides.push_back(streetSide(lot, n.roads));
        const size_t most = lot.kind == "home" ? (lot.units.empty() ? 2u : 4u) : 8u;
        auto& spots = parking_[i];
        for (const glm::vec2 out : sides) {
            const glm::vec2 across{-out.y, out.x};
            const float half = std::abs(glm::dot(out, lot.size)) * 0.5f, width = std::abs(glm::dot(across, lot.size)) * 0.5f;
            const glm::vec2 front = lot.center + out * half;
            // Pour chaque position le long de la clôture : profondeur libre depuis la clôture, sur la largeur d'une voiture.
            struct Candidate {
                float u;
                float score;
            };
            std::vector<Candidate> candidates;
            for (float u = -width + kCarWidth * 0.5f + 0.3f; u <= width - kCarWidth * 0.5f - 0.3f; u += kCell) {
                bool free = true;
                for (float depth = 0.05f; depth <= kInset + kCarLength && free; depth += kCell * 0.5f) {
                    for (float w = -kCarWidth * 0.5f; w <= kCarWidth * 0.5f + 1e-3f && free; w += kCell * 0.5f) {
                        free = !blocked(front - out * depth + across * (u + w));
                    }
                }
                if (free) candidates.push_back({u, std::abs(u)});
            }
            // Les places les plus proches du milieu de la façade d'abord (l'allée devant le portail), sans se chevaucher.
            std::ranges::sort(candidates, {}, &Candidate::score);
            std::vector<float> chosen;
            for (const Candidate& c : candidates) {
                if (spots.size() >= most) break;
                if (std::ranges::any_of(chosen, [&](float u) { return std::abs(u - c.u) < kCarWidth + 0.2f; })) continue;
                chosen.push_back(c.u);
                const glm::vec2 p = front - out * (kInset + kCarLength * 0.5f) + across * c.u;
                // Garée nez vers la maison (elle est entrée en marche avant) : elle roule dans le sens -out.
                spots.emplace_back(p.x, p.y, std::atan2(out.x, out.y));
            }
        }
        total += spots.size();
        summary += " " + lot.id + ":" + std::to_string(spots.size());
        if (spots.empty() && (lot.kind == "home" || lot.kind == "public" || lot.kind == "leisure")) {
            AFL_INFO("Stationnement : aucune place dans la parcelle {}", lot.id);
        }
    }
    AFL_INFO("Stationnement : {} places dans les parcelles ({})", total, summary);
    // Les places deviennent un vrai stationnement : dalle d'enrobé bordée de lignes blanches ; le gazon dessous est caché.
    ColorMeshBuilder pads, lines;
    const glm::vec4 asphalt{0.36f, 0.36f, 0.38f, 1.0f}, paint{0.93f, 0.93f, 0.90f, 1.0f};
    for (size_t i = 0; i < parking_.size(); ++i) {
        const float y = std::min(grids[i].ground, 0.12f) + 0.025f;
        for (const glm::vec3& s : parking_[i]) {
            const glm::vec2 c{s.x, s.y};
            const glm::vec2 along{-std::sin(s.z), -std::cos(s.z)};   // sens de la voiture (nez)
            const glm::vec2 side{-along.y, along.x};
            pads.ribbon({c - along * 2.7f, c + along * 2.7f}, 2.7f, y, asphalt);
            for (const float k : {-1.25f, 1.25f}) lines.ribbon({c + side * k - along * 2.5f, c + side * k + along * 2.5f}, 0.12f, y + 0.005f, paint);
        }
        if (parking_[i].empty()) continue;
        for (Place& place : places_) {
            if (place.lot != static_cast<int>(i)) continue;
            const glm::mat4 t = place.transform;
            const auto& spots = parking_[i];
            place.model->hideMaterialWhere("PLANTE_gazon", [&](const glm::vec3& v) {
                const glm::vec3 w = glm::vec3(t * glm::vec4(v, 1.0f));
                return std::ranges::any_of(spots, [&](const glm::vec3& s) { return underParkingPad(s, {w.x, w.z}); });
            });
        }
    }
    if (total > 0) {
        parkingPads_ = std::make_unique<ColorMesh>(scene_, pads);
        parkingLines_ = std::make_unique<ColorMesh>(scene_, lines);
    }
}

bool NeighborhoodView::underParkingPad(const glm::vec3& spot, glm::vec2 p) {
    const glm::vec2 along{-std::sin(spot.z), -std::cos(spot.z)};
    const glm::vec2 d = p - glm::vec2(spot.x, spot.y);
    return std::abs(glm::dot(d, along)) < 2.8f && std::abs(glm::dot(d, glm::vec2(-along.y, along.x))) < 1.45f;
}

void NeighborhoodView::setActiveLot(int hiddenLot, int animatedLot) {
    animatedLot_ = animatedLot;
    if (hiddenLot == hiddenLot_ && world_) return;
    hiddenLot_ = hiddenLot;
    buildGround();
}

std::vector<glm::vec3> NeighborhoodView::lamps() const {
    std::vector<glm::vec3> out;
    for (const auto& [lot, p] : lamps_) {
        if (lot != hiddenLot_) out.push_back(p);
    }
    return out;
}

void NeighborhoodView::buildGround() {
    const Neighborhood& n = neighborhood_;
    SceneRenderer& scene = scene_;
    const std::vector<std::string>& replaced = replaced_;
    const std::vector<bool>& modelled = modelled_;
    borders_.clear();
    auto isReplaced = [&](std::string_view what) { return std::ranges::find(replaced, what) != replaced.end(); };
    const bool modelSea = isReplaced("sea");
    const bool modelForest = isReplaced("forest");
    const bool modelRoads = isReplaced("roads");
    ColorMeshBuilder b;
    ColorMeshBuilder g;  // sols en herbe (ville, forêt, parcs, parcelles) : gazon détaillé par color.frag
    b.setBakedLight(false);  // dessinés éclairés : pas de fausse lumière figée dans les couleurs
    g.setBakedLight(false);
    const glm::vec2 half = n.size * 0.5f;
    // Sol : le quartier jouable, entouré d'un sol forestier qui s'étend jusqu'à l'horizon.
    const float margin = n.forestMargin;
    const glm::vec2 outer = half + glm::vec2(margin);
    g.quad({-outer.x, -0.02f, -outer.y}, {outer.x, -0.02f, -outer.y}, {outer.x, -0.02f, outer.y}, {-outer.x, -0.02f, outer.y},
           n.forestGround);
    g.quad({-half.x, 0.0f, -half.y}, {half.x, 0.0f, -half.y}, {half.x, 0.0f, half.y}, {-half.x, 0.0f, half.y}, n.ground);
    if (n.seaX && !modelSea) {
        const float coast = *n.seaX;
        b.quad({-outer.x, 0.03f, -outer.y}, {coast, 0.03f, -outer.y}, {coast, 0.03f, outer.y}, {-outer.x, 0.03f, outer.y}, n.sea);
        b.quad({coast - 3.0f, 0.035f, -outer.y}, {coast, 0.035f, -outer.y}, {coast, 0.035f, outer.y},
               {coast - 3.0f, 0.035f, outer.y}, n.sea * glm::vec4(1.15f, 1.1f, 1.04f, 1.0f));  // eau peu profonde
        b.quad({coast - 0.6f, 0.04f, -outer.y}, {coast, 0.04f, -outer.y}, {coast, 0.04f, outer.y},
               {coast - 0.6f, 0.04f, outer.y}, kWhite);  // écume
    }
    // Routes et rivières qui touchent le bord continuent dans la forêt.
    auto extend = [&](std::vector<glm::vec2> points) {
        auto push = [&](glm::vec2 end, glm::vec2 previous) {
            const bool atEdge = std::abs(end.x) >= half.x - 1.0f || std::abs(end.y) >= half.y - 1.0f;
            return atEdge ? end + glm::normalize(end - previous) * (margin + 10.0f) : end;
        };
        if (points.size() >= 2) {
            points.front() = push(points.front(), points[1]);
            points.back() = push(points.back(), points[points.size() - 2]);
        }
        return points;
    };
    for (const Area& park : n.parks) {
        const glm::vec2 lo = park.center - park.size * 0.5f;
        const glm::vec2 hi = park.center + park.size * 0.5f;
        g.quad({lo.x, 0.01f, lo.y}, {hi.x, 0.01f, lo.y}, {hi.x, 0.01f, hi.y}, {lo.x, 0.01f, hi.y}, park.color);
    }
    for (const auto& pond : n.ponds) {
        b.cylinder({pond.center.x, -0.05f, pond.center.y}, pond.radius + 0.8f, 0.07f, {0.91f, 0.86f, 0.70f, 1.0f}, 24);
        b.cylinder({pond.center.x, -0.05f, pond.center.y}, pond.radius, 0.09f, pond.color, 24);
    }
    for (const Polyline& river : n.rivers) {
        const auto points = extend(river.points);
        b.ribbon(points, river.width + 3.0f, 0.02f, river.edge);  // berges sablées
        b.ribbon(points, river.width, 0.04f, river.color);
    }
    for (const Polyline& road : n.roads) {
        if (modelRoads) break;
        const auto points = extend(road.points);
        b.ribbon(points, road.width + 1.2f, 0.05f, road.edge);  // trottoirs
        b.ribbon(points, road.width, 0.07f, road.color);
    }
    for (const Area& bridge : n.bridges) {
        const glm::vec2 lo = bridge.center - bridge.size * 0.5f;
        const glm::vec2 hi = bridge.center + bridge.size * 0.5f;
        b.box({lo.x, 0.0f, lo.y}, {hi.x, 0.45f, hi.y}, bridge.color);
        b.box({lo.x - 0.3f, 0.45f, lo.y}, {lo.x, 1.2f, hi.y}, bridge.color * glm::vec4(0.9f, 0.9f, 0.9f, 1.0f));
        b.box({hi.x, 0.45f, lo.y}, {hi.x + 0.3f, 1.2f, hi.y}, bridge.color * glm::vec4(0.9f, 0.9f, 0.9f, 1.0f));
    }
    std::mt19937 rng(n.seed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (const Lot& lot : n.lots) {
        if (&lot - n.lots.data() == hiddenLot_) continue;
        const glm::vec2 lo = lot.center - lot.size * 0.5f;
        const glm::vec2 hi = lot.center + lot.size * 0.5f;
        const glm::vec4 grass = lot.kind == "land"   ? glm::vec4(0.70f, 0.82f, 0.52f, 1.0f)
                                : lot.kind == "home" ? glm::vec4(0.62f, 0.80f, 0.48f, 1.0f)
                                                     : glm::vec4(0.66f, 0.83f, 0.53f, 1.0f);
        g.quad({lo.x, 0.02f, lo.y}, {hi.x, 0.02f, lo.y}, {hi.x, 0.02f, hi.y}, {lo.x, 0.02f, hi.y}, grass);
        if (!modelled[static_cast<size_t>(&lot - n.lots.data())]) addFeatures(b, lot, rng);
        // Lieu modélisé dans Blender : son modèle contient aussi ses bâtiments (façades, toits, terrasses).
        const bool modelledLot = modelled[static_cast<size_t>(&lot - n.lots.data())];
        const bool shop = lot.kind != "home" && lot.kind != "land";
        if (lot.house && !modelledLot) addBuilding(b, lot.center, *lot.house, shop);
        for (const HouseShape& annex : lot.annexes) {
            if (!modelledLot) addBuilding(b, lot.center, annex, shop);
        }
        if (lot.house && lot.kind == "home") {
            // allée jusqu'à la rue
            const bool north = lot.center.y > 0.0f;
            const float x = lot.center.x;
            const float from = north ? lo.y : lot.center.y + lot.house->depth * 0.5f;
            const float to = north ? lot.center.y - lot.house->depth * 0.5f : hi.y;
            b.quad({x - 0.8f, 0.03f, from}, {x + 0.8f, 0.03f, from}, {x + 0.8f, 0.03f, to}, {x - 0.8f, 0.03f, to},
                   {0.93f, 0.89f, 0.82f, 1.0f});
        }
    }
    // Arbres : positions tirées avec une graine fixe, jamais sur une parcelle, une route ou l'eau.
    for (const TreeArea& area : n.trees) {
        int placed = 0;
        for (int attempt = 0; attempt < area.count * 12 && placed < area.count; ++attempt) {
            const glm::vec2 p = area.origin + glm::vec2(unit(rng), unit(rng)) * area.size;
            if (std::abs(p.x) > half.x - 1.5f || std::abs(p.y) > half.y - 1.5f) continue;
            bool blocked = false;
            for (const Lot& lot : n.lots) {
                blocked |= std::abs(p.x - lot.center.x) < lot.size.x * 0.5f + 1.5f &&
                           std::abs(p.y - lot.center.y) < lot.size.y * 0.5f + 1.5f;
            }
            for (const Polyline& road : n.roads) blocked |= distanceToPolyline(p, road.points) < road.width * 0.5f + 2.0f;
            for (const Polyline& river : n.rivers) blocked |= distanceToPolyline(p, river.points) < river.width * 0.5f + 3.0f;
            for (const auto& pond : n.ponds) blocked |= glm::length(p - pond.center) < pond.radius + 2.5f;
            if (blocked) continue;
            addTree(b, p, 0.75f + 0.5f * unit(rng), static_cast<int>(unit(rng) * 9.0f) % 9 == 0 ? 3 : placed % 3);
            ++placed;
        }
    }
    // Forêt périphérique : dense, jamais sur l'eau ni sur une route prolongée.
    if (!modelForest) {
        std::vector<std::vector<glm::vec2>> waters;
        std::vector<std::pair<std::vector<glm::vec2>, float>> blockers;
        for (const Polyline& river : n.rivers) blockers.push_back({extend(river.points), river.width * 0.5f + 3.5f});
        for (const Polyline& road : n.roads) blockers.push_back({extend(road.points), road.width * 0.5f + 2.5f});
        int placed = 0;
        for (int attempt = 0; attempt < n.forestCount * 6 && placed < n.forestCount; ++attempt) {
            const glm::vec2 p{(unit(rng) * 2.0f - 1.0f) * outer.x, (unit(rng) * 2.0f - 1.0f) * outer.y};
            if (std::abs(p.x) < half.x + 1.0f && std::abs(p.y) < half.y + 1.0f) continue;  // quartier jouable
            if (n.seaX && p.x < *n.seaX + 2.0f) continue;                                       // mer
            bool blocked = false;
            for (const auto& [points, clearance] : blockers) blocked |= distanceToPolyline(p, points) < clearance;
            if (blocked) continue;
            addTree(b, p, 0.9f + 0.7f * unit(rng), static_cast<int>(unit(rng) * 14.0f) % 14 == 0 ? 3 : placed % 3);
            ++placed;
        }
    }
    world_ = std::make_unique<ColorMesh>(scene, b);
    ground_ = std::make_unique<ColorMesh>(scene, g);
    for (const Lot& lot : n.lots) borders_.push_back(lotBorder(scene, lot));
}

NeighborhoodView::~NeighborhoodView() = default;

int NeighborhoodView::lotAt(float x, float z) const {
    for (size_t i = 0; i < neighborhood_.lots.size(); ++i) {
        if (neighborhood_.lots[i].contains({x, z})) return static_cast<int>(i);
    }
    return -1;
}

float NeighborhoodView::lotTop(int lot) const {
    if (lot < 0 || lot >= static_cast<int>(neighborhood_.lots.size())) return 0.0f;
    const Lot& l = neighborhood_.lots[static_cast<size_t>(lot)];
    for (const Feature& f : l.features) {
        if (f.type == "statue") return 15.0f;
    }
    if (!l.house) return 1.5f;
    auto top = [](const HouseShape& h) { return h.height() + (h.gable ? std::min(h.width, h.depth) * 0.38f : 2.2f); };
    float highest = top(*l.house);
    for (const HouseShape& annex : l.annexes) highest = std::max(highest, top(annex));
    return highest;
}

void NeighborhoodView::setRoute(const std::vector<glm::vec2>& points) {
    if (points.size() < 2) {
        route_.reset();
        return;
    }
    ColorMeshBuilder b;
    constexpr glm::vec4 kRouteEdge{0.98f, 0.97f, 1.0f, 1.0f};
    constexpr glm::vec4 kRoute{0.55f, 0.36f, 0.72f, 1.0f};  // lavande de l'interface, foncée pour se lire sur la route
    // Un ruban par tronçon et un disque à chaque virage : largeur constante, même dans les angles droits.
    for (size_t i = 0; i + 1 < points.size(); ++i) b.ribbon({points[i], points[i + 1]}, 2.6f, 0.16f, kRouteEdge);
    for (size_t i = 1; i + 1 < points.size(); ++i) b.cylinder({points[i].x, 0.0f, points[i].y}, 1.3f, 0.16f, kRouteEdge, 16);
    for (size_t i = 0; i + 1 < points.size(); ++i) b.ribbon({points[i], points[i + 1]}, 1.7f, 0.18f, kRoute);
    for (size_t i = 1; i + 1 < points.size(); ++i) b.cylinder({points[i].x, 0.0f, points[i].y}, 0.85f, 0.18f, kRoute, 16);
    for (const glm::vec2 end : {points.front(), points.back()}) {  // pastilles de départ et d'arrivée
        b.cylinder({end.x, 0.0f, end.y}, 2.4f, 0.2f, kRouteEdge, 20);
        b.cylinder({end.x, 0.0f, end.y}, 1.6f, 0.22f, kRoute, 20);
    }
    route_ = std::make_unique<ColorMesh>(scene_, b);
}

void NeighborhoodView::draw(VkCommandBuffer cmd) const {
    const glm::mat4 identity(1.0f);
    scene_.bindColor(cmd, SceneRenderer::Phase::Opaque);
    ground_->draw(cmd, identity, glm::vec4(1.0f), true, 15.0f);  // herbe : gazon détaillé (shaders/surface.glsl)
    if (parkingPads_) parkingPads_->draw(cmd, identity, glm::vec4(1.0f), true, 16.0f);    // places : enrobé
    if (parkingLines_) parkingLines_->draw(cmd, identity, glm::vec4(1.0f), true, 19.0f);  // et marquage
    world_->draw(cmd, identity, glm::vec4(1.0f), true);  // routes, plage, eau, volumes : jour et nuit
    if (!decors_.empty() || !places_.empty() || vehicle_) {
        scene_.bindMesh(cmd, SceneRenderer::Phase::Opaque);
        scene_.renderer().gpuMark("·sol et routes");
        // Hors du champ de la vue en cours (caméra, carte d'ombre) : pas dessiné.
        const auto seen = [&](const SkinnedModel& m, const glm::mat4& t) {
            const auto& [lo, hi] = m.placedBounds();
            return scene_.visible(lo, hi, t);
        };
        for (const Decor& decor : decors_) {
            if (seen(*decor.model, identity)) decor.model->draw(cmd, identity, SceneRenderer::Phase::Opaque);
        }
        scene_.renderer().gpuMark("·décors");
        const auto shown = [&](const Place& place) {
            return place.lot != hiddenLot_ && !(place.detail && place.lot == animatedLot_) && seen(*place.model, place.transform);
        };
        for (const Place& place : places_) {
            if (shown(place)) place.model->draw(cmd, place.transform, SceneRenderer::Phase::Opaque, false, lampGlow_);
        }
        scene_.renderer().gpuMark("·lieux");
        if (vehicle_) vehicle_->draw(cmd, vehicleTransform_, SceneRenderer::Phase::Opaque);
        scene_.bindMesh(cmd, SceneRenderer::Phase::Outline);  // trait de contour illustré, comme les personnages
        for (const Decor& decor : decors_) {
            if (decor.outline && seen(*decor.model, identity)) decor.model->draw(cmd, identity, SceneRenderer::Phase::Outline);
        }
        for (const Place& place : places_) {
            if (shown(place)) place.model->draw(cmd, place.transform, SceneRenderer::Phase::Outline);
        }
        if (vehicle_) vehicle_->draw(cmd, vehicleTransform_, SceneRenderer::Phase::Outline);
        scene_.bindColor(cmd, SceneRenderer::Phase::Opaque);
    }
    if (route_) route_->draw(cmd, identity);
    for (size_t i = 0; i < borders_.size(); ++i) {
        const int index = static_cast<int>(i);
        if (index == hiddenLot_) continue;
        // Blanc par défaut, lavande au survol, violet vif à la sélection, doré pour la maison de la famille.
        glm::vec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
        glm::mat4 lift = identity;
        if (index == owned_) tint = {1.0f, 0.72f, 0.25f, 1.0f};
        if (index == hovered_) tint = {0.80f, 0.65f, 0.95f, 1.0f};
        if (index == selected_) {
            tint = {0.52f, 0.30f, 0.78f, 1.0f};
            lift[3][1] = 0.05f;
        }
        // Bordure ordinaire : éclairée comme le décor (elle ne luit plus en blanc pur la nuit) ; les états (survol,
        // sélection, maison de la famille) restent vifs, c'est de l'interface.
        const bool plain = index != owned_ && index != hovered_ && index != selected_;
        borders_[i]->draw(cmd, lift, tint, plain);
    }
}

} // namespace afl::game::world
