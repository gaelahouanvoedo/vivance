#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Applis Santé, Rencontres (Cœur de Lilas) et Immobilier : logique pure, testée (tests/apps_test.cpp).
// Réglages : data/tuning/health.xml, dating.xml, realty.xml. Tout l'argent passe par le registre.

// ================================================================== Santé
struct HealthTuning {
    long long consult = 10000;          // consultation (téléconsultation) sans assurance
    long long consultInsured = 2000;    // avec l'assurance santé
    long long insurance = 5000;         // assurance par mois (le 1er)
    int sportGoal = 150;                // minutes de sport par semaine
    std::map<std::string, int> sport;   // action -> minutes comptées
    std::vector<std::string> incidents; // humeurs qui signalent un malaise (fainted, passed_out, accident)
    static HealthTuning load(const std::filesystem::path& file);
};
// Journal des activités terminées (rempli par le mode vie) : save["activity_log"][uid] = [{action, day}].
void logActivity(nlohmann::json& save, const std::string& uid, const std::string& action, long long day);
int sportMinutes(const nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, long long week);
// Malaises : un par genre et par jour ; soignés par une consultation.
bool recordIncident(nlohmann::json& save, const std::string& uid, const std::string& kind, long long day);
std::vector<nlohmann::json> openIncidents(const nlohmann::json& save, const std::string& uid);
bool insured(const nlohmann::json& save, const std::string& uid);
enum class HealthResult { Done, InsufficientFunds, Already };
HealthResult setInsurance(nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, bool on, long long month, const std::string& txId);
// Assurances du mois ; impayée : l'assurance s'arrête (renvoie les personnes concernées).
std::vector<std::string> payHealthInsurance(nlohmann::json& save, const HealthTuning& tuning, long long month);
long long consultFee(const nlohmann::json& save, const HealthTuning& tuning, const std::string& uid);
HealthResult consult(nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, long long day, const std::string& txId);
// Conseils d'après les besoins (0..100) : clés health.advice.<id>.
std::vector<std::string> healthAdvice(const std::map<std::string, float>& needs, int openIncidents);
int healthScore(const std::map<std::string, float>& needs, int openIncidents);

// ================================================================== Rencontres
struct DatePlace {
    std::string lot, kind, icon;
    long long cost = 0;       // par personne
    float romance = 10.0f;    // romance gagnée
};
struct DatingTuning {
    std::vector<DatePlace> places;
    float coupleAt = 35.0f;   // romance pour être en couple
    float proposeAt = 70.0f;  // romance pour demander en mariage
    int proposeCompat = 45;   // compatibilité minimale pour accepter une demande en mariage
    int discoverAfter = 2;    // rendez-vous après lesquels un infidèle est découvert (appel de son conjoint)
    // Situation de couple des habitants : parts (sur 1) de célibataires et de couples non mariés parmi les adultes
    // (le reste est marié ; seniors : single_elder célibataires, sinon mariés) ; part d'hommes infidèles.
    float single = 0.35f, unmarried = 0.20f, singleElder = 0.25f, unfaithful = 0.15f;
    long long weddingFee = 50000;
    int anniversaryDays = 30;
    // Crushy : délai de réponse à un « j'aime » (minutes de jeu, entre answerMin et answerMax) ; sélectivité des
    // profils (0 : aime presque tout le monde, 1 : très difficile).
    long long answerMin = 60, answerMax = 600;
    float selectivityMin = 0.2f, selectivityMax = 0.8f;
    static DatingTuning load(const std::filesystem::path& file);
    const DatePlace* place(const std::string& lot) const;
};
// Compatibilité (0..100) entre deux fiches (traits, goûts, aspiration ; une part stable tirée des identifiants).
int compatibility(const nlohmann::json& a, const nlohmann::json& b);
// État : save["romance"][uid] = {partner, stage, since, dates, date:{lot, day, hour}, anniversaries}.
// stage : first_date (premier rendez-vous prévu, après un match), dating (on se fréquente), couple, engaged, married,
// together (il ou elle a emménagé).
std::string romanceStage(const nlohmann::json& save, const std::string& uid);
std::string romancePartner(const nlohmann::json& save, const std::string& uid);
bool takenBySomeoneElse(const nlohmann::json& save, const std::string& uid, const std::string& person);
// Proposer un rendez-vous : chance selon l'amitié, la romance et la compatibilité (roll 0..1).
bool proposeDate(nlohmann::json& save, const std::string& uid, const std::string& partner, const std::string& lot, long long day, int hour,
                 float friendship, float romance, int compat, float roll);
// Le rendez-vous a-t-il lieu (on est sur place le bon jour, à l'heure ou après) ? Le consomme et le renvoie.
nlohmann::json dateHere(nlohmann::json& save, const std::string& uid, const std::string& lot, long long day, int hour);
// Après un rendez-vous ou une discussion : la relation avance (fréquentation -> couple) selon la romance.
std::string updateStage(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, float romance, long long day);
// Demande en mariage : la réponse du partenaire, sans hasard : oui si la romance atteint propose_at et la
// compatibilité propose_compat ; un homme déjà marié ailleurs refuse (la vérité éclate). partner : sa fiche (habitant).
enum class ProposalAnswer { Yes, NotCouple, NotYet, LowCompat, AlreadyMarried };
ProposalAnswer proposeMarriage(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, float romance, int compat,
                               const nlohmann::json* partner);

