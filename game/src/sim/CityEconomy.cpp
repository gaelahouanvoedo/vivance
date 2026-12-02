#include "CityEconomy.hpp"

#include <algorithm>
#include <cmath>

#include <pugixml.hpp>

#include "Ledger.hpp"
#include "StockMarket.hpp"
#include "WorldLife.hpp"

namespace afl::game::sim {

namespace {

// Tirages déterministes : même personne, même jour, même résultat (rattraper des jours = les vivre).
uint32_t hashOf(const std::string& text, long long day, uint32_t salt) {
    uint32_t h = 2166136261u ^ (salt * 2654435761u);
    for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    for (int k = 0; k < 8; ++k) h = (h ^ static_cast<uint8_t>(day >> (k * 8))) * 16777619u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}
double unit(const std::string& text, long long day, uint32_t salt) { return static_cast<double>(hashOf(text, day, salt) % 1000003u) / 1000003.0; }
// Loi à peu près normale (centrée, écart 1) : somme de quatre tirages uniformes.
double gauss(const std::string& text, long long day, uint32_t salt) {
    double sum = 0.0;
    for (uint32_t k = 0; k < 4; ++k) sum += unit(text, day, salt + k * 31u);
    return (sum - 2.0) * std::sqrt(3.0);
}
long long rounded(double v) { return static_cast<long long>(std::llround(v)); }

bool isStaff(const nlohmann::json& person) { return person.contains("slot"); }
bool isAdult(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }

std::string fullName(const nlohmann::json& p) {
    const std::string last = p.value("last_name", std::string());
    return p.value("first_name", std::string()) + (last.empty() ? std::string() : " " + last);
}

float floatAttr(pugi::xml_node n, const char* name, float fallback) { return n.attribute(name).as_float(fallback); }

// Une journée d'une personne. events : ce qui mérite d'être raconté.
class Day {
public:
    Day(nlohmann::json& save, const WorldLifeTuning& world, const CityEconomyTuning& t, const StockTuning& stocks, long long day,
        int daysPerMonth, std::vector<CityEconomyEvent>& events)
        : save_(save), world_(world), t_(t), stocks_(stocks), day_(day), dpm_(std::max(1, daysPerMonth)), events_(events) {
        month_ = (day - 1) / dpm_ + 1;
        firstOfMonth_ = (day - 1) % dpm_ == 0 && month_ > 1;
    }

    void live(nlohmann::json& p) {
        const std::string uid = p.value("uid", std::string());
        const std::string age = p.value("age", std::string());
        if (uid.empty() || !p.contains("money")) return;
        if (!p.contains("assets") || !p["assets"].is_object()) p["assets"] = nlohmann::json::object();
        nlohmann::json& a = p["assets"];
        migrateStocks(p, uid);
        const long long income = monthlyIncome(p, world_, t_);
        long long money = p.value("money", 0LL);
        // Revenus du jour : salaire du personnel des lieux ; petits boulots de ceux qui n'ont pas d'emploi (le salaire
        // des habitants qui travaillent et les pensions viennent de leur journée, sim/WorldLife).
        if (isStaff(p) && isAdult(age)) {   // payé par le lieu où il travaille (entreprise cotée, sinon la ville)
            money += income / dpm_;
            const std::string slot = p.value("slot", std::string());
            notePayroll(save_, slot.substr(0, slot.find('/')), income / dpm_);
        }
        if (p.value("profession", std::string()) == "unemployed") {   // petits boulots : payés par les habitants de la ville
            money += income / dpm_;
            cityFlow(save_, -(income / dpm_));
        }
        // Vie courante : loyer ou entretien, nourriture, transport ; il réduit son train de vie s'il n'a plus rien.
        if (isAdult(age)) {
            const double share = a.value("home", 0LL) > 0 ? t_.livingOwner : t_.living;
            const long long living = std::min(money, rounded(share * static_cast<double>(std::max(income, world_.pension / 2)) / dpm_));
            money -= living;
            // Où va la vie courante : à la ville (loyers des logements de la ville, taxes, services ; c'est elle aussi qui
            // paie les métiers des habitants : l'économie de Lilas-sur-Mer est fermée, rien ne disparaît).
            cityFlow(save_, living);
        }
        if (firstOfMonth_) money = endOfMonth(p, a, uid, age, income, money);
        p["money"] = std::max(0LL, money);
        refreshStocks(p);
    }

private:
    CityEconomyEvent event(const char* kind, const nlohmann::json& p, long long amount) const {
        CityEconomyEvent e;
        e.kind = kind;
        e.uid = p.value("uid", std::string());
        e.name = fullName(p);
        if (isStaff(p)) e.role = p.value("role", std::string());
        else e.job = p.value("profession", std::string());
        e.amount = amount;
        return e;
    }

