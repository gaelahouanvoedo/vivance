// Tests des factures : électricité et eau facturées au réel chaque mois de jeu (7 journées), consommation ramenée au
// mois réel, échéance, coupure, paiement unique, facture impayée reportée, reprise des anciennes parties (compteur
// prépayé), taxe foncière annuelle des propriétaires ; tout passe par le registre des transactions (jamais deux fois).
#include "sim/Ledger.hpp"
#include "sim/Utilities.hpp"

#include <cmath>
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

bool has(const std::vector<Utilities::Notice>& notices, const char* kind) {
    for (const auto& n : notices) {
        if (n.kind == kind) return true;
    }
    return false;
}

} // namespace

int main() {
    const UtilitiesTuning tuning = UtilitiesTuning::load(std::filesystem::path(AFL_SOURCE_DIR) / "data" / "tuning" / "utilities.xml");
    constexpr int kDays = 7;  // un mois de jeu (time.xml days_per_month)
    const double scale = tuning.realDaysPerMonth / kDays;

    // Mois 1 : consommation mesurée (base + appareils, eau), rien à payer avant le relevé du 1er du mois 2.
    nlohmann::json save = {{"money", 1000000}};
    Utilities u(save, tuning);
    u.consume(10.0, 2.0);   // 10 h : base + 2 kW d'appareils
    u.useWater(1000.0);
    const double kwh = 10.0 * (tuning.power.base + 2.0);
    CHECK(std::abs(u.usageSoFar(Meter::Power, kDays) - kwh * scale) < 1e-6);
    CHECK(std::abs(u.usageSoFar(Meter::Water, kDays) - 1000.0 * scale) < 1e-6);
    for (long long day = 1; day <= kDays; ++day) u.onDay(day, kDays);
    CHECK(!u.bill(Meter::Power) && !u.bill(Meter::Water));

    // Relevé du mois 2 (jour 8) : une facture par service, au réel (ramené au mois réel) + abonnement, une seule fois
    // même si le jour est rejoué ; le compteur repart de zéro.
    u.onDay(kDays + 1, kDays);
    u.onDay(kDays + 1, kDays);
    const long long powerBill = tuning.power.fixed + std::llround(kwh * scale * tuning.power.tariff);
    const long long waterBill = tuning.water.fixed + std::llround(1000.0 * scale * tuning.water.tariff);
    CHECK(u.bill(Meter::Power) && u.bill(Meter::Power)->amount == powerBill);
    CHECK(u.bill(Meter::Water) && u.bill(Meter::Water)->amount == waterBill);
    CHECK(u.bill(Meter::Power)->dueDay == kDays + 1 + tuning.dueDays);
    CHECK(u.usageSoFar(Meter::Power, kDays) == 0.0 && u.usageSoFar(Meter::Water, kDays) == 0.0);
    const auto billNotices = u.takeNotices();
    CHECK(has(billNotices, "power_bill") && has(billNotices, "water_bill"));

    // Électricité payée à temps : débitée une fois, rien de coupé ; un second paiement ne débite rien.
    const long long before = save["money"].get<long long>();
    CHECK(u.pay(Meter::Power, kDays + 2));
    CHECK(save["money"].get<long long>() == before - powerBill);
    CHECK(!u.pay(Meter::Power, kDays + 2));
    CHECK(save["money"].get<long long>() == before - powerBill);

    // Eau impayée après l'échéance : coupée (plus de consommation comptée) ; payer la rétablit.
    for (long long day = kDays + 2; day <= kDays + 2 + tuning.dueDays; ++day) u.onDay(day, kDays);
    CHECK(u.waterCut() && !u.powerCut());
    CHECK(has(u.takeNotices(), "water_cut"));
    u.useWater(500.0);
    CHECK(u.usageSoFar(Meter::Water, kDays) == 0.0);
    const long long beforeWater = save["money"].get<long long>();
    CHECK(u.pay(Meter::Water, 13));
    CHECK(save["money"].get<long long>() == beforeWater - waterBill);
    CHECK(!u.waterCut());
    CHECK(has(u.takeNotices(), "water_back"));

    // Fonds insuffisants : rien n'est débité, la facture reste due.
    nlohmann::json poor = {{"money", 100}};
    Utilities broke(poor, tuning);
    broke.consume(100.0, 3.0);
    for (long long day = 1; day <= kDays + 1; ++day) broke.onDay(day, kDays);
    CHECK(broke.bill(Meter::Power).has_value());
    CHECK(!broke.pay(Meter::Power, kDays + 1));
    CHECK(poor["money"].get<long long>() == 100);
    // Impayée au relevé suivant : elle s'ajoute à la nouvelle facture.
    const long long unpaid = broke.bill(Meter::Power)->amount;
    for (long long day = kDays + 2; day <= 2 * kDays + 1; ++day) broke.onDay(day, kDays);
    CHECK(broke.bill(Meter::Power)->amount == unpaid + tuning.power.fixed);
    CHECK(broke.powerCut());

    // Ancienne partie (compteur prépayé, facture d'eau bimestrielle) : le crédit restant devient une avance déduite
    // de la prochaine facture d'électricité ; la facture d'eau en attente est reprise.
    nlohmann::json old = {{"money", 100000}, {"utilities", {{"power_credit", 3000.4}, {"liters", 200.0},
                                                            {"water_bill", {{"amount", 2500}, {"due_day", 5}, {"month", 3}}}}}};
    Utilities migrated(old, tuning);
    CHECK(migrated.advance(Meter::Power) == 3000);
    CHECK(migrated.bill(Meter::Water) && migrated.bill(Meter::Water)->amount == 2500);
    CHECK(!old["utilities"].contains("power_credit") && !old["utilities"].contains("water_bill"));
    for (long long day = 1; day <= kDays + 1; ++day) migrated.onDay(day, kDays);
    CHECK(!migrated.bill(Meter::Power));       // l'abonnement (10 ₳) est couvert par l'avance
    CHECK(migrated.advance(Meter::Power) == 3000 - tuning.power.fixed);

    // Taxe foncière : propriétaire, une fois au début de la 2e année ; un locataire ne la paie pas.
    nlohmann::json owner = {{"money", 1000000}, {"home", {{"tenure", "owner"}, {"rent", 150000}, {"lot", "menthe"}}}};
    Utilities o(owner, tuning);
    for (long long day = 1; day <= 12 * kDays + 1; ++day) o.onDay(day, kDays);
    CHECK(has(o.takeNotices(), "property_tax"));
    CHECK(hasTransaction(owner, "taxe-fonciere-annee-1"));
    nlohmann::json tenant = {{"money", 1000000}, {"home", {{"tenure", "tenant"}, {"rent", 150000}}}};
    Utilities t(tenant, tuning);
    for (long long day = 1; day <= 12 * kDays + 1; ++day) t.onDay(day, kDays);
    CHECK(!hasTransaction(tenant, "taxe-fonciere-annee-1"));

    if (failures == 0) std::printf("Factures : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
