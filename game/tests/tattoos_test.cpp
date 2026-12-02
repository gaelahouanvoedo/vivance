// Tests des tatouages : sauvegarde (JSON), lecture des cartes de zones, encre posée au bon endroit et seulement là,
// tour complet d'un membre (bracelet sans raccord, chemin le plus court autour du cylindre), et le vrai catalogue
// (data/tuning/tattoos.xml + cartes générées par tools/cas/build_tattoos.py).
#include "cas/Appearance.hpp"
#include "cas/Tattoos.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

using namespace afl::game::cas;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

// Zone plane de 20 x 20 cm couvrant toute une texture de 40 x 40 cases (0,5 cm par case), centrée sur 0.
ZoneMap planeMap() {
    ZoneMap m;
    m.skinWidth = m.skinHeight = 40;
    m.width = m.height = 40;
    m.sMin = m.tMin = -10.0f;
    m.sMax = m.tMax = 10.0f;
    m.texels.resize(40 * 40);
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 40; ++x) {
            auto& t = m.texels[static_cast<size_t>(y * 40 + x)];
            t.s = static_cast<int16_t>(std::lround((-10.0f + 0.5f * (static_cast<float>(x) + 0.5f)) * ZoneMap::kUnitsPerCm));
            t.t = static_cast<int16_t>(std::lround((10.0f - 0.5f * (static_cast<float>(y) + 0.5f)) * ZoneMap::kUnitsPerCm));
            t.weight = 255;
        }
    }
    return m;
}

DesignImage solid(int w, int h) {
    DesignImage d;
    d.width = w;
    d.height = h;
    d.alpha.assign(static_cast<size_t>(w * h), 255);
    return d;
}

std::vector<uint8_t> whiteSkin(int w, int h) { return std::vector<uint8_t>(static_cast<size_t>(w * h * 4), 255); }

uint8_t red(const std::vector<uint8_t>& px, int w, int x, int y) { return px[static_cast<size_t>((y * w + x) * 4)]; }

} // namespace

