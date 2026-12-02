#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// École, collège et université (data/tuning/school.xml, plan : docs/plan-ecole.md). Logique pure : l'état de chaque
// élève est dans la sauvegarde (save["sims"][i]["school"], ["diplomas"], ["skills"]["studies"]), les journées sont
// déclenchées par l'horloge (TimeSession) et l'argent passe par le registre des transactions (Ledger).

struct Establishment {
    std::string id;
    std::string lot;                 // parcelle de la ville (neighborhoods.xml)
    std::vector<std::string> ages;   // âges qui y vont
    int start = 8 * 60;              // minutes depuis minuit
    int end = 15 * 60;
    int halfEnd = 12 * 60;           // fin de la classe les demi-journées
    unsigned days = 0b0011111;       // bits : lundi = 0 ... dimanche = 6
    unsigned halfDays = 0;           // demi-journées (mercredi après-midi libre)
    int commute = 20;                // minutes : départ ce temps avant la classe
    bool university = false;         // inscription volontaire (bac exigé), filières
    bool evening = false;            // cours du soir (formation continue) : sans bac, diplôme « formation_<filière> »
    float weeksFactor = 1.0f;        // durée d'une filière ici (x semaines de la filière) : séances plus courtes le soir
    float feeFactor = 1.0f;          // frais d'une filière ici (x frais de la filière)
    std::string icon;
    std::map<std::string, float> needs;  // effets sur les besoins en classe (points par heure)
    bool admits(const std::string& age) const;
    int endOn(int weekday) const { return (halfDays >> weekday) & 1u ? halfEnd : end; }
    bool opensOn(int weekday) const { return (days >> weekday) & 1u; }
};

struct SchoolFormula {
    std::string id;
    long long fee = 0;   // frais de l'année (rentrée)
    float bonus = 0.0f;  // note en plus chaque jour
};

struct SchoolEffort {
    std::string id;
    float grade = 0.0f;
    std::map<std::string, float> needs;
};

struct Exam {
    std::string id;
    std::string age;     // âge qu'on quitte (ou à la moitié duquel on le passe)
    bool half = false;   // à la moitié de l'âge (sinon au passage à l'âge suivant)
    float pass = 10.0f;
    std::vector<float> mentions;  // assez bien, bien, très bien
};

struct Activity {
    std::string id;
    std::string lot;
    long long monthly = 0;
    std::string skill;
    std::string icon;
    int minutes = 90;   // durée après la classe (l'élève y est, puis rentre)
};

// Classe (école : CP, CE, CM) ou cycle (collège : premier cycle, second cycle) : l'âge est partagé à parts égales
// entre les niveaux d'un établissement, dans l'ordre. series : on y entre avec une série (orientation).
struct SchoolLevel {
    std::string id;
    std::string place;
    bool series = false;
};

// Série du second cycle (scientifique, littéraire) : celle du bac ; compétence travaillée chaque jour de classe ;
// traits qui y orientent quand l'élève n'a pas fait de vœu.
struct SchoolSeries {
    std::string id;
    std::string skill;
    std::vector<std::string> traits;
};

struct Major {
    std::string id;
    std::string bac;     // série du bac qui y donne accès (vide : toutes)
    std::string career;  // métier dont la licence fait commencer au 3e échelon
    int weeks = 4;
    long long fee = 0;
    std::string skill;   // compétence travaillée à chaque séance (sur 10 : celle que demandent les recruteurs)
};

struct SchoolTuning {
    std::vector<Establishment> establishments;
    std::vector<SchoolFormula> formulas;
    std::vector<SchoolEffort> efforts;
    std::map<std::string, float> traits;
    // Notes
    float start = 12.0f, follow = 0.25f, base = 11.5f, mood = 2.5f, homeworkDone = 1.5f, homeworkMissed = -2.5f;
    float lowNeed = 20.0f, tired = -2.0f, skill = 0.25f, skip = 3.0f, honorAt = 16.0f, warnAt = 8.0f, missedMeeting = -1.5f;
    int classSize = 32;
    // Devoirs
    int homeworkMinutes = 45;
    float helped = 1.5f, skillGain = 0.2f;
    // Bulletin et calendrier
    int reportWeekday = 4, reportHour = 17;
    std::vector<int> holidayMonths;  // mois du calendrier climatique sans classe
    int rentreeMonth = 10;
    int climateDaysPerMonth = 7, climateStartMonth = 11;  // weather.xml
    std::vector<Exam> exams;
    // Coûts
    long long uniform = 0, canteen = 0, bus = 0;
    std::map<std::string, long long> supplies;  // âge -> montant
    std::vector<Activity> activities;
    // Classes, cycles et séries
    std::vector<SchoolLevel> levels;
    std::vector<SchoolSeries> series;
    float seriesSkillGain = 0.1f;   // compétence de la série gagnée par jour de classe (fraction de point sur 10)
    // Université
    float scholarshipAt = 15.0f;
    float majorSkillGain = 0.25f;  // compétence de la filière gagnée par séance (fraction de point sur 10)
    std::vector<Major> majors;

