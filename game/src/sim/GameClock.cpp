#include "GameClock.hpp"

#include <algorithm>
#include <cmath>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

TimeTuning TimeTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    const auto root = doc.child("Time");
    TimeTuning t;
    t.startHour = std::clamp(root.attribute("start_hour").as_int(t.startHour), 0, 23);
    t.daysPerMonth = std::max(1, root.attribute("days_per_month").as_int(t.daysPerMonth));
    const auto speeds = root.child("Speeds");
    t.normalMinutesPerSecond = std::max(0.01, speeds.attribute("normal_minutes_per_second").as_double(1.0));
    t.multipliers = {0.0, speeds.attribute("normal").as_double(1.0), speeds.attribute("fast").as_double(3.0),
                     speeds.attribute("ultra").as_double(8.0)};
    t.sleepMultiplier = std::max(0.0, speeds.attribute("sleep").as_double(25.0));
    t.maxMinutesPerUpdate = std::max(1, root.child("Limits").attribute("max_minutes_per_frame").as_int(t.maxMinutesPerUpdate));
    return t;
}

void GameClock::setTuning(const TimeTuning& tuning) {
    multipliers_ = tuning.multipliers;
    maxMinutesPerUpdate_ = tuning.maxMinutesPerUpdate;
}

int GameClock::update(double realSeconds, const std::function<void(long long)>& onMinute) {
    if (realSeconds <= 0.0 || speed_ == GameSpeed::Pause) return 0;
    accumulated_ += realSeconds * normalRate_ * effectiveMultiplier();
    int crossed = 0;
    // Tolérance d'arrondi : 600 images de 1/60 s font bien 10 secondes, pas 9,9999...
    constexpr double kEpsilon = 1e-9;
    while (accumulated_ >= 1.0 - kEpsilon && crossed < maxMinutesPerUpdate_) {
        accumulated_ = std::max(0.0, accumulated_ - 1.0);
        ++total_;
        ++crossed;
        if (onMinute) onMinute(total_);
    }
    // Image très longue (chargement, fenêtre déplacée) : on ne rattrape pas plus que la limite.
    if (accumulated_ >= 1.0) accumulated_ = std::fmod(accumulated_, 1.0);
    return crossed;
}

void GameClock::advance(long long minutes, const std::function<void(long long)>& onMinute) {
    for (long long i = 0; i < minutes; ++i) {
        ++total_;
        if (onMinute) onMinute(total_);
    }
}

double GameClock::timeOfDayHours() const {
    return static_cast<double>(total_ % kMinutesPerDay) / 60.0 + accumulated_ / 60.0;
}

nlohmann::json GameClock::toJson() const {
    return {{"minutes", total_}, {"speed", static_cast<int>(speed_)}};
}

void GameClock::fromJson(const nlohmann::json& data) {
    total_ = data.value("minutes", total_);
    speed_ = static_cast<GameSpeed>(std::clamp(data.value("speed", 1), 0, 3));
    accumulated_ = 0.0;
}

} // namespace afl::game::sim
