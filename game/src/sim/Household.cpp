#include "sim/Household.hpp"

#include "sim/Ledger.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {

HouseholdTuning HouseholdTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) throw std::runtime_error("Foyer : tuning illisible " + file.string());
    HouseholdTuning t;
    const auto root = doc.child("Household");
    for (auto s : root.child("Staff").children("Role")) {
        t.staff.push_back({s.attribute("id").as_string(), s.attribute("icon").as_string(), s.attribute("weekly").as_llong(),
                           s.attribute("from").as_int(8), s.attribute("to").as_int(17), s.attribute("perk").as_string()});
    }
    const auto cars = root.child("Cars");
    t.fuelPrice = cars.attribute("fuel_price").as_llong(t.fuelPrice);
    t.carYearlyLoss = cars.attribute("yearly_loss").as_double(t.carYearlyLoss);
    t.carResaleStart = cars.attribute("resale").as_double(t.carResaleStart);
    for (auto c : cars.children("Car")) {
        t.cars.push_back({c.attribute("id").as_string(), c.attribute("category").as_string(), c.attribute("color").as_string("#A77BC4"),
                          c.attribute("icon").as_string("e112"), c.attribute("price").as_llong(), c.attribute("seats").as_int(4),
                          c.attribute("consumption").as_double(6.0), c.attribute("insurance").as_llong()});
    }
    const auto menu = root.child("Delivery");
    t.deliveryFee = menu.attribute("fee").as_llong(t.deliveryFee);
    t.kitchenOpen = std::clamp(menu.attribute("kitchen_open").as_int(t.kitchenOpen), 0, 23);
    t.kitchenClose = std::clamp(menu.attribute("kitchen_close").as_int(t.kitchenClose), t.kitchenOpen + 1, 24);
    for (auto i : menu.children("Item")) {
        t.menu.push_back({i.attribute("id").as_string(), i.attribute("kind").as_string("meal"), i.attribute("icon").as_string("e262"),
                          i.attribute("place").as_string(), i.attribute("dish").as_string(i.attribute("id").as_string()),
                          i.attribute("price").as_llong(), i.attribute("portions").as_int(1), i.attribute("minutes").as_int(40)});
    }
    return t;
}

const StaffRole* HouseholdTuning::role(const std::string& id) const {
    const auto it = std::ranges::find(staff, id, &StaffRole::id);
    return it != staff.end() ? &*it : nullptr;
}
const CarModel* HouseholdTuning::car(const std::string& id) const {
    const auto it = std::ranges::find(cars, id, &CarModel::id);
    return it != cars.end() ? &*it : nullptr;
}
const DeliveryItem* HouseholdTuning::item(const std::string& id) const {
    const auto it = std::ranges::find(menu, id, &DeliveryItem::id);
    return it != menu.end() ? &*it : nullptr;
}

// ------------------------------------------------------------------ personnel
StaffResult hireStaff(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& role, const std::string& name,
                      const std::string& payer, bool hasHome, long long day) {
    const StaffRole* r = tuning.role(role);
    if (!r) return StaffResult::Unknown;
    if (!hasHome) return StaffResult::NoHome;
    auto& staff = save["staff"];
    if (!staff.is_object()) staff = nlohmann::json::object();
    if (staff.contains(role)) return StaffResult::AlreadyHired;
    if (applyTransaction(save, {"personnel-" + role + "-embauche-" + std::to_string(day), "personnel", "Personnel : " + name + " (première semaine)", role,
                                -r->weekly, payer}) != LedgerResult::Applied) {
        return StaffResult::InsufficientFunds;
    }
    staff[role] = {{"name", name}, {"since", day}, {"paid_week", (day - 1) / 7}};
    return StaffResult::Hired;
}

bool fireStaff(nlohmann::json& save, const std::string& role) {
    auto& staff = save["staff"];
    if (!staff.is_object() || !staff.contains(role)) return false;
    staff.erase(role);
    return true;
}

bool hasStaff(const nlohmann::json& save, const std::string& perk, const HouseholdTuning& tuning) {
    const auto staff = save.value("staff", nlohmann::json::object());
    for (auto it = staff.begin(); it != staff.end(); ++it) {
        if (const StaffRole* r = tuning.role(it.key()); r && r->perk == perk) return true;
    }
    return false;
}

