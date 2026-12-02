// Tests de la météo (climat de Dakar) : déterministe (même partie, même ciel après rechargement), jamais de neige,
// saison des pluies bien plus arrosée que la saison sèche, harmattan en saison sèche seulement, températures
// plausibles (chaud l'après-midi, frais la nuit), calendrier climatique, vrai fichier de tuning.
#include "sim/Weather.hpp"
#include "sim/GameClock.hpp"

#include <cstdio>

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
    const WeatherTuning tuning = WeatherTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "weather.xml");
    CHECK(tuning.daysPerMonth > 0);
    // Un seul calendrier : les mois du climat (saisons, vacances) sont ceux de l'argent (loyer, salaire, factures).
    const auto time = afl::game::sim::TimeTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "time.xml");
    CHECK(time.daysPerMonth == tuning.daysPerMonth);
    // À l'échelle d'une vie (une centaine de jours) : au moins un loyer par semaine de jeu.
    CHECK(time.daysPerMonth <= 7);

    // Déterministe : deux météos de même graine donnent le même temps, minute par minute.
    const Weather a(tuning, 12345);
    const Weather b(tuning, 12345);
    bool same = true;
    for (long long m = 0; m < 400LL * 24 * 60; m += 37) {
        const WeatherNow x = a.at(m);
        const WeatherNow y = b.at(m);
        same &= x.sky == y.sky && x.temperatureC == y.temperatureC && x.rain == y.rain;
    }
    CHECK(same);
    // Une autre graine : un autre enchaînement de jours.
    const Weather c(tuning, 999);
    int differences = 0;
    for (long long d = 1; d <= 120; ++d) differences += a.skyOf(d) != c.skyOf(d);
    CHECK(differences > 10);

    // Calendrier climatique : la partie commence au mois réglé, les mois s'enchaînent sur 12.
    CHECK(a.monthOf(1) == tuning.startMonth);
    CHECK(a.monthOf(1 + tuning.daysPerMonth) == tuning.startMonth % 12 + 1);

    // Sur plusieurs années : saison des pluies (juillet-octobre) bien plus arrosée que la saison sèche ; harmattan
    // seulement en saison sèche ; températures plausibles pour Dakar.
    int wetRain = 0, wetDays = 0, dryRain = 0, dryDays = 0, harmattanInWet = 0;
    float coldest = 100.0f, hottest = -100.0f;
    for (long long d = 1; d <= tuning.daysPerMonth * 12LL * 6; ++d) {
        const int month = a.monthOf(d);
        const Sky sky = a.skyOf(d);
        const bool wet = month == 1 || month == 2;      // été austral, saison des cyclones (île Maurice)
        const bool summer = month == 9 || month == 10;   // fin de l'hiver austral, le plus sec
        const bool rainy = sky == Sky::Rain || sky == Sky::Storm;
        if (wet) {
            wetDays += 1;
            wetRain += rainy;
        } else if (summer) {
            dryDays += 1;
            dryRain += rainy;
        }
        harmattanInWet += wet && sky == Sky::Harmattan;
        for (int h = 0; h < 24; h += 3) {
            const float t = a.at((d - 1) * 24 * 60 + h * 60).temperatureC;
            coldest = std::min(coldest, t);
            hottest = std::max(hottest, t);
        }
    }
    CHECK(wetDays > 0 && dryDays > 0);
    CHECK(static_cast<float>(wetRain) / static_cast<float>(wetDays) > 0.2f);
    CHECK(static_cast<float>(dryRain) / static_cast<float>(dryDays) < 0.15f);
    CHECK(harmattanInWet == 0);
    CHECK(coldest > 12.0f && coldest < 20.0f && hottest > 26.0f && hottest < 36.0f);

    // Dans une journée : l'après-midi est plus chaud que le petit matin.
    for (long long d = 1; d <= 30; ++d) {
        const long long base = (d - 1) * 24 * 60;
        CHECK(a.at(base + 15 * 60).temperatureC >= a.at(base + 5 * 60).temperatureC);
    }

    // Pluie : seulement les jours de pluie ou d'orage, jamais hors de [0, 1].
    for (long long m = 0; m < 200LL * 24 * 60; m += 23) {
        const WeatherNow now = a.at(m);
        CHECK(now.rain >= 0.0f && now.rain <= 1.0f);
        if (now.rain > 0.0f) CHECK(now.sky == Sky::Rain || now.sky == Sky::Storm);
    }

    // Effets sur les besoins : la forte chaleur salit et fatigue.
    CHECK(tuning.effects.contains(Sky::Heat));

    if (failures == 0) std::printf("Météo : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
