#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Les deux services facturés au compteur.
enum class Meter { Power, Water };
inline constexpr std::array<Meter, 2> kMeters{Meter::Power, Meter::Water};
const char* meterId(Meter meter);  // « power », « water » (clés de la sauvegarde, des avis et des textes)

// Réglages des factures (data/tuning/utilities.xml), en centièmes d'ance.
struct UtilitiesTuning {
    // Calendrier : un mois de jeu (days_per_month journées) vaut un mois réel de real_days_per_month jours. La
    // consommation mesurée pendant le mois de jeu est ramenée à un mois réel avant d'être facturée, pour rester à
    // l'échelle des loyers et des salaires (montants mensuels réels).
    double realDaysPerMonth = 30.0;
    int dueDays = 3;               // jours de jeu pour payer une facture avant la coupure
    struct Rate {
        double tariff = 0.0;       // prix d'une unité (kWh, litre)
        long long fixed = 0;       // abonnement mensuel
        double base = 0.0;         // consommation permanente par heure (frigo, veilles ; kW pour l'électricité)
    };
    Rate power{112.0, 1000, 0.12};
    Rate water{0.75, 1500, 0.0};
    double propertyTaxRate = 0.05;  // part de la valeur locative annuelle (propriétaires)
    const Rate& rate(Meter meter) const { return meter == Meter::Power ? power : water; }
    static UtilitiesTuning load(const std::filesystem::path& file);
};

// Électricité et eau facturées au réel chaque mois, taxe foncière : l'état vit dans la sauvegarde
// (save["utilities"]) et chaque opération d'argent passe par le registre des transactions (identifiant unique : jamais
// deux fois). Logique pure, sans affichage : l'écran lui donne le temps écoulé, la consommation, et lui demande les
// paiements.
class Utilities {
public:
    Utilities(nlohmann::json& save, const UtilitiesTuning& tuning);

    // Électricité consommée pendant hours heures de jeu, avec kwInUse kW d'appareils allumés (en plus de la base).
    void consume(double hours, double kwInUse);
    void useWater(double liters);
    // Chaque nouveau jour (day : 1, 2, 3...) : relevé et factures le 1er du mois, échéances et coupures, taxe foncière.
    void onDay(long long day, int daysPerMonth);

    // Facture en attente d'un service.
    struct Bill {
        long long amount = 0;   // à payer (une facture impayée précédente comprise)
        long long dueDay = 0;   // dernier jour pour payer (jour de jeu)
        long long month = 0;    // mois facturé
        double usage = 0.0;     // consommation facturée (kWh, litres : ramenée au mois réel)
    };
    std::optional<Bill> bill(Meter meter) const;
    bool cut(Meter meter) const;
    bool powerCut() const { return cut(Meter::Power); }
    bool waterCut() const { return cut(Meter::Water); }
    // Consommation depuis le dernier relevé, ramenée au mois réel, et montant estimé de la prochaine facture.
    double usageSoFar(Meter meter, int daysPerMonth) const;
    long long estimate(Meter meter, int daysPerMonth) const;
    long long advance(Meter meter) const;  // avance déduite de la prochaine facture (ancien crédit prépayé)

    // Paiement de la facture en attente (account : celui qui paie ; vide : le payeur des factures). false : rien à
    // payer ou fonds insuffisants.
    bool pay(Meter meter, long long day, const std::string& account = {});

    // Ce qui s'est passé : facture, coupure, rétablissement, taxe foncière...
    struct Notice {
        std::string kind;  // power_bill, water_bill, power_cut, water_cut, power_back, water_back, property_tax, tax_overdue
        long long amount = 0;
    };
    std::vector<Notice> takeNotices() { return std::exchange(notices_, {}); }

private:
    nlohmann::json& state();
    const nlohmann::json& state() const;
    nlohmann::json& meter(Meter meter);
    const nlohmann::json& meter(Meter meter) const;
    void migrate();  // anciennes parties : compteur prépayé et facture d'eau bimestrielle

    nlohmann::json& save_;
    const UtilitiesTuning& tuning_;
    std::vector<Notice> notices_;
};

} // namespace afl::game::sim
