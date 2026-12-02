#include "sim/Ventures.hpp"

#include "sim/Ledger.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

// ================================================================== Mon entreprise
BusinessTuning BusinessTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Entreprises : tuning illisible " + file.string());
    BusinessTuning t;
    const auto root = doc.child("Business");
    t.registerFee = root.attribute("register_fee").as_llong(t.registerFee);
    t.employeeWeekly = root.attribute("employee_weekly").as_llong(t.employeeWeekly);
    t.maxEmployees = root.attribute("max_employees").as_int(t.maxEmployees);
    t.adsCost = root.attribute("ads_cost").as_llong(t.adsCost);
    t.restockCost = root.attribute("restock_cost").as_llong(t.restockCost);
    t.expandBase = root.attribute("expand_base").as_llong(t.expandBase);
    t.bankruptDays = root.attribute("bankrupt_days").as_int(t.bankruptDays);
    for (auto s : root.children("Sector")) {
        t.sectors.push_back({s.attribute("id").as_string(), s.attribute("icon").as_string(), s.attribute("start").as_llong(),
                             s.attribute("daily").as_llong(), s.attribute("goods").as_double(0.5), s.attribute("rent").as_llong(),
                             s.attribute("rainy").as_double(1.0)});
    }
    return t;
}

const Sector* BusinessTuning::sector(const std::string& id) const {
    const auto it = std::ranges::find(sectors, id, &Sector::id);
    return it != sectors.end() ? &*it : nullptr;
}

namespace {
nlohmann::json* company(nlohmann::json& save, size_t index) {
    auto& list = save["companies"];
    if (!list.is_array() || index >= list.size() || list[index].value("closed", false)) return nullptr;
    return &list[index];
}
bool spend(nlohmann::json& c, long long amount) {
    if (c.value("cash", 0LL) < amount) return false;
    c["cash"] = c.value("cash", 0LL) - amount;
    return true;
}
} // namespace

