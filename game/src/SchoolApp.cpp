// École dans le mode vie (docs/plan-ecole.md) : besoins pendant la classe, humeur au départ, annonces de l'horloge
// (trajets en car scolaire ou à pied, bulletins, examens, frais), devoirs faits et discussions de l'école, et l'appli
// « École » du téléphone (carnet de notes, options, université). Logique pure : sim/School.
#include "Game.hpp"
#include "IconText.hpp"
#include "SchoolText.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "live/LiveMode.hpp"
#include "sim/Ledger.hpp"
#include "sim/School.hpp"

#include <algorithm>
#include <cmath>

namespace afl::game {
namespace {

nlohmann::json* memberByUid(nlohmann::json& save, const std::string& uid) {
    if (!save.contains("sims")) return nullptr;
    for (auto& m : save["sims"]) {
        if (m.value("uid", std::string()) == uid) return &m;
    }
    return nullptr;
}

nlohmann::json* memberByName(nlohmann::json& save, const std::string& name) {
    if (!save.contains("sims")) return nullptr;
    for (auto& m : save["sims"]) {
        if (m.value("first_name", std::string()) == name) return &m;
    }
    return nullptr;
}

bool adult(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }

// Niveau d'une appli : École (« school »), Collège (« college »), Université (« university », cours du jour et du soir).
std::string levelOf(const std::string& app) {
    if (app == "college") return "college";
    if (app == "university") return "universite";
    return "ecole";
}

// L'élève relève-t-il de cette appli ? Inscrit dans un établissement de ce niveau, ou en âge d'y aller.
bool belongs(const nlohmann::json& m, const sim::SchoolTuning& tuning, const std::string& level) {
    const std::string age = m.value("age", std::string());
    const sim::Establishment* e = sim::establishmentOf(m, tuning);
    if (level == "universite") {
        if (e) return e->university;
        return (age == "young_adult" && sim::hasDiploma(m, "bac")) || sim::eveningFor(tuning, age) != nullptr;
    }
    if (e) return e->id == level;
    return age == (level == "ecole" ? "child" : "teen");
}

// Couleur de la moyenne : du rouge (sous 8) au vert (16 et plus).
std::string gradeColor(float average) {
    if (average >= 16.0f) return "#3E9E6A";
    if (average >= 13.0f) return "#6FB37F";
    if (average >= 10.0f) return "#E0A93B";
    if (average >= 8.0f) return "#E07B3B";
    return "#D9534F";
}

} // namespace

// ================================================================== mode vie

sim::NeedRates LotScreen::schoolNeeds(const nlohmann::json& member) const {
    sim::NeedRates rates;
    const sim::Establishment* e = sim::establishmentOf(member, schoolTuning_);
    if (!e) return rates;
    rates = sim::NeedRates(e->needs.begin(), e->needs.end());
    const auto s = member.value("school", nlohmann::json::object());
    if (const sim::SchoolEffort* effort = schoolTuning_.effort(s.value("effort", std::string("normal")))) {
        for (const auto& [need, rate] : effort->needs) rates[need] += rate;
    }
    // Sans cantine, il n'a que son goûter : la faim baisse presque comme à la maison.
    if (!s.value("canteen", false) && rates.contains("hunger")) rates["hunger"] *= 0.35f;
    return rates;
}

void LotScreen::storeSchoolMood(const std::string& uid) {
    if (!live_) return;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) != uid) continue;
        float lowest = 100.0f;
        for (const auto& n : live_->needs(i)) lowest = std::min(lowest, n.value);
        sim::storeDeparture(save_["sims"][live_->member(i)], sim::workMood(live_->mood(i).emotion, lowest), lowest);
    }
}

