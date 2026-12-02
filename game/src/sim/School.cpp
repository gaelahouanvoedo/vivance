#include "School.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {
namespace {

int parseClock(const char* text, int fallback) {
    int h = 0;
    int m = 0;
    char sep = 0;
    std::istringstream in(text ? text : "");
    if (in >> h >> sep >> m && sep == ':') return std::clamp(h, 0, 23) * 60 + std::clamp(m, 0, 59);
    return fallback;
}

unsigned parseDays(const char* text, unsigned fallback) {
    static constexpr const char* kDays[] = {"lun", "mar", "mer", "jeu", "ven", "sam", "dim"};
    unsigned mask = 0;
    std::istringstream in(text ? text : "");
    for (std::string d; in >> d;) {
        for (unsigned i = 0; i < 7; ++i) {
            if (d == kDays[i]) mask |= 1u << i;
        }
    }
    return mask ? mask : fallback;
}

std::map<std::string, float> parseNeeds(const char* text) {
    std::map<std::string, float> out;
    std::istringstream in(text ? text : "");
    for (std::string pair; in >> pair;) {
        if (const auto colon = pair.find(':'); colon != std::string::npos) out[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
    }
    return out;
}

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text ? text : "");
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

int weekdayOf(long long day) { return static_cast<int>((day - 1) % 7); }  // jour 1 : lundi

nlohmann::json& schoolOf(nlohmann::json& member) {
    auto& s = member["school"];
    if (!s.is_object()) s = nlohmann::json::object();
    return s;
}

std::string uidOf(const nlohmann::json& member) { return member.value("uid", std::string("eleve")); }

// Prochain jour de classe après day (vacances non comprises : les devoirs attendent la reprise).
long long nextClassDay(const Establishment& e, long long day) {
    for (long long d = day + 1; d <= day + 7; ++d) {
        if (e.opensOn(weekdayOf(d))) return d;
    }
    return day + 1;
}

float clampGrade(float g) { return std::clamp(g, 0.0f, 20.0f); }

} // namespace

// ================================================================== tuning

bool Establishment::admits(const std::string& age) const { return std::ranges::find(ages, age) != ages.end(); }

const Establishment* SchoolTuning::establishment(const std::string& id) const {
    const auto it = std::ranges::find(establishments, id, &Establishment::id);
    return it != establishments.end() ? &*it : nullptr;
}
const Establishment* SchoolTuning::forAge(const std::string& age, bool university) const {
    const auto it = std::ranges::find_if(establishments, [&](const Establishment& e) { return e.university == university && !e.evening && e.admits(age); });
    return it != establishments.end() ? &*it : nullptr;
}
const SchoolFormula* SchoolTuning::formula(const std::string& id) const {
    const auto it = std::ranges::find(formulas, id, &SchoolFormula::id);
    return it != formulas.end() ? &*it : nullptr;
}
const SchoolEffort* SchoolTuning::effort(const std::string& id) const {
    const auto it = std::ranges::find(efforts, id, &SchoolEffort::id);
    return it != efforts.end() ? &*it : nullptr;
}
const Activity* SchoolTuning::activity(const std::string& id) const {
    const auto it = std::ranges::find(activities, id, &Activity::id);
    return it != activities.end() ? &*it : nullptr;
}
const SchoolSeries* SchoolTuning::seriesFor(const std::string& id) const {
    const auto it = std::ranges::find(series, id, &SchoolSeries::id);
    return it != series.end() ? &*it : nullptr;
}

const SchoolLevel* SchoolTuning::level(const std::string& id) const {
    const auto it = std::ranges::find(levels, id, &SchoolLevel::id);
    return it != levels.end() ? &*it : nullptr;
}

std::vector<const SchoolLevel*> SchoolTuning::levelsAt(const std::string& place) const {
    std::vector<const SchoolLevel*> out;
    for (const SchoolLevel& l : levels) {
        if (l.place == place) out.push_back(&l);
    }
    return out;
}

const Major* SchoolTuning::major(const std::string& id) const {
    const auto it = std::ranges::find(majors, id, &Major::id);
    return it != majors.end() ? &*it : nullptr;
}
const Exam* SchoolTuning::exam(const std::string& id) const {
    const auto it = std::ranges::find(exams, id, &Exam::id);
    return it != exams.end() ? &*it : nullptr;
}

int SchoolTuning::climateMonth(long long day) const {
    const long long index = (day - 1) / std::max(1, climateDaysPerMonth);
    return static_cast<int>((index + climateStartMonth - 1) % 12) + 1;
}

