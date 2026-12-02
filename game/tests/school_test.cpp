// Tests de l'école : vrai tuning (data/tuning/school.xml), inscription automatique par âge, journée de classe avec
// l'horloge (départ, classe, fin ; mercredi après-midi libre ; vacances), notes et devoirs, bulletin du vendredi et
// convocation, absences (maladie, cours séché), examens et mentions, université et licence, frais (rentrée, mois,
// renvoi jusqu'au paiement), une seule fois même quand une minute est rejouée (rechargement).
#include "sim/Aging.hpp"
#include "sim/Careers.hpp"
#include "sim/GameClock.hpp"
#include "sim/Ledger.hpp"
#include "sim/School.hpp"
#include "sim/TimeSession.hpp"

#include <algorithm>
#include <cstdio>
#include <random>

using namespace afl::game::sim;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

const AgingTuning kAging;
const Careers kCareers;

long long hm(long long day, int h, int m = 0) { return (day - 1) * GameClock::kMinutesPerDay + h * 60 + m; }

void runUntil(TimeSession& session, long long minute, std::vector<TimeSession::Notice>* notices = nullptr) {
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> frame(1.0 / 60.0, 1.0 / 20.0);
    while (session.clock().totalMinutes() < minute) {
        session.tick(frame(rng) * 60.0);
        for (auto& n : session.takeNotices()) {
            if (notices) notices->push_back(n);
        }
    }
}

int count(const std::vector<TimeSession::Notice>& notices, const std::string& kind) {
    return static_cast<int>(std::ranges::count_if(notices, [&](const auto& n) { return n.kind == kind; }));
}

nlohmann::json family(long long money) {
    return {{"money", money},
            {"sims", nlohmann::json::array({{{"first_name", "Awa"}, {"age", "adult"}, {"funds_share", 10}},
                                            // Enfant depuis peu (jour 20 de l'enfance pas encore commencé) : il reste
                                            // à l'école tout le test ; le passage d'âge a son propre test.
                                            {{"first_name", "Kofi"}, {"age", "child"}, {"age_since_day", 20}, {"traits", {"bookworm"}}}})}};
}

TimeTuning earlyMorning() {
    TimeTuning t;
    t.startHour = 6;  // jour 1 (lundi), avant le départ pour l'école
    return t;
}

} // namespace

