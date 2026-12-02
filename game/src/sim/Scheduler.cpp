#include "Scheduler.hpp"

#include "GameClock.hpp"

namespace afl::game::sim {

void Scheduler::daily(std::string id, int hour, int minute, unsigned weekdays, Action action) {
    entries_.push_back({std::move(id), hour * 60 + minute, weekdays, 0, std::move(action)});
}

void Scheduler::monthly(std::string id, int dayOfMonth, int hour, int minute, Action action) {
    entries_.push_back({std::move(id), hour * 60 + minute, kEveryDay, dayOfMonth, std::move(action)});
}

void Scheduler::run(long long minute) const {
    const int minuteOfDay = static_cast<int>(minute % GameClock::kMinutesPerDay);
    const long long day = minute / GameClock::kMinutesPerDay + 1;
    const int weekday = static_cast<int>((day - 1) % 7);
    for (const Entry& e : entries_) {
        if (e.minuteOfDay != minuteOfDay) continue;
        if (e.dayOfMonth > 0) {
            if (sim::dayOfMonth(day, daysPerMonth_) != e.dayOfMonth) continue;
            e.action(minute, e.id + "-m" + std::to_string(monthOf(day, daysPerMonth_)));
        } else {
            if (!(e.weekdays & (1u << weekday))) continue;
            e.action(minute, e.id + "-j" + std::to_string(day));
        }
    }
}

} // namespace afl::game::sim
