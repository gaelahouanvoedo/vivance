#pragma once

// Économie des habitants (data/tuning/world_life.xml <Economy> et <Staff>) : l'argent et le patrimoine des 250
// habitants de la ville (save["world"]["people"]) et du personnel des lieux (save["townies"]) vivent chaque jour de
// jeu, sans qu'on les regarde. Logique pure, déterministe (tirages d'après l'identifiant et le jour), testée
// (game/tests/cityeconomy_test.cpp). Chaque personne porte :
// - money : argent liquide ;
// - assets : home (valeur du logement), debt (reste dû du crédit), mortgage (mensualité), late (mois de retard), car,
//   business (parts d'entreprise), stocks (valeur des actions au dernier cours, recalculée chaque jour) ;
// - portfolio : actions détenues {entreprise : nombre d'actions} (Bourse du jeu, sim/StockMarket).
// Ce qui se passe chaque jour : le personnel touche son salaire (celui des habitants vient de leurs journées de
// travail, sim/WorldLife) ; chacun paie sa vie courante ; les entreprises gagnent ou perdent (faillite possible). Le
// 1er du mois : maisons qui prennent de la valeur, voitures qui en perdent, bénéfices des entreprises, mensualités du
// crédit (saisie après plusieurs mois de retard), dividendes du trimestre, achats et reventes.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

struct WorldLifeTuning;
struct StockTuning;

struct CityEconomyTuning {
    float living = 0.6f;              // vie courante d'un locataire : part du revenu mensuel (loyer, nourriture, transport)
    float livingOwner = 0.45f;        // propriétaire (pas de loyer, mais l'entretien)
    float homeGrowth = 0.004f;        // valeur des logements, par mois
    float carDepreciation = 0.015f;   // décote des voitures, par mois
    float businessDrift = 0.01f;      // rendement moyen des entreprises, par mois
    float businessVolatility = 0.08f; // écart des rendements, par mois
    float businessPayout = 0.5f;      // part du bénéfice du mois versée au propriétaire (le reste reste dans l'entreprise)
    float businessFail = 0.3f;        // faillite sous cette part de sa meilleure valeur
    float mortgageRate = 0.005f;      // intérêts du crédit immobilier, par mois
    float mortgagePayment = 0.009f;   // mensualité : part du montant emprunté
    int foreclose = 3;                // mois de retard avant la vente forcée du logement
    float foreclosePrice = 0.85f;     // vente forcée : part de la valeur obtenue
    float reserveMonths = 3.0f;       // épargne gardée de côté avant un achat
    float buyHome = 0.12f;            // chance par mois d'acheter un logement, s'il en a les moyens
    float downPayment = 0.1f;         // apport
    float buyCar = 0.15f;             // chance par mois d'acheter une voiture, s'il en a les moyens
    float investAbove = 12.0f;        // au-delà de ces mois de revenu en liquide, il place en Bourse
    float invest = 0.3f;              // part de l'excédent placée
    float sellBelow = 0.5f;           // sous ces mois de revenu en liquide, il revend actions puis voiture
    float carResale = 0.8f;           // revente d'une voiture : part de sa valeur
    std::map<std::string, long long> staff;  // personnel des lieux : rôle -> salaire mensuel
    long long staffDefault = 200000;
    static CityEconomyTuning load(const std::filesystem::path& file);
};

// Ce qui s'est passé (publications Palabre, messages).
struct CityEconomyEvent {
    std::string kind;   // bought_home, bought_car, bankrupt, foreclosed, sold_car
    std::string uid, name;
    std::string role;   // personnel : son poste ; habitant : vide (voir job)
    std::string job;    // habitant : son métier
    long long amount = 0;
};

// Revenu mensuel d'une personne : salaire du poste (personnel), du métier, pension, petits boulots.
long long monthlyIncome(const nlohmann::json& person, const WorldLifeTuning& world, const CityEconomyTuning& tuning);
// Personnel des lieux sans fortune (créé avant l'économie des habitants) : épargne et patrimoine de départ.
void endowStaff(nlohmann::json& record, const WorldLifeTuning& world, const CityEconomyTuning& tuning);
// Fait vivre l'argent de la ville jusqu'au jour donné (une fois par jour ; au plus 30 jours rattrapés d'un coup).
std::vector<CityEconomyEvent> cityEconomy(nlohmann::json& save, const WorldLifeTuning& world, const CityEconomyTuning& tuning,
                                          const StockTuning& stocks, long long day, int daysPerMonth);

} // namespace afl::game::sim
