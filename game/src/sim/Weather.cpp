#include "Weather.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

const char* skyName(Sky sky) { return kSkyNames[static_cast<size_t>(sky)]; }

WeatherTuning WeatherTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    WeatherTuning out;
    const auto root = doc.child("Weather");
    out.daysPerMonth = std::max(1, root.attribute("days_per_month").as_int(7));
    out.startMonth = std::clamp(root.attribute("start_month").as_int(11), 1, 12);
    out.continuity = std::max(0.0f, root.attribute("continuity").as_float(35.0f));
    for (auto m : root.children("Month")) {
        const int id = m.attribute("id").as_int(0);
        if (id < 1 || id > 12) continue;
        ClimateMonth& month = out.months[static_cast<size_t>(id - 1)];
        month.minC = m.attribute("min").as_float(20.0f);
        month.maxC = std::max(month.minC, m.attribute("max").as_float(30.0f));
        for (size_t s = 0; s < kSkyNames.size(); ++s) month.chances[s] = std::max(0.0f, m.attribute(kSkyNames[s]).as_float(0.0f));
    }
    for (auto e : root.children("Effects")) {
        const std::string name = e.attribute("condition").as_string();
        const auto it = std::ranges::find_if(kSkyNames, [&](const char* n) { return name == n; });
        if (it == kSkyNames.end()) continue;
        NeedRates rates;
        std::istringstream effects(e.attribute("needs").as_string());
        for (std::string pair; effects >> pair;) {
            const auto colon = pair.find(':');
            if (colon != std::string::npos) rates[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
        }
        out.effects[static_cast<Sky>(it - kSkyNames.begin())] = std::move(rates);
    }
    return out;
}

double Weather::unit(long long day, uint32_t stream) const {
    // SplitMix64 : stable sur toutes les machines et toutes les versions du compilateur.
    uint64_t x = seed_ ^ (static_cast<uint64_t>(day) * 0x9E3779B97F4A7C15ull) ^ (static_cast<uint64_t>(stream) << 32);
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return static_cast<double>(x >> 11) / static_cast<double>(1ull << 53);
}

int Weather::monthOf(long long day) const {
    const long long index = (std::max(1LL, day) - 1) / tuning_.daysPerMonth;
    return static_cast<int>((index + tuning_.startMonth - 1) % 12) + 1;
}

Sky Weather::draw(long long day, int previous) const {
    std::array<float, 6> chances = tuning_.months[static_cast<size_t>(monthOf(day) - 1)].chances;
    if (previous >= 0 && chances[static_cast<size_t>(previous)] > 0.0f) chances[static_cast<size_t>(previous)] += tuning_.continuity;
    float total = 0.0f;
    for (const float c : chances) total += c;
    if (total <= 0.0f) return Sky::Sunny;
    float pick = static_cast<float>(unit(day, 1)) * total;
    for (size_t s = 0; s < chances.size(); ++s) {
        if (pick < chances[s]) return static_cast<Sky>(s);
        pick -= chances[s];
    }
    return Sky::Sunny;
}

Sky Weather::skyOf(long long day) const {
    // Le temps de la veille (tiré sans tenir compte de l'avant-veille) favorise la continuité, sans remonter tout le
    // calendrier : calcul immédiat pour n'importe quel jour.
    const int previous = day > 1 ? static_cast<int>(draw(day - 1, -1)) : -1;
    return draw(day, previous);
}

WeatherNow Weather::at(long long totalMinutes) const {
    WeatherNow now;
    const long long day = totalMinutes / (24 * 60) + 1;
    const float hour = static_cast<float>(totalMinutes % (24 * 60)) / 60.0f;
    now.sky = skyOf(day);
    now.month = monthOf(day);
    const ClimateMonth& month = tuning_.months[static_cast<size_t>(now.month - 1)];
    // Températures : plus chaud vers 15 h, plus frais vers 5 h ; un peu de variation d'un jour à l'autre.
    float low = month.minC + static_cast<float>(unit(day, 2) - 0.5) * 2.0f;
    float high = month.maxC + static_cast<float>(unit(day, 3) - 0.5) * 3.0f;
    switch (now.sky) {
    case Sky::Harmattan: low -= 2.5f; high += 0.5f; now.haze = 0.6f + 0.3f * static_cast<float>(unit(day, 4)); break;
    case Sky::Cloudy: high -= 1.5f; now.clouds = 0.6f; break;
    case Sky::Rain: high -= 3.0f; now.clouds = 0.85f; break;
    case Sky::Storm: high -= 4.0f; now.clouds = 1.0f; break;
    case Sky::Heat: high += 4.0f; low += 1.5f; break;
    case Sky::Sunny: now.clouds = 0.1f; break;
    }
    // Minimum à 5 h, maximum à 15 h (montée douce), puis baisse régulière jusqu'au petit matin suivant.
    float curve = 0.0f;
    if (hour >= 5.0f && hour <= 15.0f) {
        curve = 0.5f - 0.5f * std::cos((hour - 5.0f) / 10.0f * std::numbers::pi_v<float>);
    } else {
        const float since = hour > 15.0f ? hour - 15.0f : hour + 9.0f;  // heures depuis 15 h
        curve = 1.0f - since / 14.0f;
    }
    now.temperatureC = low + (high - low) * std::clamp(curve, 0.0f, 1.0f);
    // Pluie : une averse (ou un orage) l'après-midi ou le soir, d'une à quatre heures.
    if (now.sky == Sky::Rain || now.sky == Sky::Storm) {
        const float start = 13.0f + static_cast<float>(unit(day, 5)) * 7.0f;
        const float length = 1.0f + static_cast<float>(unit(day, 6)) * 3.0f;
        if (hour >= start && hour <= start + length) {
            const float u = (hour - start) / length;
            now.rain = std::sin(u * std::numbers::pi_v<float>) * (now.sky == Sky::Storm ? 1.0f : 0.6f);
            now.clouds = 1.0f;
            if (now.sky == Sky::Storm) {
                // Éclairs : brefs, quelques-uns par heure au cœur de l'orage.
                const long long tick = totalMinutes;
                now.lightning = u > 0.2f && u < 0.8f && unit(tick, 7) < 0.06;
            }
        }
    }
    return now;
}

std::vector<Sky> Weather::forecast(long long fromDay, int days) const {
    std::vector<Sky> out;
    for (int d = 0; d < days; ++d) out.push_back(skyOf(fromDay + d));
    return out;
}

} // namespace afl::game::sim
