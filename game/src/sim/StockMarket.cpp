#include "sim/StockMarket.hpp"

#include "sim/Ledger.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

namespace {
std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
// Tirage normal stable pour (entreprise, jour) : rattraper des jours donne le même résultat que les vivre.
double shock(const std::string& id, long long day) {
    std::mt19937_64 rng(std::hash<std::string>{}(id) ^ (static_cast<unsigned long long>(day) * 0x9E3779B97F4A7C15ull));
    return std::normal_distribution<double>(0.0, 1.0)(rng);
}
constexpr int kVersion = 3;   // 3 : valeurs de départ et parts des patrons (docs/fortunes-depart.md) ; 2 : ventes réelles
} // namespace

StockTuning StockTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Bourse : tuning illisible " + file.string());
    StockTuning t;
    const auto root = doc.child("Stocks");
    t.feeRate = root.attribute("fee_rate").as_double(t.feeRate);
    t.feeMin = root.attribute("fee_min").as_llong(t.feeMin);
    t.history = root.attribute("history").as_int(t.history);
    t.calibrationDays = std::max(1, root.attribute("calibration_days").as_int(t.calibrationDays));
    t.window = std::max(1, root.attribute("window").as_int(t.window));
    t.per = root.attribute("per").as_double(t.per);
    t.payout = std::clamp(root.attribute("payout").as_double(t.payout), 0.0, 1.0);
    t.noise = std::max(0.0, root.attribute("noise").as_double(t.noise));
    t.reversion = std::clamp(root.attribute("reversion").as_double(t.reversion), 0.0, 1.0);
    t.bankruptDays = std::max(1, root.attribute("bankrupt_days").as_int(t.bankruptDays));
    t.earlySale = std::clamp(root.attribute("early_sale").as_double(t.earlySale), 0.0, 1.0);
    for (auto c : root.children("Company")) {
        Company co;
        co.id = c.attribute("id").as_string();
        co.ticker = c.attribute("ticker").as_string();
        co.sector = c.attribute("sector").as_string();
        co.color = c.attribute("color").as_string("#A77BC4");
        co.price = c.attribute("price").as_double(1000.0);
        co.margin = c.attribute("margin").as_double(co.margin);
        co.ownerShare = std::clamp(c.attribute("owner_share").as_double(co.ownerShare), 0.0, 0.9);
        co.value = c.attribute("value").as_llong(0);
        co.lots = words(c.attribute("lots").as_string());
        co.kinds = words(c.attribute("kinds").as_string());
        t.companies.push_back(std::move(co));
    }
    for (auto b : root.children("Bond")) {
        t.bonds.push_back({b.attribute("id").as_string(), b.attribute("issuer").as_string(), b.attribute("coupon").as_double(0.05),
                           std::max(1, b.attribute("months").as_int(12)), b.attribute("nominal").as_llong(100000)});
    }
    return t;
}

const Company* StockTuning::find(const std::string& id) const {
    const auto it = std::ranges::find(companies, id, &Company::id);
    return it != companies.end() ? &*it : nullptr;
}

const BondIssue* StockTuning::bond(const std::string& id) const {
    const auto it = std::ranges::find(bonds, id, &BondIssue::id);
    return it != bonds.end() ? &*it : nullptr;
}

std::string StockTuning::companyOf(const std::string& origin, const std::string& kind) const {
    for (const Company& c : companies) {
        if (std::ranges::find(c.lots, origin) != c.lots.end() || std::ranges::find(c.kinds, kind) != c.kinds.end()) return c.id;
    }
    return {};
}

long long salesOver(const nlohmann::json& save, const std::string& id, long long today, int days) {
    // (une clé encore vide, null, compte comme aucune vente)
    const auto st = save.value("stocks", nlohmann::json::object());
    const auto all = st.contains("sales") && st["sales"].is_object() ? st["sales"] : nlohmann::json::object();
    const auto sales = all.contains(id) && all[id].is_object() ? all[id] : nlohmann::json::object();
    long long total = 0;
    for (long long d = today - days + 1; d <= today; ++d) total += sales.value(std::to_string(d), 0LL);
    return total;
}

bool calibrated(const nlohmann::json& save, const std::string& id) {
    return save.value("stocks", nlohmann::json::object()).value("shares", nlohmann::json::object()).value(id, 0.0) > 0.0;
}

