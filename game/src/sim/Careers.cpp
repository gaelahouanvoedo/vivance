#include "Careers.hpp"

#include <algorithm>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {
namespace {

// « 09:30 » -> (9, 30)
std::pair<int, int> parseTime(const char* text, std::pair<int, int> fallback) {
    int h = 0;
    int m = 0;
    char sep = 0;
    std::istringstream in(text);
    if (in >> h >> sep >> m && sep == ':') return {std::clamp(h, 0, 23), std::clamp(m, 0, 59)};
    return fallback;
}

// « lun mar mer jeu ven » -> bits (lundi = bit 0)
unsigned parseDays(const char* text) {
    static constexpr const char* kDays[] = {"lun", "mar", "mer", "jeu", "ven", "sam", "dim"};
    unsigned mask = 0;
    std::istringstream in(text);
    for (std::string d; in >> d;) {
        for (unsigned i = 0; i < 7; ++i) {
            if (d == kDays[i]) mask |= 1u << i;
        }
    }
    return mask ? mask : 0b0011111u;
}

std::map<std::string, float> parseNeeds(const char* text) {
    std::map<std::string, float> out;
    std::istringstream in(text);
    for (std::string pair; in >> pair;) {
        if (const auto colon = pair.find(':'); colon != std::string::npos) out[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
    }
    return out;
}

} // namespace

const Career* Careers::find(const std::string& id) const {
    const auto it = std::ranges::find(list, id, &Career::id);
    return it != list.end() ? &*it : nullptr;
}

Careers Careers::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    Careers c;
    for (auto n : doc.child("Careers").children("Career")) {
        Career career;
        career.id = n.attribute("id").as_string();
        career.name = n.attribute("name").as_string();
        career.place = n.attribute("place").as_string();
        std::tie(career.startHour, career.startMinute) = parseTime(n.attribute("start").as_string(), {9, 0});
        std::tie(career.endHour, career.endMinute) = parseTime(n.attribute("end").as_string(), {17, 0});
        career.workdays = parseDays(n.attribute("days").as_string());
        // Salaire mensuel ; ancien format (par jour) : 22 jours travaillés par mois.
        career.monthlyPay = n.attribute("monthly_pay").as_llong(n.attribute("daily_pay").as_llong() * 22);
        career.commute = std::clamp(n.attribute("commute").as_int(30), 0, 180);
        career.needs = parseNeeds(n.attribute("needs").as_string());
        career.icon = n.attribute("icon").as_string("e0ee");
        for (auto level : n.children("Level")) career.levels.push_back(level.attribute("pay").as_llong());
        if (career.levels.empty()) career.levels.push_back(career.monthlyPay);
        if (career.monthlyPay <= 0) career.monthlyPay = career.levels.front();
        for (const auto& [skill, level] : parseNeeds(n.attribute("requires").as_string())) {
            career.required[skill] = std::clamp(static_cast<int>(level), 0, 10);
        }
        if (const auto site = n.child("OnSite")) {
            Career::OnSite o;
            o.slot = site.attribute("slot").as_string();
            o.anim = site.attribute("anim").as_string(o.anim.c_str());
            o.gain = site.attribute("gain").as_float(o.gain);
            o.miss = site.attribute("miss").as_float(o.miss);
            o.latePerHour = site.attribute("late_per_hour").as_float(o.latePerHour);
            o.base = site.attribute("base").as_float(o.base);
            if (!o.slot.empty()) career.onSite = o;
        }
        if (const char* ages = n.attribute("ages").as_string(); *ages) {
            career.ages.clear();
            std::istringstream in(ages);
            for (std::string a; in >> a;) career.ages.push_back(a);
        }
        c.list.push_back(std::move(career));
    }
    if (const auto w = doc.child("Careers").child("Work")) {
        c.work.startPerformance = w.attribute("start_performance").as_float(c.work.startPerformance);
        c.work.promoteAt = w.attribute("promote_at").as_float(c.work.promoteAt);
        c.work.afterPromotion = w.attribute("after_promotion").as_float(c.work.afterPromotion);
        c.work.warnBelow = w.attribute("warn_below").as_float(c.work.warnBelow);
        c.work.warnings = w.attribute("warnings").as_int(c.work.warnings);
        c.work.mood = w.attribute("mood").as_float(c.work.mood);
        c.work.leaveDays = w.attribute("leave_days").as_int(c.work.leaveDays);
        c.work.sickPenalty = w.attribute("sick_penalty").as_float(c.work.sickPenalty);
        for (auto e : w.children("Effort")) {
            c.work.efforts.push_back({e.attribute("id").as_string(), e.attribute("gain").as_float(9.0f), parseNeeds(e.attribute("needs").as_string())});
        }
    }
    if (c.work.efforts.empty()) c.work.efforts.push_back({"normal", 9.0f, {}});
    if (const auto h = doc.child("Careers").child("Hiring")) {
        c.hiring.answerMin = std::max(1, h.attribute("answer_min").as_int(c.hiring.answerMin));
        c.hiring.answerMax = std::max(c.hiring.answerMin, h.attribute("answer_max").as_int(c.hiring.answerMax));
        const auto open = parseTime(h.attribute("open").as_string("08:00"), {8, 0});
        const auto close = parseTime(h.attribute("close").as_string("18:00"), {18, 0});
        c.hiring.open = open.first * 60 + open.second;
        c.hiring.close = std::max(c.hiring.open + 60, close.first * 60 + close.second);
        c.hiring.keep = std::clamp(h.attribute("keep").as_int(c.hiring.keep), 1, 30);
    }
    return c;
}

