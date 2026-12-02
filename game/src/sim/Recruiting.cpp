#include "Recruiting.hpp"

#include <algorithm>
#include <functional>

namespace afl::game::sim {
namespace {

int skillOf(const nlohmann::json& member, const std::string& id) {
    const auto skills = member.value("skills", nlohmann::json::object());
    return skills.is_object() ? skills.value(id, 0) : 0;
}

nlohmann::json& applicationsOf(nlohmann::json& member) {
    auto& a = member["applications"];
    if (!a.is_array()) a = nlohmann::json::array();
    return a;
}

nlohmann::json gapsJson(const std::vector<SkillGap>& gaps) {
    nlohmann::json out = nlohmann::json::array();
    for (const SkillGap& g : gaps) out.push_back({{"skill", g.skill}, {"need", g.need}, {"have", g.have}});
    return out;
}

} // namespace

Assessment assess(const nlohmann::json& member, const Career& career, const SchoolTuning& school, const CourseTuning& courses) {
    Assessment a;
    bool skillsOk = true;
    for (const auto& [skill, need] : career.required) {
        const int have = skillOf(member, skill);
        a.gaps.push_back({skill, need, have});
        if (have < need) skillsOk = false;
    }
    // Diplômes du domaine : licence (3e échelon), formation du soir (2e) ; certificat des Cours de Lilas (2e).
    const int degreeLevel = startLevelFor(member, school, career.id);
    bool certificate = false;
    for (const Course& c : courses.courses) {
        if (c.career == career.id && certified(member, c.id)) certificate = true;
    }
    if (degreeLevel >= 2) a.via = "degree";
    else if (degreeLevel == 1) a.via = "training";
    else if (certificate) a.via = "certificate";
    else if (career.required.empty()) a.via = "open";
    else if (skillsOk) a.via = "skills";
    a.qualified = !a.via.empty();
    a.startLevel = std::min(std::max(degreeLevel, certificate ? 1 : 0), career.topLevel());
    if (a.qualified) return a;
    std::erase_if(a.gaps, [](const SkillGap& g) { return g.have >= g.need; });   // refus : seulement ce qui manque
    return a;
}

long long answerTime(const HiringTuning& hiring, long long now, const std::string& seed) {
    const int span = std::max(0, hiring.answerMax - hiring.answerMin);
    const int hours = hiring.answerMin + static_cast<int>(std::hash<std::string>{}(seed) % static_cast<size_t>(span + 1));
    long long at = now + hours * 60LL;
    // Aux heures de bureau : avant l'ouverture -> une demi-heure après l'ouverture ; après la fermeture -> le lendemain.
    const long long day = at / (24 * 60);
    const long long minute = at % (24 * 60);
    if (minute < hiring.open) at = day * 24 * 60 + hiring.open + 30;
    else if (minute >= hiring.close) at = (day + 1) * 24 * 60 + hiring.open + 30;
    return at;
}

bool pendingFor(const nlohmann::json& member, const std::string& career) {
    for (const auto& a : member.value("applications", nlohmann::json::array())) {
        if (a.value("career", std::string()) == career && a.value("status", std::string()) == "pending") return true;
    }
    return false;
}

ApplyResult sendApplication(nlohmann::json& member, const Career& career, const HiringTuning& hiring, long long now) {
    if (!career.admits(member.value("age", std::string("young_adult")))) return ApplyResult::NotAdmitted;
    if (member.value("job", std::string()) == career.id) return ApplyResult::AlreadyEmployed;
    if (pendingFor(member, career.id)) return ApplyResult::AlreadyPending;
    auto& list = applicationsOf(member);
    const std::string seed = member.value("uid", std::string()) + ":" + career.id + ":" + std::to_string(now);
    list.push_back({{"career", career.id}, {"sent", now}, {"answer", answerTime(hiring, now, seed)}, {"status", "pending"}});
    // Historique borné : on oublie les plus anciennes réponses (jamais une candidature en attente).
    while (static_cast<int>(list.size()) > hiring.keep) {
        const auto old = std::ranges::find_if(list, [](const nlohmann::json& a) { return a.value("status", std::string()) != "pending"; });
        if (old == list.end()) break;
        list.erase(old);
    }
    return ApplyResult::Sent;
}

std::vector<Answer> dueAnswers(nlohmann::json& save, const Careers& careers, const SchoolTuning& school, const CourseTuning& courses,
                               long long now) {
    std::vector<Answer> out;
    if (!save.contains("sims") || !save["sims"].is_array()) return out;
    for (auto& member : save["sims"]) {
        if (!member.contains("applications") || !member["applications"].is_array()) continue;
        bool hired = false;
        // Plus ancienne d'abord : la première embauche l'emporte.
        for (auto& a : member["applications"]) {
            if (a.value("status", std::string()) != "pending" || a.value("answer", 0LL) > now) continue;
            const Career* career = careers.find(a.value("career", std::string()));
            Answer answer{member.value("uid", std::string()), member.value("first_name", std::string()), a.value("career", std::string())};
            if (!career || hired || !career->admits(member.value("age", std::string("young_adult")))) {
                a["status"] = "withdrawn";
                continue;
            }
            const Assessment verdict = assess(member, *career, school, courses);
            answer.accepted = verdict.qualified;
            answer.startLevel = verdict.startLevel;
            answer.gaps = verdict.gaps;
            a["status"] = verdict.qualified ? "accepted" : "rejected";
            a["level"] = verdict.startLevel;
            a["gaps"] = gapsJson(verdict.gaps);
            a["answered"] = now;
            if (verdict.qualified) hired = true;
            out.push_back(std::move(answer));
        }
        if (hired) {   // embauché : ses autres candidatures en attente sont retirées
            for (auto& a : member["applications"]) {
                if (a.value("status", std::string()) == "pending") a["status"] = "withdrawn";
            }
        }
    }
    return out;
}

} // namespace afl::game::sim
