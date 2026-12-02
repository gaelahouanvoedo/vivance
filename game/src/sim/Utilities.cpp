#include "Utilities.hpp"

#include <algorithm>
#include <cmath>

#include <pugixml.hpp>

#include "Ledger.hpp"
#include "afl/core/Error.hpp"

namespace afl::game::sim {

const char* meterId(Meter meter) { return meter == Meter::Power ? "power" : "water"; }

namespace {
// Libellé et catégorie des transactions (registre, budget de la Banque).
const char* ledgerKind(Meter meter) { return meter == Meter::Power ? "electricite" : "eau"; }

double toRealMonth(double measured, double realDays, int daysPerMonth) {
    return measured * realDays / static_cast<double>(std::max(1, daysPerMonth));
}
} // namespace

UtilitiesTuning UtilitiesTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    UtilitiesTuning out;
    const auto root = doc.child("Utilities");
    const auto billing = root.child("Billing");
    out.realDaysPerMonth = std::max(1.0, billing.attribute("real_days_per_month").as_double(out.realDaysPerMonth));
    out.dueDays = std::max(1, billing.attribute("due_days").as_int(out.dueDays));
    const auto rate = [](pugi::xml_node n, const char* unit, Rate fallback) {
        Rate r;
        r.tariff = std::max(0.0, n.attribute(unit).as_double(fallback.tariff));
        r.fixed = std::max(0LL, n.attribute("fixed").as_llong(fallback.fixed));
        r.base = std::max(0.0, n.attribute("base").as_double(fallback.base));
        return r;
    };
    out.power = rate(root.child("Electricity"), "tariff_per_kwh", out.power);
    out.water = rate(root.child("Water"), "tariff_per_liter", out.water);
    out.propertyTaxRate = std::max(0.0, root.child("PropertyTax").attribute("rate").as_double(0.05));
    return out;
}

Utilities::Utilities(nlohmann::json& save, const UtilitiesTuning& tuning) : save_(save), tuning_(tuning) { migrate(); }

nlohmann::json& Utilities::state() {
    if (!save_.contains("utilities") || !save_["utilities"].is_object()) save_["utilities"] = nlohmann::json::object();
    return save_["utilities"];
}

const nlohmann::json& Utilities::state() const {
    static const nlohmann::json empty = nlohmann::json::object();
    const auto it = save_.find("utilities");
    return it != save_.end() && it->is_object() ? *it : empty;
}

nlohmann::json& Utilities::meter(Meter m) {
    nlohmann::json& s = state();
    if (!s.contains(meterId(m)) || !s[meterId(m)].is_object()) s[meterId(m)] = nlohmann::json::object();
    return s[meterId(m)];
}

const nlohmann::json& Utilities::meter(Meter m) const {
    static const nlohmann::json empty = nlohmann::json::object();
    const auto it = state().find(meterId(m));
    return it != state().end() && it->is_object() ? *it : empty;
}

void Utilities::migrate() {
    // Parties d'avant le 26 novembre 2026 : électricité prépayée (crédit), eau facturée tous les deux mois. Le crédit
    // restant devient une avance déduite de la prochaine facture ; la facture d'eau en attente et la coupure suivent.
    nlohmann::json& s = state();
    if (s.contains("power_credit")) {
        meter(Meter::Power)["advance"] = std::max(0LL, static_cast<long long>(std::floor(s.value("power_credit", 0.0))));
        s.erase("power_credit");
    }
    if (s.contains("liters")) {
        meter(Meter::Water)["used"] = s.value("liters", 0.0);
        s.erase("liters");
    }
    if (s.contains("water_bill")) {
        const auto& old = s["water_bill"];
        if (old.is_object()) {
            meter(Meter::Water)["bill"] = {{"amount", old.value("amount", 0LL)}, {"due_day", old.value("due_day", 0LL)},
                                           {"month", old.value("month", 0LL)}, {"usage", 0.0}};
        }
        s.erase("water_bill");
    }
    if (s.contains("water_cut")) {
        meter(Meter::Water)["cut"] = s.value("water_cut", false);
        s.erase("water_cut");
    }
    if (s.contains("water_month")) {
        s["billed_month"] = s.value("water_month", 0LL);
        s.erase("water_month");
    }
}

void Utilities::consume(double hours, double kwInUse) {
    if (hours <= 0.0 || powerCut()) return;  // coupé : plus rien ne consomme
    nlohmann::json& m = meter(Meter::Power);
    m["used"] = m.value("used", 0.0) + (tuning_.power.base + std::max(0.0, kwInUse)) * hours;
}

void Utilities::useWater(double liters) {
    if (liters <= 0.0 || waterCut()) return;
    nlohmann::json& m = meter(Meter::Water);
    m["used"] = m.value("used", 0.0) + liters;
}

std::optional<Utilities::Bill> Utilities::bill(Meter m) const {
    const auto it = meter(m).find("bill");
    if (it == meter(m).end() || !it->is_object() || it->value("amount", 0LL) <= 0) return std::nullopt;
    return Bill{it->value("amount", 0LL), it->value("due_day", 0LL), it->value("month", 0LL), it->value("usage", 0.0)};
}

