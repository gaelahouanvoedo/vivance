#include "sim/Banking.hpp"

#include "sim/Ledger.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {
namespace {

nlohmann::json& stateOf(nlohmann::json& save, const std::string& uid) {
    auto& bank = save["bank"];
    if (!bank.is_object()) bank = nlohmann::json::object();
    auto& s = bank[uid];
    if (!s.is_object()) s = nlohmann::json::object();
    return s;
}
nlohmann::json stateOf(const nlohmann::json& save, const std::string& uid) {
    const auto bank = save.find("bank");
    if (bank == save.end() || !bank->is_object()) return nlohmann::json::object();
    const auto s = bank->find(uid);
    return s != bank->end() && s->is_object() ? *s : nlohmann::json::object();
}
std::vector<long long> parseList(const char* text) {
    std::vector<long long> out;
    std::istringstream in(text);
    for (long long v; in >> v;) out.push_back(v);
    return out;
}
long long monthOfDay(long long day, int daysPerMonth) {
    return (day - 1) / std::max(1, daysPerMonth) + 1;
}

} // namespace

BankTuning BankTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Banque : tuning illisible " + file.string());
    BankTuning t;
    const auto root = doc.child("Bank");
    if (const auto s = root.child("Savings")) t.savingsMonthlyRate = s.attribute("monthly_rate").as_double(t.savingsMonthlyRate);
    for (auto b : root.child("Budget").children("Category")) {
        t.categories.push_back(b.attribute("id").as_string());
        t.defaultBudget[b.attribute("id").as_string()] = b.attribute("limit").as_llong();
    }
    for (auto g : root.child("Goals").children("Goal")) t.goals.push_back({g.attribute("id").as_string(), g.attribute("target").as_llong(), g.attribute("icon").as_string()});
    for (auto d : root.child("Documents").children("Document")) {
        t.documents.push_back({d.attribute("id").as_string(), d.attribute("fee").as_llong(), d.attribute("days").as_int(1), d.attribute("needs_home").as_bool()});
    }
    if (const auto l = root.child("Loans")) {
        t.loanMax = l.attribute("max").as_llong(t.loanMax);
        t.loanMonthlyRate = l.attribute("monthly_rate").as_double(t.loanMonthlyRate);
        if (const auto m = parseList(l.attribute("months").as_string()); !m.empty()) t.loanMonths.assign(m.begin(), m.end());
        if (const auto a = parseList(l.attribute("amounts").as_string()); !a.empty()) t.loanAmounts = a;
        t.trustStart = l.attribute("trust_start").as_int(t.trustStart);
        t.trustOnTime = l.attribute("trust_on_time").as_int(t.trustOnTime);
        t.trustLate = l.attribute("trust_late").as_int(t.trustLate);
        t.trustPaidOff = l.attribute("trust_paid_off").as_int(t.trustPaidOff);
        t.trustMinimum = l.attribute("trust_minimum").as_int(t.trustMinimum);
        t.loanDocument = l.attribute("document").as_string(t.loanDocument.c_str());
    }
    if (const auto r = root.child("Requests")) {
        t.requestFriendship = r.attribute("friendship").as_int(t.requestFriendship);
        t.requestMaxTownie = r.attribute("max_townie").as_llong(t.requestMaxTownie);
    }
    return t;
}

const DocumentKind* BankTuning::document(const std::string& id) const {
    const auto it = std::ranges::find(documents, id, &DocumentKind::id);
    return it != documents.end() ? &*it : nullptr;
}
const GoalPreset* BankTuning::goal(const std::string& id) const {
    const auto it = std::ranges::find(goals, id, &GoalPreset::id);
    return it != goals.end() ? &*it : nullptr;
}