bool SchoolTuning::holiday(long long day) const {
    return std::ranges::find(holidayMonths, climateMonth(day)) != holidayMonths.end();
}

long long SchoolTuning::schoolYear(long long day) const {
    // Nombre de mois climatiques écoulés depuis le début, décalé pour que l'année change au mois de rentrée.
    const long long index = (day - 1) / std::max(1, climateDaysPerMonth) + climateStartMonth - 1;  // mois absolu (0 = janvier an 0)
    return (index - (rentreeMonth - 1) + 12 * 100) / 12 - 100;
}

SchoolTuning SchoolTuning::load(const std::filesystem::path& root) {
    SchoolTuning t;
    const auto file = root / "data" / "tuning" / "school.xml";
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    const auto top = doc.child("School");
    for (auto n : top.children("Establishment")) {
        Establishment e;
        e.id = n.attribute("id").as_string();
        e.lot = n.attribute("lot").as_string(e.id.c_str());
        e.ages = words(n.attribute("ages").as_string());
        e.start = parseClock(n.attribute("start").as_string(), e.start);
        e.end = parseClock(n.attribute("end").as_string(), e.end);
        e.halfEnd = parseClock(n.attribute("half_end").as_string(), e.end);
        e.days = parseDays(n.attribute("days").as_string(), e.days);
        e.halfDays = n.attribute("half_days") ? parseDays(n.attribute("half_days").as_string(), 0) : 0;
        e.commute = std::clamp(n.attribute("commute").as_int(20), 0, 120);
        e.university = n.attribute("university").as_bool(false);
        e.evening = n.attribute("evening").as_bool(false);
        e.weeksFactor = std::clamp(n.attribute("weeks_factor").as_float(1.0f), 0.25f, 4.0f);
        e.feeFactor = std::clamp(n.attribute("fee_factor").as_float(1.0f), 0.0f, 4.0f);
        e.icon = n.attribute("icon").as_string("e922");
        e.needs = parseNeeds(n.attribute("needs").as_string());
        t.establishments.push_back(std::move(e));
    }
    for (auto n : top.children("Formula")) {
        t.formulas.push_back({n.attribute("id").as_string(), n.attribute("fee").as_llong(), n.attribute("bonus").as_float()});
    }
    if (t.formulas.empty()) t.formulas.push_back({"standard", 0, 0.0f});
    if (const auto g = top.child("Grades")) {
        t.start = g.attribute("start").as_float(t.start);
        t.follow = std::clamp(g.attribute("follow").as_float(t.follow), 0.01f, 1.0f);
        t.base = g.attribute("base").as_float(t.base);
        t.mood = g.attribute("mood").as_float(t.mood);
        t.homeworkDone = g.attribute("homework_done").as_float(t.homeworkDone);
        t.homeworkMissed = g.attribute("homework_missed").as_float(t.homeworkMissed);
        t.lowNeed = g.attribute("low_need").as_float(t.lowNeed);
        t.tired = g.attribute("tired").as_float(t.tired);
        t.skill = g.attribute("skill").as_float(t.skill);
        t.skip = g.attribute("skip").as_float(t.skip);
        t.honorAt = g.attribute("honor_at").as_float(t.honorAt);
        t.warnAt = g.attribute("warn_at").as_float(t.warnAt);
        t.missedMeeting = g.attribute("missed_meeting").as_float(t.missedMeeting);
        t.classSize = std::max(2, g.attribute("class_size").as_int(t.classSize));
    }
    for (auto n : top.children("Effort")) {
        t.efforts.push_back({n.attribute("id").as_string(), n.attribute("grade").as_float(), parseNeeds(n.attribute("needs").as_string())});
    }
    if (t.efforts.empty()) t.efforts.push_back({"normal", 0.0f, {}});
    for (auto n : top.children("Trait")) t.traits[n.attribute("id").as_string()] = n.attribute("grade").as_float();
    if (const auto h = top.child("Homework")) {
        t.homeworkMinutes = std::max(5, h.attribute("minutes").as_int(t.homeworkMinutes));
        t.helped = h.attribute("helped").as_float(t.helped);
        t.skillGain = h.attribute("skill_gain").as_float(t.skillGain);
    }
    if (const auto r = top.child("Report")) {
        t.reportWeekday = std::clamp(r.attribute("weekday").as_int(t.reportWeekday), 0, 6);
        t.reportHour = std::clamp(r.attribute("hour").as_int(t.reportHour), 0, 23);
    }
    if (const auto h = top.child("Holidays")) {
        for (const auto& m : words(h.attribute("months").as_string())) t.holidayMonths.push_back(std::stoi(m));
        t.rentreeMonth = std::clamp(h.attribute("rentree").as_int(t.rentreeMonth), 1, 12);
    }
    for (auto n : top.children("Exam")) {
        Exam e{n.attribute("id").as_string(), n.attribute("age").as_string(), std::string(n.attribute("at").as_string("end")) == "half",
               n.attribute("pass").as_float(10.0f), {}};
        for (const auto& m : words(n.attribute("mentions").as_string())) e.mentions.push_back(std::stof(m));
        t.exams.push_back(std::move(e));
    }
    if (const auto c = top.child("Costs")) {
        t.uniform = c.attribute("uniform").as_llong();
        t.canteen = c.attribute("canteen").as_llong();
        t.bus = c.attribute("bus").as_llong();
        for (auto s : c.children("Supplies")) t.supplies[s.attribute("age").as_string()] = s.attribute("amount").as_llong();
        for (auto a : c.children("Activity")) {
            t.activities.push_back({a.attribute("id").as_string(), a.attribute("lot").as_string(), a.attribute("monthly").as_llong(),
                                    a.attribute("skill").as_string(), a.attribute("icon").as_string("e716"),
                                    std::max(15, a.attribute("minutes").as_int(90))});
        }
    }
    for (auto n : top.children("Level")) {
        t.levels.push_back({n.attribute("id").as_string(), n.attribute("place").as_string(), n.attribute("series").as_bool(false)});
    }
    if (const auto ss = top.child("Orientation")) {
        t.seriesSkillGain = std::clamp(ss.attribute("skill_gain").as_float(t.seriesSkillGain), 0.0f, 2.0f);
        for (auto n : ss.children("Series")) {
            t.series.push_back({n.attribute("id").as_string(), n.attribute("skill").as_string(), words(n.attribute("traits").as_string())});
        }
    }
    if (const auto u = top.child("University")) {
        t.scholarshipAt = u.attribute("scholarship_at").as_float(t.scholarshipAt);
        t.majorSkillGain = std::clamp(u.attribute("skill_gain").as_float(t.majorSkillGain), 0.0f, 2.0f);
        for (auto m : u.children("Major")) {
            t.majors.push_back({m.attribute("id").as_string(), m.attribute("bac").as_string(), m.attribute("career").as_string(),
                                std::max(1, m.attribute("weeks").as_int(4)), m.attribute("fee").as_llong(), m.attribute("skill").as_string()});
        }
    }
    // Calendrier climatique (vacances) : celui de la météo.
    pugi::xml_document weather;
    if (weather.load_file((root / "data" / "tuning" / "weather.xml").c_str())) {
        const auto w = weather.child("Weather");
        t.climateDaysPerMonth = std::max(1, w.attribute("days_per_month").as_int(t.climateDaysPerMonth));
        t.climateStartMonth = std::clamp(w.attribute("start_month").as_int(t.climateStartMonth), 1, 12);
    }
    return t;
}

