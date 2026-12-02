#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Vie du foyer au-delà de la maison : personnel de maison (appli Services), voitures (appli Voitures), livraison de
// repas et de courses (appli Livraison). Tout l'argent passe par le registre (identifiants uniques).
// Réglages : data/tuning/household.xml. État : save["staff"], save["cars"], save["orders"].

// ------------------------------------------------------------------ personnel de maison
struct StaffRole {
    std::string id, icon;
    long long weekly = 0;          // salaire par semaine (FCFA), payé le samedi à 9 h
    int fromHour = 8, toHour = 17; // présence à la maison
    std::string perk;              // clean, cook, nanny, garden, driver
};
// ------------------------------------------------------------------ voitures
struct CarModel {
    std::string id, category, color, icon;
    long long price = 0;
    int seats = 4;
    double consumption = 6.0;      // litres aux 100 km
    long long insurance = 0;       // par mois
};
// ------------------------------------------------------------------ livraison
struct DeliveryItem {
    std::string id, kind, icon;    // kind : meal (repas chaud, portions au frigo), grocery (courses), drink
    std::string place;             // restaurant (parcelle) pour un repas
    std::string dish;              // plat rangé au frigo (food.xml) ; par défaut l'identifiant
    long long price = 0;
    int portions = 1;
    int minutes = 40;              // délai de livraison (minutes de jeu)
};
struct HouseholdTuning {
    int kitchenOpen = 10, kitchenClose = 23;   // cuisines des restaurants (heures) : une commande attend l'ouverture
    std::vector<StaffRole> staff;
    std::vector<CarModel> cars;
    std::vector<DeliveryItem> menu;
    long long deliveryFee = 1000;
    long long fuelPrice = 800;     // FCFA le litre
    double carYearlyLoss = 0.15;   // décote par an (revente)
    double carResaleStart = 0.8;   // part du prix à la revente dès l'achat
    static HouseholdTuning load(const std::filesystem::path& file);
    const StaffRole* role(const std::string& id) const;
    const CarModel* car(const std::string& id) const;
    const DeliveryItem* item(const std::string& id) const;
};

// Personnel. hire : première semaine payée tout de suite ; payWeek : le samedi à 9 h (une fois par semaine) ; sans
// argent, l'employé s'en va (renvoie les rôles partis).
enum class StaffResult { Hired, AlreadyHired, InsufficientFunds, NoHome, Unknown };
StaffResult hireStaff(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& role, const std::string& name,
                      const std::string& payer, bool hasHome, long long day);
bool fireStaff(nlohmann::json& save, const std::string& role);
bool hasStaff(const nlohmann::json& save, const std::string& perk, const HouseholdTuning& tuning);
std::vector<std::string> payStaffWeek(nlohmann::json& save, const HouseholdTuning& tuning, long long week, const std::string& payer);
long long staffWeekly(const nlohmann::json& save, const HouseholdTuning& tuning);

// Voitures. La voiture « active » du foyer remplace le taxi : seul le carburant se paie par trajet.
enum class CarResult { Done, InsufficientFunds, Unknown };
CarResult buyCar(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& model, const std::string& color,
                 const std::string& payer, long long month, const std::string& txId);
long long carValue(const HouseholdTuning& tuning, const nlohmann::json& car, long long month);
bool sellCar(nlohmann::json& save, const HouseholdTuning& tuning, size_t index, const std::string& payer, long long month,
             const std::string& txId);
long long carsValue(const nlohmann::json& save, const HouseholdTuning& tuning, long long month);
// Assurance du mois (une fois par voiture et par mois) ; renvoie le total payé.
long long payInsurance(nlohmann::json& save, const HouseholdTuning& tuning, long long month, const std::string& payer);
long long fuelCost(const HouseholdTuning& tuning, const nlohmann::json& car, double km);
// Où est chaque voiture du foyer (save["cars"][i]["at"]) : la parcelle où elle est garée, « road » pendant une
// conduite, « work:<uid> » garée au travail de quelqu'un. Sans indication (voiture achetée avant) : devant le logement.
// Une voiture garée ailleurs ne sert qu'à qui part de là ; celle qui est en route ne sert à personne d'autre.
std::string carLocation(const nlohmann::json& save, size_t index);
int carParkedAt(const nlohmann::json& save, const std::string& lot);   // la voiture active si elle est là, sinon une autre ; -1
// Assurance impayée : la voiture ne peut plus rouler (save["cars"][i]["uninsured"]) jusqu'au paiement (retenté).
bool carInsured(const nlohmann::json& car);
int drivableCarAt(const nlohmann::json& save, const std::string& lot);   // comme carParkedAt, voitures assurées seulement
int carWithDriver(const nlohmann::json& save, const std::string& uid);  // celle garée à son travail ; -1
void moveCar(nlohmann::json& save, size_t index, const std::string& where);

// Livraison. order : payé tout de suite (frais compris) ; status d'après la minute de jeu ; arrived : les commandes
// livrées depuis la dernière fois (à ranger au frigo).
enum class OrderResult { Ordered, InsufficientFunds, Unknown };
OrderResult placeOrder(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& item, const std::string& payer,
                       long long minute, const std::string& txId);
std::string orderStatus(const nlohmann::json& order, long long minute);   // preparing, on_the_way, delivered
std::vector<nlohmann::json> takeArrived(nlohmann::json& save, long long minute);

} // namespace afl::game::sim
