#include "sim/WorldLife.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <glm/geometric.hpp>
#include <pugixml.hpp>

#include "sim/Household.hpp"
#include "sim/School.hpp"
#include "sim/Ledger.hpp"
#include "sim/Transport.hpp"

namespace afl::game::sim {

namespace {

NeedRates parseRates(const char* text) {
    NeedRates out;
    std::istringstream in(text ? text : "");
    for (std::string word; in >> word;) {
        const auto colon = word.find(':');
        if (colon == std::string::npos) continue;
        out[word.substr(0, colon)] = std::stof(word.substr(colon + 1));
    }
    return out;
}

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text ? text : "");
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

void range(const char* text, int& lo, int& hi) {
    if (!text || !*text) return;
    if (std::sscanf(text, "%d-%d", &lo, &hi) < 2) hi = lo;
}

void range(const char* text, long long& lo, long long& hi) {
    if (!text || !*text) return;
    if (std::sscanf(text, "%lld-%lld", &lo, &hi) < 2) hi = lo;
}

// Hasard déterministe : la même personne, à la même minute, pour la même question, tire toujours la même chose (les
// parties rechargées rejouent la même ville).
uint32_t hashOf(const std::string& text, long long minute, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    for (int k = 0; k < 8; ++k) h = (h ^ static_cast<uint8_t>(minute >> (k * 8))) * 16777619u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

float unit(const std::string& text, long long minute, uint32_t salt) {
    return static_cast<float>(hashOf(text, minute, salt) % 100000u) / 100000.0f;
}

constexpr const char* kRoute = "route";   // en chemin entre deux lieux
constexpr const char* kHome = "home";     // chez lui, hors de la carte (habitants ; famille sans logement)
constexpr const char* kWork = "work";     // au travail, hors de la carte (habitants)
constexpr const char* kSchool = "school"; // en classe, hors de la carte (enfants et ados des habitants)

bool isOffMap(const std::string& place) {
    return place == kHome || place == kWork || place == kSchool || place == kRoute || place.empty();
}

// Une personne suivie : un membre de la famille absent, ou un habitant.
struct Agent {
    nlohmann::json* data = nullptr;
    bool family = false;
    std::string uid;
    std::string name;
    std::string age;
    std::string home;   // sa maison (parcelle, ou « home » hors de la carte)
};

}  // namespace

bool WorldActivity::openAt(int hour) const {
    // Ouvert de open à close ; close au-delà de 24 : jusqu'au lendemain matin (bar, boîte de nuit).
    return (hour >= open && hour < close) || (close > 24 && hour + 24 < close);
}

bool WorldActivity::allows(const std::string& age) const {
    if (age == "baby" || age == "toddler") return false;
    return ages.empty() || std::ranges::find(ages, age) != ages.end();
}

const WorldActivity* WorldLifeTuning::find(const std::string& id) const {
    const auto it = std::ranges::find(activities, id, &WorldActivity::id);
    return it != activities.end() ? &*it : nullptr;
}

WorldLifeTuning WorldLifeTuning::load(const std::filesystem::path& file) {
    WorldLifeTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto root = doc.child("WorldLife");
    t.tick = std::max(1, root.attribute("tick").as_int(t.tick));
    t.population = std::max(0, root.attribute("population").as_int(t.population));
    t.materialize = std::max(0, root.attribute("materialize").as_int(t.materialize));
    t.catchUpHours = std::max(1, root.attribute("catch_up_hours").as_int(t.catchUpHours));
    {
        std::istringstream lots(root.child("Households").attribute("lots").as_string());
        for (std::string lot; lots >> lot;) t.households.push_back(lot);
    }
    if (const auto n = root.child("Travel")) {
        t.walkKm = n.attribute("walk_km").as_float(t.walkKm);
        t.walkSpeed = std::max(0.5f, n.attribute("walk_speed").as_float(t.walkSpeed));
        t.busSpeed = std::max(1.0f, n.attribute("bus_speed").as_float(t.busSpeed));
        t.busWait = n.attribute("bus_wait").as_int(t.busWait);
    }
    if (const auto n = root.child("Choice")) {
        t.taste = n.attribute("taste").as_float(t.taste);
        t.travel = n.attribute("travel").as_float(t.travel);
        t.cost = n.attribute("cost").as_float(t.cost);
        t.stay = n.attribute("stay").as_float(t.stay);
        t.noise = n.attribute("noise").as_float(t.noise);
        t.urgent = n.attribute("urgent").as_float(t.urgent);
    }
    t.home = parseRates(root.child("Home").attribute("needs").as_string());
    t.sleep = parseRates(root.child("Sleep").attribute("needs").as_string());
    if (const auto n = root.child("Work")) {
        t.work = parseRates(n.attribute("needs").as_string());
        range(n.attribute("hours").as_string(), t.workOpen, t.workClose);
        t.workDays.clear();
        for (const std::string& d : words(n.attribute("days").as_string())) t.workDays.push_back(std::stoi(d));
        t.lead = n.attribute("lead").as_int(t.lead);
    }
    if (const auto n = root.child("School")) {
        range(n.attribute("hours").as_string(), t.schoolOpen, t.schoolClose);
        t.schoolDays.clear();
        for (const std::string& d : words(n.attribute("days").as_string())) t.schoolDays.push_back(std::stoi(d));
    }
    for (const auto n : root.children("Activity")) {
        WorldActivity a;
        a.id = n.attribute("id").as_string();
        a.lots = words(n.attribute("lots").as_string());
        range(n.attribute("hours").as_string(), a.open, a.close);
        range(n.attribute("minutes").as_string(), a.minMinutes, a.maxMinutes);
        range(n.attribute("cost").as_string(), a.minCost, a.maxCost);
        a.kind = n.attribute("kind").as_string(a.kind.c_str());
        a.needs = parseRates(n.attribute("needs").as_string());
        a.taste = n.attribute("taste").as_string();
        a.outdoor = n.attribute("outdoor").as_bool(false);
        a.appeal = n.attribute("appeal").as_float(0.0f);
        a.ages = words(n.attribute("ages").as_string());
        a.use = words(n.attribute("use").as_string());
        if (!a.id.empty() && !a.lots.empty()) t.activities.push_back(std::move(a));
    }
    if (const auto n = root.child("Ambient")) {
        t.pedestrians = n.attribute("pedestrians").as_int(t.pedestrians);
        t.cars = n.attribute("cars").as_int(t.cars);
        t.ambientRadius = n.attribute("radius").as_float(t.ambientRadius);
    }
    {
        std::istringstream lots(root.child("Outdoor").attribute("lots").as_string());
        for (std::string id; lots >> id;) t.outdoorLots.push_back(id);
    }
    if (const auto n = root.child("Reputation")) {
        t.repChatGood = n.attribute("chat_good").as_float(t.repChatGood);
        t.repChatBad = n.attribute("chat_bad").as_float(t.repChatBad);
        t.repAccident = n.attribute("accident").as_float(t.repAccident);
        t.repFilthy = n.attribute("filthy").as_float(t.repFilthy);
        t.repGenerous = n.attribute("generous").as_float(t.repGenerous);
        t.firstMeet = n.attribute("first_meet").as_float(t.firstMeet);
    }
    for (const auto n : root.children("Job")) {
        WorldJob j;
        j.id = n.attribute("id").as_string();
        j.monthly = std::max(0LL, n.attribute("monthly").as_llong(j.monthly));
        j.weight = std::max(0.0f, n.attribute("weight").as_float(j.weight));
        if (!j.id.empty()) t.jobs.push_back(std::move(j));
    }
    if (const auto n = root.child("Ages")) {
        for (const char* age : {"child", "teen", "young_adult", "adult", "elder"}) {
            t.ageShares[age] = std::max(0.0f, n.attribute(age).as_float(t.ageShares[age]));
        }
        t.maxChildren = std::max(1, n.attribute("max_children").as_int(t.maxChildren));
    }
    if (const auto n = root.child("Wealth")) {
        for (const char* age : {"young_adult", "adult", "elder"}) {
            const std::string text = n.attribute(age).as_string();
            const auto dash = text.find('-');
            if (text.empty()) continue;
            const float lo = std::stof(text.substr(0, dash));
            const float hi = dash == std::string::npos ? lo : std::stof(text.substr(dash + 1));
            t.savingsMonths[age] = {lo, std::max(lo, hi)};
        }
        range(n.attribute("teen_pocket").as_string(), t.teenPocketMin, t.teenPocketMax);
        t.pension = std::max(0LL, n.attribute("pension").as_llong(t.pension));
    }
    if (const auto n = root.child("Assets")) {
        // « clé:valeur » et « clé:min-max » séparés par des espaces.
        const auto pairRange = [](const std::string& text, std::pair<float, float> fallback) {
            if (text.empty()) return fallback;
            const auto dash = text.find('-');
            const float lo = std::stof(text.substr(0, dash));
            return std::pair<float, float>{lo, dash == std::string::npos ? lo : std::max(lo, std::stof(text.substr(dash + 1)))};
        };
        const auto shares = [](const std::string& text) {
            std::map<std::string, float> out;
            for (const std::string& w : words(text.c_str())) {
                if (const auto colon = w.find(':'); colon != std::string::npos) out[w.substr(0, colon)] = std::stof(w.substr(colon + 1));
            }
            return out;
        };
        auto& a = t.assets;
        a.owner = shares(n.attribute("owner").as_string());
        a.car = shares(n.attribute("car").as_string());
        a.homeMonths = pairRange(n.attribute("home_months").as_string(), a.homeMonths);
        a.homeMin = n.attribute("home_min").as_llong(a.homeMin);
        a.carMonths = pairRange(n.attribute("car_months").as_string(), a.carMonths);
        a.carMin = n.attribute("car_min").as_llong(a.carMin);
        for (const std::string& w : words(n.attribute("business").as_string())) {
            if (const auto colon = w.find(':'); colon != std::string::npos) a.business[w.substr(0, colon)] = pairRange(w.substr(colon + 1), {0.0f, 0.0f});
        }
        a.stocks = n.attribute("stocks").as_float(a.stocks);
        a.stocksMonths = pairRange(n.attribute("stocks_months").as_string(), a.stocksMonths);
        a.mortgage = n.attribute("mortgage").as_float(a.mortgage);
        a.mortgageShare = pairRange(n.attribute("mortgage_share").as_string(), a.mortgageShare);
    }
    return t;
}

const WorldJob* WorldLifeTuning::job(const std::string& id) const {
    const auto it = std::ranges::find(jobs, id, &WorldJob::id);
    return it != jobs.end() ? &*it : nullptr;
}

namespace {

class World {
public:
    World(nlohmann::json& save, const WorldLifeTuning& tuning, const WorldContext& ctx) : save_(save), t_(tuning), ctx_(ctx) {}

