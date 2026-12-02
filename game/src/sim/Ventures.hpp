#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// ================================================================== Mon entreprise
// Une entreprise du joueur a son propre compte (save["companies"][i]["cash"]) ; l'argent qui va et vient entre le
// gérant et l'entreprise passe par le registre (genre « entreprise »). Chaque soir à 20 h, les clients passent :
// chiffre d'affaires selon le secteur, le prix, la réputation, le stock, les employés, le jour, la saison et la
// présence du gérant ; puis les charges (marchandises, salaires, loyer du local). Réglages : data/tuning/business.xml.
struct Sector {
    std::string id, icon;
    long long start = 300000;      // coût de départ (premier local, premier stock), payé par le gérant
    long long daily = 25000;       // ventes d'une journée moyenne (niveau 1)
    double goods = 0.5;            // part des ventes qui part en marchandises
    long long rent = 15000;        // loyer du local par semaine
    double rainy = 1.0;            // ventes pendant la saison des pluies (x)
};
struct BusinessTuning {
    long long registerFee = 50000;
    long long employeeWeekly = 25000;
    int maxEmployees = 5;
    long long adsCost = 20000;     // une semaine de publicité
    long long restockCost = 50000; // 50 unités de stock
    long long expandBase = 1000000;
    int bankruptDays = 5;
    std::vector<Sector> sectors;
    static BusinessTuning load(const std::filesystem::path& file);
    const Sector* sector(const std::string& id) const;
};
enum class BizResult { Done, InsufficientFunds, Invalid, Limit };
BizResult foundCompany(nlohmann::json& save, const BusinessTuning& tuning, const std::string& owner, const std::string& name,
                       const std::string& sector, long long day, const std::string& txId);
// Actions du gérant sur l'entreprise d'indice index.
BizResult setPrice(nlohmann::json& save, size_t index, const std::string& level);        // low, normal, high
BizResult restock(nlohmann::json& save, const BusinessTuning& tuning, size_t index);
BizResult hireEmployee(nlohmann::json& save, const BusinessTuning& tuning, size_t index, int delta);
BizResult advertise(nlohmann::json& save, const BusinessTuning& tuning, size_t index);
BizResult expand(nlohmann::json& save, const BusinessTuning& tuning, size_t index);
BizResult moveMoney(nlohmann::json& save, size_t index, long long amount, const std::string& txId);   // > 0 : vers le gérant
void workedToday(nlohmann::json& save, size_t index, long long day);                                   // le gérant y a travaillé
struct DayReport {
    size_t index = 0;
    long long revenue = 0, costs = 0;
    bool bankrupt = false;
};
// Les ventes du jour (une fois par jour et par entreprise). rainy : saison des pluies ; weekend : samedi ou dimanche.
std::vector<DayReport> businessDay(nlohmann::json& save, const BusinessTuning& tuning, long long day, bool rainy, bool weekend,
                                   std::mt19937& rng);
long long companyValue(const nlohmann::json& company, const BusinessTuning& tuning);

// ================================================================== Formations (e-learning)
struct Course {
    std::string id, icon, skill, career;   // career : métier qu'un certificat fait monter
    int lessons = 5;
    long long price = 2000;                 // par leçon
    std::vector<std::string> questions;     // identifiants des questions (course.<id>.<q>.q / .a1..a4, a1 juste)
};
struct CourseTuning {
    std::vector<Course> courses;
    int perDay = 2;
    int quiz = 7;
    int pass = 5;
    int minutes = 45;
    float skillGain = 0.5f;   // compétence gagnée par leçon réussie (sur 10)
    static CourseTuning load(const std::filesystem::path& file);
    const Course* find(const std::string& id) const;
};
int lessonsDone(const nlohmann::json& member, const std::string& course);
bool certified(const nlohmann::json& member, const std::string& course);
int lessonsToday(const nlohmann::json& member, long long day);
int skill(const nlohmann::json& member, const std::string& skill);
// Questions d'une leçon (tirées dans la réserve du cours).
std::vector<std::string> lessonQuiz(const CourseTuning& tuning, const Course& course, std::mt19937& rng);
enum class LessonResult { Passed, Failed, Certified, DailyLimit, AlreadyCertified };
// Le quiz d'une leçon est fini avec score bonnes réponses : leçon validée (compétence +1) ou à refaire.
LessonResult finishLesson(nlohmann::json& member, const CourseTuning& tuning, const Course& course, int score, long long day);

// ================================================================== Fortunes de Lilas
struct FortuneRow {
    std::string uid, name, role, home;
    long long worth = 0;
    int level = 1;            // niveau d'après la fortune (1..50)
    bool family = false;
};
// Fortunes : celle des habitants et du personnel est leur vraie fortune nette (sim::residentWorth, sim/CityEconomy).
int fortuneLevel(long long worth);
std::vector<FortuneRow> rankFortunes(std::vector<FortuneRow> rows);

} // namespace afl::game::sim