BizResult foundCompany(nlohmann::json& save, const BusinessTuning& tuning, const std::string& owner, const std::string& name,
                       const std::string& sector, long long day, const std::string& txId) {
    const Sector* s = tuning.sector(sector);
    if (!s || name.empty()) return BizResult::Invalid;
    // Immatriculation (mairie) + coût de départ : payés par le gérant ; l'entreprise démarre avec un stock plein.
    if (applyTransaction(save, {txId, "entreprise", "Création de l'entreprise « " + name + " »", sector, -(tuning.registerFee + s->start), owner}) !=
        LedgerResult::Applied) {
        return BizResult::InsufficientFunds;
    }
    auto& list = save["companies"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back({{"name", name}, {"sector", sector}, {"owner", owner}, {"cash", s->start / 5}, {"reputation", 2.0}, {"price", "normal"},
                    {"stock", 100}, {"employees", 0}, {"ads", 0}, {"level", 1}, {"history", nlohmann::json::array()}, {"red_days", 0},
                    {"founded", day}, {"last_day", day}, {"worked_day", -1}});
    return BizResult::Done;
}

BizResult setPrice(nlohmann::json& save, size_t index, const std::string& level) {
    nlohmann::json* c = company(save, index);
    if (!c || (level != "low" && level != "normal" && level != "high")) return BizResult::Invalid;
    (*c)["price"] = level;
    return BizResult::Done;
}

BizResult restock(nlohmann::json& save, const BusinessTuning& tuning, size_t index) {
    nlohmann::json* c = company(save, index);
    if (!c) return BizResult::Invalid;
    if (c->value("stock", 0) >= 150) return BizResult::Limit;
    if (!spend(*c, tuning.restockCost)) return BizResult::InsufficientFunds;
    (*c)["stock"] = std::min(200, c->value("stock", 0) + 50);
    return BizResult::Done;
}

BizResult hireEmployee(nlohmann::json& save, const BusinessTuning& tuning, size_t index, int delta) {
    nlohmann::json* c = company(save, index);
    if (!c) return BizResult::Invalid;
    const int n = c->value("employees", 0) + delta;
    if (n < 0 || n > tuning.maxEmployees) return BizResult::Limit;
    (*c)["employees"] = n;
    return BizResult::Done;
}

BizResult advertise(nlohmann::json& save, const BusinessTuning& tuning, size_t index) {
    nlohmann::json* c = company(save, index);
    if (!c) return BizResult::Invalid;
    if (!spend(*c, tuning.adsCost)) return BizResult::InsufficientFunds;
    (*c)["ads"] = c->value("ads", 0) + 7;
    return BizResult::Done;
}

BizResult expand(nlohmann::json& save, const BusinessTuning& tuning, size_t index) {
    nlohmann::json* c = company(save, index);
    if (!c) return BizResult::Invalid;
    const int level = c->value("level", 1);
    if (level >= 3) return BizResult::Limit;
    if (!spend(*c, tuning.expandBase * level)) return BizResult::InsufficientFunds;
    (*c)["level"] = level + 1;
    return BizResult::Done;
}

BizResult moveMoney(nlohmann::json& save, size_t index, long long amount, const std::string& txId) {
    nlohmann::json* c = company(save, index);
    if (!c || amount == 0) return BizResult::Invalid;
    const std::string owner = c->value("owner", std::string());
    if (amount > 0) {   // bénéfice versé au gérant
        if (c->value("cash", 0LL) < amount) return BizResult::InsufficientFunds;
        if (applyTransaction(save, {txId, "entreprise", "Versement de « " + c->value("name", std::string()) + " »", c->value("name", std::string()), amount,
                                    owner}) != LedgerResult::Applied) {
            return BizResult::Invalid;
        }
        // applyTransaction peut avoir déplacé la liste : on retrouve l'entreprise.
        c = company(save, index);
        (*c)["cash"] = c->value("cash", 0LL) - amount;
    } else {            // le gérant renfloue
        if (applyTransaction(save, {txId, "entreprise", "Apport à « " + c->value("name", std::string()) + " »", c->value("name", std::string()), amount,
                                    owner}) != LedgerResult::Applied) {
            return BizResult::InsufficientFunds;
        }
        c = company(save, index);
        (*c)["cash"] = c->value("cash", 0LL) - amount;
    }
    return BizResult::Done;
}

void workedToday(nlohmann::json& save, size_t index, long long day) {
    if (nlohmann::json* c = company(save, index)) (*c)["worked_day"] = day;
}

std::vector<DayReport> businessDay(nlohmann::json& save, const BusinessTuning& tuning, long long day, bool rainy, bool weekend,
                                   std::mt19937& rng) {
    std::vector<DayReport> out;
    auto& list = save["companies"];
    if (!list.is_array()) return out;
    std::uniform_real_distribution<double> luck(0.8, 1.2);
    for (size_t i = 0; i < list.size(); ++i) {
        auto& c = list[i];
        if (c.value("closed", false) || c.value("last_day", 0LL) >= day) continue;
        c["last_day"] = day;
        const Sector* s = tuning.sector(c.value("sector", std::string()));
        if (!s) continue;
        const std::string price = c.value("price", std::string("normal"));
        const double priceFactor = price == "low" ? 0.85 * 1.25 : price == "high" ? 1.3 * 0.72 : 1.0;
        const double rep = c.value("reputation", 2.0);
        const int stock = c.value("stock", 0);
        const int employees = c.value("employees", 0);
        double sales = static_cast<double>(s->daily) * c.value("level", 1) * (0.6 + rep * 0.15) * priceFactor * (stock > 0 ? 1.0 : 0.3) *
                       (1.0 + 0.25 * employees) * (weekend ? 1.2 : 1.0) * (rainy ? s->rainy : 1.0) * luck(rng) *
                       (c.value("worked_day", -1LL) == day ? 1.3 : 1.0) * (c.value("ads", 0) > 0 ? 1.15 : 1.0);
        // Chaque employé sert au plus un certain nombre de clients : au-delà, les ventes plafonnent.
        sales = std::min(sales, static_cast<double>(s->daily) * c.value("level", 1) * (1.6 + 0.6 * employees));
        const auto revenue = static_cast<long long>(std::llround(sales / 100.0)) * 100;
        const auto goods = static_cast<long long>(std::llround(static_cast<double>(revenue) * s->goods * (price == "low" ? 1.1 : 1.0)));
        const long long wages = static_cast<long long>(employees) * tuning.employeeWeekly / 7;
        const long long rent = s->rent * c.value("level", 1) / 7;
        const long long costs = goods + wages + rent;
        c["cash"] = c.value("cash", 0LL) + revenue - costs;
        c["stock"] = std::max(0, stock - static_cast<int>(sales / static_cast<double>(s->daily) * 12.0));
        // Réputation : prix justes et rayons pleins la font monter ; la publicité aussi ; un stock vide la fait baisser.
        double r = rep + (stock > 0 ? (price == "high" ? -0.03 : 0.04) : -0.15) + (c.value("ads", 0) > 0 ? 0.08 : 0.0);
        c["reputation"] = std::clamp(r, 0.0, 5.0);
        c["ads"] = std::max(0, c.value("ads", 0) - 1);
        auto& h = c["history"];
        if (!h.is_array()) h = nlohmann::json::array();
        h.push_back({{"day", day}, {"revenue", revenue}, {"profit", revenue - costs}});
        if (h.size() > 14) h.erase(h.begin());
        c["red_days"] = c.value("cash", 0LL) < 0 ? c.value("red_days", 0) + 1 : 0;
        DayReport report{i, revenue, costs, false};
        if (c.value("red_days", 0) >= tuning.bankruptDays) {
            c["closed"] = true;
            report.bankrupt = true;
        }
        out.push_back(report);
    }
    return out;
}

long long companyValue(const nlohmann::json& c, const BusinessTuning& tuning) {
    if (c.value("closed", false)) return 0;
    const Sector* s = tuning.sector(c.value("sector", std::string()));
    long long profit = 0;
    const auto h = c.value("history", nlohmann::json::array());
    for (const auto& d : h) profit += d.value("profit", 0LL);
    const long long avg = h.empty() ? 0 : profit / static_cast<long long>(h.size());
    const long long assets = (s ? s->start : 0) * c.value("level", 1);
    return std::max(0LL, c.value("cash", 0LL) + assets + std::max(0LL, avg) * 360 * 2);
}

// ================================================================== Formations
CourseTuning CourseTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Formations : tuning illisible " + file.string());
    CourseTuning t;
    const auto root = doc.child("Courses");
    t.perDay = root.attribute("per_day").as_int(t.perDay);
    t.quiz = root.attribute("quiz").as_int(t.quiz);
    t.pass = root.attribute("pass").as_int(t.pass);
    t.minutes = root.attribute("minutes").as_int(t.minutes);
    t.skillGain = root.attribute("skill_gain").as_float(t.skillGain);
    for (auto c : root.children("Course")) {
        Course course{c.attribute("id").as_string(), c.attribute("icon").as_string(), c.attribute("skill").as_string(),
                      c.attribute("career").as_string(), c.attribute("lessons").as_int(5), c.attribute("price").as_llong(2000), {}};
        const int n = c.attribute("questions").as_int(10);
        for (int q = 1; q <= n; ++q) course.questions.push_back("q" + std::to_string(q));
        t.courses.push_back(std::move(course));
    }
    return t;
}

