// Applis du téléphone (écran du terrain) : Emploi, et les vues propres des autres applis.
// Chaque appli parle aux systèmes du jeu (registre d'argent, horloge, humeurs, relations, messages) ; la logique
// pure est dans sim/ (testée), ici on relie l'interface à cette logique.
#include "sim/Recruiting.hpp"
#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "live/LiveMode.hpp"
#include "sim/Ledger.hpp"
#include "sim/LifeApps.hpp"
#include "sim/Ventures.hpp"
#include "world/NeighborhoodView.hpp"
#include "build/BuildCatalog.hpp"
#include "i18n/WorldText.hpp"

#include <algorithm>
#include <cmath>

#include <RmlUi/Core.h>

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {
namespace {
std::string two(int v) {
    return (v < 10 ? "0" : "") + std::to_string(v);
}
std::string argString(const Rml::VariantList& args, size_t i = 0) {
    return args.size() > i ? args[i].Get<std::string>() : std::string();
}
// Icône d'une catégorie de dépenses (Phosphor).
std::string categoryIcon(const std::string& cat) {
    static const std::map<std::string, std::string> kIcons = {
        {"income", "e092"}, {"housing", "e2c4"}, {"bills", "e3ec"}, {"transport", "e112"}, {"food", "e262"},
        {"leisure", "e6a2"}, {"transfers", "e094"}, {"other", "e478"}};
    const auto it = kIcons.find(cat);
    return iconChar(it != kIcons.end() ? it->second : "e478");
}
std::string percent(double ratio) {
    return std::to_string(static_cast<int>(std::clamp(ratio, 0.0, 1.0) * 100.0)) + "%";
}
std::string daysText(const sim::Career& c) {
    const int n = c.workdaysPerWeek();
    std::string days;
    for (int d = 0; d < 7; ++d) {
        if (c.workdays & (1u << d)) days += (days.empty() ? "" : ", ") + i18n::tr("weekday." + std::to_string(d));
    }
    return i18n::tr("jobsapp.days", {{"n", std::to_string(n)}, {"days", days}});
}
} // namespace

// ================================================================== liaisons
void LotScreen::bindPhoneApps(Rml::DataModelConstructor& model) {
    model.Bind("phone_custom", &phoneCustom_);
    // ---------------------------------------------------------- Banque
    if (auto r = model.RegisterStruct<BankRow>()) {
        r.RegisterMember("id", &BankRow::id);
        r.RegisterMember("icon", &BankRow::icon);
        r.RegisterMember("title", &BankRow::title);
        r.RegisterMember("detail", &BankRow::detail);
        r.RegisterMember("amount", &BankRow::amount);
        r.RegisterMember("action", &BankRow::action);
        r.RegisterMember("width", &BankRow::width);
        r.RegisterMember("photo", &BankRow::photo);
        r.RegisterMember("flag", &BankRow::flag);
    }
    model.RegisterArray<std::vector<BankRow>>();
    if (auto c = model.RegisterStruct<BankChip>()) {
        c.RegisterMember("id", &BankChip::id);
        c.RegisterMember("label", &BankChip::label);
        c.RegisterMember("active", &BankChip::active);
        c.RegisterMember("icon", &BankChip::icon);
    }
    model.RegisterArray<std::vector<BankChip>>();
    model.Bind("bank_tab", &bankTab_);
    model.Bind("bank_hidden", &bankHidden_);
    model.Bind("bank_filter", &bankFilter_);
    model.Bind("bk_name", &bkName_);
    model.Bind("bk_number", &bkNumber_);
    model.Bind("bk_holder", &bkHolder_);
    model.Bind("bk_kind", &bkKind_);
    model.Bind("bk_balance", &bkBalance_);
    model.Bind("bk_today", &bkToday_);
    model.Bind("bk_worth", &bkWorth_);
    model.Bind("bk_savings", &bkSavings_);
    model.Bind("bk_rate", &bkRate_);
    model.Bind("bk_trust", &bkTrust_);
    model.Bind("bk_trust_width", &bkTrustWidth_);
    model.Bind("bk_limit", &bkLimit_);
    model.Bind("bk_loan_preview", &bkLoanPreview_);
    model.Bind("bk_amount", &bkAmount_);
    model.Bind("bk_payer", &bkPayer_);
    model.Bind("bk_month_in", &bkMonthIn_);
    model.Bind("bk_month_out", &bkMonthOut_);
    model.Bind("bk_has_account", &bkHasAccount_);
    model.Bind("bk_can_loan", &bkCanLoan_);
    model.Bind("bank_holders", &bankHolders_);
    model.Bind("bank_amounts", &bankAmounts_);
    model.Bind("bank_filters", &bankFilters_);
    model.Bind("loan_amount_chips", &loanAmountChips_);
    model.Bind("loan_month_chips", &loanMonthChips_);
    model.Bind("bank_bills", &bankBills_);
    model.Bind("bank_budget", &bankBudget_);
    model.Bind("bank_people", &bankPeople_);
    model.Bind("bank_goals", &bankGoals_);
    model.Bind("bank_presets", &bankPresets_);
    model.Bind("bank_history", &bankHistory_);
    model.Bind("bank_docs", &bankDocs_);
    model.Bind("bank_loans", &bankLoans_);
    model.Bind("bank_chart", &bankChart_);
    // Une seule entrée pour toutes les actions de l'appli : bank(action, argument).
    model.BindEventCallback("bank", AFL_EVENT { bankAction(argString(args, 0), argString(args, 1)); });
    // ---------------------------------------------------------- Jeux (suite)
    model.Bind("ludo_cells", &ludoCells_);
    model.Bind("ludo_players", &ludoPlayers_);
    model.Bind("ludo_dice", &ludoDice_);
    model.Bind("ludo_status", &ludoStatus_);
    model.Bind("ludo_can_roll", &ludoCanRoll_);
    model.Bind("ludo_over", &ludoOver_);
    model.Bind("pool_balls", &poolBalls_);
    model.Bind("pool_dots", &poolDots_);
    model.Bind("pool_powers", &poolPowers_);
    model.Bind("pool_status", &poolStatus_);
    model.Bind("pool_groups", &poolGroups_);
    model.Bind("pool_my_turn", &poolMyTurn_);
    model.Bind("pool_over", &poolOver_);
    model.Bind("run_things", &runThings_);
    model.Bind("run_taxi_left", &runTaxiLeft_);
    model.Bind("run_score", &runScore_);
    model.Bind("run_best", &runBest_);
    model.Bind("run_over", &runOver_);
    model.Bind("run_running", &runRunning_);
    model.Bind("word_cells", &wordCells_);
    model.Bind("word_list", &wordList_);
    model.Bind("words_theme", &wordsTheme_);
    model.Bind("words_status", &wordsStatus_);
    model.Bind("words_done", &wordsDone_);
    model.Bind("challenge_rows", &challengeRows_);
    model.Bind("gs_tiles", &gsTiles_);
    model.Bind("gs_cats", &gsCats_);
    model.Bind("gs_feature", &gsFeature_);
    model.Bind("gs_feature_name", &gsFeatureName_);
    model.Bind("gs_feature_text", &gsFeatureText_);
    model.Bind("gs_feature_icon", &gsFeatureIcon_);
    model.Bind("gs_feature_art", &gsFeatureArt_);
    model.Bind("leader_rows", &leaderRows_);
    model.Bind("leader_chips", &leaderChips_);
    model.BindEventCallback("game", AFL_EVENT { gameAction(argString(args, 0), argString(args, 1)); });
    // ---------------------------------------------------------- Palabre
    if (auto p = model.RegisterStruct<PostRow>()) {
        p.RegisterMember("id", &PostRow::id);
        p.RegisterMember("name", &PostRow::name);
        p.RegisterMember("initial", &PostRow::initial);
        p.RegisterMember("photo", &PostRow::photo);
        p.RegisterMember("meta", &PostRow::meta);
        p.RegisterMember("text", &PostRow::text);
        p.RegisterMember("image", &PostRow::image);
        p.RegisterMember("likes", &PostRow::likes);
        p.RegisterMember("comments", &PostRow::comments);
        p.RegisterMember("c1", &PostRow::c1);
        p.RegisterMember("c2", &PostRow::c2);
        p.RegisterMember("topic_icon", &PostRow::topicIcon);
        p.RegisterMember("liked", &PostRow::liked);
        p.RegisterMember("mine", &PostRow::mine);
    }
    model.RegisterArray<std::vector<PostRow>>();
    model.Bind("pal_tab", &palTab_);
    model.Bind("pal_sub", &palSub_);
    model.Bind("pal_group", &palGroup_);
    model.Bind("pal_topic", &palTopic_);
    model.Bind("pal_photo", &palPhoto_);
    model.Bind("pal_audience", &palAudience_);
    model.Bind("pal_compose", &palCompose_);
    model.Bind("pal_posts", &palPosts_);
    model.Bind("pal_groups", &palGroups_);
    model.Bind("pal_events", &palEvents_);
    model.Bind("pal_market", &palMarket_);
    model.Bind("pal_suggest", &palSuggest_);
    model.Bind("pal_badges", &palBadges_);
    model.Bind("pal_topics", &palTopics_);
    model.Bind("pal_photos", &palPhotos_);
    model.Bind("pal_me_name", &palMeName_);
    model.Bind("pal_me_photo", &palMePhoto_);
    model.Bind("pal_me_initial", &palMeInitial_);
    model.Bind("pal_me_stats", &palMeStats_);
    model.Bind("pal_friends", &palFriends_);
    model.Bind("pal_friends_width", &palFriendsWidth_);
    model.Bind("pal_group_title", &palGroupTitle_);
    model.Bind("pal_notice", &palNotice_);
    model.BindEventCallback("pal", AFL_EVENT { palabreAction(argString(args, 0), argString(args, 1)); });
    // ---------------------------------------------------------- Emploi
    if (auto o = model.RegisterStruct<JobOffer>()) {
        o.RegisterMember("id", &JobOffer::id);
        o.RegisterMember("icon", &JobOffer::icon);
        o.RegisterMember("name", &JobOffer::name);
        o.RegisterMember("first", &JobOffer::first);
        o.RegisterMember("pay", &JobOffer::pay);
        o.RegisterMember("desc", &JobOffer::desc);
        o.RegisterMember("hours", &JobOffer::hours);
        o.RegisterMember("days", &JobOffer::days);
        o.RegisterMember("current", &JobOffer::current);
        o.RegisterMember("req", &JobOffer::req);
        o.RegisterMember("hint", &JobOffer::hint);
        o.RegisterMember("state", &JobOffer::state);
    }
    model.RegisterArray<std::vector<JobOffer>>();
    if (auto a = model.RegisterStruct<JobApp>()) {
        a.RegisterMember("id", &JobApp::id);
        a.RegisterMember("icon", &JobApp::icon);
        a.RegisterMember("name", &JobApp::name);
        a.RegisterMember("status", &JobApp::status);
        a.RegisterMember("detail", &JobApp::detail);
        a.RegisterMember("state", &JobApp::state);
    }
    model.RegisterArray<std::vector<JobApp>>();
    model.Bind("job_apps", &jobApps_);
    if (auto l = model.RegisterStruct<LadderRow>()) {
        l.RegisterMember("title", &LadderRow::title);
        l.RegisterMember("pay", &LadderRow::pay);
        l.RegisterMember("state", &LadderRow::state);
    }
    model.RegisterArray<std::vector<LadderRow>>();
    model.Bind("job_tab", &jobTab_);
    model.Bind("job_offers", &jobOffers_);
    model.Bind("job_ladder", &jobLadder_);
    model.Bind("job_intro", &jobIntro_);
    model.Bind("jm_has", &jmHas_);
    model.Bind("jm_icon", &jmIcon_);
    model.Bind("jm_name", &jmName_);
    model.Bind("jm_title", &jmTitle_);
    model.Bind("jm_level", &jmLevel_);
    model.Bind("jm_pay", &jmPay_);
    model.Bind("jm_perf", &jmPerf_);
    model.Bind("jm_perf_width", &jmPerfWidth_);
    model.Bind("jm_warnings", &jmWarnings_);
    model.Bind("jm_schedule", &jmSchedule_);
    model.Bind("jm_today", &jmToday_);
    model.Bind("jm_effort", &jmEffort_);
    model.Bind("jm_leave", &jmLeave_);
    model.Bind("jm_onsite", &jmOnSite_);
    model.Bind("jm_follow", &jmFollow_);
    model.BindEventCallback("job_tab_set", AFL_EVENT {
        const std::string tab = argString(args);
        jobTab_ = tab == "mine" || tab == "apps" ? tab : "offers";
        refreshJobsApp();
    });
    model.BindEventCallback("job_apply", AFL_EVENT { applyForJob(argString(args)); });
    model.BindEventCallback("job_effort", AFL_EVENT {
        if (!live_) return;
        auto& member = save_["sims"][live_->member(live_->selected())];
        const std::string effort = argString(args);
        if (!member.contains("job") || !careers_.work.effort(effort)) return;
        member["career"]["effort"] = effort;   // vaut pour la prochaine journée (et celle en cours, en fin de journée)
        say(i18n::tr("jobsapp.effort_set." + effort, {{"name", live_->name(live_->selected())}}));
        refreshJobsApp();
    });
    model.BindEventCallback("job_off", AFL_EVENT {
        // Congé ou arrêt maladie pour demain (ou aujourd'hui, si la journée n'a pas commencé).
        if (!live_ || !time_) return;
        auto& member = save_["sims"][live_->member(live_->selected())];
        const sim::Career* career = careers_.find(member.value("job", std::string()));
        if (!career) return;
        const std::string kind = argString(args) == "sick" ? "sick" : "leave";
        const long long today = time_->clock().day();
        const int now = time_->clock().hour() * 60;
        const bool beforeWork = now < career->startHour * 60 + career->startMinute - career->commute && !member.value("at_work", false);
        long long day = beforeWork ? today : today + 1;
        // Le prochain jour travaillé à partir de là.
        for (int i = 0; i < 7 && !(career->workdays & (1u << static_cast<unsigned>((day - 1) % 7))); ++i) ++day;
        const long long month = (day - 1) / time_->daysPerMonth() + 1;
        const auto r = sim::takeDayOff(member, *career, careers_.work, kind, day, month);
        const std::string name = live_->name(live_->selected());
        const std::string when = day == today ? i18n::tr("phone.today") : day == today + 1 ? i18n::tr("phone.tomorrow")
                                                                                            : i18n::tr("weekday." + std::to_string((day - 1) % 7));
        switch (r) {
            case sim::DayOffResult::Done:
                say(i18n::tr("jobsapp.off_done." + kind, {{"name", name}, {"when", when}}));
                break;
            case sim::DayOffResult::AlreadyOff: say(i18n::tr("jobsapp.off_already", {{"name", name}, {"when", when}})); break;
            case sim::DayOffResult::NoLeaveLeft: say(i18n::tr("jobsapp.off_none", {{"name", name}})); break;
            default: break;
        }
        refreshJobsApp();
    });
}

// ================================================================== Emploi
sim::NeedRates LotScreen::workNeeds(const nlohmann::json& member) const {
    sim::NeedRates rates;
    const sim::Career* career = careers_.find(member.value("job", std::string()));
    if (!career) return rates;
    rates = sim::NeedRates(career->needs.begin(), career->needs.end());
    const auto c = member.value("career", nlohmann::json::object());
    if (const sim::WorkEffort* e = careers_.work.effort(c.value("effort", std::string("normal")))) {
        for (const auto& [need, rate] : e->needs) rates[need] += rate;   // à fond : plus fatigant ; tranquille : moins
    }
    return rates;
}

void LotScreen::storeWorkMood(const std::string& uid) {
    // Humeur au départ (émotion dominante, besoin le plus bas) : elle compte dans la performance du jour.
    if (!live_) return;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) != uid) continue;
        float lowest = 100.0f;
        for (const auto& n : live_->needs(i)) lowest = std::min(lowest, n.value);
        auto& member = save_["sims"][live_->member(i)];
        if (member.contains("job")) member["career"]["mood"] = sim::workMood(live_->mood(i).emotion, lowest);
    }
}