    // Anciennes parties : les placements étaient une simple valeur ; ils deviennent de vraies actions (deux
    // entreprises, au cours du jour).
    void migrateStocks(nlohmann::json& p, const std::string& uid) {
        if (p.contains("portfolio") || stocks_.companies.empty()) return;
        p["portfolio"] = nlohmann::json::object();
        const long long value = p["assets"].value("stocks", 0LL);
        if (value <= 0) return;
        const size_t n = stocks_.companies.size();
        const size_t first = hashOf(uid, 0, 229u) % n;
        const size_t second = (first + 1 + hashOf(uid, 0, 233u) % std::max<size_t>(1, n - 1)) % n;  // une autre, si possible
        for (const size_t k : {first, second}) {
            const Company& c = stocks_.companies[k];
            const double shares = static_cast<double>(value) * 0.5 / std::max(1.0, price(save_, stocks_, c.id));
            p["portfolio"][c.id] = p["portfolio"].value(c.id, 0.0) + shares;
        }
    }

    void refreshStocks(nlohmann::json& p) {
        double value = 0.0;
        for (const auto& [id, shares] : p.value("portfolio", nlohmann::json::object()).items()) {
            value += shares.get<double>() * price(save_, stocks_, id);
        }
        if (value >= 1.0) p["assets"]["stocks"] = rounded(value);
        else p["assets"].erase("stocks");
    }

    long long endOfMonth(nlohmann::json& p, nlohmann::json& a, const std::string& uid, const std::string& age, long long income,
                         long long money) {
        // Logement et voiture : valeur qui monte, décote.
        if (const long long home = a.value("home", 0LL); home > 0) a["home"] = rounded(static_cast<double>(home) * (1.0 + t_.homeGrowth));
        if (const long long car = a.value("car", 0LL); car > 0) a["car"] = rounded(static_cast<double>(car) * (1.0 - t_.carDepreciation));
        // Entreprise : le résultat du mois (bénéfice ou perte) ; une part du bénéfice est versée au propriétaire, le reste
        // reste dans l'entreprise, dont la valeur suit ainsi ses résultats. Des pertes répétées la mènent à la faillite
        // (valeur tombée sous business_fail × sa meilleure valeur).
        if (const long long business = a.value("business", 0LL); business > 0) {
            const double rate = t_.businessDrift + t_.businessVolatility * gauss(uid, month_, 223u);
            const long long result = rounded(static_cast<double>(business) * rate);
            const long long payout = result > 0 ? rounded(static_cast<double>(result) * t_.businessPayout) : 0;
            const long long value = business + result - payout;
            money += payout;
            a["business_result"] = result;
            a["business_peak"] = std::max(a.value("business_peak", business), value);
            if (value <= rounded(static_cast<double>(a.value("business_peak", business)) * t_.businessFail)) {
                a.erase("business");
                a.erase("business_result");
                a.erase("business_peak");
                events_.push_back(event("bankrupt", p, business));
            } else {
                a["business"] = value;
            }
        }
        // Dividendes du trimestre : le dernier dividende par action versé par l'entreprise (bénéfice réel, sim/StockMarket).
        if (month_ % 3 == 0) {
            const auto dps = save_.value("stocks", nlohmann::json::object()).value("dps", nlohmann::json::object());
            for (const auto& [id, shares] : p.value("portfolio", nlohmann::json::object()).items()) {
                if (stocks_.find(id) && shares.is_number()) money += rounded(shares.get<double>() * dps.value(id, 0.0));
            }
        }
        money = payMortgage(p, a, money);
        if (isAdult(age) && income > 0) money = decide(p, a, uid, income, money);
        return money;
    }