void LotScreen::schoolNotice(const sim::TimeSession::Notice& n) {
    if (const std::string text = schoolNoticeText(n, game_.economy()); !text.empty()) say(text);
    if (!live_) return;
    const std::string& kind = n.kind;
    if (kind == "school_leave") {
        storeSchoolMood(n.uid);
        startCommute(n.uid, n.who, false, true);
    } else if (kind == "school_start" && std::ranges::none_of(commutes_, [&](const Commute& c) { return c.uid == n.uid; }) &&
               !live_->isAway(n.uid)) {
        storeSchoolMood(n.uid);
        startCommute(n.uid, n.who, false, true);  // pas parti à l'heure (partie chargée entre-temps) : il part maintenant
    } else if (kind == "school_end") {
        std::erase_if(commutes_, [&](const Commute& c) { return c.uid == n.uid && !c.homeward; });
        live_->cancelLeave(n.uid);  // jamais parti : il reste à la maison
        startCommute(n.uid, n.who, true, true);
    } else if (kind == "school_report") {
        const std::string outcome = n.detail.substr(n.detail.rfind(':') + 1);
        if (outcome == "honor") {
            live_->addMoodlet("honor_roll", n.who);
            messageEvents_[n.uid].push_back("honor_roll");
            palabreEvent(n.uid, "honor_roll", {{"average", gradeText(n.amount)}}, 0.6f);
        } else if (outcome == "meeting") {
            live_->addMoodlet("bad_report", n.who);
            messageEvents_[n.uid].push_back("school_meeting");
        }
    } else if (kind == "school_exam_pass" || kind == "school_degree") {
        const std::string exam = n.detail.substr(0, n.detail.find(':'));
        live_->addMoodlet(kind == "school_degree" ? "graduated" : "exam_passed", n.who);
        messageEvents_[n.uid].push_back(kind == "school_degree" ? "graduated" : "exam_passed");
        const std::string name = exam.rfind("licence_", 0) == 0     ? i18n::tr("school.degree", {{"major", i18n::tr("school.major." + exam.substr(8))}})
                                 : exam.rfind("formation_", 0) == 0 ? i18n::tr("school.training", {{"major", i18n::tr("school.major." + exam.substr(10))}})
                                                                    : i18n::tr("school.exam." + exam);
        palabreEvent(n.uid, kind == "school_degree" ? "graduated" : "exam_passed", {{"exam", name}, {"course", name}}, 0.9f);
    } else if (kind == "school_exam_fail" || kind == "school_degree_fail") {
        live_->addMoodlet("exam_failed", n.who);
        messageEvents_[n.uid].push_back("exam_failed");
    } else if (kind == "school_holidays") {
        live_->addMoodlet("holidays", n.who);
    } else if (kind == "school_unpaid") {
        live_->addMoodlet("expelled", n.who);
    }
    if (phoneOpen_ && isSchoolApp(phoneApp_)) refreshPhone();
}

void LotScreen::schoolCompleted(const std::string& uid, const std::string& action) {
    if (action != "do_homework") return;
    nlohmann::json* member = memberByUid(save_, uid);
    if (!member || !sim::doHomework(*member, schoolTuning_, false)) return;
    say(i18n::tr("school.toast.homework_done", about(member->value("first_name", std::string()))));
}

void LotScreen::schoolSocial(const std::string& who, const std::string& other, const std::string& interaction, bool success) {
    if (!live_ || !success) return;
    nlohmann::json* target = memberByName(save_, other);
    if (!target) return;
    if (interaction == "help_homework") {
        if (sim::doHomework(*target, schoolTuning_, true)) {
            live_->addMoodlet("homework_help", other);
            say(i18n::tr("school.toast.helped", {{"name", who}, {"other", other}}));
        }
    } else if (interaction == "praise_report" || interaction == "scold_report") {
        if (target->contains("school") && (*target)["school"].contains("report")) (*target)["school"]["report"]["discussed"] = true;
    }
}

void LotScreen::schoolVisit() {
    // Convocation des parents : un adulte de la famille présent à l'école (ou au collège) de l'élève rencontre
    // l'enseignant ; la convocation est honorée.
    if (!live_) return;
    for (auto& m : save_["sims"]) {
        if (!sim::meetingPending(m)) continue;
        const sim::Establishment* e = sim::establishmentOf(m, schoolTuning_);
        if (!e || e->lot != lotId_) continue;
        for (size_t i = 0; i < live_->count(); ++i) {
            const auto& parent = save_["sims"][live_->member(i)];
            if (!adult(parent.value("age", std::string())) || !live_->isHere(live_->uid(i))) continue;
            if (sim::attendMeeting(m)) {
                live_->addMoodlet("praised", live_->name(i));
                say(i18n::tr("schoolapp.meeting_done", {{"name", live_->name(i)}, {"other", m.value("first_name", std::string())}}));
            }
            break;
        }
    }
}