void LotScreen::applyForJob(const std::string& id) {
    if (!live_ || !time_) return;
    if (live_->away(static_cast<int>(live_->selected()))) {  // on ne change pas d'emploi en pleine journée de travail
        say(i18n::tr("live.toast.at_work", {{"name", live_->name(live_->selected())}}));
        return;
    }
    auto& member = save_["sims"][live_->member(live_->selected())];
    const std::string name = live_->name(live_->selected());
    if (id == "quit") {
        if (!member.contains("job")) return;
        sim::quitJob(member);
        say(i18n::tr("phone.job_quit", {{"name", name}}));
    } else if (const sim::Career* career = careers_.find(id)) {
        // Candidature (sim/Recruiting) : le recruteur répond plus tard, aux heures de bureau, et n'embauche que si l'on
        // a les compétences exigées (ou un diplôme / certificat du domaine).
        switch (sim::sendApplication(member, *career, careers_.hiring, time_->clock().totalMinutes())) {
            case sim::ApplyResult::NotAdmitted: say(i18n::tr("jobsapp.not_admitted", {{"name", name}})); return;
            case sim::ApplyResult::AlreadyPending: say(i18n::tr("jobsapp.already_pending", {{"name", name}})); return;
            case sim::ApplyResult::AlreadyEmployed: return;
            case sim::ApplyResult::Sent:
                say(i18n::tr("jobsapp.sent", {{"name", name}, {"job", i18n::tr("career." + career->id + ".name")}}));
                jobTab_ = "apps";
                break;
        }
    }
    refreshJobs();
    refreshJobsApp();
    refreshLive();
}

// « Bureautique 1/3, Technique 0/4 » : compétences exigées et niveau du personnage.
std::string LotScreen::skillGaps(const nlohmann::json& gaps) const {
    std::string out;
    for (const auto& g : gaps) {
        if (!out.empty()) out += ", ";
        out += i18n::tr("skill." + g.value("skill", std::string())) + " " + std::to_string(g.value("have", 0)) + "/" +
               std::to_string(g.value("need", 0));
    }
    return out;
}

// Où apprendre ce qu'exige un métier : le cours de l'appli Cours, la filière de l'université (cours du soir pour un adulte).
std::string LotScreen::learnHint(const std::string& career) const {
    std::string course, major;
    for (const sim::Course& c : courseTuning_.courses) {
        if (c.career == career) course = i18n::tr("course." + c.id + ".name");
    }
    for (const sim::Major& m : schoolTuning_.majors) {
        if (m.career == career) major = i18n::tr("school.major." + m.id);
    }
    if (!course.empty() && !major.empty()) return i18n::tr("jobsapp.learn.both", {{"course", course}, {"major", major}});
    if (!course.empty()) return i18n::tr("jobsapp.learn.course", {{"course", course}});
    if (!major.empty()) return i18n::tr("jobsapp.learn.major", {{"major", major}});
    return {};
}

void LotScreen::tickRecruiting() {
    if (!time_ || !live_) return;
    const long long now = time_->clock().totalMinutes();
    // Pas de réponse pendant qu'il est au travail : elle l'attend à son retour (on ne change pas d'emploi en pleine journée).
    for (auto& member : save_["sims"]) {
        if (!member.value("at_work", false) || !member.contains("applications")) continue;
        for (auto& a : member["applications"]) {
            if (a.value("status", std::string()) == "pending" && a.value("answer", 0LL) <= now) a["answer"] = now + 30;
        }
    }
    const auto answers = sim::dueAnswers(save_, careers_, schoolTuning_, courseTuning_, now);
    if (answers.empty()) return;
    const long long today = time_->clock().day();
    for (const sim::Answer& answer : answers) {
        nlohmann::json* member = nullptr;
        for (auto& m : save_["sims"]) {
            if (m.value("uid", std::string()) == answer.uid) member = &m;
        }
        const sim::Career* career = careers_.find(answer.career);
        if (!member || !career) continue;
        const std::string job = i18n::tr("career." + career->id + ".name");
        if (!answer.accepted) {
            nlohmann::json gaps = nlohmann::json::array();
            for (const sim::SkillGap& g : answer.gaps) gaps.push_back({{"skill", g.skill}, {"need", g.need}, {"have", g.have}});
            const std::string hint = learnHint(career->id);
            say(i18n::tr("jobsapp.rejected", {{"name", answer.name}, {"job", job}, {"missing", skillGaps(gaps)}}) + (hint.empty() ? "" : " " + hint));
            continue;
        }
        // Embauché : il commence demain, à l'échelon que lui valent ses diplômes ou son certificat.
        sim::hire(*member, *career, careers_.work, today);
        if (answer.startLevel > 0) (*member)["career"]["level"] = std::min(answer.startLevel, career->topLevel());
        messageEvents_[answer.uid].push_back("new_job");   // les proches félicitent
        for (size_t i = 0; i < live_->count(); ++i) {
            if (live_->uid(i) == answer.uid) live_->addMoodlet("new_job", live_->name(i));
        }
        palabreEvent(answer.uid, "new_job", {{"job", job}}, 1.0f);
        say(i18n::tr("jobsapp.hired", {{"name", answer.name},
                                       {"title", i18n::trGender("career." + career->id + ".level" + std::to_string(sim::careerLevel(*member)), member->value("sex", std::string()))},
                                       {"job", job}}));
    }
    storeLive();
    game_.saves().write(save_);
    refreshJobs();
    refreshJobsApp();
    refreshLive();
}

