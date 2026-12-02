#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Appli Banque, au-delà des comptes du registre (Ledger) : épargne et intérêts, objectifs d'épargne, budget du mois
// par catégorie, papiers (carte d'identité, certificat de résidence), micro-crédit avec score de confiance,
// statistiques de l'historique. Tout l'argent qui bouge passe par applyTransaction (identifiants uniques).
// État par personne : save["bank"][uid] = {savings, goals[], budget{}, docs{}, loans[], trust, alerts{}}.
// Réglages : data/tuning/bank.xml.

struct GoalPreset {
    std::string id;
    long long target = 0;
    std::string icon;
};
struct DocumentKind {
    std::string id;
    long long fee = 0;
    int days = 1;              // délai avant d'être prêt (jours de jeu)
    bool needsHome = false;    // certificat de résidence : il faut un logement
};
struct BankTuning {
    double savingsMonthlyRate = 0.005;          // intérêts versés le 1er du mois
    std::vector<std::string> categories;        // ordre d'affichage
    std::map<std::string, long long> defaultBudget;
    std::vector<GoalPreset> goals;
    std::vector<DocumentKind> documents;
    // Micro-crédit
    long long loanMax = 1'000'000;              // plafond à confiance 100
    double loanMonthlyRate = 0.02;              // intérêts par mois, sur le capital
    std::vector<int> loanMonths{3, 6, 12};
    std::vector<long long> loanAmounts{50000, 100000, 250000, 500000};
    int trustStart = 50;
    int trustOnTime = 3;
    int trustLate = 15;
    int trustPaidOff = 10;
    int trustMinimum = 20;                      // en dessous : plus de crédit
    std::string loanDocument = "id_card";       // papier exigé
    int requestFriendship = 30;                 // amitié minimale pour qu'un habitant prête de l'argent
    long long requestMaxTownie = 20000;
    static BankTuning load(const std::filesystem::path& file);
    const DocumentKind* document(const std::string& id) const;
    const GoalPreset* goal(const std::string& id) const;
};

// Catégorie d'une transaction d'après son genre (salaire -> income, loyer -> housing, taxi -> transport...).
std::string category(const std::string& kind);

// ------------------------------------------------------------------ statistiques
struct Totals {
    long long in = 0;
    long long out = 0;   // positif
};
Totals dayTotals(const nlohmann::json& save, const std::string& uid, long long day);
// Dépenses du mois par catégorie (positives) ; mois de daysPerMonth jours.
std::map<std::string, long long> monthSpending(const nlohmann::json& save, const std::string& uid, long long month, int daysPerMonth);
// Solde net de chaque jour du mois (entrées - sorties), pour le graphique.
std::vector<long long> monthDaily(const nlohmann::json& save, const std::string& uid, long long month, int daysPerMonth);

// ------------------------------------------------------------------ épargne
long long savings(const nlohmann::json& save, const std::string& uid);
bool deposit(nlohmann::json& save, const std::string& uid, long long amount, const std::string& id);
bool withdraw(nlohmann::json& save, const std::string& uid, long long amount, const std::string& id);

// ------------------------------------------------------------------ objectifs
struct SavingsGoal {
    std::string id;       // identifiant unique
    std::string preset;   // voiture, maison, voyage...
    long long target = 0;
    long long saved = 0;
};
std::vector<SavingsGoal> goals(const nlohmann::json& save, const std::string& uid);
std::string addGoal(nlohmann::json& save, const std::string& uid, const GoalPreset& preset, long long day);
enum class GoalResult { Saved, Reached, NotFound, InsufficientFunds };
GoalResult contribute(nlohmann::json& save, const std::string& uid, const std::string& goalId, long long amount, const std::string& id);
// Clore un objectif : l'argent mis de côté revient sur le compte.
bool closeGoal(nlohmann::json& save, const std::string& uid, const std::string& goalId, const std::string& id);
long long goalsTotal(const nlohmann::json& save, const std::string& uid);

// ------------------------------------------------------------------ budget
long long budgetFor(const nlohmann::json& save, const std::string& uid, const std::string& cat, const BankTuning& tuning);
void setBudget(nlohmann::json& save, const std::string& uid, const std::string& cat, long long limit);
// Catégories qui viennent de dépasser leur budget ce mois (une seule alerte par catégorie et par mois).
std::vector<std::string> newBudgetAlerts(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, long long month,
                                         int daysPerMonth);

// ------------------------------------------------------------------ papiers
enum class DocumentState { None, Pending, Ready };
DocumentState documentState(const nlohmann::json& save, const std::string& uid, const std::string& doc, long long day);
enum class DocumentResult { Requested, AlreadyHave, NeedsHome, InsufficientFunds, Unknown };
DocumentResult requestDocument(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, const std::string& doc,
                               long long day, bool hasHome, const std::string& id);

// ------------------------------------------------------------------ micro-crédit
struct Loan {
    std::string id;
    long long principal = 0;
    long long remaining = 0;   // reste à rembourser (intérêts compris)
    long long monthly = 0;
    int months = 0;
    long long firstMonth = 0;  // premier mois de remboursement
    int late = 0;
};
int trust(const nlohmann::json& save, const std::string& uid, const BankTuning& tuning);
std::vector<Loan> loans(const nlohmann::json& save, const std::string& uid);
long long loanLimit(const nlohmann::json& save, const std::string& uid, const BankTuning& tuning);
long long monthlyPayment(long long principal, int months, const BankTuning& tuning);
enum class LoanResult { Granted, NoDocument, LowTrust, TooMuch, AlreadyHasLoan, Invalid };
LoanResult takeLoan(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, long long amount, int months,
                    long long month, long long day, const std::string& id);
bool repayLoan(nlohmann::json& save, const std::string& uid, const std::string& loanId, const BankTuning& tuning, const std::string& id);
long long debt(const nlohmann::json& save, const std::string& uid);

// ------------------------------------------------------------------ le 1er du mois
struct BankNotice {
    std::string kind;   // interest, loan_paid, loan_late, loan_done
    std::string uid;
    long long amount = 0;
};
// Intérêts de l'épargne et mensualités des crédits (identifiants par mois : jamais deux fois).
std::vector<BankNotice> bankMonth(nlohmann::json& save, const BankTuning& tuning, long long month);

} // namespace afl::game::sim
