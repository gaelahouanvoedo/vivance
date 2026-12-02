#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Bourse de Lilas (appli Bourse) : les entreprises cotées sont celles qui existent dans le jeu (restaurants, bars,
// boutiques, salle de gym, piscine, musée, Cab, Dlivr). Leur cours suit leurs VENTES RÉELLES : chaque dépense de la
// famille (registre des transactions : lieu d'origine, genre) et de chaque habitant de la ville (sim/WorldLife : sa
// sortie payée de sa poche) est notée (noteSpending dans sim/Ledger), puis comptée à l'entreprise qui l'a encaissée.
// Après quelques jours d'observation (calibrage), le cours tend vers cours d'introduction × (ventes récentes / ventes
// du calibrage), avec un petit bruit de marché ; le nombre d'actions découle du calibrage (capitalisation = PER ×
// bénéfice annuel). Dividendes trimestriels = part du bénéfice réel ; la trésorerie de l'entreprise (bénéfices moins
// dividendes et coupons) paie ses obligations : sans trésorerie, le coupon n'est pas versé (défaut).
// Obligations : de la ville (garanties) ou d'une entreprise ; achetées au nominal, coupon chaque mois de jeu, nominal
// remboursé à l'échéance ; revendables avant à 98 %.
// État : save["stocks"] = {hour, price{id}, close{id: []}, sales{id: {jour: montant}}, base{id}, shares{id}, cash{id},
//        listed (jour d'introduction), dps{id} (dernier dividende par action)} ; save["spending"] = dépenses à compter ;
// portefeuilles : save["portfolio"][uid][id] = {shares, cost} ; obligations : save["bonds"][uid] = [{id, units, month,
// maturity, defaulted}].
struct Company {
    std::string id, ticker, sector, color;
    double price = 1000.0;          // cours d'introduction (centièmes d'ance)
    double margin = 0.15;           // part des ventes qui fait le bénéfice
    std::vector<std::string> lots;  // lieux dont les ventes sont les siennes (origine des dépenses)
    std::vector<std::string> kinds; // genres de dépenses qui sont les siennes (taxi -> Cab, livraison -> Dlivr)
    double ownerShare = 0.5;        // part des actions tenue par son propriétaire, un habitant (sim/CityEconomy)
    long long value = 0;            // capitalisation de départ (centièmes d'ance ; docs/fortunes-depart.md) : actions =
                                    // valeur / cours d'introduction, dès l'introduction (0 : d'après les ventes du calibrage)
};
struct BondIssue {
    std::string id, issuer;         // issuer : identifiant d'entreprise, ou « ville » (garanties par la ville)
    double coupon = 0.05;           // taux annuel
    int months = 12;                // durée (mois de jeu)
    long long nominal = 100000;     // valeur d'une obligation (centièmes d'ance)
};
struct StockTuning {
    std::vector<Company> companies;
    std::vector<BondIssue> bonds;
    double feeRate = 0.01;          // frais de courtage
    long long feeMin = 100;
    std::vector<long long> amounts{1000, 5000, 25000, 100000};
    int history = 60;               // jours de cours gardés
    int calibrationDays = 2;        // jours de ventes observés avant le premier vrai cours
    int window = 3;                 // jours de ventes récentes qui font le cours
    double per = 12.0;              // capitalisation / bénéfice annuel
    double payout = 0.5;            // part du bénéfice versée en dividendes
    double noise = 0.01;            // bruit de marché quotidien (écart-type)
    double reversion = 0.25;        // part de l'écart au cours visé rattrapée chaque jour
    int bankruptDays = 14;          // jours de suite avec la trésorerie dans le rouge avant la faillite
    double earlySale = 0.98;        // obligation revendue avant l'échéance : part du nominal
    static StockTuning load(const std::filesystem::path& file);
    const Company* find(const std::string& id) const;
    const BondIssue* bond(const std::string& id) const;
    std::string companyOf(const std::string& origin, const std::string& kind) const;   // qui encaisse cette dépense
};

// Compte les dépenses notées depuis le dernier appel, puis avance les cours jusqu'à l'heure de jeu donnée.
void updatePrices(nlohmann::json& save, const StockTuning& tuning, long long hourIndex, int daysPerMonth);
double price(const nlohmann::json& save, const StockTuning& tuning, const std::string& id);
std::vector<double> closes(const nlohmann::json& save, const std::string& id);   // anciens d'abord
double change(const nlohmann::json& save, const StockTuning& tuning, const std::string& id, int days);  // variation sur n jours
long long salesOver(const nlohmann::json& save, const std::string& id, long long today, int days);    // ventes des n derniers jours
bool calibrated(const nlohmann::json& save, const std::string& id);
// Dividende par action du trimestre qui vient de finir (bénéfice réel × payout / actions) ; 0 avant le calibrage.
double quarterDividend(const nlohmann::json& save, const StockTuning& tuning, const std::string& id, long long today, int daysPerMonth);

struct Holding {
    std::string id;
    double shares = 0.0;
    long long cost = 0;             // montant investi (frais compris)
};
std::vector<Holding> holdings(const nlohmann::json& save, const std::string& uid);
long long portfolioValue(const nlohmann::json& save, const StockTuning& tuning, const std::string& uid);
long long portfolioCost(const nlohmann::json& save, const std::string& uid);
long long fee(const StockTuning& tuning, long long amount);
enum class TradeResult { Done, InsufficientFunds, Invalid };
TradeResult buy(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, long long amount,
                const std::string& txId);
TradeResult sell(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, double part,
                 const std::string& txId);
// Dividendes du trimestre (mois 3, 6, 9, 12...) : une fois par entreprise, personne et trimestre. Renvoie le total.
long long payDividends(nlohmann::json& save, const StockTuning& tuning, long long month, long long today, int daysPerMonth);
// Actions d'entreprises qui ne sont plus cotées (anciennes parties) : revendues au dernier cours connu.
long long liquidateDelisted(nlohmann::json& save, const StockTuning& tuning);

// ---- Obligations
struct BondHolding {
    size_t index = 0;
    std::string id;
    int units = 0;
    long long month = 0, maturity = 0;
    bool defaulted = false;
};
std::vector<BondHolding> bondHoldings(const nlohmann::json& save, const std::string& uid);
TradeResult buyBond(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, int units, long long month,
                    const std::string& txId);
TradeResult sellBond(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, size_t index, const std::string& txId);
struct BondEvent {
    std::string uid, id, kind;      // coupon, repaid (nominal remboursé), default (coupon non versé)
    long long amount = 0;
};
// Le 1er du mois : coupons du mois, remboursements à l'échéance (sur la trésorerie de l'émetteur).
std::vector<BondEvent> payBonds(nlohmann::json& save, const StockTuning& tuning, long long month);
long long companyCash(const nlohmann::json& save, const std::string& id);
// Capitalisation : cours × nombre d'actions (0 avant la fin du calibrage).
long long marketCap(const nlohmann::json& save, const StockTuning& tuning, const std::string& id);
// Propriétaire (habitant de save["world"]["people"]) : identifiant, vide s'il n'en a pas encore.
std::string companyOwner(const nlohmann::json& save, const std::string& id);

} // namespace afl::game::sim