void LotScreen::refreshJobsApp() {
    jobOffers_.clear();
    jobApps_.clear();
    jobLadder_.clear();
    jmHas_ = false;
    jmOnSite_ = false;
    jmFollow_ = false;
    jobIntro_.clear();
    if (live_ && time_) {
        const auto& member = save_["sims"][live_->member(live_->selected())];
        const std::string name = live_->name(live_->selected());
        const std::string age = member.value("age", std::string("young_adult"));
        const std::string current = member.value("job", std::string());
        const auto& eco = game_.economy();
        // Offres : les métiers ouverts à son âge, avec les compétences exigées et les siennes.
        for (const sim::Career& c : careers_.list) {
            if (!c.admits(age) || c.id == current) continue;   // son emploi est dans « Mon emploi », pas dans les offres
            const sim::Assessment fit = sim::assess(member, c, schoolTuning_, courseTuning_);
            std::string req, state;
            if (c.required.empty()) {
                req = i18n::tr("jobsapp.req.open");
                state = "open";
            } else {
                nlohmann::json gaps = nlohmann::json::array();
                for (const auto& [skill, need] : c.required) {
                    gaps.push_back({{"skill", skill}, {"need", need}, {"have", member.value("skills", nlohmann::json::object()).value(skill, 0)}});
                }
                req = i18n::tr("jobsapp.req", {{"skills", skillGaps(gaps)}});
                state = fit.qualified ? "ok" : "missing";
            }
            if (fit.via == "degree" || fit.via == "training" || fit.via == "certificate") req += " · " + i18n::tr("jobsapp.via." + fit.via);
            if (sim::pendingFor(member, c.id)) state = "pending";
            jobOffers_.push_back({c.id, iconChar(c.icon), i18n::tr("career." + c.id + ".name"),
                                  i18n::tr("jobsapp.starts_as", {{"title", i18n::trGender("career." + c.id + ".level" + std::to_string(fit.startLevel), member.value("sex", std::string()))}}),
                                  eco.format(c.payAt(fit.startLevel)), i18n::tr("career." + c.id + ".desc"),
                                  two(c.startHour) + ":" + two(c.startMinute) + " – " + two(c.endHour) + ":" + two(c.endMinute), daysText(c),
                                  c.id == current, req, state == "missing" ? learnHint(c.id) : std::string(), state});
        }
        // Candidatures : la plus récente d'abord.
        const auto apps = member.value("applications", nlohmann::json::array());
        for (auto it = apps.rbegin(); it != apps.rend(); ++it) {
            const sim::Career* c = careers_.find(it->value("career", std::string()));
            if (!c) continue;
            const std::string status = it->value("status", std::string("pending"));
            const long long sent = it->value("sent", 0LL);
            std::string detail;
            if (status == "pending") detail = i18n::tr("jobsapp.app.pending_detail", {{"day", std::to_string(sent / (24 * 60) + 1)}});
            else if (status == "rejected") detail = i18n::tr("jobsapp.app.missing", {{"skills", skillGaps(it->value("gaps", nlohmann::json::array()))}}) + " " + learnHint(c->id);
            else if (status == "accepted") detail = i18n::tr("jobsapp.app.accepted_detail", {{"title", i18n::trGender("career." + c->id + ".level" + std::to_string(it->value("level", 0)), member.value("sex", std::string()))}});
            else detail = i18n::tr("jobsapp.app.withdrawn_detail");
            jobApps_.push_back({c->id, iconChar(c->icon), i18n::tr("career." + c->id + ".name"), i18n::tr("jobsapp.app." + status), detail, status});
        }
        if (jobOffers_.empty()) jobIntro_ = i18n::tr("phone.jobs_too_young", {{"name", name}});
        else jobIntro_ = current.empty() ? i18n::tr("jobsapp.intro", {{"name", name}}) : i18n::tr("jobsapp.intro_change", {{"name", name}});
        // Mon emploi.
        if (const sim::Career* c = careers_.find(current)) {
            jmHas_ = true;
            const auto car = member.value("career", nlohmann::json::object());
            const int level = sim::careerLevel(member);
            const float perf = car.value("performance", careers_.work.startPerformance);
            jmIcon_ = iconChar(c->icon);
            jmName_ = i18n::tr("career." + c->id + ".name");
            jmTitle_ = i18n::trGender("career." + c->id + ".level" + std::to_string(level), member.value("sex", std::string()));
            jmLevel_ = i18n::tr("jobsapp.level", {{"n", std::to_string(level + 1)}, {"total", std::to_string(c->topLevel() + 1)}});
            jmPay_ = eco.format(c->payAt(level));
            jmPerf_ = level >= c->topLevel() ? i18n::tr("jobsapp.top", {{"value", std::to_string(static_cast<int>(perf))}})
                                             : std::to_string(static_cast<int>(perf)) + " / " +
                                                   std::to_string(static_cast<int>(careers_.work.promoteAt));
            jmPerfWidth_ = std::to_string(static_cast<int>(std::clamp(perf / careers_.work.promoteAt, 0.0f, 1.0f) * 100.0f)) + "%";
            const int warnings = car.value("warnings", 0);
            jmWarnings_ = warnings > 0 ? i18n::tr("jobsapp.warnings", {{"n", std::to_string(warnings)}, {"max", std::to_string(careers_.work.warnings)}})
                                       : std::string();
            jmSchedule_ = two(c->startHour) + ":" + two(c->startMinute) + " – " + two(c->endHour) + ":" + two(c->endMinute) + " · " + daysText(*c);
            const long long today = time_->clock().day();
            const long long start = car.value("start_day", 0LL);
            const std::string off = sim::dayOff(member, today);
            const bool workday = (c->workdays & (1u << static_cast<unsigned>((today - 1) % 7))) != 0;
            jmToday_ = today < start                     ? i18n::tr("jobsapp.today.starts", {{"when", start == today + 1 ? i18n::tr("phone.tomorrow") : std::to_string(start)}})
                       : member.value("at_work", false)  ? i18n::tr("jobsapp.today.working")
                       : off == "leave"                  ? i18n::tr("jobsapp.today.leave")
                       : off == "sick"                   ? i18n::tr("jobsapp.today.sick")
                       : workday                         ? i18n::tr("jobsapp.today.workday")
                                                         : i18n::tr("jobsapp.today.rest");
            jmEffort_ = car.value("effort", std::string("normal"));
            jmOnSite_ = c->onSite.has_value();
            jmFollow_ = car.value("follow", false);
            jmLeave_ = i18n::tr("jobsapp.leave_left", {{"n", std::to_string(sim::leaveLeft(member, careers_.work, time_->month()))},
                                                       {"max", std::to_string(careers_.work.leaveDays)}});
            for (int l = 0; l <= c->topLevel(); ++l) {
                jobLadder_.push_back({i18n::trGender("career." + c->id + ".level" + std::to_string(l), member.value("sex", std::string())), eco.format(c->payAt(l)),
                                      l < level ? "done" : l == level ? "current" : "next"});
            }
        } else {
            jobIntro_ = i18n::tr("jobsapp.no_job", {{"name", name}});
        }
    }
    if (model_) {
        for (const char* v : {"job_tab", "job_offers", "job_apps", "job_ladder", "job_intro", "jm_has", "jm_icon", "jm_name", "jm_title", "jm_level", "jm_pay",
                              "jm_perf", "jm_perf_width", "jm_warnings", "jm_schedule", "jm_today", "jm_effort", "jm_leave", "jm_onsite", "jm_follow"}) {
            model_.DirtyVariable(v);
        }
    }
}

// ================================================================== Banque
long long LotScreen::householdWorth() const {
    // Patrimoine du foyer : comptes, épargne, objectifs, logement possédé, terrains de placement, moins les crédits.
    long long worth = sim::householdTotal(save_);
    for (const auto& h : sim::accountHolders(save_)) worth += sim::savings(save_, h.uid) + sim::goalsTotal(save_, h.uid) - sim::debt(save_, h.uid);
    if (city_ && time_) {
        const auto& lots = city_->neighborhood().lots;
        const auto home = save_.value("home", nlohmann::json::object());
        if (home.value("tenure", std::string()) == "owner") {
            if (const auto it = std::ranges::find(lots, home.value("lot", std::string()), &world::Lot::id); it != lots.end()) worth += it->price;
        }
        for (const auto& p : save_.value("properties", nlohmann::json::array())) {
            if (const auto it = std::ranges::find(lots, p.value("lot", std::string()), &world::Lot::id); it != lots.end()) {
                worth += game_.economy().landValue(it->price, time_->month());
            }
        }
    }
    return worth;
}

void LotScreen::checkBudgets() {
    // Une fois par heure de jeu : dépassements de budget du mois (alerte + humeur), pour chaque compte.
    if (!time_ || !live_) return;
    const long long hour = time_->clock().totalMinutes() / 60;
    if (hour == lastBudgetCheck_) return;
    lastBudgetCheck_ = hour;
    for (const auto& h : sim::accountHolders(save_)) {
        for (const std::string& cat : sim::newBudgetAlerts(save_, h.uid, bankTuning_, time_->month(), time_->daysPerMonth())) {
            say(i18n::tr("bankapp.budget_alert", {{"name", h.name}, {"category", i18n::tr("bankapp.cat." + cat)}}));
            live_->addMoodlet("over_budget", h.name);
        }
    }
}

nlohmann::json* LotScreen::residentRecord(const std::string& uid) {
    // Fiche d'un habitant (vie de la ville) ou d'un membre du personnel des lieux : là où est son argent.
    if (nlohmann::json* p = sim::worldPerson(save_, uid)) return p;
    if (save_.contains("townies") && save_["townies"].is_array()) {
        for (auto& t : save_["townies"]) {
            if (t.value("uid", std::string()) == uid && t.value("alive", true)) return &t;
        }
    }
    return nullptr;
}

void LotScreen::bankAction(const std::string& action, const std::string& arg) {
    if (!time_) return;
    const sim::Economy& eco = game_.economy();
    const std::string me = bankViewed();
    std::string myName;
    for (const auto& h : sim::accountHolders(save_)) {
        if (h.uid == me) myName = h.name;
    }
    const long long day = time_->clock().day();
    const long long amount = eco.transferAmounts.empty() ? 0 : eco.transferAmounts[bankAmount_ % eco.transferAmounts.size()];
    const i18n::Params who{{"name", myName}, {"amount", eco.format(amount)}};
    bool saved = true;
    if (action == "tab") {
        bankTab_ = arg;
        saved = false;
    } else if (action == "hide") {
        bankHidden_ = !bankHidden_;
        saved = false;
    } else if (action == "holder") {
        bankView_ = arg;
        saved = false;
    } else if (action == "amount") {
        bankAmount_ = static_cast<size_t>(std::stoul(arg));
        saved = false;
    } else if (action == "filter") {
        bankFilter_ = arg;
        saved = false;
    } else if (action == "payer") {
        bankDo("bill_payer");
    } else if (action == "send" && arg.rfind("f:", 0) == 0) {
        bankDo("send:" + arg.substr(2));   // virement à la famille (règles du registre)
        return;
    } else if (action == "send" && arg.rfind("t:", 0) == 0) {
        // À un ami de la ville : l'argent quitte le foyer ; l'amitié grandit.
        const std::string to = arg.substr(2);
        std::string toName;
        for (const auto& c : contactsOf(me, time_->clock().hour())) {
            if (c.uid == to) toName = c.name;
        }
        // L'argent arrive vraiment chez l'habitant (son épargne : save["world"]["people"] ou personnel des lieux).
        nlohmann::json* resident = residentRecord(to);
        if (resident && sim::applyTransaction(save_, {sim::newTransactionId("virement"), "virement", "Envoi à " + toName, to, -amount, me}) ==
                            sim::LedgerResult::Applied) {
            (*resident)["money"] = resident->value("money", 0LL) + amount;
            if (live_) live_->befriend(me, to, eco.transferFriendship * 2.0f);
            if (live_) live_->remember(me, to, "gift");
            say(i18n::tr("phone.bank_sent", {{"from", myName}, {"name", toName}, {"amount", eco.format(amount)}}));
        } else {
            say(i18n::tr("phone.not_enough", {{"name", myName}}));
        }
    } else if (action == "lend" && arg.rfind("t:", 0) == 0) {
        // Prêter à un ami de la ville : l'argent passe chez lui, il le rendra à l'échéance (relations.xml <Debts>).
        const std::string to = arg.substr(2);
        std::string toName;
        for (const auto& c : contactsOf(me, time_->clock().hour())) {
            if (c.uid == to) toName = c.name;
        }
        nlohmann::json* resident = residentRecord(to);
        const std::string id = sim::newTransactionId("pret_ami");
        if (resident && live_ && sim::applyTransaction(save_, {id, "pret_ami", "Prêt à " + toName, to, -amount, me}) == sim::LedgerResult::Applied) {
            (*resident)["money"] = resident->value("money", 0LL) + amount;
            const int days = live_->relationsTuning().debtDays;
            auto& debts = save_["debts"];
            if (!debts.is_array()) debts = nlohmann::json::array();
            debts.push_back({{"id", id}, {"lender", me}, {"borrower", to}, {"name", toName}, {"amount", amount}, {"day", day},
                             {"due", day + days}, {"state", "open"}});
            live_->remember(me, to, "lent");
            say(i18n::tr("bankapp.lent", {{"name", myName}, {"other", toName}, {"amount", eco.format(amount)}, {"days", std::to_string(days)}}));
        } else {
            say(i18n::tr("phone.not_enough", {{"name", myName}}));
        }
    } else if (action == "request") {
        // Demander de l'argent : un proche accepte selon l'amitié (et s'il en a) ; un habitant une fois par jour.
        const bool family = arg.rfind("f:", 0) == 0;
        const std::string from = arg.substr(2);
        std::string fromName;
        float friendship = 0.0f;
        for (const auto& c : contactsOf(me, time_->clock().hour())) {
            if (c.uid == from) fromName = c.name;
        }
        if (live_) {
            if (const sim::Bond* b = live_->social().find(me, from)) friendship = b->friendship;
        }
        auto& asked = save_["bank"][me]["asked"];
        if (!asked.is_object()) asked = nlohmann::json::object();
        if (asked.value(from, 0LL) == day) {
            say(i18n::tr("bankapp.request_today", {{"name", fromName}}));
        } else {
            asked[from] = day;
            const bool willing = family ? friendship >= 0.0f : friendship >= static_cast<float>(bankTuning_.requestFriendship);
            bool ok = false;
            if (willing && family) {
                ok = sim::transfer(save_, from, me, amount, sim::newTransactionId("virement")) == sim::TransferResult::Done;
            } else if (willing) {
                // Il ne donne que ce qu'il a : l'argent sort de son épargne.
                nlohmann::json* resident = residentRecord(from);
                const long long gift = resident ? std::min({amount, bankTuning_.requestMaxTownie, resident->value("money", 0LL)}) : 0;
                ok = gift > 0 && sim::applyTransaction(save_, {sim::newTransactionId("cadeau"), "cadeau", "Envoyé par " + fromName, from, gift, me}) ==
                                     sim::LedgerResult::Applied;
                if (ok) (*resident)["money"] = resident->value("money", 0LL) - gift;
            }
            if (ok && live_) live_->befriend(from, me, 1.0f);
            say(i18n::tr(ok ? "bankapp.request_ok" : "bankapp.request_no", {{"name", fromName}, {"amount", eco.format(amount)}}));
        }
    } else if (action == "save" || action == "unsave") {
        const bool ok = action == "save" ? sim::deposit(save_, me, amount, sim::newTransactionId("epargne"))
                                         : sim::withdraw(save_, me, amount, sim::newTransactionId("epargne"));
        say(i18n::tr(ok ? "bankapp." + action + "_done" : "bankapp." + action + "_fail", who));
    } else if (action == "goal_add") {
        if (const sim::GoalPreset* p = bankTuning_.goal(arg)) {
            sim::addGoal(save_, me, *p, day);
            say(i18n::tr("bankapp.goal_added", {{"name", myName}, {"goal", i18n::tr("bankapp.goal." + arg)}}));
        }
    } else if (action == "goal_put") {
        const auto r = sim::contribute(save_, me, arg, amount, sim::newTransactionId("objectif"));
        if (r == sim::GoalResult::Reached) {
            say(i18n::tr("bankapp.goal_reached", who));
            if (live_) live_->addMoodlet("goal_reached", myName);
            palabreEvent(me, "goal_reached", nlohmann::json::object(), 0.8f);
        } else if (r == sim::GoalResult::Saved) {
            say(i18n::tr("bankapp.goal_put", who));
        } else if (r == sim::GoalResult::InsufficientFunds) {
            say(i18n::tr("phone.not_enough", {{"name", myName}}));
        }
    } else if (action == "goal_close") {
        if (sim::closeGoal(save_, me, arg, sim::newTransactionId("objectif"))) say(i18n::tr("bankapp.goal_closed", who));
    } else if (action == "budget") {
        // arg : « <catégorie>:+ » ou « <catégorie>:- » (par 5 000 FCFA).
        const auto colon = arg.find(':');
        const std::string cat = arg.substr(0, colon);
        const long long step = arg.substr(colon + 1) == "+" ? 5000 : -5000;
        sim::setBudget(save_, me, cat, sim::budgetFor(save_, me, cat, bankTuning_) + step);
    } else if (action == "doc") {
        // Les papiers se demandent dans eGov (portail des démarches de la ville) : Monéo y renvoie.
        phoneApp_ = "egov";
        appTab_ = "procs";
        appSel_ = me;
        refreshPhone();
        return;
    } else if (action == "loan_amount") {
        loanAmount_ = static_cast<size_t>(std::stoul(arg));
        saved = false;
    } else if (action == "loan_months") {
        loanMonths_ = static_cast<size_t>(std::stoul(arg));
        saved = false;
    } else if (action == "loan_take" && !bankTuning_.loanAmounts.empty() && !bankTuning_.loanMonths.empty()) {
        const long long principal = bankTuning_.loanAmounts[loanAmount_ % bankTuning_.loanAmounts.size()];
        const int months = bankTuning_.loanMonths[loanMonths_ % bankTuning_.loanMonths.size()];
        const auto r = sim::takeLoan(save_, me, bankTuning_, principal, months, time_->month(), day, sim::newTransactionId("pret"));
        const char* key = r == sim::LoanResult::Granted         ? "bankapp.loan_granted"
                          : r == sim::LoanResult::NoDocument    ? "bankapp.loan_no_doc"
                          : r == sim::LoanResult::LowTrust      ? "bankapp.loan_low_trust"
                          : r == sim::LoanResult::AlreadyHasLoan ? "bankapp.loan_already"
                                                                : "bankapp.loan_too_much";
        say(i18n::tr(key, {{"name", myName}, {"amount", eco.format(principal)},
                           {"monthly", eco.format(sim::monthlyPayment(principal, months, bankTuning_))}, {"months", std::to_string(months)}}));
    } else if (action == "loan_repay") {
        say(i18n::tr(sim::repayLoan(save_, me, arg, bankTuning_, sim::newTransactionId("credit")) ? "bankapp.loan_repaid" : "phone.not_enough",
                     who));
    } else if (action == "bill") {
        // Payer maintenant : le loyer du mois prochain (d'avance), la facture d'eau ; recharger l'électricité.
        if (arg == "rent" && save_.contains("home")) {
            auto& home = save_["home"];
            const long long next = home.value("paid_through_month", 0LL) + 1;
            const long long rent = home.value("rent", 0LL);
            if (sim::applyTransaction(save_, {"loyer-avance-m" + std::to_string(next), "loyer", "Loyer du mois " + std::to_string(next) + " (d'avance)",
                                              home.value("lot", std::string()), -rent, me}) == sim::LedgerResult::Applied) {
                home["paid_through_month"] = next;
                home["rent_overdue"] = false;
                say(i18n::tr("bankapp.rent_paid", {{"name", myName}, {"amount", eco.format(rent)}}));
            } else {
                say(i18n::tr("phone.not_enough", {{"name", myName}}));
            }
        } else if ((arg == "water" || arg == "power") && time_->utilities()) {
            const sim::Meter which = arg == "power" ? sim::Meter::Power : sim::Meter::Water;
            say(i18n::tr(time_->utilities()->pay(which, day, me) ? "bankapp." + arg + "_paid" : "phone.not_enough", who));
        }
    } else {
        return;
    }
    fundsLabel_ = eco.format(funds());
    if (saved) {
        if (live_) storeLive();
        game_.saves().write(save_);
    }
    refreshBankApp();
    refresh();
}