    std::vector<WorldEvent> run() {
        auto& world = save_["world"];
        if (!world.is_object()) world = nlohmann::json::object();
        // Habitants d'une partie plus ancienne : on leur donne métier et fortune.
        if (world.contains("people") && world["people"].is_array()) {
            for (auto& p : world["people"]) {
                if (!p.contains("money") || !p.contains("assets")) endowResident(p, t_);
            }
        }
        if (!world.contains("minute")) {  // première fois : la ville part d'ici
            world["minute"] = ctx_.minute;
            return {};
        }
        long long last = world.value("minute", ctx_.minute);
        const long long earliest = ctx_.minute - static_cast<long long>(t_.catchUpHours) * 60;
        if (last < earliest) last = earliest - earliest % t_.tick;  // longue absence : on rattrape au plus catch_up_hours
        for (long long m = last + t_.tick; m <= ctx_.minute; m += t_.tick) {
            step(m);
            last = m;
        }
        world["minute"] = last;
        return std::move(events_);
    }

private:
    nlohmann::json& save_;
    const WorldLifeTuning& t_;
    const WorldContext& ctx_;
    std::vector<WorldEvent> events_;

    std::vector<Agent> agents() {
        std::vector<Agent> out;
        if (save_.contains("sims") && save_["sims"].is_array()) {
            for (auto& m : save_["sims"]) {
                const std::string place = m.value("place", std::string());
                const std::string age = m.value("age", std::string());
                // Avec le joueur (sur le terrain où l'on joue), au travail, en classe, ou trop petit pour sortir seul :
                // pas ici.
                if (place.empty() || place == ctx_.played || m.value("at_work", false) || m.value("at_school", false)) continue;
                if (age == "baby" || age == "toddler") continue;
                out.push_back({&m, true, m.value("uid", std::string()), m.value("first_name", std::string()), age,
                               ctx_.home.empty() ? std::string(kHome) : ctx_.home});
            }
        }
        auto& people = save_["world"]["people"];
        if (people.is_array()) {
            for (auto& p : people) {
                const std::string age = p.value("age", std::string());
                if (age == "baby" || age == "child") continue;   // nés en ville : à la maison avec leurs parents
                out.push_back({&p, false, p.value("uid", std::string()), p.value("first_name", std::string()),
                               p.value("age", std::string()), kHome});
            }
        }
        return out;
    }

