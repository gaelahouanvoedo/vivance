#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace afl::game::sim {

// Réglages économiques (data/tuning/economy.xml) : monnaie et fonds de départ.
struct Economy {
    // Monnaie du jeu (economy.xml Currency) : l'ance (₳). Les montants sont gardés partout en centièmes (subunits par unité) ;
    // seul l'affichage les ramène à l'unité.
    std::string currencyName = "Ance";
    std::string currencyPlural = "Ances";
    std::string currencySymbol = "₳";
    long long subunits = 100;
    long long startingFunds = 500'000;      // fortune du foyer proposée par défaut dans le créateur
    long long startingFundsMax = 5'000'000; // fortune de départ du foyer au plus (répartie entre les adultes)
    long long startingFundsStep = 250'000;  // pas des boutons + / - du créateur
    int depositMonths = 2;  // location : caution (rendue au départ)
    int advanceMonths = 1;  // location : loyers payés d'avance à l'entrée
    // Banque (un compte par habitant) : montants proposés pour un virement, amitié gagnée en recevant un virement
    // et en se faisant inviter (taxi payé par un autre).
    std::vector<long long> transferAmounts{1000, 2500, 5000, 10000, 25000, 50000, 100000};
    float transferFriendship = 3.0f;
    float treatFriendship = 1.0f;
    double landGrowth = 0.03;  // terrains à revendre : hausse de leur valeur par mois de jeu (composée)
    // Valeur d'un terrain au mois de jeu donné (1 : premier mois) : prix de départ, augmenté chaque mois.
    long long landValue(long long basePrice, long long month) const;

    long long rentalDeposit(long long monthlyRent) const { return monthlyRent * depositMonths; }
    long long rentalEntry(long long monthlyRent) const { return monthlyRent * (depositMonths + advanceMonths); }
    // Départ d'une location en cours de mois : le loyer se paie d'avance, au prorata des jours occupés. Le jour du
    // départ compte comme occupé. Positif : jours payés d'avance non occupés, rendus (mois en cours et mois d'avance) ;
    // négatif : loyers impayés dus (mois entiers d'avant, plus les jours occupés du mois en cours).
    static long long rentOnLeave(long long monthlyRent, long long paidThroughMonth, long long month, int dayOfMonth,
                                 int daysPerMonth) {
        if (monthlyRent <= 0 || daysPerMonth <= 0) return 0;
        const long long used = std::clamp(dayOfMonth, 1, daysPerMonth);
        if (paidThroughMonth >= month) {
            return monthlyRent * (daysPerMonth - used) / daysPerMonth + (paidThroughMonth - month) * monthlyRent;
        }
        return -((month - 1 - paidThroughMonth) * monthlyRent + monthlyRent * used / daysPerMonth);
    }

    static Economy load(const std::filesystem::path& file);
    // « 10 000 ₳ » (fr) / « 10,000 ₳ » (en) pour 1 000 000 centièmes : séparateur et modèle de la langue du jeu.
    std::string format(long long amount) const;
};

} // namespace afl::game::sim
