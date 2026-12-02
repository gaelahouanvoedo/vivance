#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Blink (data/tuning/blink.xml) : la néobanque concurrente de Monéo, à installer depuis le Store du téléphone. Un
// compte par adulte, séparé de son compte Monéo (le registre, sim/Ledger) : l'argent y arrive par virement depuis
// Monéo (gratuit) et en repart vers Monéo (frais) ; on ne paie rien en ville avec Blink. Avantages : intérêts versés
// chaque jour, cryptomonnaies ; inconvénients : pas de crédit, pas de paiement en ville, retrait payant, cryptos
// volatiles. Logique pure, déterministe (cours tirés d'après l'heure), testée (game/tests/apps_test.cpp).
// État : save["phone"]["installed"] = [appli...] ; save["blink"] = {accounts{uid: {balance, crypto{id: unités},
// cost{id}, opened}}, price{id}, close{id: [...]}, hour, interest_day}.

struct Crypto {
    std::string id, ticker, color;
    double price = 10000.0;     // cours de départ (centièmes d'ance)
    double volatility = 0.05;   // écart-type quotidien
    double drift = 0.0;         // tendance quotidienne
};

struct BlinkTuning {
    double interest = 0.03;     // taux annuel, versé chaque jour
    double withdrawFee = 0.005; // virement de Blink vers Monéo
    double cryptoFee = 0.015;   // achat ou vente de crypto
    long long feeMin = 100;
    std::vector<long long> amounts{10000, 50000, 250000, 1000000};
    int history = 30;           // cours de clôture gardés (jours)
    std::vector<Crypto> cryptos;
    const Crypto* crypto(const std::string& id) const;
    static BlinkTuning load(const std::filesystem::path& file);
};

// Applis installées depuis le Store.
bool installed(const nlohmann::json& save, const std::string& app);
void install(nlohmann::json& save, const std::string& app);
void uninstall(nlohmann::json& save, const std::string& app);

enum class BlinkResult { Done, NoAccount, NotAdult, AlreadyOpen, InvalidAmount, InsufficientFunds, UnknownCrypto };
bool hasBlinkAccount(const nlohmann::json& save, const std::string& uid);
BlinkResult openBlinkAccount(nlohmann::json& save, const std::string& uid, long long day);
long long blinkBalance(const nlohmann::json& save, const std::string& uid);
// Monéo -> Blink (gratuit) ; Blink -> Monéo (frais withdrawFee, au moins feeMin). Deux écritures, un seul identifiant.
BlinkResult blinkDeposit(nlohmann::json& save, const std::string& uid, long long amount);
BlinkResult blinkWithdraw(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, long long amount);
// Cryptos : achat pour un montant (frais déduits), vente d'une part (0..1) de ce qu'on détient.
BlinkResult buyCrypto(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, const std::string& id, long long amount);
BlinkResult sellCrypto(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, const std::string& id, double part);
double cryptoUnits(const nlohmann::json& save, const std::string& uid, const std::string& id);
double cryptoPrice(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& id);
std::vector<double> cryptoCloses(const nlohmann::json& save, const std::string& id);
// Variation sur n jours (fraction), d'après les clôtures.
double cryptoChange(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& id, int days);
// Ce que vaut tout ce qu'il a chez Blink (compte + cryptos au cours du moment).
long long blinkWorth(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid);
// Cours heure par heure jusqu'à hour (heures de jeu depuis le début) ; clôture chaque jour ; intérêts du jour versés
// une fois par jour (taux annuel / jours d'une année de jeu). Rattrape au plus 30 jours d'un coup.
void updateBlink(nlohmann::json& save, const BlinkTuning& tuning, long long hour, int daysPerMonth);

} // namespace afl::game::sim