// ================================================================== appli École

void LotScreen::refreshSchoolApp() {
    appRows_.clear();
    appRows2_.clear();
    appRows3_.clear();
    appChart_.clear();
    appChips_.clear();
    appChips2_.clear();
    appChips3_.clear();
    appTitle_.clear();
    appSub_.clear();
    appNote_.clear();
    appValue_.clear();
    appValue2_.clear();
    appFlag_ = appFlag2_ = false;
    if (!time_ || !live_) return;
    if (appTab_.empty()) appTab_ = "carnet";
    const auto& eco = game_.economy();
    const long long day = time_->clock().day();
    // Élèves du foyer pour cette appli : à l'École les enfants, au Collège les ados ; à l'Université les étudiants, les
    // jeunes adultes qui ont le bac et les adultes qui peuvent suivre les cours du soir (formation continue).
    const std::string level = levelOf(phoneApp_);
    std::string first;
    for (const auto& m : save_["sims"]) {
        if (!belongs(m, schoolTuning_, level)) continue;
        const std::string uid = m.value("uid", std::string());
        if (first.empty()) first = uid;
        appChips_.push_back({uid, m.value("first_name", std::string()), false});
    }
    if (appChips_.empty()) {
        appNote_ = i18n::tr("schoolapp.nobody." + level);
        return;
    }
    if (std::ranges::none_of(appChips_, [&](const BankChip& c) { return c.id == appSel_; })) appSel_ = first;
    for (auto& c : appChips_) c.active = c.id == appSel_;
    const nlohmann::json* member = memberByUid(save_, appSel_);
    if (!member) return;
    const std::string name = member->value("first_name", std::string());
    const std::string age = member->value("age", std::string());
    const sim::Establishment* e = sim::establishmentOf(*member, schoolTuning_);
    const auto s = member->value("school", nlohmann::json::object());
    appFlag_ = e != nullptr;

    // ---------------------------------------------------------- carnet
    if (e) {
        appTitle_ = i18n::tr("school.place_name." + e->id);
        // Classe (école) ou cycle (collège), et la série au second cycle.
        if (const std::string level = s.value("level", std::string()); !level.empty()) {
            appTitle_ += " · " + i18n::tr("school.level_long." + level);
            if (const std::string series = s.value("series", std::string()); !series.empty()) {
                appTitle_ += " " + i18n::tr("school.series." + series);
            }
        }
        appColor_ = gradeColor(s.value("average", schoolTuning_.start));
        const float average = s.value("average", schoolTuning_.start);
        appValue_ = gradeText(average);
        appWidth_ = std::to_string(static_cast<int>(std::lround(average / 20.0f * 100.0f))) + "%";
        const auto report = s.value("report", nlohmann::json::object());
        if (report.contains("rank")) {
            appValue2_ = i18n::tr("schoolapp.rank", {{"rank", std::to_string(report.value("rank", 1))}, {"size", std::to_string(schoolTuning_.classSize)}});
            appNote_ = i18n::tr("school.comment." + report.value("comment", std::string("fair")));
        } else {
            appNote_ = i18n::tr("schoolapp.no_report");
        }
        // Où en est-il aujourd'hui ?
        if (sim::expelled(*member)) appSub_ = i18n::tr("schoolapp.status.expelled");
        else if (member->value("at_school", false)) appSub_ = i18n::tr("schoolapp.status.in_class");
        else if (schoolTuning_.holiday(day)) appSub_ = i18n::tr("schoolapp.status.holidays");
        else if (!sim::absenceOn(*member, day).empty()) appSub_ = i18n::tr("schoolapp.status.absent." + sim::absenceOn(*member, day));
        else if (!e->opensOn(static_cast<int>((day - 1) % 7))) appSub_ = i18n::tr("schoolapp.status.no_class");
        else appSub_ = i18n::tr("schoolapp.status.today", {{"start", std::to_string(e->start / 60) + " h"},
                                                          {"end", std::to_string(e->endOn(static_cast<int>((day - 1) % 7)) / 60) + " h"}});
        // Lignes du carnet
        const bool pending = sim::homeworkPending(*member);
        const auto homework = s.value("homework", nlohmann::json::object());
        appRows_.push_back({"homework", iconChar("e0e6"), i18n::tr("schoolapp.homework"),
                            i18n::tr(pending ? "schoolapp.homework.todo" : homework.value("done", false) ? "schoolapp.homework.done" : "schoolapp.homework.none"),
                            {}, {}, {}, {}, !pending});
        const auto week = s.value("week", nlohmann::json::object());
        appRows_.push_back({"week", iconChar("e10a"), i18n::tr("schoolapp.week"),
                            i18n::tr("schoolapp.week.detail", {{"days", std::to_string(week.value("index", -1LL) == (day - 1) / 7 ? week.value("days", 0) : 0)},
                                                              {"absences", std::to_string(week.value("index", -1LL) == (day - 1) / 7 ? week.value("absences", 0) : 0)}}),
                            {}, {}, {}, {}, true});
        // Collège : vœu d'orientation au premier cycle (décidé au brevet), série au second.
        if (e->id == "college" && !schoolTuning_.series.empty()) {
            if (const std::string series = s.value("series", std::string()); !series.empty()) {
                appRows_.push_back({"series", iconChar("e62c"), i18n::tr("schoolapp.series"), i18n::tr("cas.series." + series), {}, {}, {}, {}, true});
            } else {
                const std::string wish = s.value("series_wish", std::string());
                appRows_.push_back({"wish", iconChar("e62c"), i18n::tr("schoolapp.wish"),
                                    wish.empty() ? i18n::tr("schoolapp.wish.none", {{"series", i18n::tr("cas.series." + sim::orientation(*member, schoolTuning_))}})
                                                 : i18n::tr("cas.series." + wish),
                                    {}, i18n::tr("schoolapp.wish.change"), {}, {}, !wish.empty()});
            }
        }
        if (sim::meetingPending(*member)) {
            // Convocation : un parent doit aller à l'établissement rencontrer l'enseignant (LotScreen::schoolVisit).
            appRows_.push_back({"meeting", iconChar("e3a8"), i18n::tr("schoolapp.meeting"), i18n::tr("schoolapp.meeting.go"), {}, {}, {}, {}, false});
        }
        if (sim::expelled(*member)) {
            long long due = 0;
            for (const sim::Fee& f : sim::yearlyFees(*member, schoolTuning_, schoolTuning_.schoolYear(day))) {
                if (!sim::hasTransaction(save_, f.id)) due += f.amount;
            }
            appRows_.push_back({"pay", iconChar("e588"), i18n::tr("schoolapp.unpaid"), eco.format(due), {}, i18n::tr("schoolapp.pay"), {}, {}, false});
        }
        if (e->university) {
            const sim::Major* major = schoolTuning_.major(s.value("major", std::string()));
            const int done = s.value("study_days", 0);
            const int total = major ? sim::studyDaysFor(*major, *e) : 1;
            const std::string degree = major ? i18n::tr(e->evening ? "school.training" : "school.degree", {{"major", i18n::tr("school.major." + major->id)}}) : std::string();
            appRows_.push_back({"degree", iconChar("e62c"), degree,
                                i18n::tr("schoolapp.degree.progress", {{"done", std::to_string(done)}, {"total", std::to_string(total)}}), {}, {},
                                std::to_string(std::min(100, done * 100 / std::max(1, total))) + "%", {}, false});
        }
        // Effort (comme au travail)
        for (const sim::SchoolEffort& eff : schoolTuning_.efforts) {
            appChips2_.push_back({eff.id, i18n::tr("schoolapp.effort." + eff.id), s.value("effort", std::string("normal")) == eff.id});
        }
        // Prévenir une absence : malade (excusée) ; un ado peut aussi sécher (non excusée).
        appChips3_.push_back({"sick", i18n::tr("schoolapp.absence.sick"), false});
        if (age != "child") appChips3_.push_back({"skip", i18n::tr("schoolapp.absence.skip"), false});
    }

    // ---------------------------------------------------------- options (formule, cantine, car, activité)
    if (e && !e->university) {
        for (const sim::SchoolFormula& f : schoolTuning_.formulas) {
            appRows2_.push_back({"formula:" + f.id, iconChar(f.bonus > 0.0f ? "e46a" : "e922"), i18n::tr("schoolapp.formula." + f.id),
                                 i18n::tr("schoolapp.formula." + f.id + ".desc"), f.fee > 0 ? i18n::tr("schoolapp.per_year", {{"amount", eco.format(f.fee)}}) : i18n::tr("schoolapp.free"),
                                 {}, {}, {}, s.value("formula", std::string()) == f.id});
        }
    }
    if (e && !e->evening) {   // (le soir : ni cantine, ni car, ni activité)
        appRows2_.push_back({"canteen", iconChar("e262"), i18n::tr("schoolapp.canteen"), i18n::tr("schoolapp.canteen.desc"),
                             i18n::tr("schoolapp.per_month", {{"amount", eco.format(schoolTuning_.canteen)}}), {}, {}, {}, s.value("canteen", false)});
        if (!e->university) {
            appRows2_.push_back({"bus", iconChar("e102"), i18n::tr("schoolapp.bus"), i18n::tr("schoolapp.bus.desc"),
                                 i18n::tr("schoolapp.per_month", {{"amount", eco.format(schoolTuning_.bus)}}), {}, {}, {}, s.value("bus", false)});
        }
        for (const sim::Activity& a : schoolTuning_.activities) {
            appRows3_.push_back({"activity:" + a.id, iconChar(a.icon), i18n::tr("schoolapp.activity." + a.id), i18n::tr("schoolapp.activity." + a.id + ".desc"),
                                 i18n::tr("schoolapp.per_month", {{"amount", eco.format(a.monthly)}}), {}, {}, {}, s.value("activity", std::string()) == a.id});
        }
    }

    // ---------------------------------------------------------- diplômes et université
    for (const auto& d : member->value("diplomas", nlohmann::json::array())) {
        const std::string id = d.value("id", std::string());
        const std::string title = id.rfind("licence_", 0) == 0     ? i18n::tr("school.degree", {{"major", i18n::tr("school.major." + id.substr(8))}})
                                  : id.rfind("master_", 0) == 0    ? i18n::tr("school.master", {{"major", i18n::tr("school.major." + id.substr(7))}})
                                    : id.rfind("doctorat_", 0) == 0  ? i18n::tr("school.doctorate", {{"major", i18n::tr("school.major." + id.substr(9))}})
                                    : id.rfind("formation_", 0) == 0 ? i18n::tr("school.training", {{"major", i18n::tr("school.major." + id.substr(10))}})
                                                                   : i18n::tr("school.exam." + id);
        const std::string mention = d.value("mention", std::string());
        appChart_.push_back({id, iconChar("e182"), title, mention.empty() ? i18n::tr("schoolapp.passed") : i18n::tr("school.mention." + mention),
                             gradeText(d.value("average", 10.0f)) + "/20", {}, {}, {}, true});
    }
    const bool uniApp = level == "universite";
    const bool dayUni = uniApp && !e && age == "young_adult" && sim::hasDiploma(*member, "bac");
    const sim::Establishment* evening = e || !uniApp ? nullptr : sim::eveningFor(schoolTuning_, age);
    appFlag2_ = dayUni || evening != nullptr;
    if (!appFlag_ && !appFlag2_) {   // en âge d'y aller, pas encore inscrit : il le sera à la rentrée
        appNote_ = i18n::tr("schoolapp.not_enrolled." + level, about(name));
        appChart_.clear();
    }
    if (dayUni) {
        appValue_ = i18n::tr("school.place_name.universite");
        appTitle_ = i18n::tr("schoolapp.uni_title");
        const float bac = member->value("exams", nlohmann::json::object()).value("bac", nlohmann::json::object()).value("average", 0.0f);
        const bool scholarship = bac >= schoolTuning_.scholarshipAt;
        if (scholarship) appSub_ = i18n::tr("schoolapp.scholarship");
        // Chaque filière demande la série de son bac (un ancien bac sans série les ouvre toutes).
        const std::string mySeries = sim::bacSeries(*member);
        for (const sim::Major& m : schoolTuning_.majors) {
            const bool open = m.bac.empty() || mySeries.empty() || mySeries == m.bac;
            std::string detail = i18n::tr("schoolapp.major.detail", {{"weeks", std::to_string(m.weeks)}, {"career", i18n::tr("career." + m.career + ".name")}});
            if (!m.bac.empty()) detail += " · " + i18n::tr("schoolapp.major.bac", {{"series", i18n::tr("school.series." + m.bac)}});
            appChart_.push_back({"major:" + m.id, iconChar("e62c"), i18n::tr("school.major_title." + m.id), detail,
                                 !open ? i18n::tr("schoolapp.major.closed") : scholarship ? i18n::tr("schoolapp.free")
                                                                            : i18n::tr("schoolapp.per_year", {{"amount", eco.format(m.fee)}}),
                                 open ? i18n::tr("schoolapp.enroll") : std::string(), {}, {}, false});
        }
    }
    // Cours du soir de l'université (formation continue, sans bac) : après le travail, la compétence de la filière monte à
    // chaque séance ; diplôme de formation à la fin (2e échelon du métier).
    if (evening) {
        if (!dayUni) {
            appValue_ = i18n::tr("school.place_name." + evening->id);
            appTitle_ = i18n::tr("schoolapp.evening_title");
            appSub_ = i18n::tr("schoolapp.evening_hours", {{"start", std::to_string(evening->start / 60) + " h " + (evening->start % 60 < 10 ? "0" : "") + std::to_string(evening->start % 60)},
                                                           {"end", std::to_string(evening->end / 60) + " h" + (evening->end % 60 ? " " + std::to_string(evening->end % 60) : std::string())}});
        }
        for (const sim::Major& m : schoolTuning_.majors) {
            const int weeks = (sim::studyDaysFor(m, *evening) + 4) / 5;
            appChart_.push_back({"evening:" + m.id, iconChar("e19a"), i18n::tr("schoolapp.evening_major", {{"major", i18n::tr("school.major." + m.id)}}),
                                 i18n::tr("schoolapp.evening_detail", {{"weeks", std::to_string(weeks)}, {"skill", i18n::tr("skill." + m.skill)},
                                                                       {"career", i18n::tr("career." + m.career + ".name")}}),
                                 i18n::tr("schoolapp.per_year", {{"amount", eco.format(std::llround(static_cast<double>(m.fee) * evening->feeFactor))}}),
                                 i18n::tr("schoolapp.enroll"), {}, {}, false});
        }
    }
    (void)name;
}

