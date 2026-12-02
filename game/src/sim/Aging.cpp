#include "Aging.hpp"

#include <algorithm>
#include <cmath>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

int AgingTuning::daysIn(const std::string& age, const std::string& lifespan) const {
    const auto stage = std::ranges::find(stages, age, &std::pair<std::string, int>::first);
    if (stage == stages.end() || stage->second <= 0) return 0;
    const auto span = std::ranges::find(lifespans, lifespan, &std::pair<std::string, double>::first);
    const double factor = span != lifespans.end() ? span->second : 1.0;
    if (factor <= 0.0) return 0;
    return std::max(1, static_cast<int>(std::lround(stage->second * factor)));
}

int AgingTuning::deathAfter(const std::string& lifespan) const {
    if (elderDays <= 0) return 0;
    const auto span = std::ranges::find(lifespans, lifespan, &std::pair<std::string, double>::first);
    const double factor = span != lifespans.end() ? span->second : 1.0;
    if (factor <= 0.0) return 0;
    return std::max(1, static_cast<int>(std::lround(elderDays * factor)));
}

std::string AgingTuning::next(const std::string& age) const {
    const auto stage = std::ranges::find(stages, age, &std::pair<std::string, int>::first);
    if (stage == stages.end() || stage + 1 == stages.end()) return {};
    return (stage + 1)->first;
}

AgingTuning AgingTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    AgingTuning t;
    t.stages.clear();
    t.lifespans.clear();
    const auto root = doc.child("Aging");
    for (auto s : root.children("Stage")) {
        t.stages.emplace_back(s.attribute("age").as_string(), s.attribute("days").as_int());
        if (s.attribute("death_after")) t.elderDays = s.attribute("death_after").as_int();
    }
    for (auto l : root.children("Lifespan")) t.lifespans.emplace_back(l.attribute("id").as_string(), l.attribute("factor").as_double(1.0));
    if (t.stages.empty()) fail("aging.xml : aucun âge (<Stage>)");
    return t;
}

} // namespace afl::game::sim