// ------------------------------------------------------------------ Crushy : j'aime, match, conversation, premier rendez-vous
// save["crushy"][uid]["likes"][autre] = {state, at, answer, yes} ; state : pending (réponse pas encore arrivée), match
// (il ou elle aime aussi), no (pas de réponse : comme dans une vraie appli, on ne le sait pas autrement), passed (profil
// passé), ended (fini après un premier rendez-vous raté ou une rupture).
// Sélectivité d'un profil (stable, d'après son identifiant ; les traits ouverts la baissent, les exigeants la montent).
float selectivity(const DatingTuning& tuning, const nlohmann::json& person);
std::string likeState(const nlohmann::json& save, const std::string& uid, const std::string& other);
long long matchedAt(const nlohmann::json& save, const std::string& uid, const std::string& other);   // -1 : pas de match
// « J'aime » : sa réponse est décidée tout de suite (compatibilité, sélectivité ; tirage stable) mais n'arrive qu'entre
// answerMin et answerMax minutes plus tard. Faux si ce profil a déjà été aimé ou passé.
bool like(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, const std::string& other, int compat, float picky,
          long long minute);
void pass(nlohmann::json& save, const std::string& uid, const std::string& other, long long minute);
// Réponses arrivées à cette minute : les profils qui aiment aussi (state -> match) ; les autres passent à « no ».
std::vector<std::string> dueAnswers(nlohmann::json& save, const std::string& uid, long long minute);
void endMatch(nlohmann::json& save, const std::string& uid, const std::string& other);
// Le premier rendez-vous a-t-il plu (compatibilité et romance du moment ; roll 0..1) ?
bool firstDateWorks(int compat, float romance, float roll);

// ------------------------------------------------------------------ couples des habitants
// save["world"]["people"][i]["couple"] = {status : single | couple | married, partner : uid, unfaithful : bool}. Un homme
// et une femme (règle du jeu), d'âges proches ; tirages stables d'après les identifiants.
void assignCouples(nlohmann::json& save, const DatingTuning& tuning);
std::string coupleStatus(const nlohmann::json& person);   // « single » sans fiche de couple
bool unfaithful(const nlohmann::json& person);
// Sur Crushy : adulte célibataire, ou homme infidèle (en couple ou marié, il se dit célibataire).
bool onCrushy(const nlohmann::json& person);
nlohmann::json* worldPerson(nlohmann::json& save, const std::string& uid);
const nlohmann::json* worldPerson(const nlohmann::json& save, const std::string& uid);
// Un membre de la famille est en couple (ou marié) avec cet habitant : sa fiche le dit (un infidèle garde la sienne).
void bindResidentCouple(nlohmann::json& save, const std::string& resident, const std::string& member, const std::string& status);
enum class WeddingResult { Done, NotEngaged, NotAtTownHall, InsufficientFunds };
WeddingResult wedding(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, bool atTownHall, long long day, const std::string& txId);
// Anniversaire de rencontre (tous les anniversaryDays jours) : le numéro du mois atteint, 0 si rien de neuf.
int anniversary(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, long long day);
void breakUp(nlohmann::json& save, const std::string& uid);

// ================================================================== Immobilier
struct RealtyTuning {
    double downPayment = 0.2;   // apport minimum
    double mortgageRate = 0.008; // intérêts par mois
    std::vector<int> years{10, 15, 20};
    std::vector<int> offers{85, 90, 95, 100};   // offres proposées (% du prix)
    std::map<int, double> acceptance{{85, 0.2}, {90, 0.45}, {95, 0.75}, {100, 1.0}};
    double vacancy = 0.0;        // part des mois sans locataire (pas encore utilisé : 0)
    static RealtyTuning load(const std::filesystem::path& file);
};
long long mortgagePayment(long long principal, int months, double rate);
// Offre sur un bien (une par bien et par jour) ; acceptée selon le pourcentage (roll 0..1).
bool makeOffer(nlohmann::json& save, const RealtyTuning& tuning, const std::string& lot, int percent, long long day, float roll);
int acceptedOffer(const nlohmann::json& save, const std::string& lot, long long day);   // % accepté aujourd'hui, 0 sinon
enum class BuyResult { Done, InsufficientFunds, NoOffer, Owned };
// Achat comptant ou avec un crédit immobilier (apport, durée) au prix de l'offre acceptée.
BuyResult buyProperty(nlohmann::json& save, const RealtyTuning& tuning, const std::string& lot, long long price, const std::string& owner,
                      long long month, bool mortgage, int years, const std::string& txId);
bool owns(const nlohmann::json& save, const std::string& lot);
bool setRented(nlohmann::json& save, const std::string& lot, bool rented);
// Le 1er du mois : loyers encaissés (biens loués) et mensualités des crédits immobiliers. rents : loyer de chaque bien.
struct RealtyMonth {
    long long rents = 0, paid = 0;
    std::vector<std::string> late;   // crédits impayés
    std::vector<std::string> newTenants, leftTenants;   // « bien:habitant » : locataire arrivé, parti (loyer impayé)
};
// Prix plancher du vendeur d'une maison cette semaine (pourcentage de sa valeur, 85 à 100) : une offre qui l'atteint est
// acceptée, sinon refusée (réponse raisonnée, pas un tirage au sort).
int sellerFloor(const std::string& lot, long long day, int daysPerWeek = 7);
// Locataire d'un bien loué (un habitant) : vide s'il n'y en a pas encore.
std::string tenantOf(const nlohmann::json& save, const std::string& lot);
RealtyMonth realtyMonth(nlohmann::json& save, long long month, const std::map<std::string, long long>& rents);
long long mortgageLeft(const nlohmann::json& save, const std::string& owner);
// Garder le logement possédé quand on déménage (il devient un bien à louer).
void keepHomeOnMove(nlohmann::json& save, bool keep);

} // namespace afl::game::sim