    long long payMortgage(nlohmann::json& p, nlohmann::json& a, long long money) {
        const long long debt = a.value("debt", 0LL);
        if (debt <= 0) return money;
        if (!a.contains("mortgage")) a["mortgage"] = std::max(1LL, rounded(static_cast<double>(debt) * t_.mortgagePayment));  // crédit d'avant
        const long long payment = std::min(a.value("mortgage", 0LL), rounded(static_cast<double>(debt) * (1.0 + t_.mortgageRate)));
        if (money >= payment) {
            money -= payment;
            const long long left = rounded(static_cast<double>(debt) * (1.0 + t_.mortgageRate)) - payment;
            if (left <= 0) {
                a.erase("debt");
                a.erase("mortgage");
            } else {
                a["debt"] = left;
            }
            a.erase("late");
            return money;
        }
        // Mensualité impayée ; trop de retard : le logement est vendu, le reste du prix lui revient.
        const int late = a.value("late", 0) + 1;
        if (late < t_.foreclose) {
            a["late"] = late;
            return money;
        }
        const long long home = a.value("home", 0LL);
        money += std::max(0LL, rounded(static_cast<double>(home) * t_.foreclosePrice) - debt);
        for (const char* k : {"home", "debt", "mortgage", "late"}) a.erase(k);
        events_.push_back(event("foreclosed", p, home));
        return money;
    }

    long long decide(nlohmann::json& p, nlohmann::json& a, const std::string& uid, long long income, long long money) {
        const double monthly = static_cast<double>(income);
        const long long reserve = rounded(t_.reserveMonths * monthly);
        const auto& wa = world_.assets;
        const auto between = [&](std::pair<float, float> r, uint32_t salt) {
            return static_cast<double>(r.first) + static_cast<double>(r.second - r.first) * unit(uid, day_, salt);
        };
        // Plus assez pour vivre : il revend ses actions, puis sa voiture.
        if (money < rounded(t_.sellBelow * monthly)) {
            if (const long long value = a.value("stocks", 0LL); value > 0) {
                money += rounded(static_cast<double>(value) * (1.0 - stocks_.feeRate));
                p["portfolio"] = nlohmann::json::object();
            }
            if (money < rounded(t_.sellBelow * monthly)) {
                if (const long long car = a.value("car", 0LL); car > 0) {
                    money += rounded(static_cast<double>(car) * t_.carResale);
                    a.erase("car");
                    events_.push_back(event("sold_car", p, car));
                }
            }
            return money;
        }
        // Devenir propriétaire : apport + épargne de précaution, le reste à crédit.
        if (a.value("home", 0LL) <= 0 && unit(uid, day_, 241u) < t_.buyHome) {
            const long long price = std::max(wa.homeMin, rounded(monthly * between(wa.homeMonths, 251u)));
            const long long down = rounded(static_cast<double>(price) * t_.downPayment);
            if (money >= down + reserve) {
                money -= down;
                a["home"] = price;
                a["debt"] = price - down;
                a["mortgage"] = std::max(1LL, rounded(static_cast<double>(price - down) * t_.mortgagePayment));
                a.erase("late");
                events_.push_back(event("bought_home", p, price));
            }
        }
        // Une voiture, payée comptant.
        if (a.value("car", 0LL) <= 0 && unit(uid, day_, 257u) < t_.buyCar) {
            const long long price = std::max(wa.carMin, rounded(monthly * between(wa.carMonths, 263u)));
            if (money >= price + reserve) {
                money -= price;
                a["car"] = price;
                events_.push_back(event("bought_car", p, price));
            }
        }
        // Trop d'argent qui dort : une part va en Bourse (une entreprise, frais de courtage compris).
        const long long cushion = rounded(t_.investAbove * monthly);
        if (money > cushion && !stocks_.companies.empty()) {
            const long long amount = rounded(static_cast<double>(money - cushion) * t_.invest);
            const Company& c = stocks_.companies[hashOf(uid, day_, 269u) % stocks_.companies.size()];
            const double net = static_cast<double>(amount) * (1.0 - stocks_.feeRate);
            if (amount > 0) {
                if (!p.contains("portfolio") || !p["portfolio"].is_object()) p["portfolio"] = nlohmann::json::object();
                p["portfolio"][c.id] = p["portfolio"].value(c.id, 0.0) + net / std::max(1.0, price(save_, stocks_, c.id));
                money -= amount;
            }
        }
        return money;
    }