    const Establishment* establishment(const std::string& id) const;
    const Establishment* forAge(const std::string& age, bool university = false) const;
    const SchoolFormula* formula(const std::string& id) const;
    const SchoolEffort* effort(const std::string& id) const;
    const Activity* activity(const std::string& id) const;
    const Major* major(const std::string& id) const;
    const Exam* exam(const std::string& id) const;
    const SchoolSeries* seriesFor(const std::string& id) const;
    const SchoolLevel* level(const std::string& id) const;
    std::vector<const SchoolLevel*> levelsAt(const std::string& place) const;
    // Mois du calendrier climatique (1 à 12) d'un jour de jeu ; vacances ; jour de rentrée (premier jour de classe du
    // mois de rentrée).
    int climateMonth(long long day) const;
    bool holiday(long long day) const;
    long long schoolYear(long long day) const;  // année scolaire (change au mois de rentrée)

    static SchoolTuning load(const std::filesystem::path& root);  // data/tuning/school.xml (+ weather.xml)
};

// ------------------------------------------------------------------ inscription
// Inscrit (ou réinscrit) un élève dans l'établissement de son âge ; sans effet pour les âges sans école. Garde la
// formule et les options (cantine, car, activité). Les jeunes adultes ne vont à l'université que s'ils s'y inscrivent.
// true si l'élève change d'établissement.
bool enrollForAge(nlohmann::json& member, const SchoolTuning& tuning, long long today);
void leaveSchool(nlohmann::json& member);
const Establishment* establishmentOf(const nlohmann::json& member, const SchoolTuning& tuning);
bool enrolled(const nlohmann::json& member);
bool hasDiploma(const nlohmann::json& member, const std::string& id);

// ------------------------------------------------------------------ classes et cycles
// Niveau d'après l'avancée dans l'âge (progress : jours déjà passés dans l'âge, days : durée de l'âge) : met à jour
// school["level"]. En entrant dans un cycle à séries, l'élève est orienté (vœu de la famille, sinon ses traits et ses
// compétences) : school["series"]. Retourne la série donnée ce jour-là (vide sinon).
std::string updateLevel(nlohmann::json& member, const SchoolTuning& tuning, long long progress, int days);
// Jours déjà passés dans l'âge au début de ce niveau (créateur : un enfant créé en CE, un ado en second cycle).
int levelStart(const SchoolTuning& tuning, const std::string& level, int days);
// Série où l'on orienterait l'élève aujourd'hui : son vœu, sinon ses traits, sinon sa meilleure compétence.
std::string orientation(const nlohmann::json& member, const SchoolTuning& tuning);
// Série du bac de l'élève (vide : bac sans série, ou pas de bac).
std::string bacSeries(const nlohmann::json& member);

// Université : inscription dans une filière (bac exigé, de la série de la filière). Frais payés à part (tuitionFor).
enum class StudyResult { Done, NoBac, UnknownMajor, NotAdult, AlreadyStudying, WorkClash, WrongSeries };
// evening : cours du soir (établissement evening de son âge, sans bac). Le métier ne doit pas tomber pendant les cours.
StudyResult startStudies(nlohmann::json& member, const SchoolTuning& tuning, const std::string& major, long long today,
                         bool evening = false, int workEndMinutes = -1);
// Établissement de cours du soir ouvert à cet âge (nullptr sinon).
const Establishment* eveningFor(const SchoolTuning& tuning, const std::string& age);
// Jours de cours d'une filière dans cet établissement (semaines x 5 x facteur du soir).
int studyDaysFor(const Major& major, const Establishment& place);
// Diplôme d'une filière : « licence_<filière> » (université, le jour) ou « formation_<filière> » (cours du soir).
std::string degreeId(const Major& major, const Establishment& place);