    glm::vec2 positionOf(const std::string& place) const {
        const auto it = std::ranges::find(ctx_.places, place, &WorldPlace::id);
        return it != ctx_.places.end() ? it->center : glm::vec2(0.0f);
    }

    // Trajet (minutes, et prix pour la famille en Tukki) entre deux lieux.
    struct Trip {
        int minutes = 0;
        long long price = 0;
        bool taxi = false;
        bool car = false;      // dans sa propre voiture (habitants : person["car"], garée là d'où il part)
        long long fuel = 0;    // carburant du trajet en voiture
    };

    // Sa voiture est-elle garée là où il est ? (at vide : chez lui.)
    static bool carAt(const Agent& a, const std::string& place) {
        if (a.family) return false;   // la famille du joueur : ses voitures (save["cars"]) et ses trajets à elle
        const auto it = a.data->find("car");
        if (it == a.data->end() || !it->is_object() || it->value("model", std::string()).empty()) return false;
        std::string at = it->value("at", std::string());
        if (at.empty()) at = kHome;
        return at == place;
    }

    long long fuelFor(const Agent& a, double km) const {
        if (!ctx_.household) return 0;
        return fuelCost(*ctx_.household, *a.data->find("car"), km);
    }
    Trip tripBetween(const Agent& a, const std::string& from, const std::string& to) const {
        Trip trip;
        if (from == to) return trip;
        // Hors de la carte (chez lui en ville, au travail) : un quart d'heure de bus ou de marche.
        if (isOffMap(from) || isOffMap(to)) {
            trip.minutes = 15;
            if (carAt(a, from)) trip.car = true, trip.fuel = fuelFor(a, 3.0);   // ~3 km jusqu'au bord de la carte
            return trip;
        }
        const double km = glm::distance(positionOf(from), positionOf(to)) * ctx_.realScale / 1000.0;
        // Monde réel : la durée du vrai chemin (routes en voiture, trottoirs à pied), aux vitesses du jeu.
        const auto lotOf = [&](const std::string& place) { return place == kHome ? (a.family ? a.home : a.data->value("home_lot", std::string(kHome))) : place; };
        const float drive = ctx_.pathMeters ? ctx_.pathMeters(lotOf(from), lotOf(to), false) : -1.0f;
        const float walk = ctx_.pathMeters ? ctx_.pathMeters(lotOf(from), lotOf(to), true) : -1.0f;
        const auto driveMinutes = [&](int estimate) {
            return drive > 0.0f ? std::max(1, static_cast<int>(std::ceil(drive / ctx_.driveMetersPerMinute))) : estimate;
        };
        if (carAt(a, from) && ctx_.transport && !ctx_.transport->classes.empty()) {
            // Sa voiture : même temps de route qu'un Cab, sans attente ; il paie le carburant.
            const RideQuote q = ctx_.transport->quote(ctx_.transport->classes.front(), km, 1);
            trip.minutes = driveMinutes(q.minutes);
            trip.car = true;
            trip.fuel = fuelFor(a, km);
        } else if (km <= t_.walkKm) {
            trip.minutes = walk > 0.0f ? std::max(1, static_cast<int>(std::ceil(walk / ctx_.walkMetersPerMinute)))
                                       : std::max(2, static_cast<int>(std::lround(km / t_.walkSpeed * 60.0)));
        } else if (ctx_.transport && !ctx_.transport->classes.empty()) {
            // Sans voiture (ou elle est restée ailleurs) : un Cab, payé de sa poche (5 minutes : il vient le chercher).
            const RideQuote q = ctx_.transport->quote(ctx_.transport->classes.front(), km, 1);
            trip = {driveMinutes(q.minutes) + 5, q.price, true};
        } else {
            trip.minutes = t_.busWait + static_cast<int>(std::lround(km / t_.busSpeed * 60.0));
        }
        return trip;
    }

    long long balanceOf(const Agent& a) const {
        if (!a.family) return a.data->value("money", 0LL);
        return hasAccounts(save_) ? balance(save_, a.uid) : save_.value("money", 0LL);
    }

    bool night(const Agent& a, int hour) const {
        const int bed = ctx_.needs ? ctx_.needs->bedHourOf(a.age) : 22;
        return hour >= bed || hour < 6;
    }

    bool working(const Agent& a, long long minute) const {
        if (a.family || !a.data->value("job", false)) return false;
        const int m = static_cast<int>(minute % 1440);
        const int weekday = static_cast<int>(((minute / 1440) % 7)) + 1;
        // Il part avant l'heure (le temps du trajet) : il arrive à l'heure.
        return std::ranges::find(t_.workDays, weekday) != t_.workDays.end() && m >= t_.workOpen * 60 - t_.lead && m < t_.workClose * 60;
    }

    // Heures de classe d'un enfant ou d'un ado des habitants (départ compris).
    bool schoolTime(const nlohmann::json& p, long long minute) const {
        const std::string age = p.value("age", std::string());
        if (age != "child" && age != "teen") return false;
        // Vacances (mêmes mois que pour la famille, school.xml Holidays) : pas de classe, ils vivent comme les autres jours.
        if (ctx_.school && ctx_.school->holiday(minute / 1440 + 1)) return false;
        const int m = static_cast<int>(minute % 1440);
        const int weekday = static_cast<int>(((minute / 1440) % 7)) + 1;
        return std::ranges::find(t_.schoolDays, weekday) != t_.schoolDays.end() && m >= t_.schoolOpen * 60 - t_.lead &&
               m < t_.schoolClose * 60;
    }

    static bool schoolTrip(const nlohmann::json& p) {
        if (p.value("place", std::string()) == kSchool) return true;
        if (p.value("place", std::string()) != kRoute) return false;
        const auto travel = p.value("world", nlohmann::json::object()).value("travel", nlohmann::json::object());
        return travel.value("activity", std::string()) == kSchool || travel.value("from", std::string()) == kSchool;
    }