int Career::workdaysIn(long long month, int daysPerMonth) const {
    int count = 0;
    for (int d = 1; d <= daysPerMonth; ++d) {
        const long long day = (month - 1) * daysPerMonth + d;
        if (workdays & (1u << static_cast<unsigned>((day - 1) % 7))) ++count;  // jour 1 : lundi
    }
    return count;
}

int Career::workdaysPerWeek() const {
    int n = 0;
    for (unsigned i = 0; i < 7; ++i) n += static_cast<int>((workdays >> i) & 1u);
    return n;
}

long long Career::payAt(int level) const {
    if (levels.empty()) return monthlyPay;
    return levels[static_cast<size_t>(std::clamp(level, 0, topLevel()))];
}

bool Career::admits(const std::string& age) const {
    return std::ranges::find(ages, age) != ages.end();
}

const WorkEffort* WorkTuning::effort(const std::string& id) const {
    const auto it = std::ranges::find(efforts, id, &WorkEffort::id);
    return it != efforts.end() ? &*it : nullptr;
}

// ------------------------------------------------------------------ carrière d'un personnage
namespace {
nlohmann::json& careerOf(nlohmann::json& member) {
    auto& c = member["career"];
    if (!c.is_object()) c = nlohmann::json::object();
    return c;
}
bool workday(const Career& career, long long day) {
    return (career.workdays & (1u << static_cast<unsigned>((day - 1) % 7))) != 0;  // jour 1 : lundi
}
} // namespace

void hire(nlohmann::json& member, const Career& career, const WorkTuning& work, long long today) {
    member["job"] = career.id;
    member.erase("at_work");
    member["career"] = {{"level", 0}, {"performance", work.startPerformance}, {"warnings", 0}, {"effort", "normal"},
                        {"start_day", today + 1}, {"mood", 0.0}, {"days", 0}};
}

void quitJob(nlohmann::json& member) {
    member.erase("job");
    member.erase("at_work");
    member.erase("career");
}

int careerLevel(const nlohmann::json& member) {
    const auto it = member.find("career");
    return it != member.end() && it->is_object() ? it->value("level", 0) : 0;
}

std::string dayOff(const nlohmann::json& member, long long day) {
    const auto it = member.find("career");
    if (it == member.end() || !it->is_object()) return {};
    const auto off = it->value("off", nlohmann::json::object());
    return off.value("day", 0LL) == day ? off.value("kind", std::string()) : std::string();
}

bool worksOn(const nlohmann::json& member, long long day) {
    const auto it = member.find("career");
    if (it != member.end() && it->is_object() && day < it->value("start_day", 0LL)) return false;
    return dayOff(member, day).empty();
}