std::vector<std::string> payStaffWeek(nlohmann::json& save, const HouseholdTuning& tuning, long long week, const std::string& payer) {
    std::vector<std::string> left;
    auto& staff = save["staff"];
    if (!staff.is_object()) return left;
    std::vector<std::string> roles;
    for (auto it = staff.begin(); it != staff.end(); ++it) roles.push_back(it.key());
    for (const std::string& role : roles) {
        const StaffRole* r = tuning.role(role);
        auto& s = staff[role];
        if (!r || s.value("paid_week", -1LL) >= week) continue;
        const auto paid = applyTransaction(save, {"personnel-" + role + "-s" + std::to_string(week), "personnel",
                                                  "Salaire de la semaine : " + s.value("name", std::string()), role, -r->weekly, payer});
        if (paid == LedgerResult::InsufficientFunds) {
            left.push_back(role);
            staff.erase(role);
        } else {
            s["paid_week"] = week;
        }
    }
    return left;
}

long long staffWeekly(const nlohmann::json& save, const HouseholdTuning& tuning) {
    long long total = 0;
    const auto staff = save.value("staff", nlohmann::json::object());
    for (auto it = staff.begin(); it != staff.end(); ++it) {
        if (const StaffRole* r = tuning.role(it.key())) total += r->weekly;
    }
    return total;
}

// ------------------------------------------------------------------ voitures
CarResult buyCar(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& model, const std::string& color,
                 const std::string& payer, long long month, const std::string& txId) {
    const CarModel* m = tuning.car(model);
    if (!m) return CarResult::Unknown;
    if (applyTransaction(save, {txId, "voiture", "Achat d'une voiture : " + model, model, -m->price, payer}) != LedgerResult::Applied) {
        return CarResult::InsufficientFunds;
    }
    auto& cars = save["cars"];
    if (!cars.is_array()) cars = nlohmann::json::array();
    for (auto& c : cars) c["active"] = false;
    cars.push_back({{"model", model}, {"color", color}, {"month", month}, {"paid", m->price}, {"active", true}, {"insured_month", month}});
    return CarResult::Done;
}

long long carValue(const HouseholdTuning& tuning, const nlohmann::json& car, long long month) {
    const double years = static_cast<double>(std::max(0LL, month - car.value("month", month))) / 12.0;
    const double share = tuning.carResaleStart * std::pow(1.0 - tuning.carYearlyLoss, years);
    return static_cast<long long>(std::llround(static_cast<double>(car.value("paid", 0LL)) * share / 1000.0)) * 1000;
}

bool sellCar(nlohmann::json& save, const HouseholdTuning& tuning, size_t index, const std::string& payer, long long month,
             const std::string& txId) {
    auto& cars = save["cars"];
    if (!cars.is_array() || index >= cars.size()) return false;
    if (carLocation(save, index) == "road") return false;   // en route : on ne vend pas une voiture qui roule
    const long long value = carValue(tuning, cars[index], month);
    if (applyTransaction(save, {txId, "revente", "Revente de la voiture : " + cars[index].value("model", std::string()),
                                cars[index].value("model", std::string()), value, payer}) != LedgerResult::Applied) {
        return false;
    }
    const bool wasActive = cars[index].value("active", false);
    cars.erase(index);
    if (wasActive && !cars.empty()) cars[0]["active"] = true;
    return true;
}

long long carsValue(const nlohmann::json& save, const HouseholdTuning& tuning, long long month) {
    long long total = 0;
    for (const auto& c : save.value("cars", nlohmann::json::array())) total += carValue(tuning, c, month);
    return total;
}

long long payInsurance(nlohmann::json& save, const HouseholdTuning& tuning, long long month, const std::string& payer) {
    long long total = 0;
    auto& cars = save["cars"];
    if (!cars.is_array()) return 0;
    for (size_t i = 0; i < cars.size(); ++i) {
        auto& c = cars[i];
        const CarModel* m = tuning.car(c.value("model", std::string()));
        if (!m || m->insurance <= 0 || c.value("insured_month", 0LL) >= month) continue;
        if (applyTransaction(save, {"assurance-" + std::to_string(i) + "-" + c.value("model", std::string()) + "-m" + std::to_string(month), "voiture",
                                    "Assurance auto du mois", c.value("model", std::string()), -m->insurance, payer}) == LedgerResult::Applied) {
            c["insured_month"] = month;
            c.erase("uninsured");
            total += m->insurance;
        } else {
            c["uninsured"] = true;   // impayée : la voiture reste garée jusqu'au paiement
        }
    }
    return total;
}

long long fuelCost(const HouseholdTuning& tuning, const nlohmann::json& car, double km) {
    const CarModel* m = tuning.car(car.value("model", std::string()));
    if (!m) return 0;
    const double liters = km * m->consumption / 100.0;
    return std::max(100LL, static_cast<long long>(std::llround(liters * static_cast<double>(tuning.fuelPrice) / 50.0)) * 50);
}