void LotScreen::refreshBankApp() {
    const sim::Economy& eco = game_.economy();
    bkHasAccount_ = sim::hasAccounts(save_) && time_;
    bankHolders_.clear();
    bankAmounts_.clear();
    bankFilters_.clear();
    loanAmountChips_.clear();
    loanMonthChips_.clear();
    for (auto* rows : {&bankBills_, &bankBudget_, &bankPeople_, &bankGoals_, &bankPresets_, &bankHistory_, &bankDocs_, &bankLoans_, &bankChart_}) {
        rows->clear();
    }
    if (bkHasAccount_) {
        const std::string me = bankViewed();
        const auto holders = sim::accountHolders(save_);
        const auto self = std::ranges::find(holders, me, &sim::AccountHolder::uid);
        const long long day = time_->clock().day();
        const long long month = time_->month();
        const int dpm = time_->daysPerMonth();
        bkName_ = self != holders.end() ? self->name : std::string();
        bkKind_ = i18n::tr(self != holders.end() && self->kind == sim::AccountKind::Pocket ? "phone.bank_kind_pocket" : "phone.bank_kind_account");
        bkBalance_ = bankHidden_ ? "•••••• " + eco.currencySymbol : eco.format(sim::balance(save_, me));
        // Carte Hazina : 4 derniers chiffres tirés de l'identifiant du titulaire (toujours les mêmes), nom complet.
        unsigned digits = 2166136261u;
        for (const char ch : me) digits = (digits ^ static_cast<unsigned char>(ch)) * 16777619u;
        bkNumber_ = "••••  ••••  ••••  " + std::to_string(1000 + digits % 9000);
        bkHolder_ = bkName_ + (save_.value("family_name", std::string()).empty() ? std::string() : " " + save_.value("family_name", std::string()));
        const sim::Totals today = sim::dayTotals(save_, me, day);
        bkToday_ = i18n::tr("bankapp.today", {{"in", eco.format(today.in)}, {"out", eco.format(today.out)}});
        bkWorth_ = bankHidden_ ? "••••••" : eco.format(householdWorth());
        for (const auto& h : holders) bankHolders_.push_back({h.uid, h.name, h.uid == me});
        for (size_t i = 0; i < eco.transferAmounts.size(); ++i) {
            bankAmounts_.push_back({std::to_string(i), eco.format(eco.transferAmounts[i]), i == bankAmount_ % eco.transferAmounts.size()});
        }
        bkAmount_ = eco.transferAmounts.empty() ? std::string() : eco.format(eco.transferAmounts[bankAmount_ % eco.transferAmounts.size()]);
        const std::string payer = sim::billPayer(save_);
        const auto payerIt = std::ranges::find(holders, payer, &sim::AccountHolder::uid);
        bkPayer_ = i18n::tr("phone.bank_payer", {{"name", payerIt != holders.end() ? payerIt->name : std::string("?")}});

        // ---- Accueil : factures à venir, budget du mois
        const auto home = save_.value("home", nlohmann::json::object());
        if (home.value("tenure", std::string()) == "tenant" && home.value("rent", 0LL) > 0) {
            const long long next = home.value("paid_through_month", 0LL) + 1;
            const long long daysLeft = (next - 1) * dpm + 1 - day;
            bankBills_.push_back({"rent", iconChar("e2c4"), i18n::tr("bankapp.bill.rent"),
                                  i18n::tr("bankapp.bill.in_days", {{"days", std::to_string(std::max(0LL, daysLeft))}}),
                                  eco.format(home.value("rent", 0LL)), i18n::tr("bankapp.pay_now"), {}, {}, home.value("rent_overdue", false)});
        }
        if (sim::Utilities* bills = time_->utilities()) {
            // Factures d'électricité et d'eau du mois en attente (au réel, relevé le 1er du mois).
            for (const sim::Meter which : sim::kMeters) {
                const auto due = bills->bill(which);
                if (!due) continue;
                const std::string id = sim::meterId(which);
                bankBills_.push_back({id, iconChar(which == sim::Meter::Power ? "e2de" : "e210"), i18n::tr("bankapp.bill." + id),
                                      i18n::tr("bankapp.bill.in_days", {{"days", std::to_string(std::max(0LL, due->dueDay - day))}}),
                                      eco.format(due->amount), i18n::tr("bankapp.pay_now"), {}, {}, bills->cut(which)});
            }
        }
        for (const sim::Loan& l : sim::loans(save_, me)) {
            bankBills_.push_back({"loan", iconChar("ea8c"), i18n::tr("bankapp.bill.loan"),
                                  i18n::tr("bankapp.bill.in_days", {{"days", std::to_string(std::max(0LL, month * dpm + 1 - day))}}),
                                  eco.format(l.monthly), {}, {}, {}, l.late > 0});
        }
        const auto spent = sim::monthSpending(save_, me, month, dpm);
        for (const std::string& cat : bankTuning_.categories) {
            const long long limit = sim::budgetFor(save_, me, cat, bankTuning_);
            const long long used = spent.contains(cat) ? spent.at(cat) : 0;
            if (limit <= 0 && used <= 0) continue;
            bankBudget_.push_back({cat, categoryIcon(cat), i18n::tr("bankapp.cat." + cat),
                                   limit > 0 ? i18n::tr("bankapp.budget_of", {{"spent", eco.format(used)}, {"limit", eco.format(limit)}})
                                             : eco.format(used),
                                   {}, {}, limit > 0 ? percent(static_cast<double>(used) / static_cast<double>(limit)) : "0%", {}, limit > 0 && used > limit});
        }
        // ---- Envoyer : la famille et les amis de la ville
        for (const auto& c : contactsOf(me, time_->clock().hour())) {
            const bool family = c.role.empty();
            if (!family && c.relation == "acquaintance") continue;
            const bool hasAccount = save_.contains("accounts") && save_["accounts"].contains(c.uid);
            if (family && !hasAccount) continue;
            bankPeople_.push_back({(family ? "f:" : "t:") + c.uid, std::string(1, c.name.empty() ? '?' : c.name[0]), c.name,
                                   family ? i18n::tr("bankapp.family") : roleText(c.role), {}, {}, {}, contactPhoto(c.uid), family});
        }
        // ---- Épargne et objectifs
        bkSavings_ = bankHidden_ ? "••••••" : eco.format(sim::savings(save_, me));
        bkRate_ = i18n::tr("bankapp.rate", {{"rate", std::to_string(bankTuning_.savingsMonthlyRate * 100.0).substr(0, 3)}});
        for (const sim::SavingsGoal& g : sim::goals(save_, me)) {
            const sim::GoalPreset* p = bankTuning_.goal(g.preset);
            bankGoals_.push_back({g.id, iconChar(p ? p->icon : "ea04"), i18n::tr("bankapp.goal." + g.preset),
                                  i18n::tr("bankapp.budget_of", {{"spent", eco.format(g.saved)}, {"limit", eco.format(g.target)}}), {}, {},
                                  percent(static_cast<double>(g.saved) / static_cast<double>(std::max(1LL, g.target))), {}, g.saved >= g.target});
        }
        for (const sim::GoalPreset& p : bankTuning_.goals) {
            bankPresets_.push_back({p.id, iconChar(p.icon), i18n::tr("bankapp.goal." + p.id), {}, eco.format(p.target)});
        }
        // ---- Historique : filtres, graphique du mois, transactions
        bankFilters_.push_back({"all", i18n::tr("bankapp.cat.all"), bankFilter_ == "all"});
        for (const char* cat : {"income", "housing", "bills", "transport", "food", "leisure", "transfers", "other"}) {
            bankFilters_.push_back({cat, i18n::tr(std::string("bankapp.cat.") + cat), bankFilter_ == cat});
        }
        const auto daily = sim::monthDaily(save_, me, month, dpm);
        long long peak = 1, in = 0, out = 0;
        for (const long long v : daily) peak = std::max(peak, std::llabs(v));
        const auto history = save_.value("transactions", nlohmann::json::array());
        for (const auto& tr : history) {
            if (tr.value("account", std::string()) != me || (tr.value("day", 1LL) - 1) / dpm + 1 != month) continue;
            const long long a = tr.value("amount", 0LL);
            (a >= 0 ? in : out) += std::llabs(a);
        }
        bkMonthIn_ = eco.format(in);
        bkMonthOut_ = eco.format(out);
        for (size_t d = 0; d < daily.size(); ++d) {
            const long long v = daily[d];
            bankChart_.push_back({std::to_string(d + 1), {}, {}, {}, {}, {}, std::to_string(std::max(2LL, std::llabs(v) * 60 / peak)) + "dp", {},
                                  v >= 0});
        }
        int shown = 0;
        for (auto it = history.rbegin(); it != history.rend() && shown < 40; ++it) {
            if (it->value("account", std::string()) != me) continue;
            const std::string cat = sim::category(it->value("kind", std::string()));
            if (bankFilter_ != "all" && cat != bankFilter_) continue;
            const long long a = it->value("amount", 0LL);
            bankHistory_.push_back({cat, categoryIcon(cat), it->value("label", std::string()),
                                    i18n::tr("bankapp.day", {{"day", std::to_string(it->value("day", 1LL))}}) + " · " + i18n::tr("bankapp.cat." + cat),
                                    (a >= 0 ? "+" : "−") + eco.format(std::llabs(a)), {}, {}, {}, a >= 0});
            ++shown;
        }
        // ---- Crédit et papiers
        const int t = sim::trust(save_, me, bankTuning_);
        bkTrust_ = std::to_string(t) + " / 100";
        bkTrustWidth_ = percent(t / 100.0);
        bkLimit_ = i18n::tr("bankapp.limit", {{"amount", eco.format(sim::loanLimit(save_, me, bankTuning_))}});
        bkCanLoan_ = self != holders.end() && self->kind == sim::AccountKind::Bank;
        for (const sim::DocumentKind& d : bankTuning_.documents) {
            const auto state = sim::documentState(save_, me, d.id, day);
            bankDocs_.push_back({d.id, iconChar(d.id == "id_card" ? "e2c8" : "e2c4"), i18n::tr("bankapp.doc." + d.id),
                                 state == sim::DocumentState::Ready     ? i18n::tr("bankapp.doc_ready")
                                 : state == sim::DocumentState::Pending ? i18n::tr("bankapp.doc_pending")
                                                                        : i18n::tr("bankapp.doc_in_egov"),
                                 {}, state == sim::DocumentState::None ? i18n::tr("bankapp.doc_open_egov") : std::string(), {}, {},
                                 state == sim::DocumentState::Ready});
        }
        for (size_t i = 0; i < bankTuning_.loanAmounts.size(); ++i) {
            loanAmountChips_.push_back({std::to_string(i), eco.format(bankTuning_.loanAmounts[i]), i == loanAmount_ % bankTuning_.loanAmounts.size()});
        }
        for (size_t i = 0; i < bankTuning_.loanMonths.size(); ++i) {
            loanMonthChips_.push_back({std::to_string(i), i18n::tr("bankapp.months", {{"n", std::to_string(bankTuning_.loanMonths[i])}}),
                                       i == loanMonths_ % bankTuning_.loanMonths.size()});
        }
        if (!bankTuning_.loanAmounts.empty() && !bankTuning_.loanMonths.empty()) {
            const long long principal = bankTuning_.loanAmounts[loanAmount_ % bankTuning_.loanAmounts.size()];
            const int months = bankTuning_.loanMonths[loanMonths_ % bankTuning_.loanMonths.size()];
            const long long monthly = sim::monthlyPayment(principal, months, bankTuning_);
            bkLoanPreview_ = i18n::tr("bankapp.loan_preview", {{"monthly", eco.format(monthly)}, {"months", std::to_string(months)},
                                                               {"total", eco.format(monthly * months)}});
        }
        for (const sim::Loan& l : sim::loans(save_, me)) {
            bankLoans_.push_back({l.id, iconChar("ea8c"), i18n::tr("bankapp.loan_line", {{"amount", eco.format(l.principal)}}),
                                  i18n::tr("bankapp.loan_left", {{"left", eco.format(l.remaining)}, {"monthly", eco.format(l.monthly)}}) +
                                      (l.late > 0 ? " · " + i18n::tr("bankapp.loan_late_n", {{"n", std::to_string(l.late)}}) : std::string()),
                                  {}, i18n::tr("bankapp.loan_repay"), {}, {}, l.late > 0});
        }
    }
    if (model_) {
        for (const char* v : {"bank_tab", "bank_hidden", "bank_filter", "bk_name", "bk_number", "bk_holder", "bk_kind", "bk_balance", "bk_today", "bk_worth", "bk_savings", "bk_rate",
                              "bk_trust", "bk_trust_width", "bk_limit", "bk_loan_preview", "bk_amount", "bk_payer", "bk_month_in", "bk_month_out",
                              "bk_has_account", "bk_can_loan", "bank_holders", "bank_amounts", "bank_filters", "loan_amount_chips", "loan_month_chips",
                              "bank_bills", "bank_budget", "bank_people", "bank_goals", "bank_presets", "bank_history", "bank_docs", "bank_loans",
                              "bank_chart"}) {
            model_.DirtyVariable(v);
        }
    }
}