long long companyCash(const nlohmann::json& save, const std::string& id) {
    return save.value("stocks", nlohmann::json::object()).value("cash", nlohmann::json::object()).value(id, 0LL);
}

long long liquidateDelisted(nlohmann::json& save, const StockTuning& tuning) {
    const auto st = save.value("stocks", nlohmann::json::object());
    const auto old = st.value("old_price", st.value("price", nlohmann::json::object()));
    long long total = 0;
    if (save.contains("portfolio") && save["portfolio"].is_object()) {
        for (auto& [uid, items] : save["portfolio"].items()) {
            if (!items.is_object()) continue;
            for (auto it = items.begin(); it != items.end();) {
                if (tuning.find(it.key())) {
                    ++it;
                    continue;
                }
                const auto value = static_cast<long long>(std::llround(it->value("shares", 0.0) * old.value(it.key(), 0.0)));
                if (value > 0) {
                    applyTransaction(save, {"liquidation-" + it.key() + "-" + uid, "vente_action", "Actions retirées de la cote : " + it.key(),
                                            it.key(), value, uid});
                    total += value;
                }
                it = items.erase(it);
            }
        }
    }
    if (save.contains("world") && save["world"].contains("people") && save["world"]["people"].is_array()) {
        for (auto& p : save["world"]["people"]) {
            if (!p.contains("portfolio") || !p["portfolio"].is_object()) continue;
            auto& items = p["portfolio"];
            for (auto it = items.begin(); it != items.end();) {
                if (tuning.find(it.key())) {
                    ++it;
                    continue;
                }
                const double shares = it->is_number() ? it->get<double>() : 0.0;
                p["money"] = p.value("money", 0LL) + static_cast<long long>(std::llround(shares * old.value(it.key(), 0.0)));
                it = items.erase(it);
            }
        }
    }
    return total;
}