// ------------------------------------------------------------------ journées
// Va-t-il en classe ce jour-là ? Inscrit, jour de classe, pas en vacances, pas renvoyé (frais impayés), pas absent.
bool attendsOn(const nlohmann::json& member, const SchoolTuning& tuning, long long day);
// Absence prévue pour un jour : « sick » (excusée) ou « skip » (séchée) ; vide sinon.
std::string absenceOn(const nlohmann::json& member, long long day);
enum class AbsenceResult { Done, NotEnrolled, NoClass, AlreadyAbsent };
AbsenceResult planAbsence(nlohmann::json& member, const SchoolTuning& tuning, const std::string& kind, long long day);
// Humeur au départ (-1 à 1) et besoin le plus bas : retenus pour la note du jour.
void storeDeparture(nlohmann::json& member, float mood, float lowestNeed);

struct SchoolDay {
    float grade = 0.0f;      // note de la journée
    float average = 0.0f;    // nouvelle moyenne
    bool studied = false;    // université : un jour de cours de plus
};
// Fin de journée de classe : note du jour (effort, humeur, devoirs, fatigue, compétence, traits, formule), moyenne,
// devoirs pour le prochain jour de classe. traits : ceux du personnage.
SchoolDay endSchoolDay(nlohmann::json& member, const SchoolTuning& tuning, const std::vector<std::string>& traits,
                       long long day);
// Journée séchée : une mauvaise note et une absence non excusée.
SchoolDay skippedDay(nlohmann::json& member, const SchoolTuning& tuning, long long day);
// Devoirs faits (action « Faire ses devoirs ») ; helped : un adulte a aidé. false s'il n'y en avait pas à faire.
bool doHomework(nlohmann::json& member, const SchoolTuning& tuning, bool helped);
bool homeworkPending(const nlohmann::json& member);

// ------------------------------------------------------------------ bulletin et convocation
enum class ReportOutcome { None, Honor, Meeting };
struct Report {
    float average = 0.0f;
    int rank = 1;
    int days = 0;          // jours de classe de la semaine
    int absences = 0;      // dont séchés
    std::string comment;   // appréciation : excellent, good, fair, weak, poor
    ReportOutcome outcome = ReportOutcome::None;
};
// Bulletin de la semaine (le vendredi) : rang dans la classe, appréciation, tableau d'honneur ou convocation des
// parents (rendez-vous le lendemain). Une convocation précédente non honorée fait baisser la moyenne. Vide si
// l'élève n'a pas eu classe de la semaine.
std::optional<Report> weeklyReport(nlohmann::json& member, const SchoolTuning& tuning, long long day);
// Rendez-vous avec l'enseignant honoré (un parent est allé à l'école).
bool attendMeeting(nlohmann::json& member);
bool meetingPending(const nlohmann::json& member);

// ------------------------------------------------------------------ examens et diplômes
struct ExamResult {
    std::string exam;
    bool passed = false;
    std::string mention;   // vide, « fair », « good », « very_good »
    float average = 0.0f;
};
// Examens dus pour ce passage : at = end, en quittant fromAge ; at = half, à mi-parcours. Chaque examen n'est passé
// qu'une fois. halfway : on est à la moitié de l'âge actuel (examens « half »).
std::vector<ExamResult> takeExams(nlohmann::json& member, const SchoolTuning& tuning, const std::string& age, bool halfway,
                                  long long day);
// Université : la licence, au bout du nombre de semaines de la filière.
std::optional<ExamResult> graduate(nlohmann::json& member, const SchoolTuning& tuning, long long day);
// Échelon de départ d'un métier grâce aux diplômes : 2 avec la licence de la filière, sinon 0.
// Échelon de départ que donne un diplôme pour ce métier : licence -> 3e (2), formation du soir -> 2e (1), sinon 0.
int startLevelFor(const nlohmann::json& member, const SchoolTuning& tuning, const std::string& career);

// ------------------------------------------------------------------ argent
// Ce que coûte la scolarité d'un élève : à la rentrée (frais de la formule, fournitures, uniforme si nouvel
// établissement), et chaque mois (cantine, car, activité). Montants seulement ; le paiement passe par le Ledger.
struct Fee {
    std::string id;      // identifiant de transaction (une seule fois)
    std::string kind;    // scolarite, fournitures, uniforme, cantine, car_scolaire, activite, universite
    std::string label;   // libellé (journal des transactions)
    long long amount = 0;
};
std::vector<Fee> yearlyFees(const nlohmann::json& member, const SchoolTuning& tuning, long long schoolYear);
std::vector<Fee> monthlyFees(const nlohmann::json& member, const SchoolTuning& tuning, long long month);
// Frais payés ou non (renvoyé jusqu'au paiement).
void markPaid(nlohmann::json& member, long long schoolYear);
void markUnpaid(nlohmann::json& member, bool unpaid);
bool expelled(const nlohmann::json& member);

} // namespace afl::game::sim