    // Aller et retour de l'école des enfants et des ados des habitants : robotaxi Cab payé par le parent le plus aisé ;
    // sinon dans la voiture d'un parent qui vient de partir de la même maison ; sinon à pied.
    void schoolRun(long long minute) {
        auto& people = save_["world"]["people"];
        if (!people.is_array()) return;
        std::map<std::string, nlohmann::json*> byUid;
        for (auto& p : people) byUid[p.value("uid", std::string())] = &p;
        long long fare = 0;
        if (ctx_.transport && !ctx_.transport->classes.empty()) fare = ctx_.transport->quote(ctx_.transport->classes.front(), 3.0, 1).price;
        const auto go = [&](nlohmann::json& kid, const std::string& from, const std::string& to, const std::string& activity) {
            std::string mode = "walk";
            nlohmann::json* payer = nullptr;
            nlohmann::json* driver = nullptr;
            for (const auto& u : kid.value("parents", nlohmann::json::array())) {
                const auto it = byUid.find(u.is_string() ? u.get<std::string>() : std::string());
                if (it == byUid.end()) continue;
                nlohmann::json& parent = *it->second;
                if (!payer || parent.value("money", 0LL) > payer->value("money", 0LL)) payer = &parent;
                const auto trip = parent.value("world", nlohmann::json::object()).value("travel", nlohmann::json::object());
                if (parent.value("place", std::string()) == kRoute && trip.value("mode", std::string()) == "car" &&
                    trip.value("from", std::string()) == from && trip.value("left", 0LL) >= minute - t_.tick) {
                    driver = &parent;
                }
            }
            if (payer && fare > 0 && payer->value("money", 0LL) >= fare) {
                (*payer)["money"] = payer->value("money", 0LL) - fare;
                noteSpending(save_, kSchool, "taxi", fare);   // une course de plus pour Cab (Bourse)
                mode = "cab";
            } else if (driver) {
                mode = "ride";
            }
            auto& state = kid["world"];
            if (!state.is_object()) state = nlohmann::json::object();
            kid["place"] = kRoute;
            kid.erase("with");
            state["activity"] = "";
            state["travel"] = {{"to", to}, {"arrive", minute + (mode == "walk" ? 30 : 15)}, {"activity", activity}, {"from", from},
                               {"mode", mode}, {"left", minute}};
            if (driver) state["travel"]["driver"] = driver->value("uid", std::string());
        };
        for (auto& kid : people) {
            const std::string age = kid.value("age", std::string());
            if (age != "child" && age != "teen") continue;
            auto& state = kid["world"];
            if (!state.is_object()) state = nlohmann::json::object();
            const std::string place = kid.value("place", std::string(kHome));
            if (place == kRoute && schoolTrip(kid)) {   // arrivée (à l'école, ou à la maison au retour)
                const auto travel = state.value("travel", nlohmann::json::object());
                if (minute < travel.value("arrive", 0LL)) continue;
                const std::string to = travel.value("to", std::string(kHome));
                kid["place"] = to;
                state.erase("travel");
                state["activity"] = to == kSchool ? std::string(kSchool) : std::string("home");
                state["until"] = to == kSchool ? minute - minute % 1440 + t_.schoolClose * 60 : minute + 60;
                continue;
            }
            const int m = static_cast<int>(minute % 1440);
            if (schoolTime(kid, minute) && place != kSchool && place != kRoute && m < t_.schoolClose * 60 - 60) {
                go(kid, place, kSchool, kSchool);
            } else if (!schoolTime(kid, minute) && place == kSchool) {
                go(kid, kSchool, kHome, "home");
            }
        }
    }

    NeedRates ratesFor(const Agent& a, const std::string& activity, int hour) const {
        if (activity == "home") return night(a, hour) ? t_.sleep : t_.home;
        if (activity == "work") return t_.work;
        if (const WorldActivity* act = t_.find(activity)) return act->needs;
        return {};
    }

    float tasteFor(const Agent& a, const std::string& taste) const {
        if (taste.empty()) return 0.0f;
        float bonus = 0.0f;
        if (a.family) {
            if (const auto it = ctx_.tastes.find(a.uid); it != ctx_.tastes.end()) {
                if (const auto b = it->second.find(taste); b != it->second.end()) bonus = b->second;
            }
        } else {
            bonus = a.data->value("likes", nlohmann::json::object()).value(taste, 0.0f);
        }
        // Les bonus des goûts et des traits valent ±20 pour un goût franc : ramenés au poids du tuning.
        return std::clamp(bonus, -40.0f, 40.0f) * (t_.taste / 20.0f);
    }

    void step(long long minute) {
        const int hour = static_cast<int>((minute / 60) % 24);
        const float hours = static_cast<float>(t_.tick) / 60.0f;
        for (Agent& a : agents()) {
            nlohmann::json& d = *a.data;
            auto& state = d["world"];
            if (!state.is_object()) state = nlohmann::json::object();
            std::string place = d.value("place", std::string(kHome));
            if (place.empty()) place = kHome;
            const std::string activity = state.value("activity", std::string());
            // Besoins : la baisse naturelle et l'effet de ce qu'il fait (en chemin : la baisse seule).
            if (ctx_.needs) {
                Needs needs = Needs::fromJson(*ctx_.needs, d.value("needs", nlohmann::json::object()));
                needs.advance(*ctx_.needs, hours, place == kRoute ? NeedRates{} : ratesFor(a, activity, hour));
                d["needs"] = needs.toJson(*ctx_.needs);
            }
            if (!a.family) payIncome(a, minute);
            if (!a.family && (schoolTrip(d) || schoolTime(d, minute))) continue;   // l'école (schoolRun)
            if (place == kRoute) {
                const auto travel = state.value("travel", nlohmann::json::object());
                if (minute >= travel.value("arrive", 0LL)) arrive(a, travel.value("to", std::string(kHome)), travel.value("activity", std::string("home")), minute);
                continue;
            }
            // L'activité est finie, ou un besoin presse (sauf la nuit chez soi : il dort), ou l'heure du travail sonne :
            // il décide de la suite.
            bool urgent = false;
            if (ctx_.needs && !(activity == "home" && night(a, hour))) {
                const Needs needs = Needs::fromJson(*ctx_.needs, d.value("needs", nlohmann::json::object()));
                for (const char* vital : {"hunger", "bladder", "energy"}) urgent = urgent || needs.value(*ctx_.needs, vital) < t_.urgent * 0.5f;
            }
            // Rendez-vous avec quelqu'un de la famille (sim/Relations) : l'heure venue, il y va.
            const auto date = state.value("appointment", nlohmann::json::object());
            const bool dateNow = !a.family && !date.empty() && minute >= date.value("from", 0LL) && minute < date.value("until", 0LL) &&
                                 place != date.value("lot", std::string());
            const bool due = activity.empty() || minute >= state.value("until", 0LL) || urgent || dateNow ||
                             (working(a, minute) && activity != "work") || (activity == "work" && !working(a, minute));
            if (due) decide(a, place, activity, minute, hour);
        }
        schoolRun(minute);   // après les parents : un enfant peut partir dans la voiture de celui qui vient de partir
        followParents();
    }