std::string category(const std::string& kind) {
    static const std::map<std::string, std::string> kMap = {
        {"salaire", "income"},        {"vente_terrain", "income"},   {"revente", "income"},       {"caution_rendue", "income"},
        {"remboursement", "income"},  {"interets", "income"},        {"pret", "income"},          {"cadeau", "income"},
        {"dividende", "income"},      {"loyer_recu", "income"},
        {"sante", "bills"},           {"mariage", "leisure"},      {"vente_action", "income"},    {"vente_occasion", "income"},
        {"loyer", "housing"},         {"location", "housing"},       {"achat_logement", "housing"}, {"caution", "housing"},
        {"loyer_prorata", "housing"}, {"construction", "housing"},   {"achat_terrain", "housing"}, {"annulation", "housing"},
        {"electricite", "bills"},     {"eau", "bills"},              {"taxe_fonciere", "bills"},  {"papiers", "bills"},
        {"credit", "bills"},          {"personnel", "bills"},
        {"taxi", "transport"},        {"voiture", "transport"},      {"carburant", "transport"},
        {"courses", "food"},          {"livraison", "food"},
        {"loisirs", "leisure"},       {"formation", "leisure"},      {"occasion", "leisure"},
        {"virement", "transfers"},    {"epargne", "transfers"},      {"objectif", "transfers"},   {"achat_action", "transfers"},
        {"entreprise", "transfers"},
    };
    const auto it = kMap.find(kind);
    return it != kMap.end() ? it->second : "other";
}

// ------------------------------------------------------------------ statistiques
Totals dayTotals(const nlohmann::json& save, const std::string& uid, long long day) {
    Totals t;
    const auto history = save.find("transactions");
    if (history == save.end() || !history->is_array()) return t;
    for (const auto& tr : *history) {
        if (tr.value("account", std::string()) != uid || tr.value("day", 0LL) != day) continue;
        const long long a = tr.value("amount", 0LL);
        (a >= 0 ? t.in : t.out) += std::llabs(a);
    }
    return t;
}

std::map<std::string, long long> monthSpending(const nlohmann::json& save, const std::string& uid, long long month, int daysPerMonth) {
    std::map<std::string, long long> out;
    const auto history = save.find("transactions");
    if (history == save.end() || !history->is_array()) return out;
    for (const auto& tr : *history) {
        if (tr.value("account", std::string()) != uid || monthOfDay(tr.value("day", 1LL), daysPerMonth) != month) continue;
        const long long a = tr.value("amount", 0LL);
        if (a < 0) out[category(tr.value("kind", std::string()))] += -a;
    }
    return out;
}

std::vector<long long> monthDaily(const nlohmann::json& save, const std::string& uid, long long month, int daysPerMonth) {
    std::vector<long long> out(static_cast<size_t>(std::max(1, daysPerMonth)), 0);
    const auto history = save.find("transactions");
    if (history == save.end() || !history->is_array()) return out;
    for (const auto& tr : *history) {
        const long long day = tr.value("day", 1LL);
        if (tr.value("account", std::string()) != uid || monthOfDay(day, daysPerMonth) != month) continue;
        out[static_cast<size_t>((day - 1) % daysPerMonth)] += tr.value("amount", 0LL);
    }
    return out;
}

// ------------------------------------------------------------------ épargne
long long savings(const nlohmann::json& save, const std::string& uid) {
    return stateOf(save, uid).value("savings", 0LL);
}

bool deposit(nlohmann::json& save, const std::string& uid, long long amount, const std::string& id) {
    if (amount <= 0) return false;
    if (applyTransaction(save, {id, "epargne", "Versement sur l'épargne", "epargne", -amount, uid}) != LedgerResult::Applied) return false;
    auto& s = stateOf(save, uid);
    s["savings"] = s.value("savings", 0LL) + amount;
    return true;
}

bool withdraw(nlohmann::json& save, const std::string& uid, long long amount, const std::string& id) {
    auto& s = stateOf(save, uid);
    if (amount <= 0 || s.value("savings", 0LL) < amount) return false;
    if (applyTransaction(save, {id, "epargne", "Retrait de l'épargne", "epargne", amount, uid}) != LedgerResult::Applied) return false;
    s["savings"] = s.value("savings", 0LL) - amount;
    return true;
}