// ================================================================== Palabre (réseau social)
namespace {
std::string paramsText(const std::string& key, const nlohmann::json& params) {
    i18n::Params p;
    for (auto it = params.begin(); it != params.end(); ++it) p.push_back({it.key(), it->is_string() ? it->get<std::string>() : it->dump()});
    return i18n::tr(key, p);
}
std::string agoText(long long minutes) {
    if (minutes < 60) return i18n::tr("pal.ago.min", {{"n", std::to_string(std::max(1LL, minutes))}});
    if (minutes < 24 * 60) return i18n::tr("pal.ago.hours", {{"n", std::to_string(minutes / 60)}});
    return i18n::tr("pal.ago.days", {{"n", std::to_string(minutes / (24 * 60))}});
}
const char* kArt[] = {"corbeille_mangues", "portrait_femme", "rythmes", "ville_crepuscule"};
} // namespace

std::vector<sim::FeedPerson> LotScreen::feedPeople() const {
    std::vector<sim::FeedPerson> out;
    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
        const std::string age = m.value("age", std::string());
        if (age == "baby" || m.value("uid", std::string()).empty()) continue;
        out.push_back({m.value("uid", std::string()), m.value("first_name", std::string()), {}, true});
    }
    for (const auto& t : save_.value("townies", nlohmann::json::array())) {
        if (!t.value("alive", true) || t.value("uid", std::string()).empty()) continue;
        out.push_back({t.value("uid", std::string()), t.value("first_name", std::string()), t.value("role", std::string()), false});
    }
    return out;
}

std::vector<sim::FeedPerson> LotScreen::marketSellers() const {
    // Vendeurs du marché d'occasion : le personnel des lieux et tous les habitants de la ville (vie de la ville) ; la
    // famille est écartée par sim::marketListings. Même liste pour l'affichage et l'achat (tirage déterministe).
    std::vector<sim::FeedPerson> out = feedPeople();
    for (const auto& p : save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
        if (p.value("uid", std::string()).empty() || p.value("age", std::string()) == "child" || p.value("age", std::string()) == "baby") continue;
        out.push_back({p.value("uid", std::string()), p.value("first_name", std::string()), {}, false});
    }
    return out;
}

std::string LotScreen::furniturePhoto(const std::string& id) const {
    // Gardée avec les sauvegardes (vignettes communes à toutes les parties), refaite si le modèle a changé depuis.
    const auto* type = catalog_ ? catalog_->find(id) : nullptr;
    if (!type) return {};
    const auto file = SaveSystem::pathOf(save_).parent_path() / "vignettes" / ("meuble-" + id + ".png");
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return {};
    const auto model = game_.root() / type->model;
    if (std::filesystem::exists(model, ec) && std::filesystem::last_write_time(model, ec) > std::filesystem::last_write_time(file, ec)) return {};
    return file.generic_string();
}

std::string LotScreen::roleText(const std::string& role) {
    // Habitant de la ville (« resident:<métier> ») : son métier ; personnel des lieux : son poste.
    return role.rfind("resident:", 0) == 0 ? i18n::tr("world.job." + role.substr(9)) : i18n::tr("townie.role." + role);
}

std::string LotScreen::carPhoto(int index) const {
    const auto cars = save_.value("cars", nlohmann::json::array());
    if (index < 0 || static_cast<size_t>(index) >= cars.size()) return {};
    const auto file = SaveSystem::pathOf(save_).parent_path() / "vignettes" /
                      ("voiture-" + cars[static_cast<size_t>(index)].value("model", std::string()) + ".png");
    std::error_code ec;
    return std::filesystem::exists(file, ec) ? file.generic_string() : std::string();
}

void LotScreen::palabreEvent(const std::string& uid, const std::string& trigger, const nlohmann::json& params, float chance) {
    // Les grands moments de la famille font aussi un article dans Agora (toujours, pas au hasard).
    if (time_ && !uid.empty()) {
        const std::string day = std::to_string(time_->clock().day());
        nlohmann::json p = params.is_object() ? params : nlohmann::json::object();
        p["name"] = familyName(uid);
        p["id"] = uid + ":" + trigger + ":" + day;
        if (trigger == "promoted") reportNews("family_promoted", p);
        else if (trigger == "new_job") reportNews("family_new_job", p);
        else if (trigger == "graduated") reportNews("family_graduated", p);
        else if (trigger == "exam_passed") reportNews("family_exam", p);
    }
    // Un événement de la vie d'un membre de la famille devient (parfois) une publication.
    if (!time_ || uid.empty() || std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_) >= chance) return;
    for (const auto& p : feedPeople()) {
        if (p.uid != uid) continue;
        if (!feed_.autoPost(feedTuning_, trigger, p, time_->clock().totalMinutes(), params, msgRng_).empty()) {
            save_["palabre"]["feed"] = feed_.toJson();
        }
    }
}

int LotScreen::deliveredCount(const std::string& furniture) const {
    int n = 0;
    for (const auto& d : save_.value("deliveries", nlohmann::json::array())) n += d.value("furniture", std::string()) == furniture ? 1 : 0;
    return n;
}

void LotScreen::refreshFurnitureLabels() {
    // Les meubles livrés (marché de Palabre) s'affichent « Livré » dans le catalogue : on les pose sans payer.
    if (!catalog_) return;
    for (auto& c : furnitureChoices_) {
        const auto* type = catalog_->find(c.id);
        if (!type) continue;
        const int n = deliveredCount(c.id);
        c.price = n > 0 ? i18n::tr("pal.delivered", {{"n", std::to_string(n)}}) : game_.economy().format(type->price);
    }
    if (model_) model_.DirtyVariable("furniture");
}

