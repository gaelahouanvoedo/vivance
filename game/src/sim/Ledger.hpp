#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Banque du foyer : chaque habitant a son propre argent, il n'y a pas d'argent commun.
//  - ados et adultes : un compte bancaire (salaire, virements, achats, factures) ;
//  - enfants : pas de compte, seulement de l'argent de poche donné par un adulte ;
//  - bébés : rien.
// Les soldes vivent dans save["accounts"] (identifiant du personnage -> FCFA) ; save["money"] reste le total du
// foyer (résumé des menus). Les factures automatiques (loyer, taxe foncière) sont payées par le payeur des factures
// (save["bill_payer"], réglé dans l'appli Banque) ; tout le reste est payé par celui qui agit.
//
// Toute opération d'argent passe par le registre : chaque transaction porte un identifiant unique, une origine, une
// date et le compte concerné, et n'est appliquée qu'une seule fois (pas de double débit ni de double versement, même
// si l'action est relancée). Historique dans la sauvegarde : save["transactions"].
struct Transaction {
    std::string id;      // unique (voir newTransactionId)
    std::string kind;    // taxi, achat_logement, location, revente, caution, virement...
    std::string label;   // texte lisible (« Taxi Tukki Éco : Maison Citron → La Plage »)
    std::string origin;  // ce qui l'a provoquée (identifiant de parcelle, de course...)
    long long amount = 0;  // positif : crédit ; négatif : débit
    std::string account;   // identifiant du personnage ; vide : le payeur des factures
};

enum class LedgerResult { Applied, Duplicate, InsufficientFunds };

// Applique la transaction au compte concerné et l'inscrit dans l'historique. Un débit plus grand que le solde du
// compte est refusé (rien ne change). Une transaction déjà inscrite (même id) n'est pas rejouée.
// Partie sans compte (famille pas encore créée) : l'argent est celui de save["money"].
LedgerResult applyTransaction(nlohmann::json& save, const Transaction& transaction);
// Dépense faite dans la ville (famille : chaque débit du registre ; habitants : leurs sorties, sim/WorldLife) : notée
// pour la Bourse, qui la compte aux ventes de l'entreprise qui l'a encaissée (origine = lieu, ou genre de dépense).
void noteSpending(nlohmann::json& save, const std::string& origin, const std::string& kind, long long amount);
// Règle de l'argent : tout mouvement a une origine et une destination réelles. Les mouvements avec la ville (taxes,
// factures, loyers et cautions de la ville, papiers, école, ventes de terrains) passent par sa trésorerie
// save["city"]["treasury"] ; l'épargne, les crédits et leurs intérêts par la caisse de la banque save["banks"]["moneo"] ;
// une paie est notée save["payroll"] (o : lieu ou « job:<uid>:<métier> », a : montant) et sera prise, par la Bourse, sur
// la trésorerie de l'employeur (entreprise cotée du lieu) ou de la ville. Les achats en ville vont aux entreprises
// (noteSpending) ; virements, cadeaux, occasions, loyers reçus : réglés à part avec l'habitant concerné.
void notePayroll(nlohmann::json& save, const std::string& employer, long long amount);
void cityFlow(nlohmann::json& save, long long amountToCity);   // + : la ville reçoit ; - : elle paie
long long cityTreasury(const nlohmann::json& save);
bool hasTransaction(const nlohmann::json& save, const std::string& id);
// Identifiant unique : « <kind>-<millisecondes>-<compteur> ».
std::string newTransactionId(const std::string& kind);

constexpr size_t kLedgerHistory = 500;  // transactions gardées dans la sauvegarde (les plus récentes)

// --------------------------------------------------------------------------------------------- comptes
enum class AccountKind { None, Pocket, Bank };
AccountKind accountKind(const std::string& age);  // baby : aucun ; child : argent de poche ; teen et plus : compte

// Ouvre les comptes qui manquent (identifiants des membres, nouveaux membres, ancienne partie à argent commun) et
// ferme ceux des personnes parties (leur argent revient au payeur des factures). Les fonds communs d'une ancienne
// partie (ou d'une nouvelle famille) sont répartis entre les adultes selon member["funds_share"] (poids, réglé
// dans le créateur ; à parts égales par défaut). Sans effet si tout est déjà en place.
void ensureAccounts(nlohmann::json& save);

long long balance(const nlohmann::json& save, const std::string& uid);
long long householdTotal(const nlohmann::json& save);
bool hasAccounts(const nlohmann::json& save);

// Payeur des factures automatiques : celui choisi s'il a toujours un compte, sinon le premier adulte.
std::string billPayer(const nlohmann::json& save);
bool setBillPayer(nlohmann::json& save, const std::string& uid);

// Membres qui ont de l'argent (compte ou poche), dans l'ordre du foyer.
struct AccountHolder {
    std::string uid;
    std::string name;
    AccountKind kind = AccountKind::None;
    long long balance = 0;
};
std::vector<AccountHolder> accountHolders(const nlohmann::json& save);

enum class TransferResult { Done, SameAccount, NotAllowed, InvalidAmount, InsufficientFunds };
// Virement d'un membre à un autre (deux écritures, un seul identifiant de base : jamais rejoué). Un ado ou un adulte
// peut envoyer à un autre compte ; l'argent de poche d'un enfant ne vient que d'un adulte ; un enfant n'envoie rien.
TransferResult transfer(nlohmann::json& save, const std::string& from, const std::string& to, long long amount,
                        const std::string& id);

} // namespace afl::game::sim