// ------------------------------------------------------------------ objectifs
std::vector<SavingsGoal> goals(const nlohmann::json& save, const std::string& uid) {
    std::vector<SavingsGoal> out;
    for (const auto& g : stateOf(save, uid).value("goals", nlohmann::json::array())) {
        out.push_back({g.value("id", std::string()), g.value("preset", std::string()), g.value("target", 0LL), g.value("saved", 0LL)});
    }
    return out;
}

std::string addGoal(nlohmann::json& save, const std::string& uid, const GoalPreset& preset, long long day) {
    auto& s = stateOf(save, uid);
    auto& list = s["goals"];
    if (!list.is_array()) list = nlohmann::json::array();
    const std::string id = preset.id + "-" + std::to_string(day) + "-" + std::to_string(list.size() + s.value("goal_counter", 0));
    s["goal_counter"] = s.value("goal_counter", 0) + 1;
    list.push_back({{"id", id}, {"preset", preset.id}, {"target", preset.target}, {"saved", 0}});
    return id;
}

GoalResult contribute(nlohmann::json& save, const std::string& uid, const std::string& goalId, long long amount, const std::string& id) {
    auto& list = stateOf(save, uid)["goals"];
    if (!list.is_array()) return GoalResult::NotFound;
    for (auto& g : list) {
        if (g.value("id", std::string()) != goalId) continue;
        const long long left = g.value("target", 0LL) - g.value("saved", 0LL);
        const long long put = std::min(amount, std::max(0LL, left));
        if (put <= 0) return GoalResult::Reached;
        if (applyTransaction(save, {id, "objectif", "Objectif d'épargne", goalId, -put, uid}) != LedgerResult::Applied) {
            return GoalResult::InsufficientFunds;
        }
        g["saved"] = g.value("saved", 0LL) + put;
        return g.value("saved", 0LL) >= g.value("target", 0LL) ? GoalResult::Reached : GoalResult::Saved;
    }
    return GoalResult::NotFound;
}

bool closeGoal(nlohmann::json& save, const std::string& uid, const std::string& goalId, const std::string& id) {
    auto& list = stateOf(save, uid)["goals"];
    if (!list.is_array()) return false;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].value("id", std::string()) != goalId) continue;
        const long long saved = list[i].value("saved", 0LL);
        if (saved > 0 && applyTransaction(save, {id, "objectif", "Objectif d'épargne clos", goalId, saved, uid}) != LedgerResult::Applied) {
            return false;
        }
        list.erase(i);
        return true;
    }
    return false;
}

long long goalsTotal(const nlohmann::json& save, const std::string& uid) {
    long long total = 0;
    for (const SavingsGoal& g : goals(save, uid)) total += g.saved;
    return total;
}

// ------------------------------------------------------------------ budget
long long budgetFor(const nlohmann::json& save, const std::string& uid, const std::string& cat, const BankTuning& tuning) {
    const auto b = stateOf(save, uid).value("budget", nlohmann::json::object());
    if (b.contains(cat)) return b.value(cat, 0LL);
    const auto it = tuning.defaultBudget.find(cat);
    return it != tuning.defaultBudget.end() ? it->second : 0;
}

void setBudget(nlohmann::json& save, const std::string& uid, const std::string& cat, long long limit) {
    stateOf(save, uid)["budget"][cat] = std::max(0LL, limit);
}

std::vector<std::string> newBudgetAlerts(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, long long month,
                                         int daysPerMonth) {
    std::vector<std::string> out;
    const auto spent = monthSpending(save, uid, month, daysPerMonth);
    auto& s = stateOf(save, uid);
    auto& alerts = s["alerts"];
    if (!alerts.is_object() || alerts.value("month", 0LL) != month) alerts = {{"month", month}, {"done", nlohmann::json::array()}};
    for (const std::string& cat : tuning.categories) {
        const long long limit = budgetFor(save, uid, cat, tuning);
        const auto it = spent.find(cat);
        if (limit <= 0 || it == spent.end() || it->second <= limit) continue;
        auto& done = alerts["done"];
        if (std::ranges::find(done, nlohmann::json(cat)) != done.end()) continue;
        done.push_back(cat);
        out.push_back(cat);
    }
    return out;
}

