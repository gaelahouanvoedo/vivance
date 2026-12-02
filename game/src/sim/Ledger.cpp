#include "Ledger.hpp"

#include <set>
#include <algorithm>
#include <atomic>
#include <chrono>

namespace afl::game::sim {

namespace {

bool isAdult(const std::string& age) {
    return age == "young_adult" || age == "adult" || age == "elder";
}

std::string ageOf(const nlohmann::json& sim) {
    return sim.value("age", std::string("young_adult"));
}

const nlohmann::json* findSim(const nlohmann::json& save, const std::string& uid) {
    const auto sims = save.find("sims");
    if (uid.empty() || sims == save.end() || !sims->is_array()) return nullptr;
    for (const auto& sim : *sims) {
        if (sim.value("uid", std::string()) == uid) return &sim;
    }
    return nullptr;
}

AccountKind kindOf(const nlohmann::json& save, const std::string& uid) {
    const nlohmann::json* sim = findSim(save, uid);
    return sim ? accountKind(ageOf(*sim)) : AccountKind::None;
}

std::string trimmed(std::string s) {
    const auto first = s.find_first_not_of(" 	");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" 	") - first + 1);
}

std::string nameOf(const nlohmann::json& save, const std::string& uid) {
    const nlohmann::json* sim = findSim(save, uid);
    return sim ? trimmed(sim->value("first_name", std::string())) : std::string();
}

void recordTotal(nlohmann::json& save) {
    save["money"] = householdTotal(save);
}

} // namespace

AccountKind accountKind(const std::string& age) {
    if (age == "baby") return AccountKind::None;
    if (age == "child") return AccountKind::Pocket;
    return AccountKind::Bank;
}

bool hasTransaction(const nlohmann::json& save, const std::string& id) {
    const auto history = save.find("transactions");
    if (history == save.end() || !history->is_array()) return false;
    for (const auto& t : *history) {
        if (t.value("id", std::string()) == id) return true;
    }
    return false;
}

bool hasAccounts(const nlohmann::json& save) {
    const auto accounts = save.find("accounts");
    return accounts != save.end() && accounts->is_object() && !accounts->empty();
}

long long balance(const nlohmann::json& save, const std::string& uid) {
    if (!hasAccounts(save)) return uid.empty() ? save.value("money", 0LL) : 0;
    const auto& accounts = save["accounts"];
    const auto it = accounts.find(uid.empty() ? billPayer(save) : uid);
    return it != accounts.end() && it->is_number() ? it->get<long long>() : 0;
}

long long householdTotal(const nlohmann::json& save) {
    if (!hasAccounts(save)) return save.value("money", 0LL);
    long long total = 0;
    for (const auto& [uid, value] : save["accounts"].items()) {
        if (value.is_number()) total += value.get<long long>();
    }
    return total;
}

std::string billPayer(const nlohmann::json& save) {
    if (!hasAccounts(save)) return {};
    const auto& accounts = save["accounts"];
    const std::string chosen = save.value("bill_payer", std::string());
    if (accounts.contains(chosen) && kindOf(save, chosen) == AccountKind::Bank) return chosen;
    std::string firstBank;
    for (const auto& sim : save.value("sims", nlohmann::json::array())) {
        const std::string uid = sim.value("uid", std::string());
        if (!accounts.contains(uid) || accountKind(ageOf(sim)) != AccountKind::Bank) continue;
        if (isAdult(ageOf(sim))) return uid;
        if (firstBank.empty()) firstBank = uid;
    }
    return firstBank;
}

bool setBillPayer(nlohmann::json& save, const std::string& uid) {
    if (!hasAccounts(save) || !save["accounts"].contains(uid) || kindOf(save, uid) != AccountKind::Bank) return false;
    save["bill_payer"] = uid;
    return true;
}

std::vector<AccountHolder> accountHolders(const nlohmann::json& save) {
    std::vector<AccountHolder> out;
    if (!hasAccounts(save)) return out;
    for (const auto& sim : save.value("sims", nlohmann::json::array())) {
        const std::string uid = sim.value("uid", std::string());
        if (!save["accounts"].contains(uid)) continue;
        out.push_back({uid, trimmed(sim.value("first_name", std::string())), accountKind(ageOf(sim)), balance(save, uid)});
    }
    return out;
}