const Course* CourseTuning::find(const std::string& id) const {
    const auto it = std::ranges::find(courses, id, &Course::id);
    return it != courses.end() ? &*it : nullptr;
}

int lessonsDone(const nlohmann::json& member, const std::string& course) {
    return member.value("courses", nlohmann::json::object()).value(course, nlohmann::json::object()).value("done", 0);
}
bool certified(const nlohmann::json& member, const std::string& course) {
    return member.value("courses", nlohmann::json::object()).value(course, nlohmann::json::object()).value("certified", false);
}
int lessonsToday(const nlohmann::json& member, long long day) {
    const auto t = member.value("courses_today", nlohmann::json::object());
    return t.value("day", 0LL) == day ? t.value("n", 0) : 0;
}
int skill(const nlohmann::json& member, const std::string& s) {
    return member.value("skills", nlohmann::json::object()).value(s, 0);
}

std::vector<std::string> lessonQuiz(const CourseTuning& tuning, const Course& course, std::mt19937& rng) {
    std::vector<std::string> q = course.questions;
    std::ranges::shuffle(q, rng);
    if (static_cast<int>(q.size()) > tuning.quiz) q.resize(static_cast<size_t>(tuning.quiz));
    return q;
}

LessonResult finishLesson(nlohmann::json& member, const CourseTuning& tuning, const Course& course, int score, long long day) {
    if (certified(member, course.id)) return LessonResult::AlreadyCertified;
    if (lessonsToday(member, day) >= tuning.perDay) return LessonResult::DailyLimit;
    auto& today = member["courses_today"];
    if (!today.is_object() || today.value("day", 0LL) != day) today = {{"day", day}, {"n", 0}};
    today["n"] = today.value("n", 0) + 1;
    if (score < tuning.pass) return LessonResult::Failed;
    auto& c = member["courses"][course.id];
    if (!c.is_object()) c = nlohmann::json::object();
    c["done"] = c.value("done", 0) + 1;
    if (!course.skill.empty()) {
        // Progression fractionnaire gardée dans le cours (skill_xp) ; la compétence affichée et exigée est sa partie entière.
        const float base = static_cast<float>(skill(member, course.skill));
        const float xp = std::min(10.0f, std::max(c.value("skill_xp", base), base) + tuning.skillGain);
        c["skill_xp"] = xp;
        member["skills"][course.skill] = std::max(skill(member, course.skill), static_cast<int>(xp));
    }
    if (c.value("done", 0) >= course.lessons) {
        c["certified"] = true;
        c["certified_day"] = day;
        return LessonResult::Certified;
    }
    return LessonResult::Passed;
}

// ================================================================== Fortunes
int fortuneLevel(long long worth) {
    // Un niveau par palier (×1,35) à partir de 100 000 FCFA.
    if (worth <= 100000) return 1;
    return std::clamp(1 + static_cast<int>(std::log(static_cast<double>(worth) / 100000.0) / std::log(1.35)), 1, 50);
}

std::vector<FortuneRow> rankFortunes(std::vector<FortuneRow> rows) {
    for (auto& r : rows) r.level = fortuneLevel(r.worth);
    std::ranges::stable_sort(rows, [](const FortuneRow& a, const FortuneRow& b) { return a.worth > b.worth; });
    return rows;
}

} // namespace afl::game::sim
