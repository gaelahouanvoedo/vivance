#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Besoin (data/tuning/needs.xml) : baisse avec le temps de jeu, comblé par les actions.
struct NeedType {
    std::string id;
    float decay = 5.0f;   // points perdus par heure de jeu
    float weight = 1.0f;  // importance pour l'autonomie
    float start = 80.0f;  // valeur d'un nouveau personnage
    bool interrupts = false;  // vital (vessie, faim, énergie) : presque à zéro, il interrompt toute autre action
    bool autonomous = true;   // faux : le personnage ne s'en occupe jamais seul (c'est au joueur de le faire)
};

struct NeedsTuning {
    std::vector<NeedType> needs;
    float idleMinutes = 6.0f;  // autonomie : minutes de jeu sans rien faire avant de choisir seul
    float threshold = 4.0f;    // autonomie : utilité minimale d'une action choisie seule
    float critical = 15.0f;    // urgence : sous ce niveau, il interrompt ce qu'il fait pour s'en occuper
    float retryMinutes = 30.0f;  // urgence sans solution : délai avant de réessayer
    // Autonomie : un personnage n'agit seul que pour un besoin passé sous ce seuil (le plus pressant) ; sinon il reste
    // tranquille ou va discuter avec quelqu'un de libre (chat_chance : probabilité à chaque réflexion).
    float actBelow = 50.0f;
    float chatChance = 0.35f;
    // Rythme de la journée : la nuit (night_start à night_end), un personnage dont l'énergie est sous sleep_at_night
    // va se coucher.
    int nightStart = 22;
    int nightEnd = 6;
    float sleepAtNight = 75.0f;
    float helpsMin = 5.0f;  // une action comble un besoin si elle le remonte d'au moins autant par heure (net)
    // Utility AI (sim/Autonomy) : vital presque à zéro (sous interrupt_below) : interrompt ; coûts du trajet (par
    // mètre, normal / urgence) ; pénalité de répétition (part du score) ; personnalité (échelle des bonus) ; tirage
    // parmi les top_n meilleures.
    float interruptBelow = 5.0f;
    float distanceCost = 0.15f;
    float urgentDistanceCost = 0.05f;
    float repeatPenalty = 0.3f;
    float personalityScale = 0.25f;
    float likeBonus = 20.0f;
    int topN = 3;
    int afterAction = 1;  // minutes de jeu après la fin d'une action avant de rechoisir (au lieu d'idle_minutes)
    // Matin : couché la nuit, on dort au moins jusqu'à wake_hour (plus jusqu'à wake_spread minutes, au hasard), sauf
    // besoin vital ; au lever, la routine (morning : actions dans l'ordre, chacune si un meuble la propose).
    int socialRest = 60;  // minutes de jeu sans relancer seul une discussion après la précédente
    int wakeHour = 6;
    int wakeSpread = 60;
    std::vector<std::string> morning;
    // Besoin vital à zéro (needs.xml AtZero) : faim -> malaise (par terre faint_minutes, puis faim à faint_hunger) ;
    // énergie -> endormi par terre (floor_sleep_minutes) ; vessie -> accident (hygiène - accident_hygiene).
    // Survie : faim sous self_feed_below, il va seul prendre une part au frigo (ou un en-cas) ; un bébé dont la faim
    // passe sous feed_baby_below est nourri par un adulte ou un ado libre de la famille.
    int faintMinutes = 25;
    float faintHunger = 15.0f;
    int floorSleepMinutes = 150;
    float accidentHygiene = 40.0f;
    float selfFeedBelow = 10.0f;
    float feedBabyBelow = 25.0f;
    // Sommeil (needs.xml Rest) : énergie sous self_sleep_below, il va seul au lit (ou somnoler sur un siège) ; la nuit
    // (dès night_start), sous bed_at_night, il va se coucher ; la vessie sous wake_bladder réveille le dormeur (toilettes,
    // puis il se recouche) ; au travail, les besoins vitaux ne descendent pas sous work_floor.
    float selfSleepBelow = 10.0f;
    float bedAtNight = 30.0f;
    float wakeBladder = 8.0f;
    float workFloor = 10.0f;
    float selfToiletBelow = 10.0f;   // vessie : il va seul aux toilettes
    float changeBabyBelow = 25.0f;   // vessie d'un bébé : un adulte change sa couche
    float selfWashBelow = 10.0f;     // hygiène : libre, il va se laver seul
    float batheBabyBelow = 25.0f;    // hygiène d'un bébé : un adulte lui donne le bain
    float afterWorkShower = 40.0f;   // rentré du travail plus sale que ça : douche
    // Ordre de priorité des besoins (needs.xml Priority) : libre, avec plusieurs besoins bas, il s'occupe du premier de
    // cette liste. Une action choisie va toujours jusqu'au bout : aucun besoin ne l'interrompt.
    std::vector<std::string> priority{"bladder", "hunger", "energy", "hygiene", "social", "fun"};
    // Divertissement (needs.xml Fun) : goûts du créateur, lassitude, bébé qui s'ennuie.
    float likeScale = 1.15f;
    float dislikeScale = 0.7f;
    int wearyMinutes = 180;
    float wearySecond = 0.75f;
    float wearyMore = 0.5f;
    float playBabyBelow = 25.0f;
    // Par âge (needs.xml Age) : effets en plus (points par heure, négatif : baisse plus vite) et heure du coucher.
    std::map<std::string, std::map<std::string, float>> ageRates;
    std::map<std::string, int> bedHour;
    int bedHourOf(const std::string& age) const {
        const auto it = bedHour.find(age);
        return it != bedHour.end() ? it->second : nightStart;
    }
    int index(const std::string& id) const;  // -1 : inconnu
    static NeedsTuning load(const std::filesystem::path& file);
};