void LotScreen::tickPalabre() {
    // Une fois par heure de jeu : publications et réactions des habitants, rappels et récompenses des événements.
    if (!time_ || !live_) return;
    tickNews();   // Agora : édition du matin
    const long long now = time_->clock().totalMinutes();
    const long long hourIndex = now / 60;
    // Arrivé dans un lieu de la ville : le personnage choisi le partage (une fois par visite). La visite en cours est
    // notée dans la partie (save["visit_posted"] : le terrain) : recharger la partie n'en fait pas une nouvelle visite.
    const std::string homeLot = save_.contains("home") && save_["home"].is_object() ? save_["home"].value("lot", std::string()) : std::string();
    if (!visitPosted_) {
        visitPosted_ = true;
        if (save_.value("visit_posted", std::string()) != lotId_) {
            save_["visit_posted"] = lotId_;
            if (!lotId_.empty() && lotId_ != homeLot) palabreEvent(actorUid(), "place_visit", {{"place", lotName_}}, 0.5f);
        }
    }
    if (hourIndex == feedHour_) return;
    const long long from = feedHour_ < 0 ? hourIndex : std::max(feedHour_ + 1, hourIndex - 24);
    feedHour_ = hourIndex;
    const auto people = feedPeople();
    std::vector<std::string> family;
    for (const auto& p : people) {
        if (p.family) family.push_back(p.uid);
    }
    bool changed = false;
    for (long long h = from; h <= hourIndex; ++h) {
        for (const sim::FeedNotice& n : feed_.hour(feedTuning_, h * 60, people, family, live_->social(), msgRng_)) {
            changed = true;
            std::string owner;
            for (const auto& p : people) {
                if (p.uid == n.owner) owner = p.name;
            }
            if (n.kind == "popular") {
                live_->addMoodlet("popular", owner);
                say(i18n::tr("pal.notice.popular", {{"name", owner}}));
            } else if (n.kind == "tease") {
                live_->addMoodlet("vexed", owner);
            }
            if (n.owner == actorUid()) ++palUnread_;
        }
    }
    // Événements : rappel deux heures avant ; sur place pendant l'événement : bon moment (humeur) et publication.
    const long long day = time_->clock().day();
    const int hour = time_->clock().hour();
    for (const sim::CityEvent& e : feedTuning_.events) {
        for (const auto& p : people) {
            if (!p.family || !feed_.attending(p.uid, e.id, day)) continue;
            if (hour >= e.hour - 2 && hour < e.hour && feed_.markDone(p.uid, e.id, day, "remind")) {
                say(i18n::tr("pal.notice.remind", {{"name", p.name}, {"event", i18n::tr("event." + e.id)}, {"hour", std::to_string(e.hour)}}));
                changed = true;
            }
            if (lotId_ == e.lot && hour >= e.hour && hour < e.hour + e.hours && feed_.markDone(p.uid, e.id, day, "joined")) {
                live_->addMoodlet("event_fun", p.name);
                palabreEvent(p.uid, "event_fun", {{"event", i18n::tr("event." + e.id)}}, 0.7f);
                changed = true;
            }
        }
    }
    if (!changed) return;
    save_["palabre"]["feed"] = feed_.toJson();
    if (phoneOpen_ && phoneApp_ == "palabre") refreshPalabre();
}

void LotScreen::palabreAction(const std::string& action, const std::string& arg) {
    if (!time_ || !live_) return;
    const std::string me = actorUid();
    const std::string myName = live_->name(live_->selected());
    const long long now = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    const sim::FeedPerson self{me, myName, {}, true};
    if (action == "tab") {
        palTab_ = arg;
        palGroup_.clear();
        palCompose_ = false;
    } else if (action == "sub") {
        palSub_ = arg;
    } else if (action == "compose") {
        palCompose_ = !palCompose_;
    } else if (action == "topic") {
        palTopic_ = arg;
    } else if (action == "photo") {
        palPhoto_ = arg;
    } else if (action == "audience") {
        palAudience_ = palAudience_ == "all" ? "friends" : "all";
    } else if (action == "publish") {
        sim::FeedPost post;
        post.author = me;
        post.name = myName;
        post.topic = palTopic_;
        post.key = "post.player." + palTopic_ + "." + std::to_string(1 + static_cast<int>(msgRng_() % 3));
        post.audience = palAudience_;
        post.player = true;
        post.minute = now;
        post.group = palTab_ == "groups" ? palGroup_ : std::string();
        post.photo = palPhoto_;
        feed_.publish(feedTuning_, std::move(post));
        palCompose_ = false;
        say(i18n::tr("pal.published", {{"name", myName}}));
    } else if (action == "like") {
        feed_.like(feedTuning_, arg, me, live_->social());
    } else if (action.rfind("comment_", 0) == 0) {
        const std::string tone = action.substr(8);
        const bool ok = feed_.comment(feedTuning_, arg, self, tone, now, live_->social(), std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_));
        if (tone == "tease") say(i18n::tr(ok ? "pal.tease_ok" : "pal.tease_bad", {{"name", myName}}));
    } else if (action == "follow") {
        const bool on = !feed_.follows(me, arg);
        feed_.follow(me, arg, on);
        if (on) live_->befriend(me, arg, 2.0f);
    } else if (action == "join") {
        feed_.join(me, arg, !feed_.member(me, arg));
    } else if (action == "group") {
        palGroup_ = arg;
    } else if (action == "attend") {
        // arg : « <événement>@<jour> »
        const auto at = arg.find('@');
        const std::string ev = arg.substr(0, at);
        const long long d = std::stoll(arg.substr(at + 1));
        const bool on = !feed_.attending(me, ev, d);
        feed_.attend(me, ev, d, on);
        if (on) say(i18n::tr("pal.going", {{"name", myName}, {"event", i18n::tr("event." + ev)}}));
    } else if (action == "go") {
        // Y aller : le taxi Tukki vers le lieu de l'événement (même commande que l'appli Taxi).
        phoneOpen_ = false;
        openCompanions(arg);
        return;
    } else if (action == "buy") {
        const auto sellable = [&] {
            std::vector<std::pair<std::string, long long>> out;
            if (catalog_) {
                for (const auto& f : catalog_->furniture) {
                    if (!f.fixture && f.price > 0) out.push_back({f.id, f.price});
                }
            }
            return out;
        }();
        auto& sold = save_["palabre"]["sold"];
        if (!sold.is_array()) sold = nlohmann::json::array();
        for (const auto& l : sim::marketListings(feedTuning_, day, sellable, marketSellers(), sold)) {
            if (l.id != arg) continue;
            const auto paid = sim::applyTransaction(save_, {"occasion-" + l.id, "occasion", "Occasion : " + l.furniture + " (" + l.sellerName + ")",
                                                            l.seller, -l.price, me});
            if (paid != sim::LedgerResult::Applied) {
                say(i18n::tr("phone.not_enough", {{"name", myName}}));
                break;
            }
            sold.push_back(l.id);
            if (nlohmann::json* seller = residentRecord(l.seller)) seller->operator[]("money") = seller->value("money", 0LL) + l.price;   // le vendeur est payé
            save_["deliveries"].push_back({{"furniture", l.furniture}, {"price", l.price}, {"day", day}});
            if (!l.seller.empty()) live_->befriend(me, l.seller, 1.0f);
            const auto* type = catalog_ ? catalog_->find(l.furniture) : nullptr;
            say(i18n::tr("pal.bought", {{"item", i18n::trData("furniture." + l.furniture + ".name", type ? type->name : l.furniture)}, {"price", game_.economy().format(l.price)}}));
            fundsLabel_ = game_.economy().format(funds());
            refreshFurnitureLabels();
            break;
        }
    } else {
        return;
    }
    save_["palabre"]["feed"] = feed_.toJson();
    storeLive();
    game_.saves().write(save_);
    refreshPalabre();
    refresh();
}

void LotScreen::refreshPalabre() {
    palPosts_.clear();
    for (auto* rows : {&palGroups_, &palEvents_, &palMarket_, &palSuggest_, &palBadges_}) rows->clear();
    palTopics_.clear();
    palPhotos_.clear();
    if (time_ && live_) {
        palUnread_ = 0;
        const std::string me = actorUid();
        const long long now = time_->clock().totalMinutes();
        const long long day = time_->clock().day();
        const auto& graph = live_->social();
        const auto people = feedPeople();
        const auto& eco = game_.economy();
        palMeName_ = live_->name(live_->selected());
        palMeInitial_ = palMeName_.empty() ? "?" : palMeName_.substr(0, 1);
        palMePhoto_ = contactPhoto(me);
        // Sujets et photos du compositeur.
        for (const sim::FeedTopic& t : feedTuning_.topics) palTopics_.push_back({t.id, iconChar(t.icon) + " " + i18n::tr("pal.topic." + t.id), t.id == palTopic_});
        palPhotos_.push_back({"none", i18n::tr("pal.photo.none"), palPhoto_ == "none"});
        palPhotos_.push_back({"me", i18n::tr("pal.photo.me"), palPhoto_ == "me"});
        for (const char* a : kArt) palPhotos_.push_back({std::string("art:") + a, i18n::tr(std::string("pal.photo.") + a), palPhoto_ == std::string("art:") + a});
        // Fil (ou fil du groupe ouvert).
        const std::string group = palTab_ == "groups" ? palGroup_ : std::string();
        if (palTab_ == "feed" || (palTab_ == "groups" && !palGroup_.empty())) {
            int shown = 0;
            for (const sim::FeedPost* p : feed_.feed(me, palTab_ == "feed" ? palSub_ : "all", group, graph, now)) {
                if (shown++ >= 40) break;
                PostRow row;
                row.id = p->id;
                row.name = p->name;
                row.initial = p->name.empty() ? "?" : p->name.substr(0, 1);
                row.photo = contactPhoto(p->author);
                // Auteur : la famille, le personnel d'un lieu (son poste) ou un habitant de la ville (« resident:<métier> »).
                row.meta = (p->role.empty() ? i18n::tr("bankapp.family") : roleText(p->role)) + " · " + agoText(now - p->minute) +
                           (p->audience == "friends" ? " · " + i18n::tr("pal.audience.friends") : std::string());
                row.text = paramsText(p->key, p->params);
                if (p->photo == "me") row.image = contactPhoto(p->author);
                else if (p->photo.rfind("art:", 0) == 0) row.image = (game_.root() / "assets" / "art" / (p->photo.substr(4) + ".png")).generic_string();
                row.likes = std::to_string(p->likes.size());
                row.comments = std::to_string(p->comments.size());
                const size_t nc = p->comments.size();
                if (nc >= 1) row.c1 = p->comments[nc - 1].name + " : " + i18n::tr(p->comments[nc - 1].key);
                if (nc >= 2) row.c2 = p->comments[nc - 2].name + " : " + i18n::tr(p->comments[nc - 2].key);
                for (const sim::FeedTopic& t : feedTuning_.topics) {
                    if (t.id == p->topic) row.topicIcon = iconChar(t.icon);
                }
                row.liked = feed_.liked(p->id, me);
                row.mine = p->author == me;
                palPosts_.push_back(std::move(row));
            }
        }
        // Groupes.
        palGroupTitle_ = palGroup_.empty() ? std::string() : i18n::tr("group." + palGroup_);
        for (const sim::FeedGroup& g : feedTuning_.groups) {
            int members = feed_.member(me, g.id) ? 1 : 0;
            for (const auto& p : people) members += !p.family && std::ranges::find(g.roles, p.role) != g.roles.end() ? 1 : 0;
            palGroups_.push_back({g.id, iconChar(g.icon), i18n::tr("group." + g.id),
                                  i18n::tr("group." + g.id + ".desc") + " · " + i18n::tr("pal.members", {{"n", std::to_string(members)}}), {},
                                  feed_.member(me, g.id) ? i18n::tr("pal.leave") : i18n::tr("pal.join"), {}, {}, feed_.member(me, g.id)});
        }
        // Agenda des 7 prochains jours.
        std::vector<std::pair<long long, const sim::CityEvent*>> upcoming;
        for (const sim::CityEvent& e : feedTuning_.events) {
            for (const long long d : sim::SocialFeed::nextDays(e, day, 2)) {
                if (d < day + 7 && !(d == day && time_->clock().hour() >= e.hour + e.hours)) upcoming.push_back({d * 24 + e.hour, &e});
            }
        }
        std::ranges::sort(upcoming, [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [when, e] : upcoming) {
            const long long d = when / 24;
            const bool going = feed_.attending(me, e->id, d);
            std::string place = e->lot;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == e->lot) place = i18n::placeText(lot, "name");
                }
            }
            const std::string dayText = d == day ? i18n::tr("phone.today") : d == day + 1 ? i18n::tr("phone.tomorrow") : i18n::tr("weekday." + std::to_string((d - 1) % 7));
            const int count = 4 + static_cast<int>((std::hash<std::string>{}(e->id) + static_cast<size_t>(d)) % 20) + (going ? 1 : 0);
            palEvents_.push_back({e->id + "@" + std::to_string(d), iconChar(e->icon), i18n::tr("event." + e->id),
                                  dayText + " · " + std::to_string(e->hour) + " h · " + place + " · " + i18n::tr("pal.going_n", {{"n", std::to_string(count)}}),
                                  i18n::tr("event." + e->id + ".desc"), going ? i18n::tr("pal.going_yes") : i18n::tr("pal.going_btn"),
                                  d == day ? e->lot : std::string(), {}, going});
        }
        // Marché d'occasion.
        if (catalog_) {
            std::vector<std::pair<std::string, long long>> sellable;
            for (const auto& f : catalog_->furniture) {
                if (!f.fixture && f.price > 0) sellable.push_back({f.id, f.price});
            }
            const auto sold = save_.value("palabre", nlohmann::json::object()).value("sold", nlohmann::json::array());
            for (const auto& l : sim::marketListings(feedTuning_, day, sellable, marketSellers(), sold)) {
                const auto* type = catalog_->find(l.furniture);
                const auto cat = type ? std::ranges::find(catalog_->categories, type->category, &build::FurnitureCategory::id) : catalog_->categories.end();
                // Photo du vrai meuble (rendue une fois par le moteur) ; en attendant, l'icône de sa catégorie.
                const std::string photo = furniturePhoto(l.furniture);
                if (photo.empty()) wantPhoto("meuble:" + l.furniture);
                palMarket_.push_back({l.id, iconChar(cat != catalog_->categories.end() ? cat->icon : "e0cc"),
                                      i18n::trData("furniture." + l.furniture + ".name", type ? type->name : l.furniture),
                                      i18n::tr("pal.sold_by", {{"name", l.sellerName.empty() ? std::string("?") : l.sellerName}}), eco.format(l.price),
                                      type ? eco.format(type->price) : std::string(), {}, photo, false});
            }
        }
        // Moi : réputation, amis, badges, suggestions.
        int friends = 0;
        for (const auto& p : people) {
            if (p.family || p.uid == me) continue;
            const sim::Bond* b = graph.find(me, p.uid);
            const float f = b ? b->friendship : 0.0f;
            if (f >= 30.0f) ++friends;
            else if (palSuggest_.size() < 6) {
                palSuggest_.push_back({p.uid, p.name.empty() ? "?" : p.name.substr(0, 1), p.name, i18n::tr("townie.role." + p.role), {},
                                       feed_.follows(me, p.uid) ? i18n::tr("pal.following") : i18n::tr("pal.follow"), {}, contactPhoto(p.uid),
                                       feed_.follows(me, p.uid)});
            }
        }
        const int rep = feed_.reputation(me);
        const int posts = feed_.postsBy(me);
        palMeStats_ = i18n::tr("pal.stats", {{"posts", std::to_string(posts)}, {"rep", std::to_string(rep)}});
        palFriends_ = i18n::tr("pal.friends", {{"n", std::to_string(friends)}, {"goal", std::to_string(feedTuning_.friendsBadge)}});
        palFriendsWidth_ = percent(static_cast<double>(friends) / std::max(1, feedTuning_.friendsBadge));
        const auto badge = [&](const char* id, const char* icon, bool got) {
            palBadges_.push_back({id, iconChar(icon), i18n::tr(std::string("pal.badge.") + id), i18n::tr(std::string("pal.badge.") + id + ".desc"), {}, {}, {}, {}, got});
        };
        badge("first", "e6a2", posts >= 1);
        badge("popular", "e2a8", rep >= 20);
        badge("friends", "e68e", friends >= feedTuning_.friendsBadge);
        badge("star", "e46a", rep >= 100);
        badge("pillar", "e614", rep >= 250 && friends >= feedTuning_.friendsBadge);
    }
    if (model_) {
        for (const char* v : {"pal_tab", "pal_sub", "pal_group", "pal_topic", "pal_photo", "pal_audience", "pal_compose", "pal_posts", "pal_groups", "pal_events",
                              "pal_market", "pal_suggest", "pal_badges", "pal_topics", "pal_photos", "pal_me_name", "pal_me_photo", "pal_me_initial",
                              "pal_me_stats", "pal_friends", "pal_friends_width", "pal_group_title", "pal_notice"}) {
            model_.DirtyVariable(v);
        }
    }
}