    nlohmann::json& save_;
    const WorldLifeTuning& world_;
    const CityEconomyTuning& t_;
    const StockTuning& stocks_;
    long long day_;
    int dpm_;
    long long month_ = 1;
    bool firstOfMonth_ = false;
    std::vector<CityEconomyEvent>& events_;
};

} // namespace

CityEconomyTuning CityEconomyTuning::load(const std::filesystem::path& file) {
    CityEconomyTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto root = doc.child("WorldLife");
    if (const auto n = root.child("Economy")) {
        t.living = floatAttr(n, "living", t.living);
        t.livingOwner = floatAttr(n, "living_owner", t.livingOwner);
        t.homeGrowth = floatAttr(n, "home_growth", t.homeGrowth);
        t.carDepreciation = floatAttr(n, "car_depreciation", t.carDepreciation);
        t.businessDrift = floatAttr(n, "business_drift", t.businessDrift);
        t.businessVolatility = std::max(0.0f, floatAttr(n, "business_volatility", t.businessVolatility));
        t.businessPayout = floatAttr(n, "business_payout", t.businessPayout);
        t.businessFail = std::clamp(floatAttr(n, "business_fail", t.businessFail), 0.0f, 1.0f);
        t.mortgageRate = floatAttr(n, "mortgage_rate", t.mortgageRate);
        t.mortgagePayment = std::max(0.0001f, floatAttr(n, "mortgage_payment", t.mortgagePayment));
        t.foreclose = std::max(1, n.attribute("foreclose").as_int(t.foreclose));
        t.foreclosePrice = floatAttr(n, "foreclose_price", t.foreclosePrice);
        t.reserveMonths = floatAttr(n, "reserve_months", t.reserveMonths);
        t.buyHome = std::clamp(floatAttr(n, "buy_home", t.buyHome), 0.0f, 1.0f);
        t.downPayment = std::clamp(floatAttr(n, "down_payment", t.downPayment), 0.0f, 1.0f);
        t.buyCar = std::clamp(floatAttr(n, "buy_car", t.buyCar), 0.0f, 1.0f);
        t.investAbove = floatAttr(n, "invest_above", t.investAbove);
        t.invest = std::clamp(floatAttr(n, "invest", t.invest), 0.0f, 1.0f);
        t.sellBelow = floatAttr(n, "sell_below", t.sellBelow);
        t.carResale = floatAttr(n, "car_resale", t.carResale);
    }
    if (const auto n = root.child("Staff")) {
        t.staffDefault = std::max(0LL, n.attribute("default").as_llong(t.staffDefault));
        for (pugi::xml_node r : n.children("Role")) t.staff[r.attribute("id").as_string()] = std::max(0LL, r.attribute("monthly").as_llong(0));
    }
    return t;
}

long long monthlyIncome(const nlohmann::json& person, const WorldLifeTuning& world, const CityEconomyTuning& tuning) {
    if (isStaff(person)) {
        const auto it = tuning.staff.find(person.value("role", std::string()));
        return it != tuning.staff.end() ? it->second : tuning.staffDefault;
    }
    const std::string job = person.value("profession", std::string());
    if (const WorldJob* j = world.job(job)) return j->monthly;
    if (job == "retired") return world.pension;
    if (job == "unemployed") return world.pension / 2;
    return 0;  // élève, adolescent : argent de poche (sim/WorldLife)
}

void endowStaff(nlohmann::json& record, const WorldLifeTuning& world, const CityEconomyTuning& tuning) {
    if (record.contains("money")) return;
    const std::string uid = record.value("uid", std::string());
    const std::string age = record.value("age", std::string("young_adult"));
    const long long income = monthlyIncome(record, world, tuning);
    record["money"] = startingSavings(uid, age, income, world);
    record["assets"] = residentAssets(uid, age, record.value("role", std::string()), income, world);
}

// Propriétaires des entreprises cotées : une fois son nombre d'actions connu (fin du calibrage), chaque entreprise
// appartient à un habitant adulte de la ville, le plus fortuné de ceux qui n'en possèdent pas encore ; il reçoit sa
// part d'actions (ownerShare) : sa fortune suit le cours, il touche les dividendes. Un propriétaire disparu de la ville
// est remplacé de même.
// Le patron désigné d'une entreprise (families.xml <Owner> : person["owns"], liste d'entreprises ; ancien format : texte).
static bool designatedOwner(const nlohmann::json& p, const std::string& company) {
    const auto it = p.find("owns");
    if (it == p.end()) return false;
    if (it->is_string()) return it->get<std::string>() == company;
    return it->is_array() && std::ranges::find(*it, nlohmann::json(company)) != it->end();
}

static void assignOwners(nlohmann::json& save, const StockTuning& stocks) {
    // (sans créer de clé vide : une Bourse pas encore ouverte reste absente de la sauvegarde)
    if (!save.contains("stocks") || !save["stocks"].is_object() || !save.contains("world") || !save["world"].contains("people") ||
        !save["world"]["people"].is_array()) {
        return;
    }
    auto& st = save["stocks"];
    auto& people = save["world"]["people"];
    auto& owners = st["owner"];
    if (!owners.is_object()) owners = nlohmann::json::object();
    const auto findPerson = [&](const std::string& uid) -> nlohmann::json* {
        for (auto& p : people) {
            if (p.value("uid", std::string()) == uid) return &p;
        }
        return nullptr;
    };
    for (const Company& c : stocks.companies) {
        const double shares = st.value("shares", nlohmann::json::object()).value(c.id, 0.0);
        if (shares <= 0.0) continue;
        // Parts écrites dans families.xml (person["stakes"]) : remises une fois à chacun ; le patron est celui qui en a
        // le plus (ou son patron désigné).
        if (!st.value("staked", nlohmann::json::object()).value(c.id, false)) {
            nlohmann::json* boss = nullptr;
            double top = 0.0;
            for (auto& p : people) {
                const double stake = p.value("stakes", nlohmann::json::object()).value(c.id, 0.0);
                if (stake <= 0.0) continue;
                auto& portfolio = p["portfolio"];
                if (!portfolio.is_object()) portfolio = nlohmann::json::object();
                portfolio[c.id] = portfolio.value(c.id, 0.0) + shares * stake;
                if (designatedOwner(p, c.id) || (stake > top && !(boss && designatedOwner(*boss, c.id)))) boss = &p, top = stake;
            }
            if (boss) {
                st["staked"][c.id] = true;
                owners[c.id] = boss->value("uid", std::string());
                continue;
            }
        }
        if (c.ownerShare <= 0.0) continue;
        if (const std::string uid = owners.value(c.id, std::string()); !uid.empty() && findPerson(uid)) continue;
        nlohmann::json* best = nullptr;
        long long bestWorth = -1;
        // Son patron désigné (families.xml <Owner> : person["owns"]) d'abord ; sinon le plus fortuné qui n'en possède pas.
        for (auto& p : people) {
            if (designatedOwner(p, c.id)) best = &p;
        }
        for (auto& p : people) {
            if (best && designatedOwner(*best, c.id)) break;
            const std::string uid = p.value("uid", std::string());
            if (!isAdult(p.value("age", std::string())) || uid.empty()) continue;
            bool owns = false;
            for (const auto& [id, who] : owners.items()) owns |= who.is_string() && who.get<std::string>() == uid;
            if (owns) continue;
            const long long worth = residentWorth(p);
            if (worth > bestWorth || (worth == bestWorth && best && uid < best->value("uid", std::string()))) {
                bestWorth = worth;
                best = &p;
            }
        }
        if (!best) continue;
        auto& portfolio = (*best)["portfolio"];
        if (!portfolio.is_object()) portfolio = nlohmann::json::object();
        portfolio[c.id] = portfolio.value(c.id, 0.0) + shares * c.ownerShare;
        owners[c.id] = best->value("uid", std::string());
    }
}

std::vector<CityEconomyEvent> cityEconomy(nlohmann::json& save, const WorldLifeTuning& world, const CityEconomyTuning& tuning,
                                          const StockTuning& stocks, long long day, int daysPerMonth) {
    std::vector<CityEconomyEvent> events;
    auto& townies = save["townies"];
    if (!townies.is_array()) townies = nlohmann::json::array();
    for (auto& t : townies) {
        if (t.value("alive", true)) endowStaff(t, world, tuning);
    }
    auto& w = save["world"];
    if (!w.is_object()) w = nlohmann::json::object();
    // Première fois : on part d'aujourd'hui (pas de rattrapage depuis le début de la partie).
    const long long last = w.value("economy_day", day - 1);
    if (last >= day) return events;
    for (long long d = std::max(last + 1, day - 29); d <= day; ++d) {
        Day today(save, world, tuning, stocks, d, daysPerMonth, events);
        if (w.contains("people") && w["people"].is_array()) {
            for (auto& p : w["people"]) today.live(p);
        }
        for (auto& t : townies) {
            if (t.value("alive", true)) today.live(t);
        }
    }
    w["economy_day"] = day;
    assignOwners(save, stocks);
    return events;
}

} // namespace afl::game::sim
