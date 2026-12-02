#include "SchoolText.hpp"

#include <cmath>

#include "i18n/Localization.hpp"

namespace afl::game {
namespace {

std::pair<std::string, std::string> split(const std::string& text) {
    const auto colon = text.find(':');
    if (colon == std::string::npos) return {text, {}};
    return {text.substr(0, colon), text.substr(colon + 1)};
}

// « le certificat d'études », « la licence de gestion »...
std::string examName(const std::string& exam) {
    if (exam.rfind("licence_", 0) == 0) return i18n::tr("school.degree", {{"major", i18n::tr("school.major." + exam.substr(8))}});
    if (exam.rfind("master_", 0) == 0) return i18n::tr("school.master", {{"major", i18n::tr("school.major." + exam.substr(7))}});
    if (exam.rfind("doctorat_", 0) == 0) return i18n::tr("school.doctorate", {{"major", i18n::tr("school.major." + exam.substr(9))}});
    if (exam.rfind("formation_", 0) == 0) return i18n::tr("school.training", {{"major", i18n::tr("school.major." + exam.substr(10))}});
    return i18n::tr("school.exam." + exam);
}

} // namespace

std::string gradeText(long long tenths) {
    const long long whole = tenths / 10;
    const long long rest = tenths % 10;
    return rest == 0 ? std::to_string(whole) : std::to_string(whole) + i18n::tr("unit.decimal") + std::to_string(rest);
}

std::string gradeText(float average) { return gradeText(static_cast<long long>(std::lround(average * 10.0f))); }

std::string schoolNoticeText(const sim::TimeSession::Notice& n, const sim::Economy& economy) {
    const std::string& kind = n.kind;
    if (kind == "school_leave" || kind == "school_start" || kind == "school_end") return {};
    i18n::Params params{{"name", n.who}, {"amount", economy.format(n.amount)}, {"average", gradeText(n.amount)}};
    if (kind == "school_enrolled") {
        params.push_back({"place", i18n::tr("school.place." + n.detail)});
    } else if (kind == "school_activity") {
        params.push_back({"activity", i18n::tr("schoolapp.activity." + n.detail)});
    } else if (kind == "school_level") {
        params.push_back({"level", i18n::tr("school.level_long." + n.detail)});
    } else if (kind == "school_oriented") {
        params.push_back({"series", i18n::tr("school.series." + n.detail)});
    } else if (kind == "school_report") {
        // detail : « appréciation:rang:issue »
        const auto [comment, rest] = split(n.detail);
        const auto [rank, outcome] = split(rest);
        params.push_back({"rank", rank});
        params.push_back({"comment", i18n::tr("school.comment." + comment)});
        std::string text = i18n::tr("time.notice.school_report", params);
        if (outcome == "honor" || outcome == "meeting") text += " " + i18n::tr("time.notice.school_report_" + outcome, params);
        return text;
    } else if (kind == "school_exam_pass" || kind == "school_exam_fail" || kind == "school_degree" || kind == "school_degree_fail") {
        const auto [exam, mention] = split(n.detail);
        params.push_back({"exam", examName(exam)});
        params.push_back({"mention", mention.empty() ? std::string() : i18n::tr("school.mention_with", {{"mention", i18n::tr("school.mention." + mention)}})});
    }
    return i18n::tr("time.notice." + kind, params);
}

} // namespace afl::game
