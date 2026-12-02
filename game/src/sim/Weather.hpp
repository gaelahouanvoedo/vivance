#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "sim/Needs.hpp"

namespace afl::game::sim {

// Temps qu'il fait (climat de Dakar : jamais de neige).
enum class Sky { Sunny, Cloudy, Harmattan, Rain, Storm, Heat };
inline constexpr std::array<const char*, 6> kSkyNames{"sunny", "cloudy", "harmattan", "rain", "storm", "heat"};
const char* skyName(Sky sky);

struct ClimateMonth {
    float minC = 20.0f;
    float maxC = 30.0f;
    std::array<float, 6> chances{};  // dans l'ordre de Sky
};

// Réglages (data/tuning/weather.xml).
struct WeatherTuning {
    int daysPerMonth = 7;  // jours de jeu par mois du calendrier climatique
    int startMonth = 11;   // mois de départ d'une nouvelle partie (1 à 12)
    float continuity = 35.0f;
    std::array<ClimateMonth, 12> months{};
    std::map<Sky, NeedRates> effects;  // effets sur les besoins (en plus de la baisse naturelle)
    static WeatherTuning load(const std::filesystem::path& file);
};

// Le temps à un instant donné.
struct WeatherNow {
    Sky sky = Sky::Sunny;   // temps du jour
    int month = 1;          // mois du calendrier climatique (1 = janvier)
    float temperatureC = 25.0f;
    float rain = 0.0f;      // intensité de la pluie maintenant (0 : sec, 1 : averse d'orage)
    float clouds = 0.0f;    // couverture nuageuse (0 à 1)
    float haze = 0.0f;      // brume sèche de l'harmattan (0 à 1)
    bool lightning = false; // éclair en ce moment (orage)
};

// Météo déterministe : même graine, même jour -> même temps (une partie rechargée retrouve exactement le même ciel).
// Pas de simulation physique : un tirage par jour selon le mois, qui favorise le temps de la veille (épisodes),
// puis une évolution heure par heure (chaleur de l'après-midi, averses en fin de journée, fraîcheur de la nuit).
class Weather {
public:
    Weather(const WeatherTuning& tuning, uint64_t seed) : tuning_(tuning), seed_(seed) {}

    int monthOf(long long day) const;  // mois climatique (1 à 12) d'un jour de jeu (1, 2, 3...)
    Sky skyOf(long long day) const;    // temps de la journée
    WeatherNow at(long long totalMinutes) const;
    // Prévisions : le temps des prochains jours.
    std::vector<Sky> forecast(long long fromDay, int days) const;

private:
    Sky draw(long long day, int previous) const;  // tirage du jour (previous : temps de la veille, -1 : aucun)
    double unit(long long day, uint32_t stream) const;  // nombre pseudo-aléatoire [0, 1) propre au jour

    const WeatherTuning& tuning_;
    uint64_t seed_;
};

} // namespace afl::game::sim