    // Enfants des habitants : jamais dehors seuls. Ils suivent un parent qui sort vers un lieu ouvert aux enfants (en
    // chemin ou sur place) ; sinon ils sont à la maison.
    void followParents() {
        auto& people = save_["world"]["people"];
        if (!people.is_array()) return;
        std::map<std::string, nlohmann::json*> byUid;
        for (auto& p : people) byUid[p.value("uid", std::string())] = &p;
        for (auto& child : people) {
            if (child.value("age", std::string()) != "child") continue;
            if (schoolTrip(child)) continue;   // à l'école ou en chemin (schoolRun)
            const nlohmann::json* with = nullptr;
            for (const auto& parentUid : child.value("parents", nlohmann::json::array())) {
                const auto it = byUid.find(parentUid.is_string() ? parentUid.get<std::string>() : std::string());
                if (it == byUid.end()) continue;
                const nlohmann::json& parent = *it->second;
                const auto state = parent.value("world", nlohmann::json::object());
                const std::string place = parent.value("place", std::string(kHome));
                const std::string activity = place == kRoute ? state.value("travel", nlohmann::json::object()).value("activity", std::string())
                                                             : state.value("activity", std::string());
                const WorldActivity* act = t_.find(activity);
                if (place != kHome && place != kWork && act && act->allows("child")) {
                    with = &parent;
                    break;
                }
            }
            auto& state = child["world"];
            if (!state.is_object()) state = nlohmann::json::object();
            if (with) {
                child["place"] = with->value("place", std::string(kHome));
                const auto from = with->value("world", nlohmann::json::object());
                for (const char* key : {"activity", "until", "travel"}) {
                    if (from.contains(key)) state[key] = from[key];
                    else state.erase(key);
                }
                child["with"] = with->value("uid", std::string());
            } else {
                child["place"] = kHome;
                state["activity"] = "home";
                state.erase("travel");
                child.erase("with");
            }
        }
    }

    struct Choice {
        std::string activity;
        std::string lot;
        float score = -1e9f;
        Trip trip;
    };

    void decide(Agent& a, const std::string& place, const std::string& current, long long minute, int hour) {
        nlohmann::json& d = *a.data;
        const Needs needs = ctx_.needs ? Needs::fromJson(*ctx_.needs, d.value("needs", nlohmann::json::object())) : Needs{};
        const long long money = balanceOf(a);
        const auto noise = [&](const std::string& what) { return (unit(a.uid + what, minute, 7u) * 2.0f - 1.0f) * t_.noise; };
        Choice best;
        const auto consider = [&](const std::string& activity, const std::string& lot, float base, float hoursThere) {
            const Trip trip = tripBetween(a, place, lot);
            if (trip.taxi && money < trip.price && trip.minutes > 60) return;  // trop loin à pied sans argent
            float score = base + noise(activity + lot) - static_cast<float>(trip.minutes) * t_.travel;
            if (ctx_.needs) score += needs.utility(*ctx_.needs, ratesFor(a, activity, hour), hoursThere);
            if (lot == place) score += t_.stay;
            if (trip.taxi) score -= static_cast<float>(trip.price) / 1000.0f * t_.cost * 0.5f;
            if (trip.car) score -= static_cast<float>(trip.fuel) / 1000.0f * t_.cost * 0.5f;
            if (score > best.score) best = {activity, lot, score, trip};
        };
        // Rendez-vous avec quelqu'un de la famille (sim/Relations) : il passe avant tout le reste tant qu'il dure ; fini,
        // il s'efface.
        if (!a.family && d.contains("world") && d["world"].contains("appointment")) {
            const auto date = d["world"]["appointment"];
            if (minute >= date.value("until", 0LL)) {
                d["world"].erase("appointment");
            } else if (minute >= date.value("from", 0LL)) {
                consider(date.value("activity", std::string("park")), date.value("lot", std::string()), 1000.0f, 2.0f);
            }
        }
        // Au travail (habitants) : c'est l'heure, il y va (un rendez-vous en cours, très attirant, l'emporte).
        if (working(a, minute)) {
            consider("work", kWork, 80.0f, 2.0f);
        } else {
            // Chez lui : il se repose, mange, se lave ; la nuit, il dort (fort attrait).
            consider("home", a.home, night(a, hour) ? 60.0f : 0.0f, 2.0f);
            for (const WorldActivity& act : t_.activities) {
                if (!act.openAt(hour) || !act.allows(a.age) || (act.outdoor && ctx_.raining)) continue;
                const long long cost = (act.minCost + act.maxCost) / 2;
                if (money < act.maxCost) continue;  // il ne sort pas dépenser ce qu'il n'a pas
                // Le lieu le plus proche qui propose cette activité.
                std::string nearest;
                float nearestDistance = 1e9f;
                for (const std::string& lot : act.lots) {
                    const float dist = lot == place ? 0.0f : glm::distance(positionOf(place), positionOf(lot));
                    if (dist < nearestDistance) nearestDistance = dist, nearest = lot;
                }
                if (nearest.empty()) continue;
                float base = act.appeal + tasteFor(a, act.taste);
                if (act.id == current) base -= 10.0f;  // il varie ses sorties
                // Le prix pèse selon ce qu'il possède (habitants : revenus de la ville, peu sensibles aux petites dépenses).
                const double wealth = std::clamp(100000.0 / std::max<double>(static_cast<double>(money), 10000.0), 0.2, 5.0);
                base -= static_cast<float>(static_cast<double>(cost) / 1000.0 * t_.cost * wealth);
                consider(act.id, nearest, base, static_cast<float>(act.minMinutes + act.maxMinutes) / 120.0f);
            }
        }
        if (best.activity.empty()) return;
        if (best.lot == place) {
            start(a, best.activity, place, minute, best.activity == current);
            return;
        }
        // En route : la course est payée au départ (Cab), sinon à pied / en bus ; en voiture, le carburant.
        long long paid = 0;
        std::string mode = best.trip.car ? "car" : best.trip.taxi ? "cab" : "walk";
        if (best.trip.car) {
            const long long fuel = std::min(best.trip.fuel, a.data->value("money", 0LL));
            (*a.data)["money"] = a.data->value("money", 0LL) - fuel;
            cityFlow(save_, fuel);   // la station-service de la ville
            (*a.data)["car"]["at"] = best.lot;   // la voiture le suit
        } else if (best.trip.taxi && best.trip.price > 0 && !a.family) {
            if (a.data->value("money", 0LL) >= best.trip.price) {
                (*a.data)["money"] = a.data->value("money", 0LL) - best.trip.price;
                noteSpending(save_, best.lot, "taxi", best.trip.price);   // une course de plus pour Cab (Bourse)
            } else {
                mode = "walk";
                const double km = glm::distance(positionOf(place), positionOf(best.lot)) * ctx_.realScale / 1000.0;
                best.trip.minutes = std::max(2, static_cast<int>(std::lround(km / t_.walkSpeed * 60.0)));
            }
        } else if (best.trip.taxi && best.trip.price > 0) {
            const std::string id = "monde-taxi-" + a.uid + "-" + std::to_string(minute);
            if (applyTransaction(save_, {id, "taxi", "Cab : " + place + " -> " + best.lot, best.lot, -best.trip.price, a.uid}) ==
                LedgerResult::Applied) {
                paid = best.trip.price;
            } else {
                const double km = glm::distance(positionOf(place), positionOf(best.lot)) * ctx_.realScale / 1000.0;
                best.trip.minutes = std::max(2, static_cast<int>(std::lround(km / t_.walkSpeed * 60.0)));  // à pied
                mode = "walk";
            }
        }
        if (a.family && !isOffMap(place)) {
            events_.push_back({WorldEvent::Kind::Left, true, a.uid, a.name, place, best.activity, paid});
        }
        d["place"] = kRoute;
        d["world"]["activity"] = "";
        d["world"]["travel"] = {{"to", best.lot}, {"arrive", minute + std::max(best.trip.minutes, 1)}, {"activity", best.activity},
                                {"from", place}, {"mode", mode}, {"left", minute}};
    }

