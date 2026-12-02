// Tests du ciel (data/tuning/sky.xml, world::SkyTuning) : course du soleil à la latitude de la ville (levé à l'est,
// haut à midi, couché à l'ouest, sous l'horizon la nuit), lumière jamais rasante, étoiles la nuit seulement,
// couleurs interpolées entre les clés horaires, phases de la lune, constantes du ciel dessiné.
#include "world/SkyTuning.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using afl::game::world::SkyTuning;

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
    const SkyTuning sky = SkyTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "sky.xml");
    CHECK(sky.keys.size() >= 4);
    CHECK(std::abs(sky.latitude + 20.2f) < 0.01f);  // île Maurice (hémisphère sud)

    const float december = 340.0f;
    const auto noon = sky.at(12.5, december, 10.0);
    const auto morning = sky.at(7.5, december, 10.0);
    const auto evening = sky.at(17.5, december, 10.0);
    const auto midnight = sky.at(0.5, december, 10.0);

    // Soleil : presque au zénith à midi en décembre (été austral, 20,2° S), à l'est le matin, à l'ouest le soir.
    CHECK(noon.sunDirection.y > 0.95f);
    CHECK(noon.sunDirection.z > 0.0f);            // Z vers le sud : en décembre, le soleil passe un peu au sud du zénith
    CHECK(morning.sunDirection.x > 0.5f);         // X vers l'est
    CHECK(morning.sunDirection.y > 0.0f && morning.sunDirection.y < noon.sunDirection.y);
    CHECK(evening.sunDirection.x < -0.5f);
    CHECK(midnight.sunDirection.y < 0.0f);
    // En juin (hiver austral), le soleil de midi passe au nord, plus bas qu'en décembre.
    CHECK(sky.at(12.5, 172.0f, 10.0).sunDirection.z < 0.0f && sky.at(12.5, 172.0f, 10.0).sunDirection.y < noon.sunDirection.y);

    // Lumière principale : jamais à moins de 8° au-dessus de l'horizon.
    for (double h = 0.0; h < 24.0; h += 0.5) {
        CHECK(sky.at(h, december, 10.0).lightDirection.y >= std::sin(8.0f * 3.14159265f / 180.0f) - 1e-3f);
    }

    // Étoiles : la nuit seulement.
    CHECK(midnight.stars > 0.99f);
    CHECK(noon.stars < 0.01f);
    CHECK(sky.at(22.0, december, 10.0).stars > 0.99f);

    // Couleurs : à une heure clé, exactement la clé ; entre deux, entre les deux.
    const auto& k12 = *std::find_if(sky.keys.begin(), sky.keys.end(), [](const SkyTuning::Key& k) { return k.hour == 12.0f; });
    CHECK(std::abs(sky.at(12.0, december, 10.0).skyTop.b - k12.skyTop.b) < 1e-4f);
    CHECK(noon.skyTop.b > midnight.skyTop.b);  // ciel de jour plus clair que la nuit

    // Lune : phase entre 0 et 1, qui avance d'un jour à l'autre ; pleine lune à l'opposé du soleil.
    const float p0 = sky.at(0.0, december, 0.0).moonPhase;
    const float p1 = sky.at(0.0, december, 1.0).moonPhase;
    CHECK(p0 >= 0.0f && p0 < 1.0f);
    CHECK(std::abs((p1 - p0) - 1.0f / sky.moonCycleDays) < 1e-4f);
    const double fullMoonDay = sky.moonCycleDays * 0.5;
    const auto full = sky.at(0.5, december, fullMoonDay);
    CHECK(full.moonDirection.y > 0.5f);           // pleine lune haute à minuit

    // Constantes du ciel dessiné : couverture au moins celle du beau temps, étoiles voilées par les nuages.
    SkyTuning::Weather clear;
    SkyTuning::Weather cloudy;
    cloudy.clouds = 1.0f;
    const auto a = sky.state(midnight, clear);
    const auto b = sky.state(midnight, cloudy);
    CHECK(a.up.w >= sky.cloudCoverage - 1e-4f);
    CHECK(b.up.w > a.up.w);
    CHECK(b.forward.w < a.forward.w);

    if (failures == 0) std::printf("ciel : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