void updatePrices(nlohmann::json& save, const StockTuning& tuning, long long hourIndex, int daysPerMonth) {
    auto& st = save["stocks"];
    if (!st.is_object()) st = nlohmann::json::object();
    const long long today = hourIndex / 24 + 1;
    // Ancienne Bourse (entreprises inventées) : on garde ses derniers cours pour revendre les titres, puis on repart.
    if (st.value("version", 0) != kVersion) {
        const auto old = st.value("price", nlohmann::json::object());
        st = nlohmann::json::object();
        st["old_price"] = old;
        st["version"] = kVersion;
        liquidateDelisted(save, tuning);
        if (save.contains("portfolio") && save["portfolio"].is_object()) {
            for (auto& [uid, items] : save["portfolio"].items()) {
                if (!items.is_object()) continue;
                for (auto& [id, h] : items.items()) {
                    const auto value = static_cast<long long>(std::llround(h.value("shares", 0.0) * old.value(id, 0.0)));
                    if (value > 0) {
                        applyTransaction(save, {"revente-v3-" + id + "-" + uid, "vente_action", "Actions revendues (nouvelle cote) : " + id,
                                                id, value, uid});
                    }
                }
                items = nlohmann::json::object();
            }
        }
        if (save.contains("world") && save["world"].contains("people") && save["world"]["people"].is_array()) {
            for (auto& p : save["world"]["people"]) p.erase("portfolio");
        }
    }
    // Dépenses notées depuis la dernière fois : aux ventes de l'entreprise qui les a encaissées (et à sa trésorerie).
    if (save.contains("spending") && save["spending"].is_array()) {
        for (const auto& e : save["spending"]) {
            const std::string id = tuning.companyOf(e.value("o", std::string()), e.value("k", std::string()));
            const Company* c = tuning.find(id);
            if (!c) continue;
            const long long amount = e.value("a", 0LL);
            auto& day = st["sales"][id][std::to_string(e.value("d", today))];
            day = (day.is_number() ? day.get<long long>() : 0LL) + amount;
            st["cash"][id] = companyCash(save, id) + static_cast<long long>(std::llround(static_cast<double>(amount) * c->margin));
        }
        save["spending"] = nlohmann::json::array();
    }
    // Paies notées (règle de l'argent) : sur la trésorerie de l'entreprise cotée du lieu ; les autres employeurs (lieux
    // publics, métiers des habitants) : la ville.
    if (save.contains("payroll") && save["payroll"].is_array()) {
        for (const auto& e : save["payroll"]) {
            const std::string origin = e.value("o", std::string());
            const long long amount = e.value("a", 0LL);
            const std::string id = origin.rfind("job:", 0) == 0 ? std::string() : tuning.companyOf(origin, "");
            if (tuning.find(id)) st["cash"][id] = companyCash(save, id) - amount;
            else cityFlow(save, -amount);
        }
        save["payroll"] = nlohmann::json::array();
    }
    // Introduction en Bourse (au premier passage, ou d'une entreprise ajoutée depuis) : cours de départ, un premier point
    // de clôture ; une entreprise à valeur de départ a aussitôt ses actions et une trésorerie (2 % de sa valeur).
    const bool opening = !st.contains("hour");
    if (opening) st["listed"] = today;
    for (const Company& c : tuning.companies) {
        if (st.contains("price") && st["price"].contains(c.id)) continue;
        st["price"][c.id] = c.price;
        st["close"][c.id] = nlohmann::json::array({c.price});
        if (c.value > 0) {
            st["shares"][c.id] = static_cast<double>(c.value) / c.price;
            st["cash"][c.id] = c.value / 50;
        }
    }
    if (opening) {
        st["hour"] = hourIndex;
        return;
    }
    const long long listed = st.value("listed", today);
    const int daysPerYear = 12 * std::max(1, daysPerMonth);
    long long from = std::max(st.value("hour", hourIndex), hourIndex - static_cast<long long>(tuning.history) * 24);
    for (long long h = from + 1; h <= hourIndex; ++h) {
        if (h % 24 != 23) continue;   // le cours se fait à la clôture de chaque jour
        const long long day = h / 24 + 1;
        for (const Company& c : tuning.companies) {
            double p = st.value("price", nlohmann::json::object()).value(c.id, c.price);
            // Calibrage : les ventes des premiers jours donnent la référence et le nombre d'actions (capitalisation =
            // PER × bénéfice annuel au cours d'introduction).
            // Entreprise à valeur de départ : ses actions sont déjà là ; les ventes des premiers jours donnent seulement la
            // référence du cours.
            const bool noBase = st.value("base", nlohmann::json::object()).value(c.id, 0.0) <= 0.0;
            if (noBase && (c.value > 0 || !calibrated(save, c.id)) && day - listed + 1 >= tuning.calibrationDays) {
                const double base = static_cast<double>(salesOver(save, c.id, day, tuning.calibrationDays)) / tuning.calibrationDays;
                if (base > 0.0) {
                    st["base"][c.id] = base;
                    if (!calibrated(save, c.id)) st["shares"][c.id] = std::max(1.0, tuning.per * base * daysPerYear * c.margin / c.price);
                }
            }
            if (const double base = st.value("base", nlohmann::json::object()).value(c.id, 0.0); base > 0.0) {
                const double recent = static_cast<double>(salesOver(save, c.id, day, tuning.window)) / tuning.window;
                const double target = std::clamp(c.price * recent / base, c.price * 0.05, c.price * 20.0);
                p += (target - p) * tuning.reversion;
                p *= std::exp(tuning.noise * shock(c.id, day));
            } else if (c.value > 0) {
                // Pas encore de ventes notées dans le jeu (banque, réseau social, presse...) : le cours oscille autour de
                // son cours d'introduction, au rythme du marché.
                p += (c.price - p) * tuning.reversion * 0.2;
                p *= std::exp(tuning.noise * shock(c.id, day));
            }
            // Faillite : la trésorerie (ventes réelles moins salaires) reste dans le rouge bankrupt_days jours de suite.
            // Les actions ne valent plus rien (famille et habitants les perdent), le propriétaire est dépossédé ; un
            // autre habitant reprend l'affaire (sim/CityEconomy assignOwners), qui repart au cours d'introduction.
            if (calibrated(save, c.id)) {
                const int red = companyCash(save, c.id) < 0 ? st.value("red_days", nlohmann::json::object()).value(c.id, 0) + 1 : 0;
                st["red_days"][c.id] = red;
                if (red >= tuning.bankruptDays) {
                    nlohmann::json lost = nlohmann::json::object();   // membre de la famille -> valeur perdue
                    if (save.contains("portfolio") && save["portfolio"].is_object()) {
                        for (auto& [uid, pf] : save["portfolio"].items()) {
                            if (pf.is_object() && pf.contains(c.id)) {
                                lost[uid] = static_cast<long long>(std::llround(pf[c.id].value("shares", 0.0) * p));
                                pf.erase(c.id);
                            }
                        }
                    }
                    if (save.contains("world") && save["world"].contains("people") && save["world"]["people"].is_array()) {
                        for (auto& person : save["world"]["people"]) {
                            if (person.contains("portfolio") && person["portfolio"].is_object()) person["portfolio"].erase(c.id);
                        }
                    }
                    const std::string owner = st.value("owner", nlohmann::json::object()).value(c.id, std::string());
                    if (st.contains("owner") && st["owner"].is_object()) st["owner"].erase(c.id);
                    st["cash"][c.id] = 0;
                    st["red_days"][c.id] = 0;
                    p = c.price;
                    auto& failures = st["failures"];
                    if (!failures.is_array()) failures = nlohmann::json::array();
                    failures.push_back({{"id", c.id}, {"day", day}, {"owner", owner}, {"lost", lost}});
                }
            }
            st["price"][c.id] = p;
            auto& list = st["close"][c.id];
            if (!list.is_array()) list = nlohmann::json::array();
            list.push_back(p);
            if (static_cast<int>(list.size()) > tuning.history) list.erase(list.begin());
        }
        // Ventes de plus de deux mois : oubliées.
        for (auto& [id, days] : st["sales"].items()) {
            if (!days.is_object()) continue;
            for (auto it = days.begin(); it != days.end();) {
                it = std::stoll(it.key()) < day - 8 * std::max(1, daysPerMonth) ? days.erase(it) : std::next(it);
            }
        }
    }
    st["hour"] = hourIndex;
}