int leaveLeft(const nlohmann::json& member, const WorkTuning& work, long long month) {
    const auto it = member.find("career");
    if (it == member.end() || !it->is_object()) return work.leaveDays;
    const auto leave = it->value("leave", nlohmann::json::object());
    const int used = leave.value("month", 0LL) == month ? leave.value("used", 0) : 0;
    return std::max(0, work.leaveDays - used);
}

DayOffResult takeDayOff(nlohmann::json& member, const Career& career, const WorkTuning& work, const std::string& kind,
                        long long day, long long month) {
    if (member.value("job", std::string()) != career.id) return DayOffResult::NoJob;
    if (!workday(career, day)) return DayOffResult::NotWorkday;
    if (!dayOff(member, day).empty()) return DayOffResult::AlreadyOff;
    auto& c = careerOf(member);
    if (kind == "leave") {
        if (leaveLeft(member, work, month) <= 0) return DayOffResult::NoLeaveLeft;
        auto& leave = c["leave"];
        if (!leave.is_object() || leave.value("month", 0LL) != month) leave = {{"month", month}, {"used", 0}};
        leave["used"] = leave.value("used", 0) + 1;
    }
    c["off"] = {{"day", day}, {"kind", kind == "leave" ? "leave" : "sick"}};
    return DayOffResult::Done;
}

namespace {
WorkdayResult settle(nlohmann::json& member, const Career& career, const WorkTuning& work, float delta) {
    auto& c = careerOf(member);
    WorkdayResult r;
    const float before = c.value("performance", work.startPerformance);
    float perf = std::clamp(before + delta, 0.0f, work.promoteAt);
    int level = c.value("level", 0);
    if (perf >= work.promoteAt && level < career.topLevel()) {
        ++level;
        perf = work.afterPromotion;
        c["warnings"] = 0;
        r.outcome = WorkOutcome::Promoted;
    } else if (delta < 0.0f && perf < work.warnBelow) {
        const int warnings = c.value("warnings", 0) + 1;
        c["warnings"] = warnings;
        r.outcome = warnings >= work.warnings ? WorkOutcome::Fired : WorkOutcome::Warned;
    }
    c["performance"] = perf;
    c["level"] = level;
    c["days"] = c.value("days", 0) + 1;
    r.performance = perf;
    r.level = level;
    if (r.outcome == WorkOutcome::Fired) quitJob(member);
    return r;
}
} // namespace

WorkdayResult endWorkday(nlohmann::json& member, const Career& career, const WorkTuning& work) {
    auto& c = careerOf(member);
    const float mood = std::clamp(c.value("mood", 0.0f), -1.0f, 1.0f);
    // Journée jouée sur place (sim/Shift) : sa performance est ce qu'il a vraiment fait ; elle n'est comptée qu'une fois.
    if (c.contains("shift") && c["shift"].is_object() && !c["shift"].value("settled", true)) {
        c["shift"]["settled"] = true;
        return settle(member, career, work, c["shift"].value("gain", 0.0f) + mood * work.mood);
    }
    const WorkEffort* e = work.effort(c.value("effort", std::string("normal")));
    const float gain = e ? e->gain : 9.0f;
    return settle(member, career, work, gain + mood * work.mood);
}

WorkdayResult sickDay(nlohmann::json& member, const Career& career, const WorkTuning& work) {
    return settle(member, career, work, -work.sickPenalty);
}

float workMood(const std::string& emotion, float lowestNeed) {
    float m = 0.0f;
    if (emotion == "happy" || emotion == "energized" || emotion == "inspired" || emotion == "playful" || emotion == "serene") m = 1.0f;
    else if (emotion == "bored") m = -0.5f;
    else if (emotion == "angry" || emotion == "sad" || emotion == "tense" || emotion == "uncomfortable" || emotion == "embarrassed" ||
             emotion == "scared") m = -1.0f;
    if (lowestNeed < 15.0f) m -= 0.75f;       // à bout (faim, fatigue...) : la journée s'en ressent
    else if (lowestNeed < 30.0f) m -= 0.4f;
    return std::clamp(m, -1.0f, 1.0f);
}

} // namespace afl::game::sim
