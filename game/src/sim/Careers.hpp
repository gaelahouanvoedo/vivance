#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Métier (data/tuning/careers.xml) : horaires, jours travaillés, salaire. Échelle de Dakar, en FCFA.
struct Career {
    std::string id;
    std::string name;
    std::string place;      // parcelle du lieu de travail (identifiant dans neighborhoods.xml)
    int startHour = 9;
    int startMinute = 0;
    int endHour = 17;
    int endMinute = 0;
    unsigned workdays = 0b0011111;  // bits : lundi = 0 ... dimanche = 6
    long long monthlyPay = 0;       // salaire du mois (versé le dernier jour du mois, au prorata des jours travaillés)
    int commute = 30;               // minutes : il quitte la maison ce temps avant le début (trajet en taxi)
    std::map<std::string, float> needs;  // effets sur les besoins au travail (points par heure, en plus de leur baisse)
    std::string icon = "e0ee";           // icône Phosphor (code hexadécimal)
    std::vector<long long> levels;       // salaire mensuel de chaque échelon (le premier : monthlyPay)
    std::vector<std::string> ages = {"young_adult", "adult", "elder"};
    // Compétences exigées à l'embauche (skill -> niveau sur 10) ; vide : métier ouvert à tous (sim/Recruiting).
    std::map<std::string, int> required;
    // Travail sur place (careers.xml <OnSite>, sim/Shift) : le personnage reprend le poste d'un membre du personnel du lieu
    // (slot de townies.xml, « lieu/poste ») et fait le vrai travail du lieu (live/Service.cpp : prendre les commandes,
    // porter les assiettes, débarrasser). Chaque client servi fait la performance du jour ; chaque client parti sans être
    // servi la fait baisser.
    struct OnSite {
        std::string slot;              // poste repris (townies.xml « lieu/poste »)
        std::string anim = "Idle";     // geste au poste (libre, à sa place)
        float gain = 1.0f;             // performance par client servi
        float miss = 1.5f;             // performance perdue par client parti sans être servi
        float latePerHour = 4.0f;      // performance perdue par heure de retard à la prise de poste
        float base = 3.0f;             // performance d'une journée sans aucun client
    };
    std::optional<OnSite> onSite;
    int workdaysIn(long long month, int daysPerMonth) const;  // jours de travail prévus dans ce mois
    int workdaysPerWeek() const;
    long long payAt(int level) const;    // salaire mensuel à cet échelon (borné)
    int topLevel() const { return levels.empty() ? 0 : static_cast<int>(levels.size()) - 1; }
    bool admits(const std::string& age) const;
};

// Progression au travail (careers.xml <Work>) : performance, promotions, avertissements, congés.
struct WorkEffort {
    std::string id;
    float gain = 9.0f;                   // points de performance par journée
    std::map<std::string, float> needs;  // effets en plus sur les besoins (points par heure)
};
struct WorkTuning {
    float startPerformance = 30.0f;
    float promoteAt = 100.0f;
    float afterPromotion = 20.0f;
    float warnBelow = 15.0f;
    int warnings = 3;
    float mood = 8.0f;
    int leaveDays = 2;
    float sickPenalty = 8.0f;
    std::vector<WorkEffort> efforts;
    const WorkEffort* effort(const std::string& id) const;
};

// Recrutement (careers.xml <Hiring>) : on postule, le recruteur répond quelques heures plus tard, aux heures de bureau.
struct HiringTuning {
    int answerMin = 3;        // heures de jeu avant la réponse (au moins)
    int answerMax = 9;        // (au plus)
    int open = 8 * 60;        // heures de bureau des recruteurs (minutes depuis minuit)
    int close = 18 * 60;
    int keep = 8;             // candidatures gardées dans l'historique de chaque personnage
};

struct Careers {
    std::vector<Career> list;
    WorkTuning work;
    HiringTuning hiring;
    const Career* find(const std::string& id) const;
    static Careers load(const std::filesystem::path& file);
};

// ------------------------------------------------------------------ carrière d'un personnage (save["sims"][i])
// member["career"] : {level, performance, warnings, effort, start_day, mood, off: {day, kind}, leave: {month, used}}.
// Embauche : le métier commence le lendemain (start_day), à l'échelon 0, performance de départ.
void hire(nlohmann::json& member, const Career& career, const WorkTuning& work, long long today);
void quitJob(nlohmann::json& member);
int careerLevel(const nlohmann::json& member);
// Travaille-t-il ce jour-là ? Pas avant le jour d'embauche, ni un jour de congé ou d'arrêt maladie.
bool worksOn(const nlohmann::json& member, long long day);
// Jour de congé posé ou d'arrêt maladie (« leave » ou « sick ») pour ce jour-là ; vide sinon.
std::string dayOff(const nlohmann::json& member, long long day);
// Poser un jour de congé (payé, dans la limite du mois) ou se faire porter malade (non payé) pour un jour donné.
enum class DayOffResult { Done, NoJob, NotWorkday, AlreadyOff, NoLeaveLeft };
DayOffResult takeDayOff(nlohmann::json& member, const Career& career, const WorkTuning& work, const std::string& kind,
                        long long day, long long month);
int leaveLeft(const nlohmann::json& member, const WorkTuning& work, long long month);
// Fin de journée : la performance avance selon l'effort et l'humeur au départ (member["career"]["mood"]).
enum class WorkOutcome { None, Promoted, Warned, Fired };
struct WorkdayResult {
    WorkOutcome outcome = WorkOutcome::None;
    float performance = 0.0f;
    int level = 0;
};
WorkdayResult endWorkday(nlohmann::json& member, const Career& career, const WorkTuning& work);
// Un arrêt maladie coûte de la performance (et peut valoir un avertissement).
WorkdayResult sickDay(nlohmann::json& member, const Career& career, const WorkTuning& work);
// Humeur au départ (-1 à 1) d'après l'émotion dominante et les besoins les plus bas.
float workMood(const std::string& emotion, float lowestNeed);

} // namespace afl::game::sim