// ------------------------------------------------------------------ papiers
DocumentState documentState(const nlohmann::json& save, const std::string& uid, const std::string& doc, long long day) {
    const auto docs = stateOf(save, uid).value("docs", nlohmann::json::object());
    if (!docs.contains(doc)) return DocumentState::None;
    return day >= docs[doc].value("ready_day", 0LL) ? DocumentState::Ready : DocumentState::Pending;
}

DocumentResult requestDocument(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, const std::string& doc,
                               long long day, bool hasHome, const std::string& id) {
    const DocumentKind* kind = tuning.document(doc);
    if (!kind) return DocumentResult::Unknown;
    if (documentState(save, uid, doc, day) != DocumentState::None) return DocumentResult::AlreadyHave;
    if (kind->needsHome && !hasHome) return DocumentResult::NeedsHome;
    if (kind->fee > 0 && applyTransaction(save, {id, "papiers", "Mairie : " + doc, doc, -kind->fee, uid}) != LedgerResult::Applied) {
        return DocumentResult::InsufficientFunds;
    }
    stateOf(save, uid)["docs"][doc] = {{"requested_day", day}, {"ready_day", day + kind->days}};
    return DocumentResult::Requested;
}

// ------------------------------------------------------------------ micro-crédit
int trust(const nlohmann::json& save, const std::string& uid, const BankTuning& tuning) {
    return std::clamp(stateOf(save, uid).value("trust", tuning.trustStart), 0, 100);
}

std::vector<Loan> loans(const nlohmann::json& save, const std::string& uid) {
    std::vector<Loan> out;
    for (const auto& l : stateOf(save, uid).value("loans", nlohmann::json::array())) {
        out.push_back({l.value("id", std::string()), l.value("principal", 0LL), l.value("remaining", 0LL), l.value("monthly", 0LL),
                       l.value("months", 0), l.value("first_month", 0LL), l.value("late", 0)});
    }
    return out;
}

long long loanLimit(const nlohmann::json& save, const std::string& uid, const BankTuning& tuning) {
    const int t = trust(save, uid, tuning);
    if (t < tuning.trustMinimum) return 0;
    return tuning.loanMax * t / 100 / 1000 * 1000;
}

long long monthlyPayment(long long principal, int months, const BankTuning& tuning) {
    if (months <= 0) return 0;
    const double total = static_cast<double>(principal) * (1.0 + tuning.loanMonthlyRate * months);
    return static_cast<long long>(std::ceil(total / months / 100.0)) * 100;
}