// ================================================================== Jeux (suite)
namespace {
const char* kLudoColor[] = {"r", "g", "y", "b"};
std::string dp(float v) {
    return std::to_string(static_cast<int>(std::lround(v))) + "dp";
}
std::string gameIcon(const std::string& game) {
    static const std::map<std::string, std::string> kIcons = {{"four", "e1ee"}, {"quiz", "e3e8"}, {"ludo", "e1f8"}, {"billiards", "e18a"},
                                                              {"taxi", "e112"}, {"words", "e74e"}, {"any", "e26e"}};
    const auto it = kIcons.find(game);
    return iconChar(it != kIcons.end() ? it->second : "e26e");
}
bool winGame(const std::string& game) {
    return game == "four" || game == "ludo" || game == "billiards";
}
} // namespace

void LotScreen::finishGame(const std::string& game, bool win, int score) {
    // Fin d'une partie : records, défis du jour (récompenses), classements, humeur et publication d'une victoire.
    if (!time_) return;
    const long long day = time_->clock().day();
    const std::string uid = actorUid();
    const std::string name = live_ ? live_->name(live_->selected()) : std::string();
    const auto done = sim::recordGame(save_, challengeTuning_, day, game, win, score);
    auto& by = save_["games"][game]["best_by"];
    if (!by.is_object()) by = nlohmann::json::object();
    if (!name.empty()) by[name] = winGame(game) ? by.value(name, 0) + (win ? 1 : 0) : std::max(by.value(name, 0), score);
    if (win && live_) {
        live_->addMoodlet("game_win", name);
        palabreEvent(uid, "game_win", {{"game", i18n::tr("games." + std::string(game == "billiards" ? "pool" : game == "taxi" ? "run" : game) + ".name")}}, 0.5f);
    }
    std::string age;
    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
        if (m.value("uid", std::string()) == uid) age = m.value("age", std::string());
    }
    for (const std::string& id : done) {
        if (live_) live_->addMoodlet("challenge_done", name);
        // Un enfant ou un ado gagne un peu d'argent de poche (une fois par défi et par jour).
        if ((age == "child" || age == "teen") && challengeTuning_.kidReward > 0) {
            sim::applyTransaction(save_, {"defi-" + std::to_string(day) + "-" + id + "-" + uid, "cadeau", "Défi du jour relevé", id,
                                          challengeTuning_.kidReward, uid});
            fundsLabel_ = game_.economy().format(funds());
        }
        say(i18n::tr("games.challenge_done", {{"name", name}, {"challenge", i18n::tr("challenge." + id)}}));
    }
    if (live_) storeLive();
    game_.saves().write(save_);
}

void LotScreen::refreshGameStore() {
    // Catalogue : identifiant (games_open), catégorie, icône, note, enregistrement (save["games"]).
    struct Entry {
        const char* id;
        const char* save;
        const char* cat;
        const char* icon;
        const char* rating;
    };
    static const Entry kGames[] = {{"four", "four", "board", "e1ee", "4,8"}, {"ludo", "ludo", "board", "e1f8", "4,7"}, {"quiz", "quiz", "brain", "e3e8", "4,6"},
                                   {"words", "words", "brain", "e74e", "4,3"}, {"pool", "billiards", "action", "e18a", "4,5"}, {"run", "taxi", "action", "e112", "4,4"}};
    gsCats_.clear();
    for (const char* c : {"all", "board", "brain", "action"}) gsCats_.push_back({c, i18n::tr(std::string("gamestore.cat.") + c), gamesCat_ == c});
    gsTiles_.clear();
    const auto games = save_.value("games", nlohmann::json::object());
    for (const Entry& e : kGames) {
        if (gamesCat_ != "all" && gamesCat_ != e.cat) continue;
        const auto g = games.value(e.save, nlohmann::json::object());
        const bool wins = std::string(e.save) == "four" || std::string(e.save) == "ludo" || std::string(e.save) == "billiards";
        const std::string record = g.value("played", 0) == 0 && g.value("best", 0) == 0
                                       ? i18n::tr("gamestore.new")
                                       : wins ? i18n::tr("games.wins", {{"n", std::to_string(g.value("wins", 0))}})
                                              : i18n::tr("gamestore.best", {{"n", std::to_string(g.value("best", 0))}});
        gsTiles_.push_back({e.id, iconChar(e.icon), i18n::tr(std::string("games.") + e.id + ".name"), i18n::tr(std::string("gamestore.cat.") + e.cat), e.rating,
                            record, e.id});
    }
    // À la une : un jeu différent chaque jour.
    const long long day = time_ ? time_->clock().day() : 1;
    const Entry& f = kGames[static_cast<size_t>(day) % std::size(kGames)];
    gsFeature_ = f.id;
    gsFeatureArt_ = f.id;
    gsFeatureIcon_ = iconChar(f.icon);
    gsFeatureName_ = i18n::tr(std::string("games.") + f.id + ".name");
    gsFeatureText_ = i18n::tr(std::string("games.") + f.id + ".text");
    if (model_) {
        for (const char* v : {"gs_tiles", "gs_cats", "gs_feature", "gs_feature_name", "gs_feature_text", "gs_feature_icon", "gs_feature_art"}) model_.DirtyVariable(v);
    }
}

void LotScreen::refreshChallenges() {
    challengeRows_.clear();
    if (!time_) return;
    const long long day = time_->clock().day();
    for (const sim::Challenge& c : sim::dailyChallenges(challengeTuning_, day)) {
        const int p = std::min(sim::challengeProgress(save_, day, c), c.target);
        challengeRows_.push_back({c.id, gameIcon(c.game), i18n::tr("challenge." + c.id), {}, std::to_string(p) + " / " + std::to_string(c.target), {},
                                  percent(static_cast<double>(p) / std::max(1, c.target)), {}, p >= c.target});
    }
    if (model_) model_.DirtyVariable("challenge_rows");
}

void LotScreen::refreshLeaders() {
    leaderChips_.clear();
    leaderRows_.clear();
    for (const char* g : {"four", "quiz", "ludo", "billiards", "taxi", "words"}) {
        const std::string key = std::string("games.") + (std::string(g) == "billiards" ? "pool" : std::string(g) == "taxi" ? "run" : g) + ".name";
        leaderChips_.push_back({g, i18n::tr(key), leaderGame_ == g});
    }
    // Seulement de vrais scores : ceux de la famille (les habitants ne jouent pas à ces jeux).
    int rank = 0;
    for (const sim::LeaderRow& row : sim::leaderboard(save_, leaderGame_, {}, 10)) {
        leaderRows_.push_back({std::to_string(++rank), {}, row.name, row.family ? i18n::tr("bankapp.family") : i18n::tr("games.townie"),
                               winGame(leaderGame_) ? i18n::tr("games.wins", {{"n", std::to_string(row.score)}}) : std::to_string(row.score), {}, {}, {},
                               row.family});
    }
    if (model_) {
        model_.DirtyVariable("leader_chips");
        model_.DirtyVariable("leader_rows");
    }
}