    void start(Agent& a, const std::string& activity, const std::string& lot, long long minute, bool continuing) {
        auto& state = (*a.data)["world"];
        state["activity"] = activity;
        int minutes = 120;
        if (const WorldActivity* act = t_.find(activity)) {
            const float u = unit(a.uid + activity, minute, 11u);
            minutes = act->minMinutes + static_cast<int>(std::lround(u * static_cast<float>(act->maxMinutes - act->minMinutes)));
            // Il paie en arrivant (pas en prolongeant) : courses, repas, entrée.
            if (!continuing && act->maxCost > 0) {
                const long long amount = act->minCost + static_cast<long long>(std::lround(unit(a.uid, minute, 13u) * static_cast<float>(act->maxCost - act->minCost)));
                if (!a.family && amount > 0) {
                    (*a.data)["money"] = std::max(0LL, a.data->value("money", 0LL) - amount);  // il paie de sa poche
                    noteSpending(save_, lot, act->kind, amount);   // vente réelle du lieu (Bourse)
                } else if (a.family && amount > 0) {
                    const std::string id = "monde-" + activity + "-" + a.uid + "-" + std::to_string(minute);
                    if (applyTransaction(save_, {id, act->kind, activity + " : " + lot, lot, -amount, a.uid}) == LedgerResult::Applied) {
                        events_.push_back({WorldEvent::Kind::Paid, true, a.uid, a.name, lot, activity, amount});
                    }
                }
            }
        } else if (activity == "work") {
            // Habitant : sa journée de travail lui rapporte un cinquième de son salaire mensuel (une fois par jour).
            if (!a.family && !continuing) {
                const long long day = minute / 1440;
                if (state.value("wage_day", -1LL) != day) {
                    state["wage_day"] = day;
                    if (const WorldJob* job = t_.job(a.data->value("profession", std::string()))) {
                        (*a.data)["money"] = a.data->value("money", 0LL) + job->monthly / 5;
                        notePayroll(save_, "job:" + a.uid + ":" + job->id, job->monthly / 5);   // payé par son employeur
                    }
                }
            }
            minutes = std::max(t_.tick, (t_.workClose - static_cast<int>((minute / 60) % 24)) * 60);
        } else if (activity == "home") {
            const int hour = static_cast<int>((minute / 60) % 24);
            minutes = night(a, hour) ? (hour >= 6 ? 30 - hour + 6 : 7 - hour) * 60 : 90;  // jusqu'au matin, ou un moment
            minutes = std::clamp(minutes, 30, 10 * 60);
        }
        state["until"] = minute + minutes;
        state.erase("travel");
    }

    // Revenus sans travail, une fois par jour : pension des anciens, argent de poche des adolescents (un mois = 7 jours).
    void payIncome(Agent& a, long long minute) {
        nlohmann::json& d = *a.data;
        const long long day = minute / 1440;
        auto& state = d["world"];
        if (!state.is_object()) state = nlohmann::json::object();
        if (state.value("income_day", -1LL) == day) return;
        state["income_day"] = day;
        long long daily = 0;
        if (a.age == "elder" && !d.value("job", false)) daily = t_.pension / 7;
        if (a.age == "teen") daily = t_.teenPocketMin / 7;
        if (daily > 0) {
            d["money"] = d.value("money", 0LL) + daily;
            cityFlow(save_, -daily);   // pension et allocation des ados : payées par la ville
        }
    }