// ================================================================== inscription

bool enrolled(const nlohmann::json& member) {
    const auto it = member.find("school");
    return it != member.end() && it->is_object() && !it->value("place", std::string()).empty();
}

const Establishment* establishmentOf(const nlohmann::json& member, const SchoolTuning& tuning) {
    if (!enrolled(member)) return nullptr;
    return tuning.establishment(member["school"].value("place", std::string()));
}

bool hasDiploma(const nlohmann::json& member, const std::string& id) {
    for (const auto& d : member.value("diplomas", nlohmann::json::array())) {
        if (d.value("id", std::string()) == id) return true;
    }
    return false;
}

bool enrollForAge(nlohmann::json& member, const SchoolTuning& tuning, long long today) {
    const std::string age = member.value("age", std::string("young_adult"));
    const Establishment* current = establishmentOf(member, tuning);
    if (current && current->university) return false;  // l'étudiant finit sa licence, quel que soit son âge
    const Establishment* wanted = tuning.forAge(age);
    if (!wanted) {
        if (current) leaveSchool(member);
        return current != nullptr;
    }
    if (current == wanted) return false;
    auto& s = schoolOf(member);
    s["place"] = wanted->id;
    if (!s.contains("formula")) s["formula"] = tuning.formulas.front().id;
    if (!s.contains("effort")) s["effort"] = "normal";
    s["average"] = tuning.start;
    s["enrolled_day"] = today;
    s.erase("homework");
    s.erase("week");
    s.erase("absence");
    s.erase("meeting");
    s.erase("last_day");
    return true;
}

