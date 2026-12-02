#include "Shift.hpp"

#include <algorithm>

namespace afl::game::sim {

namespace {
nlohmann::json* shiftOf(nlohmann::json& member) {
    if (!member.contains("career") || !member["career"].is_object()) return nullptr;
    auto& c = member["career"];
    return c.contains("shift") && c["shift"].is_object() ? &c["shift"] : nullptr;
}
const nlohmann::json* shiftOf(const nlohmann::json& member) {
    const auto c = member.find("career");
    if (c == member.end() || !c->is_object()) return nullptr;
    const auto s = c->find("shift");
    return s != c->end() && s->is_object() ? &*s : nullptr;
}
} // namespace

void startShift(nlohmann::json& member, long long day, const std::string& lot, long long minute, int lateMinutes, const Career::OnSite& site) {
    auto& c = member["career"];
    if (!c.is_object()) c = nlohmann::json::object();
    const int late = std::max(0, lateMinutes);
    c["shift"] = {{"day", day}, {"lot", lot}, {"started", minute}, {"late", late}, {"served", 0}, {"lost", 0}, {"tips", 0},
                  {"gain", site.base - site.latePerHour * static_cast<float>(late) / 60.0f}, {"settled", false}};
}

bool onShift(const nlohmann::json& member, long long day, const std::string& lot) {
    const nlohmann::json* s = shiftOf(member);
    return s && s->value("day", 0LL) == day && s->value("lot", std::string()) == lot && !s->value("settled", true);
}

void recordServed(nlohmann::json& member, const Career::OnSite& site, long long tip) {
    nlohmann::json* s = shiftOf(member);
    if (!s || s->value("settled", true)) return;
    (*s)["served"] = s->value("served", 0) + 1;
    (*s)["tips"] = s->value("tips", 0LL) + std::max(0LL, tip);
    (*s)["gain"] = s->value("gain", 0.0f) + site.gain;
}

void recordLost(nlohmann::json& member, const Career::OnSite& site) {
    nlohmann::json* s = shiftOf(member);
    if (!s || s->value("settled", true)) return;
    (*s)["lost"] = s->value("lost", 0) + 1;
    (*s)["gain"] = s->value("gain", 0.0f) - site.miss;
}

ShiftSummary shiftSummary(const nlohmann::json& member) {
    ShiftSummary out;
    if (const nlohmann::json* s = shiftOf(member)) {
        out.served = s->value("served", 0);
        out.lost = s->value("lost", 0);
        out.tips = s->value("tips", 0LL);
        out.gain = s->value("gain", 0.0f);
        out.late = s->value("late", 0);
    }
    return out;
}

} // namespace afl::game::sim