void ensureAccounts(nlohmann::json& save) {
    auto sims = save.find("sims");
    if (sims == save.end() || !sims->is_array() || sims->empty()) return;  // famille pas encore créée : fonds en attente
    // Identifiants stables des membres (même règle que TimeSession).
    int next = 1;
    for (auto& sim : *sims) {
        if (sim.contains("uid")) continue;
        while (true) {
            const std::string candidate = "sim-" + std::to_string(next);
            bool used = false;
            for (const auto& other : *sims) used |= other.value("uid", std::string()) == candidate;
            if (!used) break;
            ++next;
        }
        sim["uid"] = "sim-" + std::to_string(next++);
    }
    const bool fresh = !hasAccounts(save);
    if (!save.contains("accounts") || !save["accounts"].is_object()) save["accounts"] = nlohmann::json::object();
    auto& accounts = save["accounts"];
    // Un compte (ou une poche) pour chacun de ceux qui y ont droit.
    for (const auto& sim : *sims) {
        const std::string uid = sim.value("uid", std::string());
        if (accountKind(ageOf(sim)) != AccountKind::None && !accounts.contains(uid)) accounts[uid] = 0;
    }
    if (accounts.empty()) {
        save.erase("accounts");  // que des bébés : l'argent reste commun en attendant
        return;
    }
    if (fresh) {
        // Fonds communs (nouvelle famille, ancienne partie) : partagés entre les adultes selon le créateur.
        long long pool = save.value("money", 0LL);
        std::vector<std::pair<std::string, long long>> shares;
        for (const auto& sim : *sims) {
            if (!isAdult(ageOf(sim))) continue;
            shares.emplace_back(sim.value("uid", std::string()), std::max(0LL, sim.value("funds_share", 1LL)));
        }
        if (shares.empty()) {  // pas d'adulte : les ados se partagent l'argent
            for (const auto& sim : *sims) {
                if (accountKind(ageOf(sim)) == AccountKind::Bank) shares.emplace_back(sim.value("uid", std::string()), 1);
            }
        }
        if (shares.empty()) shares.emplace_back(accounts.begin().key(), 1);
        long long weights = 0;
        for (const auto& [uid, w] : shares) weights += w;
        if (weights == 0) {
            for (auto& [uid, w] : shares) w = 1;
            weights = static_cast<long long>(shares.size());
        }
        long long given = 0;
        for (const auto& [uid, w] : shares) {
            const long long part = pool * w / weights / 100 * 100;  // arrondi à 100 FCFA
            accounts[uid] = part;
            given += part;
        }
        accounts[shares.front().first] = accounts[shares.front().first].get<long long>() + (pool - given);  // le reste
    }
    for (auto& sim : *sims) sim.erase("funds_share");
    // Comptes des personnes qui ne sont plus dans le foyer : leur argent revient au payeur des factures.
    std::vector<std::string> gone;
    for (const auto& [uid, value] : accounts.items()) {
        if (!findSim(save, uid)) gone.push_back(uid);
    }
    for (const std::string& uid : gone) {
        const long long left = accounts[uid].is_number() ? accounts[uid].get<long long>() : 0;
        accounts.erase(uid);
        if (left != 0 && !accounts.empty()) {
            const std::string to = billPayer(save);
            accounts[to] = accounts[to].get<long long>() + left;
        }
    }
    recordTotal(save);
}