void leaveSchool(nlohmann::json& member) {
    if (!member.contains("school") || !member["school"].is_object()) return;
    // Les options et l'historique (moyenne, uniforme) n'ont plus de sens hors de l'école.
    member.erase("school");
    member.erase("at_school");
}

const Establishment* eveningFor(const SchoolTuning& tuning, const std::string& age) {
    const auto it = std::ranges::find_if(tuning.establishments, [&](const Establishment& e) { return e.evening && e.admits(age); });
    return it != tuning.establishments.end() ? &*it : nullptr;
}

int studyDaysFor(const Major& major, const Establishment& place) {
    return std::max(5, static_cast<int>(std::lround(static_cast<float>(major.weeks * 5) * (place.evening ? place.weeksFactor : 1.0f))));
}

std::string degreeId(const Major& major, const Establishment& place) {
    return (place.evening ? "formation_" : "licence_") + major.id;
}

StudyResult startStudies(nlohmann::json& member, const SchoolTuning& tuning, const std::string& majorId, long long today,
                         bool evening, int workEndMinutes) {
    const Major* major = tuning.major(majorId);
    if (!major) return StudyResult::UnknownMajor;
    const std::string age = member.value("age", std::string("young_adult"));
    const Establishment* uni = evening ? eveningFor(tuning, age) : tuning.forAge(age, true);
    if (!uni) return StudyResult::NotAdult;
    if (!evening && !hasDiploma(member, "bac")) return StudyResult::NoBac;
    // La filière demande la série de son bac (un ancien bac sans série ouvre toutes les filières).
    if (const std::string series = bacSeries(member); !evening && !major->bac.empty() && !series.empty() && series != major->bac) {
        return StudyResult::WrongSeries;
    }
    if (const Establishment* e = establishmentOf(member, tuning); e && e->university) return StudyResult::AlreadyStudying;
    // Le soir : le travail doit être fini avant le départ pour les cours.
    if (evening && workEndMinutes >= 0 && workEndMinutes > uni->start - uni->commute) return StudyResult::WorkClash;
    auto& s = schoolOf(member);
    s = {{"place", uni->id}, {"major", major->id}, {"formula", tuning.formulas.front().id}, {"effort", "normal"},
         {"average", tuning.start}, {"enrolled_day", today}, {"study_days", 0}};
    return StudyResult::Done;
}

// ================================================================== classes et cycles

std::string bacSeries(const nlohmann::json& member) {
    for (const auto& d : member.value("diplomas", nlohmann::json::array())) {
        if (d.value("id", std::string()) == "bac") return d.value("series", std::string());
    }
    return {};
}

std::string orientation(const nlohmann::json& member, const SchoolTuning& tuning) {
    if (tuning.series.empty()) return {};
    const auto s = member.value("school", nlohmann::json::object());
    if (const std::string wish = s.value("series_wish", std::string()); tuning.seriesFor(wish)) return wish;
    // Sans vœu : ses traits (un passionné de lecture va en littéraire, un geek en scientifique)...
    const auto traits = member.value("traits", nlohmann::json::array());
    for (const SchoolSeries& series : tuning.series) {
        for (const auto& t : traits) {
            if (t.is_string() && std::ranges::find(series.traits, t.get<std::string>()) != series.traits.end()) return series.id;
        }
    }
    // ... sinon sa meilleure compétence ; à égalité, la première série.
    const SchoolSeries* best = &tuning.series.front();
    int bestLevel = -1;
    const auto skills = member.value("skills", nlohmann::json::object());
    for (const SchoolSeries& series : tuning.series) {
        const int level = skills.value(series.skill, 0);
        if (level > bestLevel) {
            bestLevel = level;
            best = &series;
        }
    }
    return best->id;
}

std::string updateLevel(nlohmann::json& member, const SchoolTuning& tuning, long long progress, int days) {
    const Establishment* e = establishmentOf(member, tuning);
    if (!e || e->university) return {};
    const auto levels = tuning.levelsAt(e->id);
    if (levels.empty()) return {};
    const long long n = static_cast<long long>(levels.size());
    const long long index = days > 0 ? std::clamp(progress * n / days, 0LL, n - 1) : 0;
    const SchoolLevel* level = levels[static_cast<size_t>(index)];
    auto& s = member["school"];
    s["level"] = level->id;
    if (!level->series || s.contains("series")) return {};
    const std::string series = orientation(member, tuning);
    if (series.empty()) return {};
    s["series"] = series;
    s.erase("series_wish");
    return series;
}