double price(const nlohmann::json& save, const StockTuning& tuning, const std::string& id) {
    const Company* c = tuning.find(id);
    const auto st = save.value("stocks", nlohmann::json::object());
    return st.value("price", nlohmann::json::object()).value(id, c ? c->price : 0.0);
}

std::vector<double> closes(const nlohmann::json& save, const std::string& id) {
    const auto st = save.value("stocks", nlohmann::json::object());
    return st.value("close", nlohmann::json::object()).value(id, std::vector<double>{});
}

double change(const nlohmann::json& save, const StockTuning& tuning, const std::string& id, int days) {
    const auto list = closes(save, id);
    if (list.empty()) return 0.0;
    const double before = list[list.size() > static_cast<size_t>(days) ? list.size() - static_cast<size_t>(days) - 1 : 0];
    return before > 0.0 ? price(save, tuning, id) / before - 1.0 : 0.0;
}

double quarterDividend(const nlohmann::json& save, const StockTuning& tuning, const std::string& id, long long today, int daysPerMonth) {
    const Company* c = tuning.find(id);
    const double shares = save.value("stocks", nlohmann::json::object()).value("shares", nlohmann::json::object()).value(id, 0.0);
    if (!c || shares <= 0.0) return 0.0;
    const double profit = static_cast<double>(salesOver(save, id, today, 3 * std::max(1, daysPerMonth))) * c->margin;
    return tuning.payout * profit / shares;
}

std::vector<Holding> holdings(const nlohmann::json& save, const std::string& uid) {
    std::vector<Holding> out;
    const auto p = save.value("portfolio", nlohmann::json::object()).value(uid, nlohmann::json::object());
    for (auto it = p.begin(); it != p.end(); ++it) {
        if (it->is_object() && it->value("shares", 0.0) > 1e-9) out.push_back({it.key(), it->value("shares", 0.0), it->value("cost", 0LL)});
    }
    return out;
}

long long portfolioValue(const nlohmann::json& save, const StockTuning& tuning, const std::string& uid) {
    double v = 0.0;
    for (const Holding& h : holdings(save, uid)) v += h.shares * price(save, tuning, h.id);
    return static_cast<long long>(std::llround(v));
}

long long portfolioCost(const nlohmann::json& save, const std::string& uid) {
    long long c = 0;
    for (const Holding& h : holdings(save, uid)) c += h.cost;
    return c;
}

long long fee(const StockTuning& tuning, long long amount) {
    return std::max(tuning.feeMin, static_cast<long long>(std::llround(static_cast<double>(amount) * tuning.feeRate)));
}

