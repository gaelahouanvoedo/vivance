// Tests du recrutement (appli Emploi) : compétences exigées, diplômes et certificats, échelon d'arrivée, réponse différée
// aux heures de bureau, une seule embauche à la fois ; cours du soir (sans bac, conflit avec le travail, compétence qui
// monte à chaque séance, diplôme de formation).
#include "sim/Recruiting.hpp"

#include <cstdio>
#include <filesystem>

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
constexpr long long kDay = 24 * 60;
} // namespace

int main() {
    const std::filesystem::path root(AFL_SOURCE_DIR);
    const Careers careers = Careers::load(root / "data" / "tuning" / "careers.xml");
    const SchoolTuning school = SchoolTuning::load(root);
    const CourseTuning courses = CourseTuning::load(root / "data" / "tuning" / "courses.xml");
    const Career* office = careers.find("employe_bureau");
    const Career* market = careers.find("vendeur_marche");
    CHECK(office && market);
    CHECK(office->required.at("office") == 3);
    CHECK(market->required.empty());
    CHECK(careers.hiring.open == 8 * 60 && careers.hiring.close == 18 * 60);

    // ------------------------------------------------ compétences, diplômes, certificats
    nlohmann::json m = {{"uid", "sim-1"}, {"first_name", "Awa"}, {"age", "adult"}};
    Assessment a = assess(m, *office, school, courses);
    CHECK(!a.qualified);
    CHECK(a.gaps.size() == 1 && a.gaps[0].skill == "office" && a.gaps[0].need == 3 && a.gaps[0].have == 0);
    CHECK(assess(m, *market, school, courses).qualified);                          // ouvert à tous
    CHECK(assess(m, *market, school, courses).via == "open");
    m["skills"] = {{"office", 3}};
    a = assess(m, *office, school, courses);
    CHECK(a.qualified && a.via == "skills" && a.startLevel == 0);
    m["skills"] = {{"office", 1}};
    m["courses"] = {{"bureau", {{"done", 5}, {"certified", true}}}};             // certificat des Cours de Lilas
    a = assess(m, *office, school, courses);
    CHECK(a.qualified && a.via == "certificate" && a.startLevel == 1);
    m.erase("courses");
    m["diplomas"] = nlohmann::json::array({{{"id", "formation_gestion"}}});       // formation du soir
    a = assess(m, *office, school, courses);
    CHECK(a.qualified && a.via == "training" && a.startLevel == 1);
    m["diplomas"].push_back({{"id", "licence_gestion"}});                         // licence
    a = assess(m, *office, school, courses);
    CHECK(a.qualified && a.via == "degree" && a.startLevel == 2);

    // ------------------------------------------------ candidature et réponse différée
    nlohmann::json save = {{"sims", nlohmann::json::array()}};
    nlohmann::json n = {{"uid", "sim-2"}, {"first_name", "Kofi"}, {"age", "adult"}};
    const long long sentAt = 2 * kDay + 10 * 60;                                    // jour 3, 10 h
    CHECK(sendApplication(n, *office, careers.hiring, sentAt) == ApplyResult::Sent);
    CHECK(sendApplication(n, *office, careers.hiring, sentAt) == ApplyResult::AlreadyPending);
    CHECK(pendingFor(n, "employe_bureau"));
    const long long answerAt = n["applications"][0]["answer"].get<long long>();
    CHECK(answerAt >= sentAt + careers.hiring.answerMin * 60);
    const long long minute = answerAt % kDay;
    CHECK(minute >= careers.hiring.open && minute < careers.hiring.close);       // aux heures de bureau
    nlohmann::json teen = {{"uid", "sim-3"}, {"age", "teen"}};
    CHECK(sendApplication(teen, *office, careers.hiring, sentAt) == ApplyResult::NotAdmitted);
    CHECK(sendApplication(n, *market, careers.hiring, sentAt + 1) == ApplyResult::Sent);
    save["sims"].push_back(n);
    CHECK(dueAnswers(save, careers, school, courses, sentAt + 60).empty());       // trop tôt
    const auto answers = dueAnswers(save, careers, school, courses, sentAt + 3 * kDay);
    // Bureau : refusé (aucune compétence) ; marché : embauché ; rien d'autre en attente.
    CHECK(answers.size() == 2);
    bool refused = false, hired = false;
    for (const Answer& r : answers) {
        if (r.career == "employe_bureau") refused = !r.accepted && r.gaps.size() == 1;
        if (r.career == "vendeur_marche") hired = r.accepted;
    }
    CHECK(refused && hired);
    CHECK(save["sims"][0]["applications"][0]["status"] == "rejected");
    CHECK(save["sims"][0]["applications"][1]["status"] == "accepted");
    CHECK(dueAnswers(save, careers, school, courses, sentAt + 4 * kDay).empty());  // une seule réponse par candidature
    // Une réponse arrivée la nuit est reportée à l'ouverture.
    const long long late = answerTime(careers.hiring, 2 * kDay + 17 * 60 + 30, "x");
    CHECK(late % kDay >= careers.hiring.open && late % kDay < careers.hiring.close);

    // ------------------------------------------------ cours du soir
    const Establishment* evening = eveningFor(school, "adult");
    CHECK(evening && evening->evening && evening->university);
    CHECK(school.forAge("adult", true) == nullptr);                               // l'université du jour : jeunes adultes
    nlohmann::json p = {{"uid", "sim-4"}, {"first_name", "Ama"}, {"age", "adult"}};
    CHECK(startStudies(p, school, "gestion", 5, true, 22 * 60) == StudyResult::WorkClash);   // travaille jusqu'à 22 h
    CHECK(startStudies(p, school, "gestion", 5, true, 17 * 60) == StudyResult::Done);        // sans bac, après le travail
    CHECK(establishmentOf(p, school) == evening);
    const Major* gestion = school.major("gestion");
    CHECK(gestion && gestion->skill == "office");
    const int total = studyDaysFor(*gestion, *evening);
    CHECK(total > gestion->weeks * 5);                                            // séances plus courtes : plus de semaines
    for (int d = 0; d < 12; ++d) endSchoolDay(p, school, {}, 10 + d);
    CHECK(p["skills"].value("office", 0) >= 3);                                   // la compétence monte à chaque séance
    CHECK(assess(p, *office, school, courses).qualified);
    p["school"]["study_days"] = total;
    p["school"]["average"] = 14.0f;
    const auto degree = graduate(p, school, 40);
    CHECK(degree && degree->passed);
    CHECK(hasDiploma(p, "formation_gestion"));
    CHECK(startLevelFor(p, school, "employe_bureau") == 1);

    if (failures == 0) std::printf("recrutement : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
