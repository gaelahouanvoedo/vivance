#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Vitesses du temps (comme dans les jeux de simulation de vie : pause, normale, rapide, ultra-rapide).
enum class GameSpeed { Pause = 0, Normal = 1, Fast = 2, Ultra = 3 };

// Réglages du temps (data/tuning/time.xml).
struct TimeTuning {
    int startHour = 8;       // heure du début d'une nouvelle partie (jour 1, lundi)
    double normalMinutesPerSecond = 1.0;  // vitesse normale : 1 minute de jeu par seconde (journée de 24 min)
    int daysPerMonth = 30;   // calendrier simplifié : loyers et factures chaque mois
    std::array<double, 4> multipliers{0.0, 1.0, 3.0, 8.0};  // pause, ×1, ×3, ×8 (multiples de la vitesse normale)
    double sleepMultiplier = 25.0;  // tout le foyer dort : le temps file d'autant (comme les jeux de simulation de vie)
    int maxMinutesPerUpdate = 60;  // au plus N minutes de jeu par image (une saccade ne fait pas « sauter » la journée)

    static TimeTuning load(const std::filesystem::path& file);
};

// L'heure universelle du jeu : une seule référence de temps pour toute la simulation (personnages, emplois,
// commerces, loyers, éclairage). Compte des minutes entières depuis le début de la partie (jour 1 à 00:00) ;
// le temps réel est converti selon la vitesse, et chaque minute franchie est signalée une seule fois.
class GameClock {
public:
    static constexpr long long kMinutesPerDay = 24 * 60;

    explicit GameClock(long long totalMinutes = 8 * 60) : total_(totalMinutes) {}

    void setTuning(const TimeTuning& tuning);
    // Minutes de jeu par seconde réelle à vitesse normale (options : durée d'une journée).
    void setNormalRate(double minutesPerRealSecond) { normalRate_ = minutesPerRealSecond; }
    double normalRate() const { return normalRate_; }
    void setSpeed(GameSpeed speed) { speed_ = speed; }
    GameSpeed speed() const { return speed_; }
    // Accélération automatique (tout le foyer dort) : multiple appliqué à la place de celui de la vitesse choisie s'il
    // est plus grand ; 0 : aucune. La pause reste la pause. La vitesse choisie par le joueur n'est pas changée.
    void setBoost(double multiplier) { boost_ = multiplier; }
    bool boosted() const { return boost_ > multipliers_[static_cast<size_t>(speed_)] && speed_ != GameSpeed::Pause; }
    double effectiveMultiplier() const {
        if (speed_ == GameSpeed::Pause) return 0.0;
        return std::max(boost_, multipliers_[static_cast<size_t>(speed_)]);
    }

    // Temps réel écoulé (secondes) : avance l'horloge et appelle onMinute(minute absolue) pour chaque minute
    // franchie, dans l'ordre. Renvoie le nombre de minutes franchies.
    int update(double realSeconds, const std::function<void(long long)>& onMinute);
    // Saut dans le temps (trajet, sommeil...) : les minutes sont franchies une à une, événements compris.
    void advance(long long minutes, const std::function<void(long long)>& onMinute);

    long long totalMinutes() const { return total_; }
    // Minute de jeu à la fraction près (véhicules qui roulent sans à-coups).
    double exactMinutes() const { return static_cast<double>(total_) + accumulated_; }
    int hour() const { return static_cast<int>((total_ / 60) % 24); }
    int minute() const { return static_cast<int>(total_ % 60); }
    long long day() const { return total_ / kMinutesPerDay + 1; }        // 1, 2, 3...
    int weekday() const { return static_cast<int>((day() - 1) % 7); }   // 0 = lundi ... 6 = dimanche
    // Heure continue (avec la fraction de minute en cours) : éclairage et ciel sans à-coups.
    double timeOfDayHours() const;

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& data);

private:
    long long total_;
    double accumulated_ = 0.0;  // fraction de minute en attente
    GameSpeed speed_ = GameSpeed::Normal;
    double normalRate_ = 1.0;
    std::array<double, 4> multipliers_{0.0, 1.0, 3.0, 8.0};
    int maxMinutesPerUpdate_ = 60;
    double boost_ = 0.0;
};

// Calendrier : mois et jour du mois à partir du jour de jeu.
inline long long monthOf(long long day, int daysPerMonth) { return (day - 1) / daysPerMonth + 1; }
inline int dayOfMonth(long long day, int daysPerMonth) { return static_cast<int>((day - 1) % daysPerMonth) + 1; }

} // namespace afl::game::sim