TradeResult buy(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, long long amount,
                const std::string& txId) {
    const Company* c = tuning.find(id);
    const long long f = fee(tuning, amount);
    if (!c || amount <= f) return TradeResult::Invalid;
    if (applyTransaction(save, {txId, "achat_action", "Achat d'actions " + c->ticker, "bourse", -amount, uid}) != LedgerResult::Applied) {
        return TradeResult::InsufficientFunds;
    }
    auto& h = save["portfolio"][uid][id];
    if (!h.is_object()) h = nlohmann::json::object();
    h["shares"] = h.value("shares", 0.0) + static_cast<double>(amount - f) / price(save, tuning, id);
    h["cost"] = h.value("cost", 0LL) + amount;
    return TradeResult::Done;
}

TradeResult sell(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, double part,
                 const std::string& txId) {
    const Company* c = tuning.find(id);
    auto& h = save["portfolio"][uid][id];
    if (!c || !h.is_object() || h.value("shares", 0.0) <= 1e-9 || part <= 0.0) return TradeResult::Invalid;
    part = std::min(part, 1.0);
    const double shares = h.value("shares", 0.0) * part;
    const auto gross = static_cast<long long>(std::llround(shares * price(save, tuning, id)));
    const long long net = gross - fee(tuning, gross);
    if (net <= 0) return TradeResult::Invalid;
    if (applyTransaction(save, {txId, "vente_action", "Vente d'actions " + c->ticker, "bourse", net, uid}) != LedgerResult::Applied) {
        return TradeResult::Invalid;
    }
    h["shares"] = h.value("shares", 0.0) - shares;
    h["cost"] = static_cast<long long>(std::llround(static_cast<double>(h.value("cost", 0LL)) * (1.0 - part)));
    if (part >= 1.0 - 1e-9) save["portfolio"][uid].erase(id);
    return TradeResult::Done;
}

long long payDividends(nlohmann::json& save, const StockTuning& tuning, long long month, long long today, int daysPerMonth) {
    if (month % 3 != 0) return 0;
    auto& st = save["stocks"];
    if (!st.is_object() || st.value("dividend_month", -1LL) == month) return 0;
    st["dividend_month"] = month;
    long long total = 0;
    for (const Company& c : tuning.companies) {
        const double shares = st.value("shares", nlohmann::json::object()).value(c.id, 0.0);
        double dps = quarterDividend(save, tuning, c.id, today, daysPerMonth);
        if (shares <= 0.0 || dps <= 0.0) continue;
        // Versé sur la trésorerie réelle : si elle ne suffit pas, le dividende est réduit d'autant.
        const double cash = static_cast<double>(companyCash(save, c.id));
        if (dps * shares > cash) dps = std::max(0.0, cash / shares);
        st["dps"][c.id] = dps;
        st["cash"][c.id] = static_cast<long long>(std::llround(cash - dps * shares));
        if (!save.contains("portfolio") || !save["portfolio"].is_object()) continue;
        for (auto& [uid, items] : save["portfolio"].items()) {
            for (const Holding& h : holdings(save, uid)) {
                if (h.id != c.id) continue;
                const auto amount = static_cast<long long>(std::floor(h.shares * dps));
                if (amount <= 0) continue;
                if (applyTransaction(save, {"dividende-" + h.id + "-" + uid + "-m" + std::to_string(month), "dividende", "Dividende " + c.ticker,
                                            "bourse", amount, uid}) == LedgerResult::Applied) {
                    total += amount;
                }
            }
        }
    }
    return total;
}

// ------------------------------------------------------------------ obligations
std::vector<BondHolding> bondHoldings(const nlohmann::json& save, const std::string& uid) {
    std::vector<BondHolding> out;
    const auto list = save.value("bonds", nlohmann::json::object()).value(uid, nlohmann::json::array());
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& b = list[i];
        out.push_back({i, b.value("id", std::string()), b.value("units", 0), b.value("month", 0LL), b.value("maturity", 0LL), b.value("defaulted", false)});
    }
    return out;
}

TradeResult buyBond(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, const std::string& id, int units, long long month,
                    const std::string& txId) {
    const BondIssue* b = tuning.bond(id);
    if (!b || units <= 0) return TradeResult::Invalid;
    const long long cost = b->nominal * units;
    if (applyTransaction(save, {txId, "achat_obligation", "Obligations " + id, "bourse", -cost, uid}) != LedgerResult::Applied) {
        return TradeResult::InsufficientFunds;
    }
    // L'émetteur reçoit l'argent prêté (sa trésorerie) ; la ville le reçoit dans son budget.
    if (b->issuer != "ville") save["stocks"]["cash"][b->issuer] = companyCash(save, b->issuer) + cost;
    else cityFlow(save, cost);
    save["bonds"][uid].push_back({{"id", id}, {"units", units}, {"month", month}, {"maturity", month + b->months}, {"defaulted", false}});
    return TradeResult::Done;
}