int main() {
    const SchoolTuning tuning = SchoolTuning::load(AFL_SOURCE_DIR);
    CHECK(tuning.forAge("child") && tuning.forAge("child")->id == "ecole");
    CHECK(tuning.forAge("teen") && tuning.forAge("teen")->id == "college");
    CHECK(!tuning.forAge("young_adult"));  // l'université : seulement sur inscription
    CHECK(tuning.forAge("young_adult", true) && tuning.forAge("young_adult", true)->university);
    CHECK(!tuning.forAge("baby") && !tuning.forAge("adult"));
    const Establishment& ecole = *tuning.establishment("ecole");
    CHECK(ecole.endOn(2) == 12 * 60 && ecole.endOn(0) == 15 * 60);  // mercredi après-midi libre

    // --- Calendrier : jour 1 = novembre (weather.xml) ; décembre (jours 8 à 14) : vacances de fin d'année.
    CHECK(tuning.climateMonth(1) == 11 && tuning.climateMonth(8) == 12 && tuning.climateMonth(15) == 1);
    CHECK(!tuning.holiday(1) && tuning.holiday(8) && !tuning.holiday(15));
    CHECK(tuning.schoolYear(15) == tuning.schoolYear(1) + 1);                 // janvier : rentrée (année scolaire mauricienne)
    CHECK(tuning.schoolYear(15) == tuning.schoolYear(7 * 12));                // janvier -> novembre : même année

    // --- Inscription automatique selon l'âge.
    {
        nlohmann::json kid{{"age", "child"}, {"uid", "k"}};
        CHECK(enrollForAge(kid, tuning, 1) && kid["school"]["place"] == "ecole");
        CHECK(!enrollForAge(kid, tuning, 2));  // déjà inscrit
        kid["school"]["canteen"] = true;
        kid["age"] = "teen";
        CHECK(enrollForAge(kid, tuning, 30) && kid["school"]["place"] == "college" && kid["school"]["canteen"] == true);
        kid["age"] = "young_adult";
        CHECK(enrollForAge(kid, tuning, 60) && !enrolled(kid));  // fin du collège
        nlohmann::json baby{{"age", "baby"}};
        CHECK(!enrollForAge(baby, tuning, 1) && !enrolled(baby));
    }

    // --- Activité périscolaire : après la classe, l'élève y reste (football : 90 minutes), puis rentre.
    {
        nlohmann::json sport = family(500000);
        TimeSession session(sport, earlyMorning(), kCareers, kAging);
        session.attachSchool(tuning);
        sport["sims"][1]["school"]["activity"] = "football";
        std::vector<TimeSession::Notice> seen;
        runUntil(session, hm(1, 15, 1), &seen);
        CHECK(count(seen, "school_activity") == 1 && count(seen, "school_end") == 0);   // fin de la classe : au foot
        runUntil(session, hm(1, 16, 20), &seen);
        CHECK(count(seen, "school_end") == 0);
        runUntil(session, hm(1, 16, 31), &seen);
        CHECK(count(seen, "school_end") == 1 && !sport["sims"][1].contains("activity_until"));   // 15 h + 90 min : il rentre
    }

    // --- Une semaine d'école avec l'horloge.
    nlohmann::json save = family(500000);
    std::vector<TimeSession::Notice> notices;
    {
        TimeSession session(save, earlyMorning(), kCareers, kAging);
        session.attachSchool(tuning);
        auto& kofi = save["sims"][1];
        CHECK(enrolled(kofi) && kofi["school"]["place"] == "ecole");
        CHECK(!enrolled(save["sims"][0]));
        // Frais de la rentrée payés à l'inscription : scolarité + fournitures + uniforme.
        CHECK(kofi["school"].value("paid_year", -1000LL) == tuning.schoolYear(1));
        CHECK(balance(save, billPayer(save)) == 500000 - (15000 + 15000 + 12000));
        for (auto& n : session.takeNotices()) notices.push_back(n);
        CHECK(count(notices, "school_fees") == 1);

        runUntil(session, hm(1, 7, 45), &notices);  // départ 20 min avant 8 h
        CHECK(count(notices, "school_leave") == 1);
        runUntil(session, hm(1, 8, 1), &notices);
        CHECK(kofi.value("at_school", false) && count(notices, "school_start") == 1);
        runUntil(session, hm(1, 15, 1), &notices);
        CHECK(!kofi.value("at_school", true) && count(notices, "school_end") == 1);
        CHECK(homeworkPending(kofi) && kofi["school"]["homework"]["due"] == 2);
        const float afterMonday = kofi["school"]["average"].get<float>();
        // Devoirs faits avec un parent : la journée du mardi est meilleure que sans.
        CHECK(doHomework(kofi, tuning, true) && !homeworkPending(kofi));
        CHECK(!doHomework(kofi, tuning, false));
        runUntil(session, hm(2, 15, 1), &notices);
        const float tuesdayGrade = kofi["school"]["last_grade"].get<float>();
        CHECK(tuesdayGrade > afterMonday);
        // Mardi soir : pas de devoirs ; mercredi : la classe finit à midi.
        runUntil(session, hm(3, 12, 1), &notices);
        CHECK(count(notices, "school_end") == 3 && !kofi.value("at_school", true));
        CHECK(kofi["school"]["last_grade"].get<float>() < tuesdayGrade);  // devoirs pas faits
        // Jeudi : malade (absence excusée) : pas de départ, pas de note.
        CHECK(planAbsence(kofi, tuning, "sick", 4) == AbsenceResult::Done);
        CHECK(planAbsence(kofi, tuning, "sick", 4) == AbsenceResult::AlreadyAbsent);
        CHECK(planAbsence(kofi, tuning, "sick", 6) == AbsenceResult::NoClass);  // samedi
        runUntil(session, hm(4, 16), &notices);
        CHECK(count(notices, "school_leave") == 3);
        // Vendredi 17 h : bulletin.
        runUntil(session, hm(5, 17, 5), &notices);
        CHECK(count(notices, "school_report") == 1);
        CHECK(kofi["school"]["report"]["rank"].get<int>() >= 1);
        // Week-end : pas d'école ; décembre : vacances.
        runUntil(session, hm(8, 9), &notices);
        CHECK(count(notices, "school_leave") == 4);
        CHECK(count(notices, "school_holidays") == 1);
        runUntil(session, hm(15, 9), &notices);
        CHECK(count(notices, "school_back") == 1);
        CHECK(count(notices, "school_leave") == 5);  // reprise le lundi 15
    }

    // --- Rechargement au milieu de la journée : la fin de classe n'est comptée qu'une fois.
    {
        nlohmann::json reload = save;
        TimeSession a(reload, earlyMorning(), kCareers, kAging);
        a.attachSchool(tuning);
        std::vector<TimeSession::Notice> seen;
        runUntil(a, hm(15, 15, 1), &seen);
        const float average = reload["sims"][1]["school"]["average"].get<float>();
        CHECK(reload["sims"][1]["school"].value("last_day", 0LL) == 15);
        CHECK(endSchoolDay(reload["sims"][1], tuning, {}, 15).average == average);  // déjà comptée : rien ne change
    }

    // --- Cours séché : mauvaise note, absence non excusée ; bulletin et convocation.
    {
        nlohmann::json kid{{"age", "teen"}, {"uid", "t"}};
        enrollForAge(kid, tuning, 1);
        CHECK(planAbsence(kid, tuning, "skip", 1) == AbsenceResult::Done && !attendsOn(kid, tuning, 1));
        const auto skipped = skippedDay(kid, tuning, 1);
        CHECK(skipped.grade == tuning.skip && skipped.average < tuning.start);
        for (int i = 0; i < 40; ++i) kid["school"]["average"] = 6.0f;
        const auto report = weeklyReport(kid, tuning, 5);
        CHECK(report && report->outcome == ReportOutcome::Meeting && report->absences == 1 && report->comment == "poor");
        CHECK(meetingPending(kid));
        CHECK(!weeklyReport(kid, tuning, 5));  // un seul bulletin par jour
        // Convocation non honorée : la moyenne baisse au bulletin suivant.
        kid["school"]["week"] = {{"index", 1}, {"days", 5}, {"absences", 0}};
        const auto next = weeklyReport(kid, tuning, 12);
        CHECK(next && next->average < 6.0f);
        // Honorée : rien.
        kid["school"]["meeting"] = {{"day", 13}, {"done", false}};
        CHECK(attendMeeting(kid) && !meetingPending(kid));
        // Rang : meilleure moyenne, meilleur rang ; tableau d'honneur.
        nlohmann::json good{{"age", "teen"}, {"uid", "g"}};
        enrollForAge(good, tuning, 1);
        good["school"]["average"] = 17.0f;
        good["school"]["week"] = {{"index", 0}, {"days", 5}, {"absences", 0}};
        const auto honor = weeklyReport(good, tuning, 5);
        CHECK(honor && honor->outcome == ReportOutcome::Honor && honor->rank < report->rank && honor->comment == "excellent");
    }

    // --- Examens et mentions ; université et licence.
    {
        nlohmann::json teen{{"age", "teen"}, {"uid", "e"}};
        enrollForAge(teen, tuning, 1);
        teen["school"]["average"] = 15.0f;
        const auto brevet = takeExams(teen, tuning, "teen", true, 7);
        CHECK(brevet.size() == 1 && brevet[0].exam == "brevet" && brevet[0].passed && brevet[0].mention == "good");
        CHECK(takeExams(teen, tuning, "teen", true, 8).empty());  // une seule fois
        const auto bac = takeExams(teen, tuning, "teen", false, 14);
        CHECK(bac.size() == 1 && bac[0].exam == "bac" && bac[0].passed && hasDiploma(teen, "bac"));
        teen["age"] = "young_adult";
        enrollForAge(teen, tuning, 15);
        CHECK(!enrolled(teen));
        CHECK(startStudies(teen, tuning, "inconnue", 15) == StudyResult::UnknownMajor);
        CHECK(startStudies(teen, tuning, "gestion", 15) == StudyResult::Done);
        CHECK(establishmentOf(teen, tuning)->university);
        CHECK(startStudies(teen, tuning, "gestion", 16) == StudyResult::AlreadyStudying);
        // Bourse : bac à 15 de moyenne (seuil 15) : inscription offerte, fournitures payées.
        const auto fees = yearlyFees(teen, tuning, 0);
        CHECK(std::ranges::none_of(fees, [](const Fee& f) { return f.kind == "universite"; }));
        CHECK(std::ranges::any_of(fees, [](const Fee& f) { return f.kind == "fournitures"; }));
        // Licence au bout de 4 semaines de cours (20 jours).
        for (int d = 0; d < 19; ++d) {
            teen["school"]["study_days"] = d;
            CHECK(!graduate(teen, tuning, 20 + d));
        }
        teen["school"]["study_days"] = 20;
        const auto licence = graduate(teen, tuning, 40);
        CHECK(licence && licence->passed && licence->exam == "licence_gestion" && !enrolled(teen));
        CHECK(startLevelFor(teen, tuning, "employe_bureau") == 2 && startLevelFor(teen, tuning, "enseignant") == 0);
        // Diplômes de départ du créateur : master (4e échelon) et doctorat (5e) de la même filière.
        nlohmann::json phd{{"age", "adult"}, {"uid", "d"}, {"diplomas", nlohmann::json::array({{{"id", "doctorat_gestion"}}})}};
        nlohmann::json mast{{"age", "adult"}, {"uid", "m"}, {"diplomas", nlohmann::json::array({{{"id", "master_lettres"}}})}};
        CHECK(startLevelFor(phd, tuning, "employe_bureau") == 4 && startLevelFor(mast, tuning, "enseignant") == 3);

        nlohmann::json weak{{"age", "teen"}, {"uid", "w"}};
        enrollForAge(weak, tuning, 1);
        weak["school"]["average"] = 8.0f;
        const auto failed = takeExams(weak, tuning, "teen", false, 14);
        CHECK(failed.size() == 1 && !failed[0].passed && !hasDiploma(weak, "bac"));
        weak["age"] = "young_adult";
        CHECK(startStudies(weak, tuning, "gestion", 15) == StudyResult::NoBac);
    }

    // --- Argent : options du mois ; famille sans le sou : renvoyé jusqu'au paiement.
    {
        nlohmann::json kid{{"age", "child"}, {"uid", "m"}, {"first_name", "Ama"}};
        enrollForAge(kid, tuning, 1);
        CHECK(monthlyFees(kid, tuning, 1).empty());
        kid["school"]["canteen"] = true;
        kid["school"]["bus"] = true;
        kid["school"]["activity"] = "football";
        const auto monthly = monthlyFees(kid, tuning, 1);
        CHECK(monthly.size() == 3 && monthly[0].id != monthlyFees(kid, tuning, 2)[0].id);  // un identifiant par mois

        nlohmann::json poor = family(1000);
        TimeSession session(poor, earlyMorning(), kCareers, kAging);
        session.attachSchool(tuning);
        auto& kofi = poor["sims"][1];
        CHECK(expelled(kofi) && !attendsOn(kofi, tuning, 1));
        std::vector<TimeSession::Notice> seen = session.takeNotices();
        CHECK(count(seen, "school_unpaid") == 1);
        runUntil(session, hm(1, 9), &seen);
        CHECK(count(seen, "school_leave") == 0);
        // L'argent arrive : réadmis le lendemain matin.
        applyTransaction(poor, {"don-test", "virement", "Aide", "", 100000, billPayer(poor)});
        runUntil(session, hm(2, 9), &seen);
        CHECK(!expelled(kofi) && count(seen, "school_readmitted") == 1 && count(seen, "school_leave") == 1);
        CHECK(count(seen, "school_unpaid") == 1);  // pas relancé en boucle
    }

    // --- Passage d'âge avec l'horloge : certificat d'études en quittant l'enfance, puis le collège.
    {
        nlohmann::json grow = family(500000);
        grow["sims"][1]["age_since_day"] = 1;
        TimeSession session(grow, earlyMorning(), kCareers, kAging);
        session.attachSchool(tuning);
        grow["sims"][1]["school"]["average"] = 13.0f;
        std::vector<TimeSession::Notice> seen;
        runUntil(session, hm(15, 1), &seen);  // 14 jours d'enfance (aging.xml par défaut)
        CHECK(grow["sims"][1]["age"] == "teen");
        CHECK(count(seen, "school_exam_pass") == 1 && hasDiploma(grow["sims"][1], "certificat"));
        CHECK(grow["sims"][1]["school"]["place"] == "college");
    }

    // --- Classes de l'école (CP, CE, CM), cycles du collège, orientation et série du bac, filières de l'université.
    {
        CHECK(tuning.levelsAt("ecole").size() == 3 && tuning.levelsAt("college").size() == 2 && tuning.series.size() == 2);
        CHECK(tuning.majors.size() == 6);
        for (const Major& m : tuning.majors) CHECK(tuning.seriesFor(m.bac) != nullptr);   // chaque filière a sa série de bac
        nlohmann::json kid = {{"first_name", "Lina"}, {"age", "child"}};
        enrollForAge(kid, tuning, 1);
        updateLevel(kid, tuning, 0, 14);
        CHECK(kid["school"]["level"] == "cp");
        updateLevel(kid, tuning, 5, 14);
        CHECK(kid["school"]["level"] == "ce");
        updateLevel(kid, tuning, 13, 14);
        CHECK(kid["school"]["level"] == "cm");
        CHECK(levelStart(tuning, "cp", 14) == 0 && levelStart(tuning, "ce", 14) == 5 && levelStart(tuning, "cm", 14) == 10);
        CHECK(levelStart(tuning, "second_cycle", 14) == 7);

        // Ado : premier cycle, vœu littéraire, orienté au passage ; le bac porte la série.
        nlohmann::json teen = {{"first_name", "Hugo"}, {"age", "teen"}, {"traits", {"geek"}}};
        enrollForAge(teen, tuning, 1);
        CHECK(updateLevel(teen, tuning, 2, 14).empty() && teen["school"]["level"] == "premier_cycle");
        CHECK(orientation(teen, tuning) == "scientifique");   // sans vœu : son trait
        teen["school"]["series_wish"] = "litteraire";
        CHECK(updateLevel(teen, tuning, 7, 14) == "litteraire" && teen["school"]["level"] == "second_cycle");
        CHECK(updateLevel(teen, tuning, 8, 14).empty());     // orienté une seule fois
        teen["school"]["average"] = 13.0f;
        takeExams(teen, tuning, "teen", false, 30);
        CHECK(hasDiploma(teen, "bac") && bacSeries(teen) == "litteraire");
        teen["age"] = "young_adult";
        leaveSchool(teen);
        CHECK(startStudies(teen, tuning, "sciences", 31) == StudyResult::WrongSeries);
        CHECK(startStudies(teen, tuning, "lettres", 31) == StudyResult::Done);

        // Créateur : un enfant créé en CM a déjà passé ces jours dans l'enfance.
        nlohmann::json made = family(500000);
        made["sims"][1].erase("age_since_day");
        made["sims"][1]["start_level"] = "cm";
        TimeSession session(made, earlyMorning(), kCareers, kAging);
        session.attachSchool(tuning);
        CHECK(made["sims"][1]["school"]["level"] == "cm" && !made["sims"][1].contains("start_level"));
    }

    if (failures == 0) std::printf("école : tout est bon\n");
    return failures == 0 ? 0 : 1;
}
