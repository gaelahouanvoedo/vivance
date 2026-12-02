// Tests de la banque du foyer (sim/Ledger) : un compte par habitant, pas d'argent commun ; fonds de départ partagés
// entre les adultes selon le créateur ; argent de poche des enfants ; payeur des factures ; virements.
#include "sim/Economy.hpp"
#include "sim/Ledger.hpp"

#include <cstdio>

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

nlohmann::json family() {
    return {{"money", 500000},
            {"sims", nlohmann::json::array({{{"first_name", "Awa"}, {"age", "adult"}, {"funds_share", 7}},
                                            {{"first_name", "Kofi"}, {"age", "adult"}, {"funds_share", 3}},
                                            {{"first_name", "Ada"}, {"age", "teen"}},
                                            {{"first_name", "Malik"}, {"age", "child"}},
                                            {{"first_name", "Bébé"}, {"age", "baby"}}})}};
}

std::string uid(const nlohmann::json& save, size_t i) {
    return save["sims"][i]["uid"].get<std::string>();
}
} // namespace

int main() {
    // Loyer au départ (mois de 30 jours, 90 000 / mois) : payé d'avance, puis au prorata des jours occupés.
    CHECK(Economy::rentOnLeave(90000, 3, 3, 10, 30) == 60000);    // mois payé, parti le 10 : 20 jours rendus
    CHECK(Economy::rentOnLeave(90000, 3, 3, 30, 30) == 0);        // dernier jour : rien à rendre
    CHECK(Economy::rentOnLeave(90000, 4, 3, 10, 30) == 150000);   // un mois d'avance en plus : rendu entier
    CHECK(Economy::rentOnLeave(90000, 2, 3, 10, 30) == -30000);   // mois impayé : 10 jours dus
    CHECK(Economy::rentOnLeave(90000, 1, 3, 10, 30) == -120000);  // un mois entier impayé avant
    CHECK(Economy::rentOnLeave(0, 1, 3, 10, 30) == 0);
    // Fonds de départ partagés entre les adultes selon leurs parts (70 % / 30 %) ; l'ado ouvre un compte vide,
    // l'enfant a une poche vide, le bébé n'a rien.
    auto save = family();
    ensureAccounts(save);
    CHECK(hasAccounts(save));
    CHECK(balance(save, uid(save, 0)) == 350000);
    CHECK(balance(save, uid(save, 1)) == 150000);
    CHECK(balance(save, uid(save, 2)) == 0 && save["accounts"].contains(uid(save, 2)));
    CHECK(save["accounts"].contains(uid(save, 3)));
    CHECK(!save["accounts"].contains(uid(save, 4)));
    CHECK(householdTotal(save) == 500000 && save["money"].get<long long>() == 500000);
    CHECK(!save["sims"][0].contains("funds_share"));  // la part ne sert qu'à l'ouverture
    CHECK(accountHolders(save).size() == 4);
    // Rien ne change si on rappelle (chaque écran le fait en s'ouvrant).
    ensureAccounts(save);
    CHECK(balance(save, uid(save, 0)) == 350000);

    // Chacun paie avec son propre argent : Kofi ne peut pas dépenser plus que ce qu'il a, même si Awa est riche.
    CHECK(applyTransaction(save, {"achat-1", "construction", "Lit", "maison", -200000, uid(save, 1)}) == LedgerResult::InsufficientFunds);
    CHECK(applyTransaction(save, {"achat-2", "construction", "Lit", "maison", -100000, uid(save, 1)}) == LedgerResult::Applied);
    CHECK(balance(save, uid(save, 1)) == 50000 && balance(save, uid(save, 0)) == 350000);
    CHECK(save["transactions"].back()["account"] == uid(save, 1));
    CHECK(householdTotal(save) == 400000);
    // Le bébé n'a pas d'argent : il ne paie rien.
    CHECK(applyTransaction(save, {"achat-3", "taxi", "Taxi", "plage", -100, uid(save, 4)}) == LedgerResult::InsufficientFunds);

    // Payeur des factures : le premier adulte par défaut, puis celui qu'on choisit (pas un enfant).
    CHECK(billPayer(save) == uid(save, 0));
    CHECK(!setBillPayer(save, uid(save, 3)));
    CHECK(setBillPayer(save, uid(save, 1)));
    CHECK(applyTransaction(save, {"loyer-1", "loyer", "Loyer", "maison", -30000}) == LedgerResult::Applied);  // sans compte : le payeur
    CHECK(balance(save, uid(save, 1)) == 20000);

    // Virements : entre comptes, argent de poche d'un adulte à un enfant ; jamais d'un enfant, ni d'un ado vers un enfant.
    CHECK(transfer(save, uid(save, 0), uid(save, 2), 10000, "v1") == TransferResult::Done);
    CHECK(balance(save, uid(save, 2)) == 10000 && balance(save, uid(save, 0)) == 340000);
    CHECK(transfer(save, uid(save, 0), uid(save, 2), 10000, "v1") == TransferResult::Done);  // même virement : pas rejoué
    CHECK(balance(save, uid(save, 2)) == 10000);
    CHECK(transfer(save, uid(save, 0), uid(save, 3), 2000, "v2") == TransferResult::Done);
    CHECK(balance(save, uid(save, 3)) == 2000);
    CHECK(transfer(save, uid(save, 2), uid(save, 3), 1000, "v3") == TransferResult::NotAllowed);   // ado -> enfant
    CHECK(transfer(save, uid(save, 3), uid(save, 0), 1000, "v4") == TransferResult::NotAllowed);   // enfant -> adulte
    CHECK(transfer(save, uid(save, 0), uid(save, 4), 1000, "v5") == TransferResult::NotAllowed);   // bébé
    CHECK(transfer(save, uid(save, 2), uid(save, 0), 50000, "v6") == TransferResult::InsufficientFunds);
    CHECK(transfer(save, uid(save, 0), uid(save, 0), 1000, "v7") == TransferResult::SameAccount);
    CHECK(transfer(save, uid(save, 0), uid(save, 1), 0, "v8") == TransferResult::InvalidAmount);
    // L'enfant dépense son argent de poche.
    CHECK(applyTransaction(save, {"glace", "achat", "Glace", "plage", -500, uid(save, 3)}) == LedgerResult::Applied);
    CHECK(balance(save, uid(save, 3)) == 1500);

    // Un membre quitte le foyer : son argent revient au payeur des factures, rien ne se perd.
    const long long total = householdTotal(save);
    const std::string kofi = uid(save, 1);
    const long long ada = balance(save, uid(save, 2));
    save["sims"].erase(2);  // Ada part
    ensureAccounts(save);
    CHECK(householdTotal(save) == total);
    CHECK(balance(save, kofi) == 20000 + ada);

    // Ancienne partie à argent commun : partagé à parts égales entre les adultes, le reste au premier.
    nlohmann::json old = {{"money", 100001},
                          {"sims", nlohmann::json::array({{{"first_name", "A"}, {"uid", "sim-1"}}, {{"first_name", "B"}, {"uid", "sim-2"}}})}};
    ensureAccounts(old);
    CHECK(balance(old, "sim-1") == 50001 && balance(old, "sim-2") == 50000);

    // Famille pas encore créée : l'argent reste commun en attendant les membres.
    nlohmann::json empty = {{"money", 500000}, {"sims", nlohmann::json::array()}};
    ensureAccounts(empty);
    CHECK(!hasAccounts(empty));
    CHECK(applyTransaction(empty, {"t", "taxi", "Taxi", "x", -1000}) == LedgerResult::Applied);
    CHECK(empty["money"].get<long long>() == 499000);

    if (failures == 0) std::printf("banque : tout est bon\n");
    return failures == 0 ? 0 : 1;
}