    void arrive(Agent& a, const std::string& to, const std::string& activity, long long minute) {
        (*a.data)["place"] = to;
        start(a, activity, to, minute, false);
        events_.push_back({WorldEvent::Kind::Arrived, a.family, a.uid, a.name, to, activity, 0});
    }
};

}  // namespace

std::vector<WorldEvent> tickWorld(nlohmann::json& save, const WorldLifeTuning& tuning, const WorldContext& ctx) {
    return World(save, tuning, ctx).run();
}

int balanceAges(nlohmann::json& save, const WorldLifeTuning& tuning,
                const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make) {
    auto& world = save["world"];
    if (!world.is_object() || world.value("ages_version", 0) >= 1) return 0;
    auto& people = world["people"];
    if (!people.is_array() || people.empty()) return 0;
    world["ages_version"] = 1;
    const auto share = [&](const char* a) { return tuning.ageShares.contains(a) ? tuning.ageShares.at(a) : 0.0f; };
    const auto countOf = [&](const char* age) {
        return static_cast<int>(std::ranges::count_if(people, [&](const auto& p) { return p.value("age", std::string()) == age; }));
    };
    int added = 0;
    const auto addPerson = [&](const std::string& uid, const std::string& sex, const std::string& age) -> nlohmann::json& {
        nlohmann::json person = make ? make(hashOf(uid, 0, 3u), sex, age) : nlohmann::json::object();
        if (!person.is_object()) person = nlohmann::json::object();
        person["uid"] = uid;
        person["sex"] = sex;
        person["age"] = age;
        person["place"] = kHome;
        person["job"] = false;
        person["likes"] = nlohmann::json::object();
        endowResident(person, tuning);
        people.push_back(std::move(person));
        ++added;
        return people.back();
    };
    // Seniors qui manquent (part de <Ages>, en comptant les enfants qui vont arriver).
    {
        const float total = static_cast<float>(people.size()) / std::max(0.05f, 1.0f - share("child"));
        const int missing = static_cast<int>(std::lround(share("elder") * total)) - countOf("elder");
        for (int k = 0; k < missing; ++k) {
            const std::string uid = "hab-s" + std::to_string(k + 1);
            addPerson(uid, unit(uid, 0, 9u) < 0.55f ? "F" : "M", "elder");
        }
    }
    // Enfants : chacun rattaché à un parent adulte (et à son conjoint s'il en a un dans la ville), au plus maxChildren.
    std::vector<std::string> parents;
    for (const auto& p : people) {
        const std::string age = p.value("age", std::string());
        if (age == "young_adult" || age == "adult") parents.push_back(p.value("uid", std::string()));
    }
    if (parents.empty()) return added;
    const int wanted = static_cast<int>(std::lround(share("child") / std::max(0.05f, 1.0f - share("child")) *
                                                     static_cast<float>(people.size()))) - countOf("child");
    for (int k = 0, tries = 0; k < wanted && tries < wanted * 20; ++tries) {
        const std::string& parentUid = parents[hashOf("parent", tries, 41u) % parents.size()];
        auto parent = std::ranges::find_if(people, [&](const auto& p) { return p.value("uid", std::string()) == parentUid; });
        if (parent == people.end() || static_cast<int>(parent->value("children", nlohmann::json::array()).size()) >= tuning.maxChildren) continue;
        const std::string uid = "hab-e" + std::to_string(k + 1);
        nlohmann::json family = nlohmann::json::array({parentUid});
        const std::string partner = parent->value("couple", nlohmann::json::object()).value("partner", std::string());
        if (!partner.empty()) family.push_back(partner);
        const std::string lastName = parent->value("last_name", std::string());
        nlohmann::json& child = addPerson(uid, unit(uid, 0, 9u) < 0.5f ? "F" : "M", "child");
        child["parents"] = family;
        if (!lastName.empty()) child["last_name"] = lastName;
        for (const auto& parentOf : family) {   // les parents (le pointeur parent a pu être invalidé par push_back)
            for (auto& p : people) {
                if (p.value("uid", std::string()) != parentOf.get<std::string>()) continue;
                if (!p.contains("children") || !p["children"].is_array()) p["children"] = nlohmann::json::array();
                p["children"].push_back(uid);
            }
        }
        ++k;
    }
    return added;
}

int ensurePopulation(nlohmann::json& save, const WorldLifeTuning& tuning,
                     const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make) {
    auto& world = save["world"];
    if (!world.is_object()) world = nlohmann::json::object();
    auto& people = world["people"];
    if (!people.is_array()) people = nlohmann::json::array();
    // Goûts possibles : ceux des activités de la ville.
    std::vector<std::string> tastes;
    for (const WorldActivity& a : tuning.activities) {
        if (!a.taste.empty() && std::ranges::find(tastes, a.taste) == tastes.end()) tastes.push_back(a.taste);
    }
    int created = 0;
    for (int index = static_cast<int>(people.size()); index < tuning.population; ++index) {
        const std::string uid = "hab-" + std::to_string(index + 1);
        const uint32_t seed = hashOf(uid, 0, 3u);
        // Âges des habitants tirés seuls : ados, adultes, seniors selon <Ages> ; les enfants viennent ensuite, chacun avec
        // un parent (balanceAges).
        const float u = unit(uid, 0, 5u);
        const auto share = [&](const char* a) { return tuning.ageShares.contains(a) ? tuning.ageShares.at(a) : 0.0f; };
        const float sum = std::max(0.01f, share("teen") + share("young_adult") + share("adult") + share("elder"));
        const float teen = share("teen") / sum, young = teen + share("young_adult") / sum, adult = young + share("adult") / sum;
        const std::string age = u < teen ? "teen" : u < young ? "young_adult" : u < adult ? "adult" : "elder";
        const std::string sex = unit(uid, 0, 9u) < 0.5f ? "F" : "M";
        nlohmann::json person = make ? make(seed, sex, age) : nlohmann::json::object();
        if (!person.is_object()) person = nlohmann::json::object();
        person["uid"] = uid;
        person["sex"] = sex;
        person["age"] = age;
        person["place"] = "home";
        person["job"] = (age == "young_adult" || age == "adult") && unit(uid, 0, 17u) < 0.7f;
        nlohmann::json likes = nlohmann::json::object();
        for (int k = 0; k < 3 && !tastes.empty(); ++k) {
            likes[tastes[hashOf(uid, k, 19u) % tastes.size()]] = k < 2 ? 20.0f : -20.0f;  // deux goûts, une aversion
        }
        person["likes"] = likes;
        endowResident(person, tuning);
        people.push_back(std::move(person));
        ++created;
    }
    return created;
}

// Patrimoine d'un habitant (déterministe) : logement, voiture, parts d'entreprise, placements, crédit restant.
nlohmann::json residentAssets(const std::string& uid, const std::string& age, const std::string& job, long long monthly,
                              const WorldLifeTuning& tuning) {
    const auto& a = tuning.assets;
    const auto between = [&](std::pair<float, float> r, uint32_t salt) {
        const float u = unit(uid, 0, salt);
        return r.first + (r.second - r.first) * u * u;  // plus de petits que de grands
    };
    const auto round = [](double v) { const long long x = static_cast<long long>(std::llround(v)); return x - x % 50000; };
    const double income = static_cast<double>(std::max(monthly, tuning.pension / 2));
    nlohmann::json out = nlohmann::json::object();
    if (age == "teen") return out;
    const auto share = [](const std::map<std::string, float>& m, const std::string& k) { const auto it = m.find(k); return it != m.end() ? it->second : 0.0f; };
    if (unit(uid, 0, 41u) < share(a.owner, age)) {
        const long long home = std::max(a.homeMin, round(income * between(a.homeMonths, 43u)));
        out["home"] = home;
        if (unit(uid, 0, 47u) < a.mortgage && age != "elder") out["debt"] = round(static_cast<double>(home) * between(a.mortgageShare, 53u));
    }
    if (unit(uid, 0, 59u) < share(a.car, age)) out["car"] = std::max(a.carMin, round(income * between(a.carMonths, 61u)));
    if (const auto it = a.business.find(job); it != a.business.end()) out["business"] = round(income * between(it->second, 67u));
    if (unit(uid, 0, 71u) < a.stocks) out["stocks"] = round(income * between(a.stocksMonths, 73u));
    return out;
}

long long startingSavings(const std::string& uid, const std::string& age, long long monthly, const WorldLifeTuning& tuning) {
    long long money = 0;
    if (age == "teen") {
        money = tuning.teenPocketMin +
                static_cast<long long>(unit(uid, 0, 31u) * static_cast<float>(tuning.teenPocketMax - tuning.teenPocketMin));
    } else if (const auto it = tuning.savingsMonths.find(age); it != tuning.savingsMonths.end()) {
        // Épargne : quelques mois de salaire, plus pour les aînés ; une queue de grosses fortunes (u au cube).
        const float u = unit(uid, 0, 37u);
        const float months = it->second.first + (it->second.second - it->second.first) * u * u * u;
        money = static_cast<long long>(std::lround(static_cast<double>(monthly) * months));
    }
    return money - money % 500;
}

void endowResident(nlohmann::json& person, const WorldLifeTuning& tuning) {
    const std::string uid = person.value("uid", std::string());
    // Déjà doté (partie en cours) : seulement ce qui manque (le patrimoine, ajouté après l'épargne).
    if (person.contains("money") && person.contains("profession")) {
        if (!person.contains("assets")) {
            const std::string job = person.value("profession", std::string());
            const WorldJob* j = tuning.job(job);
            const long long monthly = j ? j->monthly : job == "retired" ? tuning.pension : job == "unemployed" ? tuning.pension / 2 : 0;
            person["assets"] = residentAssets(uid, person.value("age", std::string()), job, monthly, tuning);
        }
        return;
    }
    const std::string age = person.value("age", std::string());
    std::string profession;
    long long monthly = 0;
    // Métier tiré selon la part de chaque métier dans la ville (adultes qui travaillent).
    if (person.value("job", false) && !tuning.jobs.empty()) {
        float total = 0.0f;
        for (const WorldJob& j : tuning.jobs) total += j.weight;
        float pick = unit(uid, 0, 29u) * total;
        for (const WorldJob& j : tuning.jobs) {
            profession = j.id, monthly = j.monthly;
            if ((pick -= j.weight) <= 0.0f) break;
        }
    } else if (age == "elder") {
        monthly = tuning.pension;
        profession = "retired";
    } else if (age == "teen") {
        profession = "student";
    } else if (age == "child" || age == "baby") {
        profession = "child";   // à la charge de ses parents
    } else {
        profession = "unemployed";
        monthly = tuning.pension / 2;  // petits boulots, aide de la famille
    }
    person["profession"] = profession;
    person["money"] = startingSavings(uid, age, monthly, tuning);
    person["assets"] = residentAssets(uid, age, profession, monthly, tuning);
}

long long residentWorth(const nlohmann::json& person) {
    long long worth = person.value("money", 0LL);
    const auto assets = person.value("assets", nlohmann::json::object());
    for (const char* k : {"home", "car", "business", "stocks"}) worth += assets.value(k, 0LL);
    return worth - assets.value("debt", 0LL);
}

std::string wealthSource(const nlohmann::json& person) {
    const auto assets = person.value("assets", nlohmann::json::object());
    std::string best = "savings";
    long long top = person.value("money", 0LL);
    for (const char* k : {"home", "business", "stocks", "car"}) {
        if (const long long v = assets.value(k, 0LL) - (std::string(k) == "home" ? assets.value("debt", 0LL) : 0LL); v > top) top = v, best = k;
    }
    return best;
}

std::vector<const nlohmann::json*> peopleAt(const nlohmann::json& save, const std::string& lot) {
    std::vector<const nlohmann::json*> out;
    const auto world = save.find("world");
    if (world == save.end() || !world->contains("people")) return out;
    for (const auto& p : (*world)["people"]) {
        if (p.value("place", std::string()) == lot) out.push_back(&p);
    }
    std::ranges::sort(out, {}, [](const nlohmann::json* p) { return hashOf(p->value("uid", std::string()), 0, 23u); });
    return out;
}

std::string activityOf(const nlohmann::json& person) {
    return person.value("world", nlohmann::json::object()).value("activity", std::string());
}

float reputation(const nlohmann::json& save, const std::string& uid) {
    return save.value("reputation", nlohmann::json::object()).value(uid, 0.0f);
}

void addReputation(nlohmann::json& save, const std::string& uid, float delta) {
    if (uid.empty() || delta == 0.0f) return;
    auto& rep = save["reputation"];
    if (!rep.is_object()) rep = nlohmann::json::object();
    rep[uid] = std::clamp(rep.value(uid, 0.0f) + delta, -100.0f, 100.0f);
}

}  // namespace afl::game::sim