LoanResult takeLoan(nlohmann::json& save, const std::string& uid, const BankTuning& tuning, long long amount, int months,
                    long long month, long long day, const std::string& id) {
    if (amount <= 0 || months <= 0) return LoanResult::Invalid;
    if (!tuning.loanDocument.empty() && documentState(save, uid, tuning.loanDocument, day) != DocumentState::Ready) return LoanResult::NoDocument;
    if (trust(save, uid, tuning) < tuning.trustMinimum) return LoanResult::LowTrust;
    if (!loans(save, uid).empty()) return LoanResult::AlreadyHasLoan;
    if (amount > loanLimit(save, uid, tuning)) return LoanResult::TooMuch;
    if (applyTransaction(save, {id, "pret", "Micro-crédit sur " + std::to_string(months) + " mois", id, amount, uid}) != LedgerResult::Applied) {
        return LoanResult::Invalid;
    }
    const long long monthly = monthlyPayment(amount, months, tuning);
    auto& list = stateOf(save, uid)["loans"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back({{"id", id}, {"principal", amount}, {"remaining", monthly * months}, {"monthly", monthly}, {"months", months},
                    {"first_month", month + 1}, {"late", 0}});
    return LoanResult::Granted;
}

bool repayLoan(nlohmann::json& save, const std::string& uid, const std::string& loanId, const BankTuning& tuning, const std::string& id) {
    auto& s = stateOf(save, uid);
    auto& list = s["loans"];
    if (!list.is_array()) return false;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].value("id", std::string()) != loanId) continue;
        // Remboursement anticipé : le capital restant, sans les intérêts des mois qui ne courent plus.
        const long long remaining = list[i].value("remaining", 0LL);
        const long long monthly = std::max(1LL, list[i].value("monthly", 1LL));
        const long long monthsLeft = (remaining + monthly - 1) / monthly;
        const long long principalLeft = list[i].value("principal", 0LL) * monthsLeft / std::max(1, list[i].value("months", 1));
        const long long due = std::min(remaining, std::max(principalLeft, 0LL));
        if (applyTransaction(save, {id, "credit", "Crédit remboursé en totalité", loanId, -due, uid}) != LedgerResult::Applied) return false;
        list.erase(i);
        s["trust"] = std::clamp(trust(save, uid, tuning) + tuning.trustPaidOff, 0, 100);
        return true;
    }
    return false;
}

long long debt(const nlohmann::json& save, const std::string& uid) {
    long long total = 0;
    for (const Loan& l : loans(save, uid)) total += l.remaining;
    return total;
}

std::vector<BankNotice> bankMonth(nlohmann::json& save, const BankTuning& tuning, long long month) {
    std::vector<BankNotice> out;
    const auto bank = save.find("bank");
    if (bank == save.end() || !bank->is_object()) return out;
    std::vector<std::string> uids;
    for (auto it = bank->begin(); it != bank->end(); ++it) uids.push_back(it.key());
    for (const std::string& uid : uids) {
        // Intérêts de l'épargne, versés sur le compte courant.
        const long long saved = savings(save, uid);
        const auto interest = static_cast<long long>(std::floor(static_cast<double>(saved) * tuning.savingsMonthlyRate));
        if (interest > 0 && applyTransaction(save, {"interets-" + std::to_string(month) + "-" + uid, "interets", "Intérêts de l'épargne", "epargne",
                                                    interest, uid}) == LedgerResult::Applied) {
            out.push_back({"interest", uid, interest});
        }
        // Mensualités.
        auto& s = stateOf(save, uid);
        auto& list = s["loans"];
        if (!list.is_array()) continue;
        for (size_t i = 0; i < list.size();) {
            auto& l = list[i];
            if (month < l.value("first_month", 0LL)) {
                ++i;
                continue;
            }
            const std::string id = "credit-" + l.value("id", std::string()) + "-" + std::to_string(month);
            if (hasTransaction(save, id)) {
                ++i;
                continue;
            }
            const long long due = std::min(l.value("monthly", 0LL), l.value("remaining", 0LL));
            const auto r = applyTransaction(save, {id, "credit", "Mensualité du micro-crédit", l.value("id", std::string()), -due, uid});
            if (r == LedgerResult::Applied) {
                l["remaining"] = l.value("remaining", 0LL) - due;
                s["trust"] = std::clamp(trust(save, uid, tuning) + tuning.trustOnTime, 0, 100);
                if (l.value("remaining", 0LL) <= 0) {
                    s["trust"] = std::clamp(trust(save, uid, tuning) + tuning.trustPaidOff, 0, 100);
                    out.push_back({"loan_done", uid, due});
                    list.erase(i);
                    continue;
                }
                out.push_back({"loan_paid", uid, due});
            } else {
                l["late"] = l.value("late", 0) + 1;
                s["trust"] = std::clamp(trust(save, uid, tuning) - tuning.trustLate, 0, 100);
                out.push_back({"loan_late", uid, due});
            }
            ++i;
        }
    }
    return out;
}

} // namespace afl::game::sim