int levelStart(const SchoolTuning& tuning, const std::string& id, int days) {
    const SchoolLevel* level = tuning.level(id);
    if (!level) return 0;
    const auto levels = tuning.levelsAt(level->place);
    const auto it = std::ranges::find(levels, level);
    const int index = static_cast<int>(it - levels.begin());
    const int n = static_cast<int>(levels.size());
    // Premier jour du niveau : le plus petit p tel que p * n / days == index.
    return (index * days + n - 1) / n;
}

// ================================================================== journées

std::string absenceOn(const nlohmann::json& member, long long day) {
    if (!enrolled(member)) return {};
    const auto a = member["school"].value("absence", nlohmann::json::object());
    return a.value("day", 0LL) == day ? a.value("kind", std::string()) : std::string();
}

bool expelled(const nlohmann::json& member) { return enrolled(member) && member["school"].value("unpaid", false); }

bool attendsOn(const nlohmann::json& member, const SchoolTuning& tuning, long long day) {
    const Establishment* e = establishmentOf(member, tuning);
    if (!e || expelled(member) || tuning.holiday(day) || !e->opensOn(weekdayOf(day))) return false;
    if (day < member["school"].value("enrolled_day", 0LL)) return false;
    return absenceOn(member, day).empty();
}

AbsenceResult planAbsence(nlohmann::json& member, const SchoolTuning& tuning, const std::string& kind, long long day) {
    const Establishment* e = establishmentOf(member, tuning);
    if (!e) return AbsenceResult::NotEnrolled;
    if (tuning.holiday(day) || !e->opensOn(weekdayOf(day))) return AbsenceResult::NoClass;
    if (!absenceOn(member, day).empty()) return AbsenceResult::AlreadyAbsent;
    member["school"]["absence"] = {{"day", day}, {"kind", kind == "skip" ? "skip" : "sick"}};
    return AbsenceResult::Done;
}

void storeDeparture(nlohmann::json& member, float mood, float lowestNeed) {
    if (!enrolled(member)) return;
    member["school"]["departure"] = {{"mood", std::clamp(mood, -1.0f, 1.0f)}, {"lowest", lowestNeed}};
}

namespace {

void countWeek(nlohmann::json& s, long long day, bool absent) {
    const long long week = (day - 1) / 7;
    auto& w = s["week"];
    if (!w.is_object() || w.value("index", -1LL) != week) w = {{"index", week}, {"days", 0}, {"absences", 0}};
    w["days"] = w.value("days", 0) + 1;
    if (absent) w["absences"] = w.value("absences", 0) + 1;
}

} // namespace

