#pragma once

// Vie de la ville hors de l'écran (data/tuning/world_life.xml) : la famille restée sur un autre terrain et les
// habitants de la ville vivent leur journée sans qu'on les regarde. Logique pure (aucun rendu), testée
// (game/tests/worldlife_test.cpp) ; l'état est dans la sauvegarde :
// - membre de la famille : save["sims"][i]["place"] (parcelle, « route » en chemin), ["needs"], ["world"] (activité,
//   fin, trajet) ;
// - habitants : save["world"]["people"][i] (apparence, âge, goûts, emploi, place, besoins, activité) ;
// - save["world"]["minute"] : dernière minute simulée ; save["reputation"][uid] : réputation de chaque membre.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <nlohmann/json.hpp>

#include "sim/Needs.hpp"

namespace afl::game::sim {

struct HouseholdTuning;
struct SchoolTuning;

struct Transport;

struct WorldActivity {
    std::string id;
    std::vector<std::string> lots;
    int open = 0;     // heure d'ouverture
    int close = 24;   // heure de fermeture (au-delà de 24 : le lendemain matin)
    int minMinutes = 30;
    int maxMinutes = 60;
    long long minCost = 0;
    long long maxCost = 0;
    std::string kind = "sorties";   // catégorie de dépense
    NeedRates needs;                 // effet par heure
    std::string taste;               // activité des goûts et traits
    bool outdoor = false;
    float appeal = 0.0f;             // attrait de base (habitudes : les courses)
    std::vector<std::string> ages;   // vide : tous sauf bébés
    std::vector<std::string> use;    // ce qu'il y fait sur place, quand on y joue (interactions des meubles du lieu)
    bool openAt(int hour) const;
    bool allows(const std::string& age) const;
};

// Métier d'un habitant : salaire par mois de jeu (payé un cinquième par jour travaillé), part de la population.
struct WorldJob {
    std::string id;
    long long monthly = 200000;
    float weight = 1.0f;
};

struct WorldLifeTuning {
    int tick = 10;
    int population = 250;
    // <Ages> : part de chaque âge dans la ville (enfants rattachés à des parents habitants, voir balanceAges).
    std::map<std::string, float> ageShares{{"child", 0.15f}, {"teen", 0.1f}, {"young_adult", 0.22f}, {"adult", 0.31f},
                                           {"elder", 0.22f}};
    int maxChildren = 3;   // enfants au plus par parent
    int materialize = 8;
    int catchUpHours = 24;
    std::vector<std::string> households;   // <Households lots> : maisons habitées par une famille d'habitants
    float walkKm = 0.8f;
    float walkSpeed = 4.5f;
    float busSpeed = 18.0f;
    int busWait = 8;
    float taste = 14.0f;
    float travel = 0.12f;
    float cost = 2.5f;
    float stay = 6.0f;
    float noise = 6.0f;
    float urgent = 35.0f;
    NeedRates home;
    NeedRates sleep;
    NeedRates work;
    int workOpen = 8;
    int workClose = 17;
    std::vector<int> workDays{1, 2, 3, 4, 5};
    int lead = 20;   // minutes de trajet : on part avant l'heure pour arriver à l'heure (travail, école)
    // École des enfants et des ados des habitants (hors de la carte) : robotaxi Cab payé par un parent, sinon dans la
    // voiture d'un parent qui part au même moment, sinon à pied.
    int schoolOpen = 8;
    int schoolClose = 16;
    std::vector<int> schoolDays{1, 2, 3, 4, 5};
    std::vector<WorldActivity> activities;
    int pedestrians = 6;
    int cars = 4;
    float ambientRadius = 45.0f;
    std::vector<std::string> outdoorLots;   // <Outdoor lots> : lieux en plein air, vus depuis les terrains voisins
    float repChatGood = 1.0f;
    float repChatBad = -2.0f;
    float repAccident = -6.0f;
    float repFilthy = -1.0f;
    float repGenerous = 1.0f;
    float firstMeet = 0.25f;
    std::vector<WorldJob> jobs;
    // Épargne de départ en mois de salaire (min, max) par âge ; argent de poche des ados ; pension des anciens sans emploi.
    std::map<std::string, std::pair<float, float>> savingsMonths;
    long long teenPocketMin = 10000, teenPocketMax = 60000;
    long long pension = 150000;
    const WorldJob* job(const std::string& id) const;
    // Patrimoine des habitants (world_life.xml <Assets>) : la fortune façon Forbes = tout ce qu'il possède moins ses dettes.
    struct Assets {
        std::map<std::string, float> owner;                       // âge -> part de propriétaires de leur logement
        std::pair<float, float> homeMonths{60.0f, 160.0f};        // valeur du logement en mois de revenu
        long long homeMin = 12000000;
        std::map<std::string, float> car;                         // âge -> part qui possède une voiture
        std::pair<float, float> carMonths{4.0f, 12.0f};
        long long carMin = 2500000;
        std::map<std::string, std::pair<float, float>> business;  // métier -> parts d'entreprise en mois de revenu
        float stocks = 0.25f;                                     // part qui place en Bourse
        std::pair<float, float> stocksMonths{2.0f, 24.0f};
        float mortgage = 0.5f;                                    // part des propriétaires qui remboursent encore
        std::pair<float, float> mortgageShare{0.2f, 0.7f};        // reste dû : part de la valeur du logement
    } assets;

