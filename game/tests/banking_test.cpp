// Tests de l'appli Banque (sim/Banking) : catégories, statistiques du jour et du mois, épargne et intérêts,
// objectifs, budget et alertes, papiers, micro-crédit (plafond, mensualités, retards, confiance).
#include "sim/Banking.hpp"
#include "sim/Ledger.hpp"

#include <cstdio>
#include <filesystem>

using namespace afl::game::sim;

namespace {
int failures = 0;
void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)
} // namespace

int main() {
    const BankTuning t = BankTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "bank.xml");
    CHECK(t.categories.size() >= 5);
    CHECK(t.document("id_card") && t.document("residence")->needsHome);
    CHECK(t.goal("car") != nullptr);
    CHECK(category("salaire") == "income" && category("taxi") == "transport" && category("loyer") == "housing" &&
          category("inconnu") == "other");

    nlohmann::json save = {{"money", 400000}, {"day", 1},
                           {"sims", nlohmann::json::array({{{"first_name", "Awa"}, {"age", "adult"}, {"uid", "sim-1"}}})}};
    ensureAccounts(save);
    const std::string a = "sim-1";
    CHECK(balance(save, a) == 400000);

    // Statistiques : un taxi et un salaire le jour 1, des courses le jour 2.
    applyTransaction(save, {"t1", "taxi", "Taxi", "", -3000, a});
    applyTransaction(save, {"t2", "salaire", "Salaire", "", 100000, a});
    save["day"] = 2;
    applyTransaction(save, {"t3", "courses", "Courses", "", -70000, a});
    const Totals d1 = dayTotals(save, a, 1);
    CHECK(d1.in == 100000 && d1.out == 3000);
    const auto spent = monthSpending(save, a, 1, 30);
    CHECK(spent.at("transport") == 3000 && spent.at("food") == 70000 && !spent.contains("income"));
    const auto daily = monthDaily(save, a, 1, 30);
    CHECK(daily.size() == 30 && daily[0] == 97000 && daily[1] == -70000);

    // Budget : nourriture 60 000 dépassée -> une seule alerte ce mois.
    const auto alerts = newBudgetAlerts(save, a, t, 1, 30);
    CHECK(alerts.size() == 1 && alerts[0] == "food");
    CHECK(newBudgetAlerts(save, a, t, 1, 30).empty());
    setBudget(save, a, "food", 100000);
    CHECK(budgetFor(save, a, "food", t) == 100000);

    // Épargne : versement, retrait, intérêts du mois (une seule fois).
    const long long before = balance(save, a);
    CHECK(deposit(save, a, 200000, "e1"));
    CHECK(savings(save, a) == 200000 && balance(save, a) == before - 200000);
    CHECK(!withdraw(save, a, 300000, "e2"));
    CHECK(withdraw(save, a, 50000, "e3") && savings(save, a) == 150000);
    auto notices = bankMonth(save, t, 2);
    CHECK(notices.size() == 1 && notices[0].kind == "interest" && notices[0].amount == 750);
    CHECK(bankMonth(save, t, 2).empty());

    // Objectifs : mettre de côté, atteindre, clore (l'argent revient).
    const std::string g = addGoal(save, a, *t.goal("phone"), 2);
    CHECK(goals(save, a).size() == 1);
    CHECK(contribute(save, a, g, 100000, "g1") == GoalResult::Saved);
    CHECK(contribute(save, a, g, 100000, "g2") == GoalResult::Reached);
    CHECK(goalsTotal(save, a) == 120000);
    const long long b2 = balance(save, a);
    CHECK(closeGoal(save, a, g, "g3") && balance(save, a) == b2 + 120000 && goals(save, a).empty());

    // Papiers : la carte d'identité est prête 2 jours après ; le certificat exige un logement.
    CHECK(requestDocument(save, a, t, "residence", 2, false, "p0") == DocumentResult::NeedsHome);
    CHECK(requestDocument(save, a, t, "id_card", 2, false, "p1") == DocumentResult::Requested);
    CHECK(documentState(save, a, "id_card", 3) == DocumentState::Pending);
    CHECK(documentState(save, a, "id_card", 4) == DocumentState::Ready);
    CHECK(requestDocument(save, a, t, "id_card", 4, false, "p2") == DocumentResult::AlreadyHave);

    // Micro-crédit : il faut la carte ; plafond selon la confiance (50 % de 1 000 000).
    CHECK(takeLoan(save, a, t, 100000, 3, 2, 3, "l0") == LoanResult::NoDocument);
    CHECK(loanLimit(save, a, t) == 500000);
    CHECK(takeLoan(save, a, t, 600000, 3, 2, 4, "l1") == LoanResult::TooMuch);
    const long long b3 = balance(save, a);
    CHECK(takeLoan(save, a, t, 100000, 3, 2, 4, "l2") == LoanResult::Granted);
    CHECK(balance(save, a) == b3 + 100000);
    CHECK(takeLoan(save, a, t, 50000, 3, 2, 4, "l3") == LoanResult::AlreadyHasLoan);
    CHECK(monthlyPayment(100000, 3, t) == 35400);
    CHECK(debt(save, a) == 35400 * 3);
    // Mois 3 : mensualité payée, confiance +3.
    notices = bankMonth(save, t, 3);
    CHECK(debt(save, a) == 35400 * 2 && trust(save, a, t) == 53);
    // Mois 4 : plus d'argent sur le compte -> retard, confiance -15.
    save["accounts"][a] = 0;
    notices = bankMonth(save, t, 4);
    CHECK(trust(save, a, t) == 38 && loans(save, a)[0].late == 1);
    // Remboursement anticipé.
    save["accounts"][a] = 200000;
    CHECK(repayLoan(save, a, "l2", t, "r1"));
    CHECK(loans(save, a).empty() && trust(save, a, t) == 48);

    if (failures == 0) std::printf("banking : OK\n");
    return failures == 0 ? 0 : 1;
}