bool Utilities::cut(Meter m) const { return meter(m).value("cut", false); }

long long Utilities::advance(Meter m) const { return meter(m).value("advance", 0LL); }

double Utilities::usageSoFar(Meter m, int daysPerMonth) const {
    return toRealMonth(meter(m).value("used", 0.0), tuning_.realDaysPerMonth, daysPerMonth);
}

long long Utilities::estimate(Meter m, int daysPerMonth) const {
    const auto& rate = tuning_.rate(m);
    return rate.fixed + static_cast<long long>(std::llround(usageSoFar(m, daysPerMonth) * rate.tariff));
}

void Utilities::onDay(long long day, int daysPerMonth) {
    nlohmann::json& s = state();
    if (s.value("last_day", 0LL) >= day) return;  // une seule fois par jour, même si la journée est rejouée
    s["last_day"] = day;
    const int perMonth = std::max(1, daysPerMonth);
    const long long month = (day - 1) / perMonth + 1;
    const bool firstOfMonth = (day - 1) % perMonth == 0;
    // Relevé du 1er du mois : la consommation du mois écoulé, ramenée au mois réel, facturée au tarif + abonnement ;
    // l'avance éventuelle est déduite, une facture impayée s'ajoute à la nouvelle.
    if (firstOfMonth && month > 1 && s.value("billed_month", 0LL) < month) {
        s["billed_month"] = month;
        for (const Meter which : kMeters) {
            nlohmann::json& m = meter(which);
            const double usage = usageSoFar(which, perMonth);
            long long amount = estimate(which, perMonth);
            const long long credit = std::min(amount, advance(which));
            amount -= credit;
            if (credit > 0) m["advance"] = advance(which) - credit;
            const long long previous = bill(which) ? bill(which)->amount : 0;
            m["used"] = 0.0;
            if (amount + previous <= 0) {
                m.erase("bill");
                continue;
            }
            m["bill"] = {{"amount", previous + amount}, {"due_day", day + tuning_.dueDays}, {"month", month - 1}, {"usage", usage}};
            notices_.push_back({std::string(meterId(which)) + "_bill", previous + amount});
        }
    }
    // Échéance dépassée : le service est coupé jusqu'au paiement.
    for (const Meter which : kMeters) {
        const auto due = bill(which);
        if (due && day > due->dueDay && !cut(which)) {
            meter(which)["cut"] = true;
            notices_.push_back({std::string(meterId(which)) + "_cut", due->amount});
        }
    }
    // Taxe foncière : propriétaires, une fois par an (le 1er du premier mois de chaque année de jeu, après la première).
    const auto home = save_.find("home");
    if (firstOfMonth && month > 1 && (month - 1) % 12 == 0 && home != save_.end() && home->is_object() &&
        home->value("tenure", std::string()) == "owner") {
        const long long year = (month - 1) / 12;
        const std::string id = "taxe-fonciere-annee-" + std::to_string(year);
        if (!hasTransaction(save_, id)) {
            // Valeur locative : le loyer du logement, sinon une estimation d'après son prix d'achat.
            const long long monthly = home->value("rent", 0LL) > 0 ? home->value("rent", 0LL)
                                                                     : static_cast<long long>(home->value("price", 0LL) * 0.0043);
            const long long tax = static_cast<long long>(std::llround(12.0 * static_cast<double>(monthly) * tuning_.propertyTaxRate));
            if (tax > 0) {
                const auto result = applyTransaction(save_, {id, "taxe_fonciere", "Taxe foncière, année " + std::to_string(year),
                                                             home->value("lot", std::string()), -tax, billPayer(save_)});
                notices_.push_back({result == LedgerResult::Applied ? "property_tax" : "tax_overdue", tax});
            }
        }
    }
}

bool Utilities::pay(Meter which, long long day, const std::string& account) {
    const auto due = bill(which);
    if (!due) return false;
    // Identifiant de la facture (service + mois + montant) : payée une seule fois, même si l'on clique deux fois.
    const std::string id = std::string(ledgerKind(which)) + "-facture-mois-" + std::to_string(due->month) + "-" + std::to_string(due->amount);
    const std::string label = std::string(which == Meter::Power ? "Facture d'électricité" : "Facture d'eau") + ", mois " +
                              std::to_string(due->month) + " (jour " + std::to_string(day) + ")";
    const auto result = applyTransaction(save_, {id, ledgerKind(which), label, which == Meter::Power ? "compteur" : "compteur_eau",
                                                 -due->amount, account});
    if (result == LedgerResult::InsufficientFunds) return false;
    nlohmann::json& m = meter(which);
    m.erase("bill");
    if (m.value("cut", false)) {
        m["cut"] = false;
        notices_.push_back({std::string(meterId(which)) + "_back", due->amount});
    }
    return true;
}

} // namespace afl::game::sim