int main() {
    // --- Sauvegarde : aller-retour JSON, valeurs bornées, entrées incomplètes ignorées.
    Tattoo t{"rose", "chest", "navy", 6.5f, 1.0f, 2.0f, 15.0f, 0.7f, true};
    CHECK(Tattoo::fromJson(t.toJson()) == t);
    CHECK(!Tattoo::fromJson(nlohmann::json{{"zone", "chest"}}));
    CHECK(Tattoo::fromJson(nlohmann::json{{"design", "rose"}, {"zone", "back"}, {"opacity", 3.0}})->opacity == 1.0f);
    Appearance a;
    a.tattoos = {t};
    CHECK(Appearance::fromJson(a.toJson()).tattoos == a.tattoos);
    CHECK(Appearance::fromJson(nlohmann::json::object()).tattoos.empty());  // anciennes sauvegardes

    // --- Encre : motif plein de 4 cm au centre d'une zone plane.
    {
        const ZoneMap m = planeMap();
        const DesignImage d = solid(8, 8);
        auto px = whiteSkin(40, 40);
        inkTattoo(px, 40, 40, m, d, false, {0.0f, 0.0f, 0.0f}, Tattoo{"x", "z", "", 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, false});
        CHECK(red(px, 40, 20, 20) < 10);    // centre : encré
        CHECK(red(px, 40, 2, 2) == 255);    // coin : intact
        CHECK(red(px, 40, 20, 26) == 255);  // 3 cm sous le centre : hors du motif (2 cm de demi-largeur)
        // Déplacé de 5 cm vers la droite et le haut.
        auto moved = whiteSkin(40, 40);
        inkTattoo(moved, 40, 40, m, d, false, {0.0f, 0.0f, 0.0f}, Tattoo{"x", "z", "", 4.0f, 5.0f, 5.0f, 0.0f, 1.0f, false});
        CHECK(red(moved, 40, 30, 10) < 10);
        CHECK(red(moved, 40, 20, 20) == 255);
        // Opacité : encre à moitié, mélange multiplicatif (entre la peau et l'encre).
        auto half = whiteSkin(40, 40);
        inkTattoo(half, 40, 40, m, d, false, {0.0f, 0.0f, 0.0f}, Tattoo{"x", "z", "", 4.0f, 0.0f, 0.0f, 0.0f, 0.5f, false});
        CHECK(red(half, 40, 20, 20) > 150 && red(half, 40, 20, 20) < 220);
        // Case hors zone (poids nul) : jamais encrée.
        ZoneMap holed = m;
        holed.texels[20 * 40 + 20].weight = 0;
        auto skipped = whiteSkin(40, 40);
        inkTattoo(skipped, 40, 40, holed, d, false, {0.0f, 0.0f, 0.0f}, Tattoo{"x", "z", "", 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, false});
        CHECK(red(skipped, 40, 20, 20) == 255);
        CHECK(red(skipped, 40, 21, 20) < 10);
        // Texture deux fois plus grande que la carte : même dessin, à l'échelle.
        auto big = whiteSkin(80, 80);
        inkTattoo(big, 80, 80, m, d, false, {0.0f, 0.0f, 0.0f}, Tattoo{"x", "z", "", 4.0f, 0.0f, 0.0f, 0.0f, 1.0f, false});
        CHECK(red(big, 80, 40, 40) < 10);
        CHECK(red(big, 80, 4, 4) == 255);
    }

    // --- Rotation : motif 4 x 1 cm (bande horizontale) tourné de 90° -> bande verticale.
    {
        const ZoneMap m = planeMap();
        DesignImage bar = solid(8, 2);
        auto px = whiteSkin(40, 40);
        inkTattoo(px, 40, 40, m, bar, false, {0, 0, 0}, Tattoo{"x", "z", "", 4.0f, 0.0f, 0.0f, 90.0f, 1.0f, false});
        CHECK(red(px, 40, 20, 17) < 10);    // 1,5 cm au-dessus du centre
        CHECK(red(px, 40, 17, 20) == 255);  // 1,5 cm à gauche : plus rien
    }

    // --- Cylindre de 20 cm de tour : un motif posé près de la couture passe de l'autre côté (chemin le plus court),
    // un bracelet fait le tour complet.
    {
        ZoneMap m = planeMap();
        m.cylinder = true;
        m.circumference = 20.0f;
        const DesignImage d = solid(8, 8);
        auto px = whiteSkin(40, 40);
        inkTattoo(px, 40, 40, m, d, false, {0, 0, 0}, Tattoo{"x", "z", "", 4.0f, 9.5f, 0.0f, 0.0f, 1.0f, false});
        CHECK(red(px, 40, 39, 20) < 10);  // bord droit
        CHECK(red(px, 40, 1, 20) < 10);   // repasse par le bord gauche (même point du bras)
        CHECK(red(px, 40, 20, 20) == 255);
        DesignImage band = solid(8, 2);
        auto ring = whiteSkin(40, 40);
        inkTattoo(ring, 40, 40, m, band, true, {0, 0, 0}, Tattoo{"x", "z", "", 6.0f, 0.0f, 0.0f, 0.0f, 1.0f, false});
        bool around = true;
        for (int x = 0; x < 40; ++x) around = around && red(ring, 40, x, 20) < 10;
        CHECK(around);
        CHECK(red(ring, 40, 20, 5) == 255);
    }

    // --- Fichier .atz : en-tête et données compressées lus comme l'outil les écrit (cartes réelles plus bas).
    {
        std::vector<std::byte> junk(16, std::byte{0});
        CHECK(!ZoneMap::parse(junk));
    }

    // --- Vrai catalogue et vraies cartes.
    const TattooCatalog catalog(AFL_SOURCE_DIR);
    CHECK(!catalog.empty());
    CHECK(catalog.allowed("adult"));
    CHECK(!catalog.allowed("child"));
    CHECK(!catalog.allowed("baby"));
    for (const auto& zone : catalog.zones()) {
        for (const char* sex : {"F", "M"}) {
            const ZoneMap* m = catalog.map(zone.id, sex);
            CHECK(m != nullptr);
            if (!m) continue;
            CHECK(m->cylinder == zone.cylinder);
            CHECK(m->tMax > m->tMin && m->sMax > m->sMin);
            const Tattoo made = catalog.make(catalog.designs().front().id, zone.id, sex);
            CHECK(made.x >= m->sMin && made.x <= m->sMax && made.y >= m->tMin && made.y <= m->tMax);
        }
    }
    for (const auto& design : catalog.designs()) {
        const DesignImage* image = catalog.image(design.id);
        CHECK(image != nullptr && image->width > 0);
    }
    const auto* band = catalog.design("band_lines");
    CHECK(band && band->wrap && !catalog.fits(*band, *catalog.zone("back")) && catalog.fits(*band, *catalog.zone("forearm_l")));
    // Composition réelle : un tatouage sur le haut du bras gauche change la peau, et seulement dans sa zone.
    {
        const ZoneMap* m = catalog.map("upperarm_l", "M");
        if (m) {
            std::vector<uint8_t> skin(static_cast<size_t>(m->skinWidth) * static_cast<size_t>(m->skinHeight) * 4, 200);
            const auto before = skin;
            catalog.composite(skin, m->skinWidth, m->skinHeight, {catalog.make("compass", "upperarm_l", "M")}, "M");
            size_t changed = 0;
            size_t outside = 0;
            for (int y = 0; y < m->skinHeight; ++y) {
                for (int x = 0; x < m->skinWidth; ++x) {
                    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(m->skinWidth) + static_cast<size_t>(x)) * 4;
                    if (skin[i] == before[i]) continue;
                    ++changed;
                    if (x < m->x0 || y < m->y0 || x >= m->x0 + m->width || y >= m->y0 + m->height) ++outside;
                }
            }
            CHECK(changed > 500);
            CHECK(outside == 0);
        }
    }
    // Tirage au hasard : jamais pour un enfant ; quand il y en a, il est valable.
    std::mt19937 rng(7);
    for (int i = 0; i < 200; ++i) {
        CHECK(catalog.random("F", "child", rng).empty());
        for (const Tattoo& r : catalog.random("M", "adult", rng)) {
            CHECK(catalog.design(r.design) && catalog.zone(r.zone) && catalog.ink(r.ink));
        }
    }

    if (failures == 0) std::printf("tatouages : tout est bon\n");
    return failures == 0 ? 0 : 1;
}