SchoolDay endSchoolDay(nlohmann::json& member, const SchoolTuning& tuning, const std::vector<std::string>& traits, long long day) {
    SchoolDay result;
    const Establishment* e = establishmentOf(member, tuning);
    if (!e) return result;
    auto& s = member["school"];
    result.average = s.value("average", tuning.start);
    if (s.value("last_day", 0LL) == day) return result;  // journée déjà comptée (minute rejouée au rechargement)
    s["last_day"] = day;
    float grade = tuning.base;
    if (const SchoolEffort* effort = tuning.effort(s.value("effort", std::string("normal")))) grade += effort->grade;
    const auto departure = s.value("departure", nlohmann::json::object());
    grade += tuning.mood * departure.value("mood", 0.0f);
    if (departure.value("lowest", 100.0f) < tuning.lowNeed) grade += tuning.tired;
    const auto homework = s.value("homework", nlohmann::json::object());
    if (homework.value("due", 0LL) == day) {
        grade += homework.value("done", false) ? tuning.homeworkDone + (homework.value("helped", false) ? tuning.helped : 0.0f)
                                               : tuning.homeworkMissed;
    }
    grade += tuning.skill * static_cast<float>(member.value("skills", nlohmann::json::object()).value("studies", 0));
    for (const std::string& t : traits) {
        if (const auto it = tuning.traits.find(t); it != tuning.traits.end()) grade += it->second;
    }
    if (const SchoolFormula* f = tuning.formula(s.value("formula", std::string()))) grade += f->bonus;
    result.grade = clampGrade(grade);
    result.average = clampGrade(result.average + (result.grade - result.average) * tuning.follow);
    s["average"] = result.average;
    s["last_grade"] = result.grade;
    s.erase("departure");
    countWeek(s, day, false);
    // Devoirs pour le prochain jour de classe (pas à l'université : on y travaille ses cours autrement).
    if (!e->university) s["homework"] = {{"due", nextClassDay(*e, day)}, {"done", false}, {"helped", false}};
    if (e->university) {
        s["study_days"] = s.value("study_days", 0) + 1;
        result.studied = true;
        // La compétence de la filière progresse à chaque séance (sur 10) : c'est elle que regardent les recruteurs.
        if (const Major* major = tuning.major(s.value("major", std::string())); major && !major->skill.empty()) {
            auto& xp = s["major_xp"];
            const float base = static_cast<float>(member.value("skills", nlohmann::json::object()).value(major->skill, 0));
            const float value = std::min(10.0f, std::max(xp.is_number() ? xp.get<float>() : base, base) + tuning.majorSkillGain);
            xp = value;
            if (!member["skills"].is_object()) member["skills"] = nlohmann::json::object();
            member["skills"][major->skill] = std::max(member["skills"].value(major->skill, 0), static_cast<int>(value));
        }
    }
    // Second cycle : la compétence de la série progresse un peu chaque jour de classe (sciences : technique ;
    // lettres : enseignement).
    if (const SchoolSeries* series = tuning.seriesFor(s.value("series", std::string())); series && !series->skill.empty()) {
        auto& xp = s["series_xp"];
        const float base = static_cast<float>(member.value("skills", nlohmann::json::object()).value(series->skill, 0));
        const float value = std::min(10.0f, std::max(xp.is_number() ? xp.get<float>() : base, base) + tuning.seriesSkillGain);
        xp = value;
        if (!member["skills"].is_object()) member["skills"] = nlohmann::json::object();
        member["skills"][series->skill] = std::max(member["skills"].value(series->skill, 0), static_cast<int>(value));
    }
    // Activité périscolaire (après la classe) : sa compétence progresse doucement (sur 10).
    if (const Activity* a = tuning.activity(s.value("activity", std::string())); a && !a->skill.empty()) {
        auto& xp = s["activity_xp"];
        if (!xp.is_object()) xp = nlohmann::json::object();
        const float value = xp.value(a->skill, 0.0f) + 0.15f;
        xp[a->skill] = value;
        member["skills"][a->skill] = std::max(member.value("skills", nlohmann::json::object()).value(a->skill, 0), std::min(10, static_cast<int>(value)));
    }
    return result;
}

SchoolDay skippedDay(nlohmann::json& member, const SchoolTuning& tuning, long long day) {
    SchoolDay result;
    if (!enrolled(member)) return result;
    auto& s = member["school"];
    result.average = s.value("average", tuning.start);
    if (s.value("last_day", 0LL) == day) return result;
    s["last_day"] = day;
    result.grade = tuning.skip;
    result.average = clampGrade(result.average + (result.grade - result.average) * tuning.follow);
    s["average"] = result.average;
    s["skipped"] = s.value("skipped", 0) + 1;
    countWeek(s, day, true);
    return result;
}

bool homeworkPending(const nlohmann::json& member) {
    if (!enrolled(member)) return false;
    const auto h = member["school"].value("homework", nlohmann::json::object());
    return h.contains("due") && !h.value("done", false);
}

bool doHomework(nlohmann::json& member, const SchoolTuning& tuning, bool helped) {
    if (!homeworkPending(member)) return false;
    auto& h = member["school"]["homework"];
    h["done"] = true;
    h["helped"] = helped;
    // Compétence Études (0 à 10) : un peu plus quand un adulte aide.
    auto& s = member["school"];
    const float xp = s.value("study_xp", 0.0f) + tuning.skillGain * (helped ? 1.5f : 1.0f);
    s["study_xp"] = xp;
    member["skills"]["studies"] = std::min(10, static_cast<int>(xp));
    return true;
}

// ================================================================== bulletin