LedgerResult applyTransaction(nlohmann::json& save, const Transaction& transaction) {
    if (hasTransaction(save, transaction.id)) return LedgerResult::Duplicate;
    std::string account;
    long long before = 0;
    if (hasAccounts(save)) {
        account = transaction.account.empty() ? billPayer(save) : transaction.account;
        // Un versement à quelqu'un sans compte (bébé) va au payeur des factures ; un débit est refusé.
        if (!save["accounts"].contains(account)) {
            if (transaction.amount < 0) return LedgerResult::InsufficientFunds;
            account = billPayer(save);
        }
        before = save["accounts"][account].get<long long>();
    } else {
        before = save.value("money", 0LL);
    }
    if (transaction.amount < 0 && before + transaction.amount < 0) return LedgerResult::InsufficientFunds;
    const long long after = before + transaction.amount;
    if (account.empty()) save["money"] = after;
    else {
        save["accounts"][account] = after;
        recordTotal(save);
    }
    const auto now = std::chrono::system_clock::now();
    auto& history = save["transactions"];
    if (!history.is_array()) history = nlohmann::json::array();
    history.push_back({{"id", transaction.id},
                       {"kind", transaction.kind},
                       {"label", transaction.label},
                       {"origin", transaction.origin},
                       {"amount", transaction.amount},
                       {"account", account},
                       {"balance", after},
                       {"day", save.value("day", 1)},
                       {"time", std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count()}});
    if (history.size() > kLedgerHistory) history.erase(history.begin(), history.end() - static_cast<long>(kLedgerHistory));
    if (transaction.amount < 0) noteSpending(save, transaction.origin, transaction.kind, -transaction.amount);
    // La contrepartie (règle de l'argent) : la ville, la banque ou l'employeur.
    static const std::set<std::string> kCity{"taxe_fonciere", "loyer", "location", "caution_rendue", "loyer_prorata", "papiers",
                                             "mariage", "electricite", "eau", "scolarite", "cantine", "car_scolaire", "uniforme",
                                             "fournitures", "universite", "activite", "achat_terrain", "vente_terrain",
                                             "achat_logement", "revente", "pension"};
    static const std::set<std::string> kBank{"epargne", "objectif", "interets", "credit", "pret", "remboursement"};
    if (kCity.contains(transaction.kind)) {
        cityFlow(save, -transaction.amount);
    } else if (kBank.contains(transaction.kind)) {
        auto& banks = save["banks"];
        if (!banks.is_object()) banks = nlohmann::json::object();
        banks["moneo"] = banks.value("moneo", 0LL) - transaction.amount;
    } else if (transaction.kind == "salaire" && transaction.amount > 0) {
        notePayroll(save, transaction.origin, transaction.amount);
    }
    return LedgerResult::Applied;
}

void cityFlow(nlohmann::json& save, long long amountToCity) {
    auto& city = save["city"];
    if (!city.is_object()) city = nlohmann::json::object();
    city["treasury"] = city.value("treasury", 0LL) + amountToCity;
}

long long cityTreasury(const nlohmann::json& save) { return save.value("city", nlohmann::json::object()).value("treasury", 0LL); }

void notePayroll(nlohmann::json& save, const std::string& employer, long long amount) {
    if (amount <= 0) return;
    auto& list = save["payroll"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back({{"o", employer}, {"a", amount}});
    if (list.size() > 20000) list.erase(list.begin(), list.begin() + 5000);
}

void noteSpending(nlohmann::json& save, const std::string& origin, const std::string& kind, long long amount) {
    if (amount <= 0) return;
    auto& list = save["spending"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back({{"o", origin}, {"k", kind}, {"a", amount}});
    if (list.size() > 20000) list.erase(list.begin(), list.begin() + 5000);   // jamais compté (pas de Bourse) : on borne
}

TransferResult transfer(nlohmann::json& save, const std::string& from, const std::string& to, long long amount,
                        const std::string& id) {
    if (amount <= 0) return TransferResult::InvalidAmount;
    if (from == to) return TransferResult::SameAccount;
    if (!hasAccounts(save) || !save["accounts"].contains(from) || !save["accounts"].contains(to)) return TransferResult::NotAllowed;
    const AccountKind source = kindOf(save, from);
    const AccountKind target = kindOf(save, to);
    if (source != AccountKind::Bank || target == AccountKind::None) return TransferResult::NotAllowed;
    const nlohmann::json* giver = findSim(save, from);
    if (target == AccountKind::Pocket && (!giver || !isAdult(ageOf(*giver)))) return TransferResult::NotAllowed;
    if (hasTransaction(save, id + "-envoi")) return TransferResult::Done;  // déjà fait (clic répété)
    if (balance(save, from) < amount) return TransferResult::InsufficientFunds;
    const bool pocket = target == AccountKind::Pocket;
    const std::string fromName = nameOf(save, from);
    const std::string toName = nameOf(save, to);
    applyTransaction(save, {id + "-envoi", pocket ? "argent_de_poche" : "virement",
                            (pocket ? "Argent de poche pour " : "Virement à ") + toName, to, -amount, from});
    applyTransaction(save, {id + "-reception", pocket ? "argent_de_poche" : "virement",
                            (pocket ? "Argent de poche de " : "Virement de ") + fromName, from, amount, to});
    return TransferResult::Done;
}

std::string newTransactionId(const std::string& kind) {
    static std::atomic<unsigned> counter{0};
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    return kind + "-" + std::to_string(ms) + "-" + std::to_string(counter.fetch_add(1));
}

} // namespace afl::game::sim