void LotScreen::schoolAction(const std::string& action, const std::string& a) {
    if (!time_ || !live_) return;
    const auto& eco = game_.economy();
    const long long day = time_->clock().day();
    if (action == "student") {
        appSel_ = a;
        refreshPhone();
        refresh();
        return;
    }
    nlohmann::json* member = memberByUid(save_, appSel_);
    if (!member) return;
    const std::string name = member->value("first_name", std::string());
    const i18n::Params who = about(name);
    const std::string actor = actorUid();
    const std::string actorAge = save_["sims"][live_->member(live_->selected())].value("age", std::string());
    const sim::Establishment* e = sim::establishmentOf(*member, schoolTuning_);
    // Payer maintenant : celui qui agit, sinon le payeur des factures. Une transaction par identifiant (jamais deux fois).
    const auto pay = [&](const std::string& id, const std::string& kind, const std::string& label, long long amount) {
        if (amount <= 0 || sim::hasTransaction(save_, id)) return true;
        std::string payer = sim::balance(save_, actor) >= amount ? actor : sim::billPayer(save_);
        if (sim::balance(save_, payer) < amount) {
            say(i18n::tr("schoolapp.no_money", {{"amount", eco.format(amount)}}));
            return false;
        }
        sim::applyTransaction(save_, {id, kind, label, e ? e->lot : std::string(), -amount, payer});
        return true;
    };
    const std::string uid = member->value("uid", std::string());
    const std::string monthPrefix = "ecole-" + uid + "-m" + std::to_string(time_->month()) + "-";
    if (action == "effort" && e) {
        (*member)["school"]["effort"] = a;
        say(i18n::tr("schoolapp.effort_set." + a, who));
    } else if (action == "absence" && e) {
        // Le prochain jour de classe : aujourd'hui s'il n'est pas encore parti, sinon demain ou après.
        const int now = time_->clock().hour() * 60 + time_->clock().minute();
        long long target = now < e->start - e->commute && !member->value("at_school", false) ? day : day + 1;
        for (int i = 0; i < 7 && !sim::attendsOn(*member, schoolTuning_, target) && sim::absenceOn(*member, target).empty(); ++i) ++target;
        const auto r = sim::planAbsence(*member, schoolTuning_, a, target);
        if (r == sim::AbsenceResult::Done) {
            say(i18n::tr("schoolapp.absence_done." + a, {{"name", name}, {"when", target == day ? i18n::tr("phone.today") : target == day + 1 ? i18n::tr("phone.tomorrow") : i18n::tr("weekday." + std::to_string((target - 1) % 7))}}));
        } else if (r == sim::AbsenceResult::AlreadyAbsent) {
            say(i18n::tr("schoolapp.absence_already", who));
        }
    } else if (action == "row" && a == "wish" && e && !schoolTuning_.series.empty()) {
        // Vœu d'orientation : on passe à la série suivante (pris en compte au passage au second cycle).
        auto& s = (*member)["school"];
        const std::string current = s.value("series_wish", std::string());
        auto it = std::ranges::find(schoolTuning_.series, current, &sim::SchoolSeries::id);
        it = it == schoolTuning_.series.end() || it + 1 == schoolTuning_.series.end() ? schoolTuning_.series.begin() : it + 1;
        s["series_wish"] = it->id;
        say(i18n::tr("schoolapp.wish_set", {{"name", name}, {"series", i18n::tr("school.series." + it->id)}}));
    } else if (action == "row" && a == "pay" && e) {
        const long long year = schoolTuning_.schoolYear(day);
        long long due = 0;
        const auto fees = sim::yearlyFees(*member, schoolTuning_, year);
        for (const sim::Fee& f : fees) {
            if (!sim::hasTransaction(save_, f.id)) due += f.amount;
        }
        std::string payer = sim::balance(save_, actor) >= due ? actor : sim::billPayer(save_);
        if (sim::balance(save_, payer) < due) {
            say(i18n::tr("schoolapp.no_money", {{"amount", eco.format(due)}}));
        } else {
            for (const sim::Fee& f : fees) {
                if (!sim::hasTransaction(save_, f.id)) sim::applyTransaction(save_, {f.id, f.kind, f.label, e->lot, -f.amount, payer});
            }
            sim::markPaid(*member, year);
            live_->addMoodlet("praised", name);
            say(i18n::tr("schoolapp.paid", {{"name", name}, {"amount", eco.format(due)}}));
        }
    } else if (action == "option" && e) {
        auto& s = (*member)["school"];
        if (a.rfind("formula:", 0) == 0) {
            const sim::SchoolFormula* f = schoolTuning_.formula(a.substr(8));
            const sim::SchoolFormula* before = schoolTuning_.formula(s.value("formula", std::string()));
            if (!f || f == before) return;
            // En cours d'année, la formule plus chère se paie (la différence) ; rien n'est remboursé.
            const long long year = schoolTuning_.schoolYear(day);
            const long long diff = f->fee - (before ? before->fee : 0);
            if (diff > 0 && s.value("paid_year", -1000LL) == year &&
                !pay("ecole-" + uid + "-a" + std::to_string(year) + "-formule-" + f->id, "scolarite", "Formule " + f->id + " (" + name + ")", diff)) {
                return;
            }
            s["formula"] = f->id;
            say(i18n::tr("schoolapp.formula_set", {{"name", name}, {"formula", i18n::tr("schoolapp.formula." + f->id)}}));
        } else if (a == "canteen" || a == "bus") {
            const bool on = !s.value(a, false);
            // Mis en route en cours de mois : le mois en cours se paie tout de suite (puis le 1er de chaque mois).
            if (on && !pay(monthPrefix + (a == "canteen" ? "cantine" : "car"), a == "canteen" ? "cantine" : "car_scolaire",
                           std::string(a == "canteen" ? "Cantine" : "Car scolaire") + " (" + name + ")", a == "canteen" ? schoolTuning_.canteen : schoolTuning_.bus)) {
                return;
            }
            s[a] = on;
            say(i18n::tr("schoolapp." + a + (on ? ".on" : ".off"), who));
        } else if (a.rfind("activity:", 0) == 0) {
            const std::string id = a.substr(9);
            if (s.value("activity", std::string()) == id) {
                s.erase("activity");
                say(i18n::tr("schoolapp.activity_stop", who));
            } else if (const sim::Activity* act = schoolTuning_.activity(id)) {
                if (!pay(monthPrefix + "activite", "activite", "Activité " + id + " (" + name + ")", act->monthly)) return;
                s["activity"] = id;
                say(i18n::tr("schoolapp.activity_set", {{"name", name}, {"activity", i18n::tr("schoolapp.activity." + id)}}));
            }
        }
    } else if (action == "enroll" && (a.rfind("major:", 0) == 0 || a.rfind("evening:", 0) == 0)) {
        const bool evening = a.rfind("evening:", 0) == 0;
        const std::string major = a.substr(evening ? 8 : 6);
        int workEnd = -1;   // le soir, le travail doit être fini avant le départ pour les cours
        if (const sim::Career* job = careers_.find(member->value("job", std::string()))) workEnd = job->endHour * 60 + job->endMinute;
        const auto r = sim::startStudies(*member, schoolTuning_, major, day, evening, workEnd);
        if (r == sim::StudyResult::WorkClash) {
            say(i18n::tr("schoolapp.evening_clash", who));
            return;
        }
        if (r == sim::StudyResult::Done) {
            if (!evening && (member->value("at_work", false) || member->contains("job"))) say(i18n::tr("schoolapp.enrolled_job", who));
            // Frais de l'année tout de suite (inscription, fournitures) ; sinon le lendemain matin, comme une rentrée.
            const long long year = schoolTuning_.schoolYear(day);
            const auto fees = sim::yearlyFees(*member, schoolTuning_, year);
            long long due = 0;
            for (const sim::Fee& f : fees) due += f.amount;
            std::string payer = sim::balance(save_, actor) >= due ? actor : sim::billPayer(save_);
            if (sim::balance(save_, payer) >= due) {
                for (const sim::Fee& f : fees) sim::applyTransaction(save_, {f.id, f.kind, f.label, "universite", -f.amount, payer});
                sim::markPaid(*member, year);
            }
            live_->addMoodlet("exam_passed", name);
            say(i18n::tr(evening ? "schoolapp.enrolled_evening" : "schoolapp.enrolled", {{"name", name}, {"major", i18n::tr("school.major." + major)}}));
        } else if (r == sim::StudyResult::NoBac) {
            say(i18n::tr("schoolapp.no_bac", who));
        } else if (r == sim::StudyResult::WrongSeries) {
            if (const sim::Major* m = schoolTuning_.major(major)) say(i18n::tr("schoolapp.wrong_series", {{"series", i18n::tr("school.series." + m->bac)}}));
        }
    } else if (action == "quit_studies" && e && e->university) {
        sim::leaveSchool(*member);
        say(i18n::tr("schoolapp.quit_studies", who));
    } else {
        return;
    }
    fundsLabel_ = eco.format(funds());
    storeLive();
    game_.saves().write(save_);
    refreshPhone();
    refresh();
}

} // namespace afl::game