// Effets d'une action sur les besoins : points par heure de jeu pendant qu'elle dure (identifiant -> taux).
using NeedRates = std::map<std::string, float>;

// Besoins d'un personnage (0 à 100). Logique pure : le mode vie lui donne le temps écoulé et l'action en cours.
class Needs {
public:
    Needs() = default;
    explicit Needs(const NeedsTuning& tuning);

    // hours : heures de jeu écoulées ; activity : effets de l'action en cours (vide : rien).
    void advance(const NeedsTuning& tuning, double hours, const NeedRates& activity);
    float value(const NeedsTuning& tuning, const std::string& id) const;
    void set(const NeedsTuning& tuning, const std::string& id, float v);
    // Évolution actuelle (points / heure) : baisse naturelle + effets de l'action en cours.
    float trend(const NeedsTuning& tuning, const std::string& id, const NeedRates& activity) const;
    // Autonomie : intérêt d'une action pour ce personnage maintenant. Chaque point gagné compte d'autant plus que le
    // besoin est bas (urgence au carré) et important ; les points perdus pèsent un peu (fatigue, saleté).
    float utility(const NeedsTuning& tuning, const NeedRates& rates, float hours) const;
    // Le besoin le plus urgent (vide : tous au-dessus de 50).
    std::string mostUrgent(const NeedsTuning& tuning) const;  // parmi les besoins gérés seuls (autonomous)
    // Le besoin le plus bas sous le seuil critique (vide : aucun).
    std::string critical(const NeedsTuning& tuning) const;

    nlohmann::json toJson(const NeedsTuning& tuning) const;
    static Needs fromJson(const NeedsTuning& tuning, const nlohmann::json& data);

private:
    std::vector<float> values_;  // dans l'ordre de NeedsTuning::needs
};

// Besoins à traiter maintenant, dans l'ordre de priorité : chacun sous son seuil (vessie self_toilet_below, faim
// self_feed_below, énergie self_sleep_below ou, la nuit, bed_at_night, hygiène self_wash_below, les autres critical).
std::vector<std::string> pressingNeeds(const NeedsTuning& tuning, const Needs& needs, bool night);

} // namespace afl::game::sim