TradeResult sellBond(nlohmann::json& save, const StockTuning& tuning, const std::string& uid, size_t index, const std::string& txId) {
    if (!save.contains("bonds") || !save["bonds"].contains(uid)) return TradeResult::Invalid;
    auto& list = save["bonds"][uid];
    if (!list.is_array() || index >= list.size()) return TradeResult::Invalid;
    const BondIssue* b = tuning.bond(list[index].value("id", std::string()));
    if (!b) return TradeResult::Invalid;
    // Revendue sur le marché avant l'échéance (en défaut : la moitié) ; l'émetteur n'est pas concerné.
    const double part = list[index].value("defaulted", false) ? tuning.earlySale * 0.5 : tuning.earlySale;
    const auto amount = static_cast<long long>(std::llround(static_cast<double>(b->nominal * list[index].value("units", 0)) * part));
    if (amount <= 0) return TradeResult::Invalid;
    if (applyTransaction(save, {txId, "vente_obligation", "Revente d'obligations " + b->id, "bourse", amount, uid}) != LedgerResult::Applied) {
        return TradeResult::Invalid;
    }
    list.erase(list.begin() + static_cast<long>(index));
    return TradeResult::Done;
}

std::vector<BondEvent> payBonds(nlohmann::json& save, const StockTuning& tuning, long long month) {
    std::vector<BondEvent> out;
    auto& st = save["stocks"];
    if (!st.is_object() || st.value("bond_month", -1LL) == month || !save.contains("bonds") || !save["bonds"].is_object()) return out;
    st["bond_month"] = month;
    for (auto& [uid, list] : save["bonds"].items()) {
        if (!list.is_array()) continue;
        for (auto it = list.begin(); it != list.end();) {
            const BondIssue* b = tuning.bond(it->value("id", std::string()));
            const long long bought = it->value("month", 0LL), maturity = it->value("maturity", 0LL);
            if (!b || month <= bought) {
                ++it;
                continue;
            }
            const long long units = it->value("units", 0);
            const bool city = b->issuer == "ville";
            const auto pay = [&](long long due, const std::string& what) {   // sur la trésorerie de l'émetteur
                const long long paid = city ? due : std::min(due, std::max(0LL, companyCash(save, b->issuer)));
                if (!city) st["cash"][b->issuer] = companyCash(save, b->issuer) - paid;
                else cityFlow(save, -paid);   // la ville paie sur sa trésorerie (elle peut s'endetter : garantie)
                if (paid > 0) {
                    applyTransaction(save, {what + "-" + b->id + "-" + uid + "-" + std::to_string(bought) + "-m" + std::to_string(month),
                                            what, (what == "coupon" ? "Coupon " : "Remboursement ") + b->id, "bourse", paid, uid});
                }
                return paid;
            };
            const long long coupon = static_cast<long long>(std::llround(static_cast<double>(b->nominal * units) * b->coupon / 12.0));
            const long long paidCoupon = pay(coupon, "coupon");
            if (paidCoupon < coupon) {
                (*it)["defaulted"] = true;
                out.push_back({uid, b->id, "default", coupon - paidCoupon});
            } else {
                out.push_back({uid, b->id, "coupon", paidCoupon});
            }
            if (month >= maturity) {
                const long long due = b->nominal * units;
                const long long paid = pay(due, "remboursement");
                out.push_back({uid, b->id, paid < due ? "default" : "repaid", paid});
                it = list.erase(it);
                continue;
            }
            ++it;
        }
    }
    return out;
}

long long marketCap(const nlohmann::json& save, const StockTuning& tuning, const std::string& id) {
    const double shares = save.value("stocks", nlohmann::json::object()).value("shares", nlohmann::json::object()).value(id, 0.0);
    return static_cast<long long>(std::llround(shares * price(save, tuning, id)));
}

std::string companyOwner(const nlohmann::json& save, const std::string& id) {
    return save.value("stocks", nlohmann::json::object()).value("owner", nlohmann::json::object()).value(id, std::string());
}

} // namespace afl::game::sim