std::optional<Report> weeklyReport(nlohmann::json& member, const SchoolTuning& tuning, long long day) {
    if (!enrolled(member)) return std::nullopt;
    auto& s = member["school"];
    const auto week = s.value("week", nlohmann::json::object());
    if (week.value("index", -1LL) != (day - 1) / 7 || week.value("days", 0) <= 0) return std::nullopt;
    if (s.value("report_day", 0LL) == day) return std::nullopt;
    s["report_day"] = day;
    // Convocation de la semaine passée non honorée : l'école le fait sentir.
    if (const auto meeting = s.value("meeting", nlohmann::json::object()); meeting.contains("day") && !meeting.value("done", false)) {
        s["average"] = clampGrade(s.value("average", tuning.start) + tuning.missedMeeting);
    }
    s.erase("meeting");
    Report r;
    r.average = s.value("average", tuning.start);
    r.days = week.value("days", 0);
    r.absences = week.value("absences", 0);
    // Rang : la classe suit une répartition autour de la note moyenne d'un élève (base), écart de 2,5 points.
    const float z = (r.average - tuning.base) / 2.5f;
    const float above = 0.5f * std::erfc(z / std::sqrt(2.0f));  // part de la classe au-dessus de lui
    r.rank = std::clamp(1 + static_cast<int>(std::floor(above * static_cast<float>(tuning.classSize - 1) + 0.5f)), 1, tuning.classSize);
    r.comment = r.average >= 16.0f ? "excellent" : r.average >= 13.0f ? "good" : r.average >= 10.0f ? "fair" : r.average >= tuning.warnAt ? "weak" : "poor";
    if (r.average >= tuning.honorAt) {
        r.outcome = ReportOutcome::Honor;
        s["honors"] = s.value("honors", 0) + 1;
    } else if (r.average < tuning.warnAt) {
        r.outcome = ReportOutcome::Meeting;
        s["meeting"] = {{"day", day + 1}, {"done", false}};
    }
    s["report"] = {{"day", day}, {"average", r.average}, {"rank", r.rank}, {"comment", r.comment}, {"absences", r.absences}};
    return r;
}

bool meetingPending(const nlohmann::json& member) {
    if (!enrolled(member)) return false;
    const auto m = member["school"].value("meeting", nlohmann::json::object());
    return m.contains("day") && !m.value("done", false);
}

bool attendMeeting(nlohmann::json& member) {
    if (!meetingPending(member)) return false;
    member["school"]["meeting"]["done"] = true;
    return true;
}

// ================================================================== examens

namespace {

ExamResult grade(nlohmann::json& member, const Exam& exam, float average, long long day) {
    ExamResult r{exam.id, average >= exam.pass, {}, average};
    if (r.passed) {
        static constexpr const char* kMentions[] = {"fair", "good", "very_good"};
        for (size_t i = 0; i < exam.mentions.size() && i < 3; ++i) {
            if (average >= exam.mentions[i]) r.mention = kMentions[i];
        }
        member["diplomas"].push_back({{"id", exam.id}, {"mention", r.mention}, {"average", average}, {"day", day}});
    }
    member["exams"][exam.id] = {{"passed", r.passed}, {"average", average}, {"mention", r.mention}, {"day", day}};
    return r;
}

} // namespace

std::vector<ExamResult> takeExams(nlohmann::json& member, const SchoolTuning& tuning, const std::string& age, bool halfway, long long day) {
    std::vector<ExamResult> out;
    if (!enrolled(member)) return out;
    if (!member.contains("diplomas") || !member["diplomas"].is_array()) member["diplomas"] = nlohmann::json::array();
    const float average = member["school"].value("average", tuning.start);
    for (const Exam& exam : tuning.exams) {
        if (exam.age != age || exam.half != halfway) continue;
        if (member.value("exams", nlohmann::json::object()).contains(exam.id)) continue;  // une seule fois
        out.push_back(grade(member, exam, average, day));
        // Le bac porte la série du second cycle (elle ouvre les filières de l'université).
        if (const std::string series = member["school"].value("series", std::string()); exam.id == "bac" && !series.empty()) {
            member["exams"]["bac"]["series"] = series;
            if (out.back().passed) member["diplomas"].back()["series"] = series;
        }
    }
    return out;
}

std::optional<ExamResult> graduate(nlohmann::json& member, const SchoolTuning& tuning, long long day) {
    const Establishment* e = establishmentOf(member, tuning);
    if (!e || !e->university) return std::nullopt;
    const Major* major = tuning.major(member["school"].value("major", std::string()));
    const int total = major ? studyDaysFor(*major, *e) : 0;
    if (!major || member["school"].value("study_days", 0) < total) return std::nullopt;
    if (!member.contains("diplomas") || !member["diplomas"].is_array()) member["diplomas"] = nlohmann::json::array();
    const Exam licence{degreeId(*major, *e), {}, false, 10.0f, {12.0f, 14.0f, 16.0f}};
    ExamResult r = grade(member, licence, member["school"].value("average", tuning.start), day);
    if (r.passed) leaveSchool(member);
    else member["school"]["study_days"] = total - 5;  // une semaine de plus pour la repasser
    return r;
}