    const WorldActivity* find(const std::string& id) const;
    static WorldLifeTuning load(const std::filesystem::path& file);
};

// Une parcelle de la ville (position pour les distances, en mètres de la maquette).
struct WorldPlace {
    std::string id;
    glm::vec2 center{0.0f};
};

// Ce que le monde sait à cet instant.
struct WorldContext {
    long long minute = 0;            // minute de jeu courante (totale)
    int weekday = 1;                 // 1 lundi ... 7 dimanche
    bool raining = false;
    std::string played;              // terrain où l'on joue (simulé en détail : personne de la famille n'y est géré ici)
    std::string home;                // logement de la famille (vide : aucun)
    float realScale = 1.0f;          // mètres réels par mètre de maquette
    std::vector<WorldPlace> places;
    const NeedsTuning* needs = nullptr;
    const Transport* transport = nullptr;
    const HouseholdTuning* household = nullptr;   // carburant des voitures des habitants (fuelCost)
    const SchoolTuning* school = nullptr;         // vacances scolaires (school.xml Holidays) des enfants des habitants
    // Goûts et caractère de chaque membre de la famille : activité -> bonus (PersonalityProfile::bonus).
    std::map<std::string, std::map<std::string, float>> tastes;
    // Monde réel (docs/plan-streaming.md) : longueur du vrai chemin entre deux parcelles, en mètres de maquette, à pied
    // (trottoirs) ou en voiture (routes) ; négatif : inconnue (on garde l'estimation à vol d'oiseau). Les trajets durent
    // alors le temps de ce chemin, aux vitesses du jeu (mètres par minute de jeu : celles des personnages et des voitures
    // dessinés), et les voitures et passants dessinés arrivent exactement à l'heure dite.
    std::function<float(const std::string& fromLot, const std::string& toLot, bool walking)> pathMeters;
    float walkMetersPerMinute = 1.7f;
    float driveMetersPerMinute = 12.0f;
};

// Ce qui s'est passé (messages pour le joueur ; arrivées sur le terrain où l'on joue).
struct WorldEvent {
    enum class Kind { Arrived, Left, Paid };
    Kind kind = Kind::Arrived;
    bool family = false;
    std::string uid;
    std::string name;
    std::string lot;       // où il arrive / d'où il part
    std::string activity;  // ce qu'il y fait (« home » : chez lui)
    long long amount = 0;
};

// Avance la ville jusqu'à ctx.minute (par pas de tuning.tick, au plus catch_up_hours de rattrapage).
std::vector<WorldEvent> tickWorld(nlohmann::json& save, const WorldLifeTuning& tuning, const WorldContext& ctx);

// Population des habitants : complétée jusqu'à tuning.population (sexe, âge, goûts, emploi tirés ici, de façon
// déterministe) ; make(seed, sexe, âge) donne l'apparence d'un nouvel habitant (Appearance::toJson : prénom, peau...).
// Renvoie le nombre d'habitants créés.
// Répartition des âges (une fois par partie, world["ages_version"]) : ajoute ce qui manque à la ville pour approcher
// <Ages> : des enfants, chacun rattaché à un parent habitant adulte (et à son conjoint), avec son nom de famille, et des
// seniors. make : apparence d'un nouvel habitant (graine, sexe, âge). Renvoie le nombre d'habitants ajoutés.
int balanceAges(nlohmann::json& save, const WorldLifeTuning& tuning,
                const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make);
int ensurePopulation(nlohmann::json& save, const WorldLifeTuning& tuning,
                    const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make);
// Habitant sans métier ni fortune (population créée avant leur arrivée) : on les lui donne (déterministe).
void endowResident(nlohmann::json& person, const WorldLifeTuning& tuning);
// Patrimoine de départ (déterministe d'après l'identifiant) : logement, voiture, parts d'entreprise, placements, crédit ;
// épargne de départ en mois de revenu selon l'âge. Habitants et personnel des lieux (sim/CityEconomy).
nlohmann::json residentAssets(const std::string& uid, const std::string& age, const std::string& job, long long monthly,
                              const WorldLifeTuning& tuning);
long long startingSavings(const std::string& uid, const std::string& age, long long monthly, const WorldLifeTuning& tuning);
// Fortune nette d'un habitant : argent + logement + voiture + entreprise + placements - dettes (person["assets"]).
long long residentWorth(const nlohmann::json& person);
// D'où vient sa fortune : home (immobilier), business (entreprise), stocks (placements), car, savings (épargne).
std::string wealthSource(const nlohmann::json& person);
// Habitants présents sur cette parcelle en ce moment (les plus « habitués » d'abord, ordre stable).
std::vector<const nlohmann::json*> peopleAt(const nlohmann::json& save, const std::string& lot);
// Activité en cours d'une personne (habitant ou membre absent), vide : aucune.
std::string activityOf(const nlohmann::json& person);

// Réputation d'un membre de la famille (-100 à 100) ; addReputation la borne.
float reputation(const nlohmann::json& save, const std::string& uid);
void addReputation(nlohmann::json& save, const std::string& uid, float delta);

}  // namespace afl::game::sim