std::string carLocation(const nlohmann::json& save, size_t index) {
    const auto cars = save.find("cars");
    if (cars == save.end() || !cars->is_array() || index >= cars->size()) return {};
    const auto& car = (*cars)[index];
    if (const auto at = car.find("at"); at != car.end() && at->is_string()) return at->get<std::string>();
    return save.value("home", nlohmann::json::object()).value("lot", std::string());
}

bool carInsured(const nlohmann::json& car) { return !car.value("uninsured", false); }

int drivableCarAt(const nlohmann::json& save, const std::string& lot) {
    const auto cars = save.value("cars", nlohmann::json::array());
    const int i = carParkedAt(save, lot);
    if (i >= 0 && carInsured(cars[static_cast<size_t>(i)])) return i;
    for (size_t k = 0; k < cars.size(); ++k) {
        if (carLocation(save, k) == lot && carInsured(cars[k])) return static_cast<int>(k);
    }
    return -1;
}

int carParkedAt(const nlohmann::json& save, const std::string& lot) {
    const auto cars = save.value("cars", nlohmann::json::array());
    if (lot.empty()) return -1;
    int found = -1;
    for (size_t i = 0; i < cars.size(); ++i) {
        if (carLocation(save, i) != lot) continue;
        if (cars[i].value("active", false)) return static_cast<int>(i);
        if (found < 0) found = static_cast<int>(i);
    }
    return found;
}

int carWithDriver(const nlohmann::json& save, const std::string& uid) {
    const auto cars = save.value("cars", nlohmann::json::array());
    for (size_t i = 0; i < cars.size(); ++i) {
        if (carLocation(save, i) == "work:" + uid) return static_cast<int>(i);
    }
    return -1;
}

void moveCar(nlohmann::json& save, size_t index, const std::string& where) {
    auto& cars = save["cars"];
    if (cars.is_array() && index < cars.size()) cars[index]["at"] = where;
}

// ------------------------------------------------------------------ livraison
OrderResult placeOrder(nlohmann::json& save, const HouseholdTuning& tuning, const std::string& item, const std::string& payer,
                       long long minute, const std::string& txId) {
    const DeliveryItem* i = tuning.item(item);
    if (!i) return OrderResult::Unknown;
    const long long total = i->price + tuning.deliveryFee;
    if (balance(save, payer) < total) return OrderResult::InsufficientFunds;
    // Deux vrais destinataires : le plat au restaurant qui le cuisine, les frais à Dlivr (ventes de chacun en Bourse).
    if (applyTransaction(save, {txId, "restaurant", "Commande : " + item, i->place.empty() ? item : i->place, -i->price, payer}) != LedgerResult::Applied) {
        return OrderResult::InsufficientFunds;
    }
    applyTransaction(save, {txId + "-frais", "livraison", "Livraison Dlivr : " + item, "dlivr", -tuning.deliveryFee, payer});
    // Un repas se cuisine quand la cuisine du restaurant est ouverte : avant l'ouverture, la commande attend.
    long long kitchen = minute;
    if (i->kind == "meal") {
        const int hour = static_cast<int>((minute / 60) % 24);
        if (hour < tuning.kitchenOpen) kitchen = minute - minute % (24 * 60) + tuning.kitchenOpen * 60LL;
        else if (hour >= tuning.kitchenClose) kitchen = minute - minute % (24 * 60) + 24 * 60 + tuning.kitchenOpen * 60LL;
    }
    auto& orders = save["orders"];
    if (!orders.is_array()) orders = nlohmann::json::array();
    orders.push_back({{"id", txId}, {"item", item}, {"dish", i->dish}, {"kind", i->kind}, {"portions", i->portions}, {"ordered", minute},
                      {"kitchen", kitchen}, {"arrives", kitchen + i->minutes}, {"payer", payer}, {"done", false}});
    return OrderResult::Ordered;
}

std::string orderStatus(const nlohmann::json& order, long long minute) {
    const long long arrives = order.value("arrives", 0LL);
    const long long kitchen = order.value("kitchen", order.value("ordered", 0LL));
    if (minute >= arrives) return "delivered";
    if (minute < kitchen) return "waiting_open";   // la cuisine du restaurant n'est pas encore ouverte
    return minute - kitchen < (arrives - kitchen) / 2 ? "preparing" : "on_the_way";
}

std::vector<nlohmann::json> takeArrived(nlohmann::json& save, long long minute) {
    std::vector<nlohmann::json> out;
    auto& orders = save["orders"];
    if (!orders.is_array()) return out;
    for (auto& o : orders) {
        if (!o.value("done", false) && minute >= o.value("arrives", 0LL)) {
            o["done"] = true;
            out.push_back(o);
        }
    }
    // On garde les 20 dernières commandes (historique de l'appli).
    if (orders.size() > 20) orders.erase(orders.begin(), orders.end() - 20);
    return out;
}

} // namespace afl::game::sim