void LotScreen::refreshLudo() {
    ludoCells_.assign(225, BankRow{});
    for (int r = 0; r < 15; ++r) {
        for (int c = 0; c < 15; ++c) {
            BankRow& cell = ludoCells_[static_cast<size_t>(r * 15 + c)];
            cell.id = std::to_string(r * 15 + c);
            const bool top = r < 6, bottom = r > 8, left = c < 6, right = c > 8;
            if (top && left) cell.action = "r";
            else if (top && right) cell.action = "g";
            else if (bottom && right) cell.action = "y";
            else if (bottom && left) cell.action = "b";
            else if (r >= 6 && r <= 8 && c >= 6 && c <= 8) cell.action = "center";
            else cell.action = "track";
        }
    }
    for (int cell = 0; cell < sim::Ludo::kTrack; ++cell) {
        // Cases protégées : départs (colorés) et étoiles.
        for (int p = 0; p < 4; ++p) {
            const auto [r, c] = sim::Ludo::cell(p, 0, (cell - p * 13 + 52) % 52);
            if (sim::Ludo::absolute(p, (cell - p * 13 + 52) % 52) != cell) continue;
            if (cell % 13 == 0 && cell / 13 == p) ludoCells_[static_cast<size_t>(r * 15 + c)].action = std::string("track ") + kLudoColor[p];
            else if (sim::Ludo::safe(cell) && cell % 13 == 8) ludoCells_[static_cast<size_t>(r * 15 + c)].action = "track safe";
            break;
        }
    }
    for (int p = 0; p < 4; ++p) {
        for (int k = 51; k < 56; ++k) {
            const auto [r, c] = sim::Ludo::cell(p, 0, k);
            ludoCells_[static_cast<size_t>(r * 15 + c)].action = std::string("track ") + kLudoColor[p];
        }
    }
    const std::vector<int> movable = ludo_.turn() == 0 ? ludo_.movable() : std::vector<int>{};
    for (int p = 0; p < ludo_.players(); ++p) {
        for (int t = 0; t < 4; ++t) {
            const auto [r, c] = sim::Ludo::cell(p, t, ludo_.pos(p, t));
            BankRow& cell = ludoCells_[static_cast<size_t>(r * 15 + c)];
            const int already = cell.title.empty() ? 0 : std::max(1, std::atoi(cell.title.c_str()));
            cell.title = already > 0 ? std::to_string(already + 1) : std::string("●");
            if (already == 0) cell.action += std::string(" p") + kLudoColor[p];
            if (p == 0 && std::ranges::find(movable, t) != movable.end() && cell.action.find(" can") == std::string::npos) cell.action += " can";
        }
    }
    for (BankRow& cell : ludoCells_) {
        if (cell.title == "●") cell.title = std::string();
    }
    ludoPlayers_.clear();
    for (int p = 0; p < ludo_.players(); ++p) {
        int home = 0;
        for (int t = 0; t < 4; ++t) home += ludo_.pos(p, t) == sim::Ludo::kHome ? 1 : 0;
        ludoPlayers_.push_back({std::to_string(p), {}, p < static_cast<int>(ludoNames_.size()) ? ludoNames_[static_cast<size_t>(p)] : std::string(), {},
                                std::to_string(home) + "/4", {}, {}, {}, ludo_.turn() == p && !ludo_.over()});
    }
    ludoDice_ = ludo_.dice() > 0 ? std::to_string(ludo_.dice()) : std::string("·");
    ludoOver_ = ludo_.over();
    ludoCanRoll_ = !ludoOver_ && ludo_.turn() == 0 && !ludo_.rolled();
    const std::string who = ludo_.turn() < static_cast<int>(ludoNames_.size()) ? ludoNames_[static_cast<size_t>(ludo_.turn())] : std::string();
    ludoStatus_ = ludoOver_ ? (ludo_.winner() == 0 ? i18n::tr("ludo.won") : i18n::tr("ludo.lost", {{"name", ludoNames_[static_cast<size_t>(ludo_.winner())]}}))
                  : ludo_.turn() != 0 ? i18n::tr("ludo.their_turn", {{"name", who}})
                  : ludo_.rolled()    ? i18n::tr("ludo.pick")
                                      : i18n::tr("ludo.your_turn");
    if (model_) {
        for (const char* v : {"ludo_cells", "ludo_players", "ludo_dice", "ludo_status", "ludo_can_roll", "ludo_over"}) model_.DirtyVariable(v);
    }
}

void LotScreen::refreshPool() {
    poolBalls_.clear();
    poolDots_.clear();
    const auto& balls = pool_.balls();
    for (size_t i = 0; i < balls.size(); ++i) {
        if (balls[i].in) continue;
        const std::string kind = i == 0 ? "cue" : i == 8 ? "black" : i < 8 ? "solid" : "stripe";
        poolBalls_.push_back({std::to_string(i), {}, i == 0 ? std::string() : std::to_string(i), {}, dp(balls[i].y * 100.0f - 3.5f), kind,
                              dp(balls[i].x * 100.0f - 3.5f)});
    }
    poolMyTurn_ = !pool_.over() && pool_.turn() == 0 && !pool_.moving();
    if (poolMyTurn_) {
        for (const auto& [x, y] : pool_.aimLine(poolAngle_, 10)) poolDots_.push_back({{}, {}, {}, {}, dp(y * 100.0f - 1.0f), {}, dp(x * 100.0f - 1.0f)});
    }
    poolPowers_.clear();
    for (const int p : {25, 50, 75, 100}) poolPowers_.push_back({std::to_string(p), std::to_string(p) + " %", std::lround(poolPower_ * 100.0f) == p});
    poolOver_ = pool_.over();
    const auto groupName = [](int g) { return g == 1 ? i18n::tr("pool.solids") : g == 2 ? i18n::tr("pool.stripes") : i18n::tr("pool.open"); };
    poolGroups_ = i18n::tr("pool.groups", {{"me", groupName(pool_.group(0))}, {"cpu", groupName(pool_.group(1))}});
    poolStatus_ = poolOver_ ? i18n::tr(pool_.winner() == 0 ? "pool.won" : "pool.lost")
                  : pool_.moving() ? i18n::tr("pool.rolling")
                  : pool_.turn() == 0 ? i18n::tr(pool_.lastFoul() ? "pool.your_turn_foul" : "pool.your_turn")
                                      : i18n::tr("pool.cpu_turn");
    if (model_) {
        for (const char* v : {"pool_balls", "pool_dots", "pool_powers", "pool_status", "pool_groups", "pool_my_turn", "pool_over"}) model_.DirtyVariable(v);
    }
}

void LotScreen::refreshRun() {
    runThings_.clear();
    for (const auto& t : taxiRun_.things()) {
        runThings_.push_back({{}, iconChar(t.client ? "e4d0" : "e112"), {}, {}, dp(t.y * 168.0f), t.client ? "client" : "car",
                              dp(13.0f + static_cast<float>(t.lane) * 66.0f)});
    }
    runTaxiLeft_ = dp(13.0f + static_cast<float>(taxiRun_.lane()) * 66.0f);
    runScore_ = i18n::tr("run.score", {{"score", std::to_string(taxiRun_.score())}, {"clients", std::to_string(taxiRun_.clients())}});
    runBest_ = i18n::tr("run.best", {{"best", std::to_string(save_.value("games", nlohmann::json::object()).value("taxi", nlohmann::json::object()).value("best", 0))}});
    runOver_ = taxiRun_.over();
    runRunning_ = taxiRun_.running();
    if (model_) {
        for (const char* v : {"run_things", "run_taxi_left", "run_score", "run_best", "run_over", "run_running"}) model_.DirtyVariable(v);
    }
}

void LotScreen::refreshWords() {
    wordCells_.clear();
    wordList_.clear();
    for (int r = 0; r < words_.size(); ++r) {
        for (int c = 0; c < words_.size(); ++c) {
            const int idx = r * words_.size() + c;
            wordCells_.push_back({std::to_string(idx), {}, std::string(1, words_.at(r, c)), {}, {},
                                  idx == wordPick_ ? "pick" : words_.inFound(r, c) ? "found" : ""});
        }
    }
    for (const auto& p : words_.placed()) wordList_.push_back({{}, {}, p.word, {}, {}, {}, {}, {}, p.found});
    wordsDone_ = words_.done();
    wordsStatus_ = wordsDone_ ? i18n::tr("words.done", {{"seconds", std::to_string(static_cast<int>(wordsTime_))}})
                              : i18n::tr("words.progress", {{"n", std::to_string(words_.foundCount())}, {"total", std::to_string(words_.placed().size())}});
    if (model_) {
        for (const char* v : {"word_cells", "word_list", "words_theme", "words_status", "words_done"}) model_.DirtyVariable(v);
    }
}

void LotScreen::gameAction(const std::string& action, const std::string& arg) {
    if (action == "open") {
        if (arg == "ludo") {
            // Le personnage choisi (rouge) contre trois adversaires joués par l'ordinateur (vert, jaune, bleu) : ils
            // portent son nom, pas celui de la famille.
            ludo_ = sim::Ludo(4);
            ludoWait_ = 0.0f;
            ludoCounted_ = false;
            ludoNames_ = {live_ ? live_->name(live_->selected()) : i18n::tr("games.you")};
            for (int k = 1; ludoNames_.size() < 4; ++k) ludoNames_.push_back(i18n::tr("games.cpu_n", {{"n", std::to_string(k)}}));
        } else if (arg == "pool") {
            pool_ = sim::Billiards();
            poolAngle_ = 0.0f;
            poolWait_ = 0.0f;
            poolCounted_ = false;
        } else if (arg == "run") {
            taxiRun_ = sim::TaxiRun();
            runCounted_ = false;
        } else if (arg == "words") {
            if (wordTuning_.themes.empty()) return;
            const sim::WordList& theme = wordTuning_.themes[msgRng_() % wordTuning_.themes.size()];
            const bool en = i18n::current().language() == "en";
            words_.generate(en ? theme.en : theme.fr, wordTuning_.size, wordTuning_.words, msgRng_);
            wordsTheme_ = i18n::tr("words.theme." + theme.id);
            wordPick_ = -1;
            wordsTime_ = 0.0f;
            wordsCounted_ = false;
        } else if (arg == "leaders") {
            phoneApp_ = arg;
            refreshPhone();
            return;
        }
        phoneApp_ = arg;
        startPhoneGame();
        refreshPhone();
        return;
    }
    if (action == "ludo_roll" && ludo_.turn() == 0 && !ludo_.rolled() && !ludo_.over()) {
        ludo_.roll(msgRng_);
        ludoWait_ = 0.0f;
    } else if (action == "ludo_cell" && ludo_.turn() == 0 && ludo_.rolled()) {
        const int idx = std::stoi(arg);
        for (const int t : ludo_.movable()) {
            const auto [r, c] = sim::Ludo::cell(0, t, ludo_.pos(0, t));
            if (r * 15 + c == idx) {
                ludo_.move(t);
                ludoWait_ = 0.0f;
                break;
            }
        }
        if (ludo_.over() && !ludoCounted_) {
            ludoCounted_ = true;
            finishGame("ludo", ludo_.winner() == 0, ludo_.winner() == 0 ? 1 : 0);
        }
    } else if (action == "pool_aim") {
        poolAngle_ += static_cast<float>(std::stoi(arg)) * 3.14159265f / 180.0f;
    } else if (action == "pool_power") {
        poolPower_ = static_cast<float>(std::stoi(arg)) / 100.0f;
    } else if (action == "pool_shoot" && pool_.turn() == 0) {
        pool_.shoot(poolAngle_, poolPower_);
    } else if (action == "run_start") {
        taxiRun_.start();
        runCounted_ = false;
    } else if (action == "run_steer") {
        taxiRun_.steer(std::stoi(arg));
    } else if (action == "word_cell" && !words_.done()) {
        const int idx = std::stoi(arg);
        if (wordPick_ < 0) {
            wordPick_ = idx;
        } else {
            const int n = words_.size();
            words_.select(wordPick_ / n, wordPick_ % n, idx / n, idx % n);
            wordPick_ = -1;
            if (words_.done() && !wordsCounted_) {
                wordsCounted_ = true;
                finishGame("words", true, std::max(100, 1000 - static_cast<int>(wordsTime_) * 3));
            }
        }
    } else if (action == "cat") {
        gamesCat_ = arg;
        refreshGames();
        return;
    } else if (action == "leader_game") {
        leaderGame_ = arg;
    } else {
        return;
    }
    refreshPhone();
}

void LotScreen::tickMoreGames(float realSeconds) {
    if (!phoneOpen_) return;
    if (phoneApp_ == "ludo" && !ludo_.over() && ludo_.turn() != 0) {
        // Les autres joueurs : lancer, puis jouer leur meilleur pion, avec un petit temps entre les deux.
        ludoWait_ += realSeconds;
        if (ludoWait_ < 0.7f) return;
        ludoWait_ = 0.0f;
        if (!ludo_.rolled()) ludo_.roll(msgRng_);
        else if (const int t = ludo_.bestToken(); t >= 0) ludo_.move(t);
        if (ludo_.over() && !ludoCounted_) {
            ludoCounted_ = true;
            finishGame("ludo", false, 0);
        }
        refreshLudo();
    } else if (phoneApp_ == "pool") {
        if (pool_.moving() || (!pool_.over() && pool_.turn() == 1)) {
            if (pool_.moving()) {
                pool_.update(realSeconds);
            } else {
                poolWait_ += realSeconds;
                if (poolWait_ >= 1.0f) {
                    poolWait_ = 0.0f;
                    const auto [angle, power] = pool_.aiShot(msgRng_, 0.035f);
                    pool_.shoot(angle, power);
                }
            }
            if (pool_.over() && !poolCounted_) {
                poolCounted_ = true;
                finishGame("billiards", pool_.winner() == 0, pool_.winner() == 0 ? 1 : 0);
            }
            refreshPool();
        }
    } else if (phoneApp_ == "run" && taxiRun_.running()) {
        taxiRun_.update(realSeconds, msgRng_);
        if (taxiRun_.over() && !runCounted_) {
            runCounted_ = true;
            finishGame("taxi", taxiRun_.score() >= 1000, taxiRun_.score());
        }
        refreshRun();
    } else if (phoneApp_ == "words" && !words_.done()) {
        const int before = static_cast<int>(wordsTime_);
        wordsTime_ += realSeconds;
        if (static_cast<int>(wordsTime_) != before) refreshWords();
    }
}

} // namespace afl::game