int startLevelFor(const nlohmann::json& member, const SchoolTuning& tuning, const std::string& career) {
    int level = 0;
    for (const Major& m : tuning.majors) {
        if (m.career != career) continue;
        // Doctorat : 5e échelon, master : 4e, licence : 3e (au plus le dernier échelon du métier, voir Recruiting).
        if (hasDiploma(member, "doctorat_" + m.id)) return 4;
        if (hasDiploma(member, "master_" + m.id)) return 3;
        if (hasDiploma(member, "licence_" + m.id)) return 2;
        if (hasDiploma(member, "formation_" + m.id)) level = 1;
    }
    return level;
}

// ================================================================== argent

std::vector<Fee> yearlyFees(const nlohmann::json& member, const SchoolTuning& tuning, long long schoolYear) {
    std::vector<Fee> fees;
    const Establishment* e = establishmentOf(member, tuning);
    if (!e) return fees;
    const auto& s = member["school"];
    const std::string prefix = "ecole-" + uidOf(member) + "-a" + std::to_string(schoolYear) + "-";
    const std::string name = member.value("first_name", std::string());
    if (e->university) {
        const Major* major = tuning.major(s.value("major", std::string()));
        const float bac = member.value("exams", nlohmann::json::object()).value("bac", nlohmann::json::object()).value("average", 0.0f);
        if (e->evening) {   // cours du soir : frais de la filière x facteur, sans bourse
            const long long fee = major ? std::llround(static_cast<double>(major->fee) * e->feeFactor) : 0;
            if (fee > 0) fees.push_back({prefix + "cours-du-soir", "universite", "Cours du soir à l'université (" + name + ")", fee});
        } else if (major && major->fee > 0 && bac < tuning.scholarshipAt) {
            fees.push_back({prefix + "universite", "universite", "Inscription à l'université (" + name + ")", major->fee});
        }
    } else if (const SchoolFormula* f = tuning.formula(s.value("formula", std::string())); f && f->fee > 0) {
        fees.push_back({prefix + "scolarite", "scolarite", "Frais de scolarité (" + name + ")", f->fee});
    }
    if (const auto it = tuning.supplies.find(member.value("age", std::string())); it != tuning.supplies.end() && it->second > 0) {
        fees.push_back({prefix + "fournitures", "fournitures", "Fournitures scolaires (" + name + ")", it->second});
    }
    if (!e->university && tuning.uniform > 0 && s.value("uniform_for", std::string()) != e->id) {
        fees.push_back({prefix + "uniforme-" + e->id, "uniforme", "Uniforme (" + name + ")", tuning.uniform});
    }
    return fees;
}

std::vector<Fee> monthlyFees(const nlohmann::json& member, const SchoolTuning& tuning, long long month) {
    std::vector<Fee> fees;
    if (!enrolled(member)) return fees;
    const auto& s = member["school"];
    const std::string prefix = "ecole-" + uidOf(member) + "-m" + std::to_string(month) + "-";
    const std::string name = member.value("first_name", std::string());
    if (s.value("canteen", false) && tuning.canteen > 0) fees.push_back({prefix + "cantine", "cantine", "Cantine (" + name + ")", tuning.canteen});
    if (s.value("bus", false) && tuning.bus > 0) fees.push_back({prefix + "car", "car_scolaire", "Car scolaire (" + name + ")", tuning.bus});
    if (const Activity* a = tuning.activity(s.value("activity", std::string())); a && a->monthly > 0) {
        fees.push_back({prefix + "activite", "activite", "Activité " + a->id + " (" + name + ")", a->monthly});
    }
    return fees;
}

void markPaid(nlohmann::json& member, long long schoolYear) {
    if (!enrolled(member)) return;
    auto& s = member["school"];
    s["paid_year"] = schoolYear;
    s["unpaid"] = false;
    s["uniform_for"] = s.value("place", std::string());
}

void markUnpaid(nlohmann::json& member, bool unpaid) {
    if (enrolled(member)) member["school"]["unpaid"] = unpaid;
}

} // namespace afl::game::sim
