// Vie de la ville vue du terrain où l'on joue (sim/WorldLife) : la ville avance avec l'horloge, la famille restée
// ailleurs fait ses sorties et revient, les habitants présents sur ce lieu y apparaissent, arrivent et repartent ;
// passants sur les trottoirs et voitures dans les rues autour du terrain.
#include <algorithm>
#include <cmath>
#include <format>
#include <set>
#include <random>
#include <optional>
#include <fstream>
#include <filesystem>

#include <glm/gtc/matrix_transform.hpp>

#include "Game.hpp"
#include "Screens.hpp"
#include "Settings.hpp"
#include "afl/core/Log.hpp"
#include "afl/scene/SkinnedModel.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "live/LiveMode.hpp"
#include "sim/Families.hpp"
#include "world/CityWalk.hpp"
#include "world/NeighborhoodView.hpp"

namespace afl::game {

namespace {
constexpr float kCarSpeed = 8.0f;  // m/s
constexpr float kCarLane = 1.6f;   // on roule à droite

std::pair<glm::vec2, glm::vec2> pointAlong(const world::RoadNetwork::Route& path, float travelled) {
    if (path.points.size() < 2) return {path.points.empty() ? glm::vec2(0.0f) : path.points.front(), glm::vec2(0.0f, 1.0f)};
    float remaining = travelled;
    for (size_t i = 0; i + 1 < path.points.size(); ++i) {
        const glm::vec2 a = path.points[i];
        const glm::vec2 b = path.points[i + 1];
        const float length = glm::distance(a, b);
        if (length < 1e-4f) continue;
        if (remaining <= length) return {a + (b - a) / length * remaining, (b - a) / length};
        remaining -= length;
    }
    return {path.points.back(), glm::normalize(path.points.back() - path.points[path.points.size() - 2])};
}

}  // namespace

void LotScreen::tickWorldLife() {
    if (!city_ || !live_ || !time_) return;
    if (!worldReady_) {
        // Les familles de la ville (data/tuning/families.xml) : installées une fois, avec leurs relations de départ ; elles
        // remplacent les habitants tirés au hasard des parties d'avant.
        {
            std::vector<std::string> taken;
            if (hasHomeLot()) taken.push_back(save_["home"].value("lot", std::string()));
            for (const auto& p : save_.value("properties", nlohmann::json::array())) taken.push_back(p.value("lot", std::string()));
            const sim::FamilyCounts families = sim::ensureFamilies(
                save_, game_.root() / "data" / "tuning" / "families.xml", worldLife_,
                [&](uint32_t seed, const std::string& sex, const std::string& age) { return live_->randomLook(sex, age, seed); }, taken);
            if (families.people > 0) {
                live_->social() = sim::SocialGraph::fromJson(save_.value("social", nlohmann::json::object()));
                AFL_INFO("Ville : {} habitants installés en {} familles, {} relations de départ", families.people,
                         families.households, families.bonds);
            }
        }
        // Sans fichier des familles seulement : habitants tirés au hasard (world_life.xml population), puis enfants et
        // seniors qui manquent.
        if (!save_["world"].contains("families_version")) {
            const int made = sim::ensurePopulation(save_, worldLife_, [&](uint32_t seed, const std::string& sex, const std::string& age) {
                return live_->randomLook(sex, age, seed);
            });
            if (made > 0) AFL_INFO("Ville : {} habitants créés", made);
            const int balanced = sim::balanceAges(save_, worldLife_, [&](uint32_t seed, const std::string& sex, const std::string& age) {
                return live_->randomLook(sex, age, seed);
            });
            if (balanced > 0) AFL_INFO("Ville : {} habitants ajoutés (enfants et seniors)", balanced);
        }
    }
    const auto& hood = city_->neighborhood();
    sim::WorldContext ctx;
    ctx.minute = time_->clock().totalMinutes();
    ctx.weekday = static_cast<int>((time_->clock().day() - 1) % 7) + 1;
    ctx.raining = weather_ && weather_->at(ctx.minute).rain > 0.3f;
    ctx.played = lotId_;
    ctx.home = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
    ctx.realScale = hood.realScale;
    for (const world::Lot& l : hood.lots) ctx.places.push_back({l.id, l.center});
    ctx.needs = &worldNeeds_;
    ctx.transport = &transport_;
    ctx.household = &householdTuning_;
    ctx.school = &schoolTuning_;
    for (size_t i = 0; i < live_->count(); ++i) ctx.tastes[live_->uid(i)] = live_->tastesOf(live_->uid(i));
    ctx.pathMeters = [this](const std::string& from, const std::string& to, bool walking) { return pathMeters(from, to, walking); };
    const auto events = sim::tickWorld(save_, worldLife_, ctx);
    for (const sim::WorldEvent& e : events) {
        if (!e.family) continue;
        const auto lot = std::ranges::find(hood.lots, e.lot, &world::Lot::id);
        const std::string place = lot != hood.lots.end() ? i18n::placeText(*lot, "name") : std::string();
        i18n::Params params = about(e.name);
        params.emplace_back("place", place);
        params.emplace_back("what", i18n::tr("world.activity." + e.activity));
        if (e.kind == sim::WorldEvent::Kind::Arrived && e.lot == lotId_) {
            // Il arrive ici : du trottoir à l'entrée, avec les besoins qu'il a maintenant.
            for (auto& member : save_["sims"]) {
                if (member.value("uid", std::string()) != e.uid) continue;
                member["place"] = lotId_;
                live_->arriveFromElsewhere(e.uid, curbLot_, member.value("needs", nlohmann::json::object()));
            }
            say(i18n::tr(e.activity == "home" ? "world.toast.back_home" : "world.toast.here", params));
        } else if (e.kind == sim::WorldEvent::Kind::Arrived) {
            say(i18n::tr(e.activity == "home" ? "world.toast.home" : "world.toast.went", params));
        }
    }
    // L'argent de la ville, une fois par jour : vie courante, salaires du personnel, entreprises, crédits, Bourse,
    // achats et reventes ; ce qui marque se raconte sur Palabre.
    for (const sim::CityEconomyEvent& e : sim::cityEconomy(save_, worldLife_, cityEconomy_, stockTuning_, time_->clock().day(), time_->daysPerMonth())) {
        cityEconomyEvent(e);
    }
    // Maisons habitées par des familles d'habitants (attribuées une fois ; jamais la maison du joueur ni ses biens).
    {
        std::vector<std::string> taken;
        if (hasHomeLot()) taken.push_back(save_["home"].value("lot", std::string()));
        for (const auto& p : save_.value("properties", nlohmann::json::array())) taken.push_back(p.value("lot", std::string()));
        sim::ensureHouseholds(save_, worldLife_.households, taken);
        // Déménagements : familles qui partent, couples qui s'installent, nouvelles familles en ville.
        std::vector<std::string> houses;
        for (const world::Lot& l : city_->neighborhood().lots) {
            if (l.kind == "home" && l.price > 0 && l.units.empty() && l.house) houses.push_back(l.id);
        }
        const auto look = [&](uint32_t seed, const std::string& sex, const std::string& age) { return live_->randomLook(sex, age, seed); };
        for (const sim::CoupleEvent& e : sim::moveLife(save_, coupleTuning_, houses, taken, worldLife_.population, time_->clock().day(), look)) {
            std::string place = e.detail;
            for (const world::Lot& l : city_->neighborhood().lots) {
                if (l.id == e.detail) place = i18n::placeText(l, "name");
            }
            const std::string family = sim::residentName(save_, e.b);
            const std::string last = family.substr(family.find(' ') + 1);
            const std::string id = e.kind + ":" + e.b + ":" + std::to_string(time_->clock().day());
            if (e.kind == "moved_out") reportNews("townie_moved_out", {{"id", id}, {"family", last}, {"place", place}});
            else if (e.kind == "moved_in") reportNews("townie_moved_in", {{"id", id}, {"family", last}, {"place", place}});
            else if (e.kind == "arrived") reportNews(e.detail.empty() ? "townie_arrived" : "townie_arrived_house", {{"id", id}, {"family", last}, {"place", place}});
            AFL_INFO("Déménagements : {} (famille {}, {})", e.kind, last, place);
        }
    }
    // Vie de couple des habitants (une fois par jour) : rencontres, mariages, naissances, séparations ; Agora en parle.
    const auto make = [&](uint32_t seed, const std::string& sex, const std::string& age) { return live_->randomLook(sex, age, seed); };
    for (const sim::CoupleEvent& e : sim::coupleLife(save_, coupleTuning_, aging_, game_.settings().lifespan, time_->clock().day(), make)) {
        const std::string a = sim::residentName(save_, e.a), b = sim::residentName(save_, e.b);
        if (e.kind == "married") reportNews("townie_wedding", {{"id", e.a + ":" + e.b}, {"name", a}, {"partner", b}});
        else if (e.kind == "birth") reportNews("townie_birth", {{"id", e.child}, {"name", a}, {"partner", b}, {"child", sim::residentName(save_, e.child)}});
        else if (e.kind == "divorce") reportNews("townie_divorce", {{"id", e.a + ":" + e.b + ":" + std::to_string(time_->clock().day())}, {"name", a}, {"partner", b}});
        else if (e.kind == "breakup") reportNews("townie_breakup", {{"id", e.a + ":" + e.b + ":" + std::to_string(time_->clock().day())}, {"name", a}, {"partner", b}});
        if (e.kind != "grew_up") AFL_INFO("Couples de la ville : {} ({}, {})", e.kind, a, b);
    }
    syncResidents(!worldReady_);
    worldReady_ = true;
    if (!events.empty()) fundsLabel_ = game_.economy().format(funds());
}

void LotScreen::cityEconomyEvent(const sim::CityEconomyEvent& e) {
    // Agora : tout se sait en ville (faillites, saisies, achats), l'article est toujours écrit.
    reportNews("economy_" + e.kind, {{"id", e.kind + ":" + e.uid + ":" + std::to_string(time_->clock().day())}, {"name", e.name},
                                     {"job", e.role.empty() ? i18n::tr("world.job." + e.job) : i18n::tr("townie.role." + e.role)},
                                     {"amount", game_.economy().format(e.amount)}});
    // Une partie seulement se raconte (tout le monde ne publie pas sa vie) ; la faillite et la saisie, toujours.
    const bool always = e.kind == "bankrupt" || e.kind == "foreclosed";
    if (!always && std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_) > 0.5f) return;
    // Auteur : son poste (personnel des lieux) ou « resident:<métier> » (habitant), affiché sous son nom.
    const sim::FeedPerson author{e.uid, e.name, e.role.empty() ? "resident:" + e.job : e.role, false};
    const nlohmann::json params = {{"amount", game_.economy().format(e.amount)}};
    if (!feed_.autoPost(feedTuning_, "wealth_" + e.kind, author, time_->clock().totalMinutes(), params, msgRng_).empty()) {
        save_["palabre"]["feed"] = feed_.toJson();
    }
    AFL_INFO("Économie de la ville : {} ({}) {}", e.name, e.kind, game_.economy().format(e.amount));
}

void LotScreen::syncResidents(bool atLoad) {
    if (!live_) return;
    // Pas d'inconnus chez soi : les habitants viennent dans les lieux publics, les commerces, les loisirs ; à la maison,
    // seulement ceux qu'on a invités (rendez-vous à ce terrain : Contacts, Crushy).
    const bool publicPlace = !lot_.residential();
    std::set<std::string> wanted;
    {
        auto present = sim::peopleAt(save_, lotId_);
        // Maison d'une famille d'habitants : ceux qui sont chez eux sont là (les bébés aussi, dans les bras de personne :
        // ils restent hors de la scène).
        for (const std::string& uid : sim::householdMembers(save_, lotId_)) {
            for (const auto& p : save_["world"]["people"]) {
                if (p.value("uid", std::string()) == uid && p.value("place", std::string()) == "home" && p.value("age", std::string()) != "baby") present.push_back(&p);
            }
        }
        const std::vector<std::string> household = sim::householdMembers(save_, lotId_);
        if (!publicPlace) {
            std::erase_if(present, [&](const nlohmann::json* p) {
                if (std::ranges::find(household, p->value("uid", std::string())) != household.end()) return false;   // chez lui
                return p->value("world", nlohmann::json::object()).value("appointment", nlohmann::json::object()).value("lot", std::string()) != lotId_;
            });
        }
        for (size_t i = 0; i < present.size() && static_cast<int>(i) < worldLife_.materialize; ++i) {
            wanted.insert(present[i]->value("uid", std::string()));
        }
        for (const nlohmann::json* p : present) {
            const std::string uid = p->value("uid", std::string());
            // Ce qu'il vient faire ici (world_life.xml use) : manger à une table, nager, courir sur le tapis...
            const sim::WorldActivity* act = worldLife_.find(sim::activityOf(*p));
            if (wanted.contains(uid) && std::ranges::find(passersby_, uid) != passersby_.end()) {
                live_->removeVisitor(uid);
                std::erase(passersby_, uid);
            }
            if (wanted.contains(uid) && live_->addResident(uid, *p, !atLoad, act ? act->use : std::vector<std::string>{})) AFL_INFO("Ville : {} arrive sur {} ({})", p->value("first_name", std::string()), lotId_, sim::activityOf(*p));
        }
    }
    int leaving = 0;
    for (const std::string& uid : live_->residents()) {
        if (!wanted.contains(uid)) {
            live_->residentLeave(uid);  // sa sortie est finie : il repart
            ++leaving;
        }
    }
    if (atLoad || leaving > 0 || static_cast<int>(live_->residents().size()) != static_cast<int>(wanted.size())) {
        AFL_INFO("Ville : {} habitant(s) sur {} ({} repartent)", wanted.size(), lotId_, leaving);
    }
}

void LotScreen::advanceAmbient(float seconds) {
    if (!live_ || !city_ || seconds <= 0.0f) return;
    // Monde réel : les habitants des lieux en plein air voisins ; ceux qui marchent, sur leur vrai chemin ; les voitures et
    // les Cab, sur leur vrai trajet.
    updatePresence(seconds);
    updateWalkers();
    updateCityVehicles();
}

namespace {
constexpr float kDriveSpeed = 20.0f;   // m par minute de jeu : Cab qui rejoint son client, qui rentre à sa station
constexpr float kCarMetersPerMinute = 12.0f;   // voitures des habitants (WorldContext::driveMetersPerMinute)
constexpr int kFleet = 6;              // Cab permanents dans la ville
constexpr int kFleetMax = 12;          // plus si tous sont pris
constexpr float kVehicleView = 1000.0f; // m : toute la ville (hors du champ de la caméra : pas dessinés, Stage3D)
constexpr float kCabPickup = 5.0f;     // minutes : le Cab rejoint son client (WorldLife compte 5 min d'attente)

nlohmann::json pointsJson(const std::vector<glm::vec2>& pts) {
    nlohmann::json out = nlohmann::json::array();
    for (const glm::vec2 p : pts) out.push_back({std::round(p.x * 100.0f) / 100.0f, std::round(p.y * 100.0f) / 100.0f});
    return out;
}
std::vector<glm::vec2> pointsFrom(const nlohmann::json& j) {
    std::vector<glm::vec2> out;
    if (!j.is_array()) return out;
    for (const auto& p : j) {
        if (p.is_array() && p.size() == 2) out.emplace_back(p[0].get<float>(), p[1].get<float>());
    }
    return out;
}
// Le long d'une polyligne, à la part u (0 à 1) de sa longueur : position et direction.
std::pair<glm::vec2, glm::vec2> along(const std::vector<glm::vec2>& pts, double u) {
    if (pts.empty()) return {glm::vec2(0.0f), glm::vec2(0.0f, 1.0f)};
    if (pts.size() == 1) return {pts[0], glm::vec2(0.0f, 1.0f)};
    float total = 0.0f;
    for (size_t k = 1; k < pts.size(); ++k) total += glm::distance(pts[k - 1], pts[k]);
    float rest = static_cast<float>(std::clamp(u, 0.0, 1.0)) * total;
    for (size_t k = 1; k < pts.size(); ++k) {
        const float seg = glm::distance(pts[k - 1], pts[k]);
        const glm::vec2 dir = seg > 1e-4f ? (pts[k] - pts[k - 1]) / seg : glm::vec2(0.0f, 1.0f);
        if (rest <= seg || k + 1 == pts.size()) return {pts[k - 1] + dir * std::min(rest, seg), dir};
        rest -= seg;
    }
    return {pts.back(), glm::vec2(0.0f, 1.0f)};
}
float lengthOf(const std::vector<glm::vec2>& pts) {
    float total = 0.0f;
    for (size_t k = 1; k < pts.size(); ++k) total += glm::distance(pts[k - 1], pts[k]);
    return total;
}
// Place de stationnement : position et cap (pose de LotScreen::freeParking).
nlohmann::json spotJson(const glm::mat4& m) {
    return {std::round(m[3].x * 100.0f) / 100.0f, std::round(m[3].z * 100.0f) / 100.0f, std::atan2(m[2][0], m[2][2])};
}
glm::mat4 spotPose(const nlohmann::json& s) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(s[0].get<float>(), 0.03f, s[1].get<float>()));
    return glm::rotate(m, s[2].get<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
}
glm::vec2 spotPoint(const nlohmann::json& s) { return {s[0].get<float>(), s[1].get<float>()}; }
glm::mat4 drivePose(glm::vec2 p, glm::vec2 dir) {
    const glm::vec2 q = p + glm::vec2(-dir.y, dir.x) * kCarLane;   // on roule à droite
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(q.x, 0.03f, q.y));
    return glm::rotate(m, std::atan2(-dir.x, -dir.y), glm::vec3(0.0f, 1.0f, 0.0f));
}
float headingOf(glm::vec2 dir) { return std::atan2(-dir.x, -dir.y); }
float blendAngle(float a, float b, float t) {
    float d = std::fmod(b - a, 6.2831853f);
    if (d > 3.14159265f) d -= 6.2831853f;
    if (d < -3.14159265f) d += 6.2831853f;
    return a + d * t;
}
// Pose d'une voiture sur son trajet (part u de la longueur). Trajet marqué « out » : le premier tronçon sort d'une place
// de la parcelle en marche arrière (de son cap « yaw0 » au cap de la rue, en rejoignant sa voie) ; « in » : le dernier
// entre dans la place en marche avant (cap « yaw1 », en quittant sa voie). Personne ne saute d'une place à la rue.
glm::mat4 tripPose(const nlohmann::json& trip, const std::vector<glm::vec2>& pts, double u) {
    if (pts.size() < 2) return drivePose(pts.empty() ? glm::vec2(0.0f) : pts[0], glm::vec2(0.0f, 1.0f));
    float total = 0.0f;
    for (size_t k = 1; k < pts.size(); ++k) total += glm::distance(pts[k - 1], pts[k]);
    float rest = static_cast<float>(std::clamp(u, 0.0, 1.0)) * total;
    size_t k = 1;
    for (; k + 1 < pts.size(); ++k) {
        const float seg = glm::distance(pts[k - 1], pts[k]);
        if (rest <= seg) break;
        rest -= seg;
    }
    const float seg = glm::distance(pts[k - 1], pts[k]);
    const glm::vec2 dir = seg > 1e-4f ? (pts[k] - pts[k - 1]) / seg : glm::vec2(0.0f, 1.0f);
    const float s = seg > 1e-4f ? std::clamp(rest / seg, 0.0f, 1.0f) : 1.0f;
    const glm::vec2 p = pts[k - 1] + dir * std::min(rest, seg);
    const float ease = s * s * (3.0f - 2.0f * s);
    const auto place = [](glm::vec2 q, float yaw) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(q.x, 0.03f, q.y));
        return glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    };
    const auto unit = [](glm::vec2 v) { return glm::length(v) > 1e-4f ? glm::normalize(v) : glm::vec2(0.0f, 1.0f); };
    if (k == 1 && pts.size() >= 3 && trip.value("out", false)) {
        const glm::vec2 next = unit(pts[2] - pts[1]);
        return place(p + glm::vec2(-next.y, next.x) * kCarLane * ease, blendAngle(trip.value("yaw0", headingOf(-dir)), headingOf(next), ease));
    }
    if (k + 1 == pts.size() && pts.size() >= 3 && trip.value("in", false)) {
        const glm::vec2 prev = unit(pts[k - 1] - pts[k - 2]);
        return place(p + glm::vec2(-prev.y, prev.x) * kCarLane * (1.0f - ease), blendAngle(headingOf(prev), trip.value("yaw1", headingOf(dir)), ease));
    }
    return drivePose(p, dir);
}
} // namespace

glm::vec2 LotScreen::cityExit(glm::vec2 near) const {
    // Le bord de la carte le plus proche (les routes continuent dans la forêt) : la voiture y quitte la ville, loin.
    const glm::vec2 half = city_ ? city_->neighborhood().size * 0.5f : glm::vec2(140.0f, 100.0f);
    const float dx = half.x - std::abs(near.x), dy = half.y - std::abs(near.y);
    glm::vec2 edge = near;
    if (dx < dy) edge.x = near.x < 0.0f ? -half.x : half.x;
    else edge.y = near.y < 0.0f ? -half.y : half.y;
    return lotRoads_ ? lotRoads_->nearestRoadPoint(edge) : edge;
}

void LotScreen::updateCityVehicles() {
    if (!lotRoads_ || !city_ || !time_ || !save_.contains("world") || !save_["world"].contains("people") ||
        !save_["world"]["people"].is_array()) {
        return;
    }
    const double now = time_->clock().exactMinutes();
    const auto& lots = city_->neighborhood().lots;
    const auto lotById = [&](const std::string& id) -> const world::Lot* {
        for (const world::Lot& l : lots) {
            if (l.id == id) return &l;
        }
        return nullptr;
    };
    const auto route = [&](glm::vec2 a, glm::vec2 b) {
        const auto r = lotRoads_->route(a, b);
        if (!r.found || r.points.size() < 2) return std::vector<glm::vec2>{a, b};
        return r.points;
    };
    // Hors de la carte : la route continue dans la forêt jusqu'à 80 m au-delà du bord, où la voiture s'éloigne.
    const auto outOfTown = [&](std::vector<glm::vec2> pts, bool atEnd) {
        if (pts.size() < 2) return pts;
        const glm::vec2 a = atEnd ? pts[pts.size() - 2] : pts[1], b = atEnd ? pts.back() : pts.front();
        const glm::vec2 dir = glm::length(b - a) > 1e-3f ? glm::normalize(b - a) : glm::vec2(0.0f, 1.0f);
        if (atEnd) pts.push_back(b + dir * 80.0f);
        else pts.insert(pts.begin(), b + dir * 80.0f);
        return pts;
    };
    auto& people = save_["world"]["people"];
    // Places déjà prises : voitures du foyer garées ici, voitures et Cab garés.
    std::vector<glm::vec2> taken;
    std::map<std::string, bool> garages;
    const auto cars = save_.value("cars", nlohmann::json::array());
    for (size_t i = 0; i < cars.size(); ++i) {
        const int slot = parkedSlot(static_cast<int>(i));
        if (slot < 0) continue;
        const glm::mat4 m = parkedCarPose(slot);
        taken.emplace_back(m[3].x, m[3].z);
        if (slot == 0 && lot_.garage) garages[lotId_] = true;
    }
    auto& cabs = save_["cabs"];
    if (!cabs.is_array()) cabs = nlohmann::json::array();
    // Une fois : les voitures garées sur la chaussée (anciennes parties) vont se garer dans les parcelles.
    if (save_["world"].value("parking_version", 0) < 1) {
        for (auto& p : people) {
            if (p.contains("car") && p["car"].is_object()) p["car"].erase("spot");
        }
        for (auto& c : cabs) {
            if (!c.contains("legs") || c["legs"].empty()) c.erase("spot");
        }
        save_["world"]["parking_version"] = 1;
    }
    for (const auto& p : people) {
        const auto c = p.value("car", nlohmann::json::object());
        if (c.contains("spot")) taken.push_back(spotPoint(c["spot"]));
        if (c.contains("trip") && c["trip"].contains("dest")) taken.push_back(spotPoint(c["trip"]["dest"]));   // place réservée
    }
    for (const auto& c : cabs) {
        if (c.contains("spot")) taken.push_back(spotPoint(c["spot"]));
        if (c.contains("end_spot")) taken.push_back(spotPoint(c["end_spot"]));
    }
    const auto park = [&](const world::Lot& lot) { return spotJson(freeParking(lot, taken, garages[lot.id])); };

    // 1. Voitures des habitants.
    for (auto& p : people) {
        if (!p.contains("car") || !p["car"].is_object() || p["car"].value("model", std::string()).empty()) continue;
        auto& car = p["car"];
        const std::string homeLot = p.value("home_lot", std::string());
        const auto lotOf = [&](const std::string& place) { return lotById(place == "home" ? homeLot : place); };
        if (car.contains("trip") && now >= car["trip"].value("arrive", 0.0)) {   // arrivée : elle est garée à sa place
            const world::Lot* to = lotById(car["trip"].value("to", std::string()));
            const nlohmann::json dest = car["trip"].value("dest", nlohmann::json());
            car.erase("trip");
            if (dest.is_array() && dest.size() == 3) car["spot"] = dest;
            else if (to) car["spot"] = park(*to);
            else car["away"] = true;   // partie hors de la ville (travail, école)
        }
        const auto travel = p.value("world", nlohmann::json::object()).value("travel", nlohmann::json::object());
        if (!car.contains("trip") && travel.value("mode", std::string()) == "car" &&
            travel.value("left", -1LL) != car.value("left", -2LL) && now < static_cast<double>(travel.value("arrive", 0LL))) {
            const world::Lot* from = lotOf(travel.value("from", std::string()));
            const world::Lot* to = lotOf(travel.value("to", std::string()));
            // Elle sort de sa place en marche arrière jusqu'à la rue, roule, puis entre dans une place réservée à l'arrivée.
            const bool fromSpot = car.contains("spot");
            const glm::mat4 startSpot = fromSpot ? spotPose(car["spot"]) : glm::mat4(1.0f);
            const glm::vec2 start = fromSpot ? spotMouth(startSpot) : from ? curbOf(*from) : cityExit(to ? to->center : lot_.center);
            std::optional<glm::mat4> destSpot;
            if (to) destSpot = freeParking(*to, taken, garages[to->id]);
            const glm::vec2 end = destSpot ? spotMouth(*destSpot) : cityExit(start);
            auto pts = route(start, end);
            if (!to) pts = outOfTown(pts, true);
            if (!fromSpot && !from) pts = outOfTown(pts, false);   // elle revient de hors de la ville
            if (fromSpot) pts.insert(pts.begin(), glm::vec2(startSpot[3].x, startSpot[3].z));
            if (destSpot) pts.emplace_back((*destSpot)[3].x, (*destSpot)[3].z);
            const long long leftAt = travel.value("left", 0LL);
            const double drive = static_cast<double>(lengthOf(pts)) / kCarMetersPerMinute;
            const double arriveAt = to && from ? static_cast<double>(travel.value("arrive", 0LL)) : static_cast<double>(leftAt) + drive;
            car["trip"] = {{"left", leftAt}, {"arrive", arriveAt}, {"to", to ? to->id : std::string()}, {"points", pointsJson(pts)}};
            if (fromSpot) {
                car["trip"]["out"] = true;
                car["trip"]["yaw0"] = car["spot"][2];
            }
            if (destSpot) {
                car["trip"]["in"] = true;
                car["trip"]["dest"] = spotJson(*destSpot);
                car["trip"]["yaw1"] = car["trip"]["dest"][2];
            }
            car["left"] = travel.value("left", 0LL);
            car.erase("spot");
            car.erase("away");
        }
        if (!car.contains("trip") && !car.contains("spot") && !car.value("away", false)) {   // première fois : à sa place
            std::string at = car.value("at", std::string());
            if (at.empty() || at == "home") at = homeLot;
            if (const world::Lot* l = lotById(at)) car["spot"] = park(*l);
            else car["away"] = true;
        }
    }

    if (static bool logged = false; !logged) {   // journal : où sont les voitures des habitants
        logged = true;
        int parked = 0, driving = 0, away = 0;
        std::string where;
        for (const auto& p : people) {
            const auto c = p.value("car", nlohmann::json::object());
            if (c.value("model", std::string()).empty()) continue;
            if (c.contains("trip")) ++driving;
            else if (c.contains("spot")) {
                ++parked;
                const glm::vec2 s = spotPoint(c["spot"]);
                where += std::format(" ({:.0f},{:.0f})", s.x, s.y);
            } else ++away;
        }
        AFL_INFO("Voitures des habitants : {} garées{}, {} en route, {} hors de la ville", parked, where, driving, away);
    }
    // 2. La flotte de Cab : 6 permanents, garés aux lieux publics, qui vont chercher leurs clients.
    std::vector<const world::Lot*> stands;
    for (const world::Lot& l : lots) {
        if (!l.residential() && l.kind != "land" && !lotSpots(l).empty()) stands.push_back(&l);
    }
    if (stands.empty()) return;
    const auto nearestStand = [&](glm::vec2 p) {
        const world::Lot* best = stands.front();
        for (const world::Lot* l : stands) {
            if (glm::distance(l->center, p) < glm::distance(best->center, p)) best = l;
        }
        return best;
    };
    while (cabs.size() < static_cast<size_t>(kFleet)) {
        const world::Lot* stand = stands[cabs.size() % stands.size()];
        cabs.push_back({{"id", "cab-" + std::to_string(cabs.size() + 1)}, {"spot", park(*stand)}});
    }
    // Vers le parking d'une station (lieu public) : par la route jusque devant la place, puis il y entre.
    const auto toStand = [&](nlohmann::json& cab, glm::vec2 from, double t0, bool fromOutside) {
        const world::Lot* stand = nearestStand(from);
        const glm::mat4 spot = freeParking(*stand, taken, garages[stand->id]);
        auto pts = route(fromOutside ? cityExit(from) : from, spotMouth(spot));
        if (fromOutside) pts = outOfTown(pts, false);
        pts.emplace_back(spot[3].x, spot[3].z);
        nlohmann::json leg = {{"t0", t0}, {"t1", t0 + lengthOf(pts) / kDriveSpeed}, {"points", pointsJson(pts)}, {"in", true}};
        cab["end_spot"] = spotJson(spot);
        leg["yaw1"] = cab["end_spot"][2];
        cab["end"] = stand->id;
        return leg;
    };
    for (auto& cab : cabs) {
        if (!cab.contains("spot") && (!cab.contains("legs") || cab["legs"].empty())) {   // sans place (ancienne partie) : à une station
            const world::Lot* stand = stands[std::hash<std::string>{}(cab.value("id", std::string())) % stands.size()];
            cab["spot"] = park(*stand);
            continue;
        }
        // Course finie : il est garé à la station (place réservée), ou il revient de hors de la ville jusqu'à une station.
        if (!cab.contains("legs") || cab["legs"].empty() || now < cab["legs"].back().value("t1", 0.0)) continue;
        const glm::vec2 last = pointsFrom(cab["legs"].back()["points"]).back();
        const nlohmann::json endSpot = cab.value("end_spot", nlohmann::json());
        const bool parked = cab["legs"].back().value("in", false) && endSpot.is_array();
        cab.erase("legs");
        cab.erase("rider");
        cab.erase("end_spot");
        if (parked) {
            cab["spot"] = endSpot;
        } else if (lotById(cab.value("end", std::string()))) {   // ancienne course : il rejoint une station
            cab["legs"] = nlohmann::json::array({toStand(cab, last, now, false)});
        } else {   // reparti hors de la ville avec son client : il revient se garer à la station la plus proche
            cab["legs"] = nlohmann::json::array({toStand(cab, last, now, true)});
        }
    }
    for (auto& p : people) {   // habitants en Cab : un Cab libre (le plus proche) vient les chercher
        const auto travel = p.value("world", nlohmann::json::object()).value("travel", nlohmann::json::object());
        if (travel.value("mode", std::string()) != "cab" || now >= static_cast<double>(travel.value("arrive", 0LL))) continue;
        const std::string uid = p.value("uid", std::string());
        const long long left = travel.value("left", 0LL);
        if (std::ranges::any_of(cabs, [&](const nlohmann::json& c) { return c.value("rider", std::string()) == uid && c.value("left", -1LL) == left; })) continue;
        const std::string homeLot = p.value("home_lot", std::string());
        const auto lotOf = [&](const std::string& place) { return lotById(place == "home" ? homeLot : place); };
        const world::Lot* from = lotOf(travel.value("from", std::string()));
        const world::Lot* to = lotOf(travel.value("to", std::string()));
        const glm::vec2 pickup = from ? curbOf(*from) : cityExit(to ? to->center : lot_.center);
        const glm::vec2 drop = to ? curbOf(*to) : cityExit(pickup);
        nlohmann::json* chosen = nullptr;
        for (auto& c : cabs) {
            if (!c.contains("spot") || (c.contains("legs") && !c["legs"].empty())) continue;
            if (!chosen || glm::distance(spotPoint(c["spot"]), pickup) < glm::distance(spotPoint((*chosen)["spot"]), pickup)) chosen = &c;
        }
        glm::vec2 start;
        std::optional<nlohmann::json> fromSpot;
        if (chosen) {
            fromSpot = (*chosen)["spot"];
            start = spotMouth(spotPose(*fromSpot));
        } else if (cabs.size() < static_cast<size_t>(kFleetMax)) {   // tous pris : un Cab de plus arrive dans la ville
            cabs.push_back({{"id", "cab-" + std::to_string(cabs.size() + 1)}});
            chosen = &cabs.back();
            start = cityExit(pickup);
        } else {
            continue;   // flotte au complet et occupée : il attend un Cab libre
        }
        const double arrive = static_cast<double>(travel.value("arrive", 0LL));
        const double pickTime = std::min(std::max(now, static_cast<double>(left)) + kCabPickup, arrive - 0.5);
        auto toClient = route(start, pickup);
        if (!fromSpot && !from) toClient = outOfTown(toClient, false);
        if (fromSpot) toClient.insert(toClient.begin(), spotPoint(*fromSpot));   // il sort de sa place en marche arrière
        auto ride = route(pickup, drop);
        if (!to) ride = outOfTown(ride, true);
        nlohmann::json legs = nlohmann::json::array();
        if (pickTime > now) {
            nlohmann::json leg = {{"t0", now}, {"t1", pickTime}, {"points", pointsJson(toClient)}};
            if (fromSpot) leg["out"] = true, leg["yaw0"] = (*fromSpot)[2];
            legs.push_back(std::move(leg));
        }
        legs.push_back({{"t0", std::max(now, pickTime)}, {"t1", arrive}, {"points", pointsJson(ride)}});
        // Client déposé : il retourne se garer à la station la plus proche (jamais devant une maison).
        chosen->erase("spot");
        if (to) legs.push_back(toStand(*chosen, drop, arrive, false));
        else chosen->erase("end");
        (*chosen)["legs"] = std::move(legs);
        (*chosen)["rider"] = uid;
        (*chosen)["left"] = left;
    }
}

void LotScreen::updatePresence(float seconds) {
    if (!cityWalk_ || !live_ || !city_ || !save_.contains("world") || !save_["world"].contains("people") ||
        !save_["world"]["people"].is_array()) {
        return;
    }
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    const auto& lots = city_->neighborhood().lots;
    static std::mt19937 rng(0x9A3C);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    // Obstacles du lieu (bâtiments, bancs, bassins : <lieu>.obstacles.json et éléments fixes), une fois.
    const auto obstaclesOf = [&](const world::Lot& lot) -> const std::vector<glm::vec4>& {
        auto [it, fresh] = lotObstacles_.try_emplace(lot.id);
        if (!fresh) return it->second;
        for (const char* ext : {".obstacles.json", ".fixtures.json"}) {
            auto file = lot.model;
            file.replace_extension(ext);
            std::error_code ec;
            if (lot.model.empty() || !std::filesystem::exists(file, ec)) continue;
            try {
                std::ifstream in(file);
                const auto j = nlohmann::json::parse(in);
                for (const auto& r : j.value("rects", nlohmann::json::array())) {
                    if (r.is_array() && r.size() == 4) {
                        it->second.push_back({lot.center.x + r[0].get<float>(), lot.center.y + r[1].get<float>(),
                                              lot.center.x + r[2].get<float>(), lot.center.y + r[3].get<float>()});
                    }
                }
                for (const auto& f : j.value("fixtures", nlohmann::json::array())) {
                    it->second.push_back({lot.center.x + f.value("x0", 0.0f), lot.center.y + f.value("z0", 0.0f),
                                          lot.center.x + f.value("x1", 0.0f), lot.center.y + f.value("z1", 0.0f)});
                }
            } catch (const std::exception& e) {
                AFL_WARN("Obstacles du lieu {} illisibles : {}", lot.id, e.what());
            }
        }
        return it->second;
    };
    const auto blocked = [](const std::vector<glm::vec4>& rects, glm::vec2 p, float margin) {
        return std::ranges::any_of(rects, [&](const glm::vec4& r) {
            return p.x > std::min(r.x, r.z) - margin && p.x < std::max(r.x, r.z) + margin && p.y > std::min(r.y, r.w) - margin &&
                   p.y < std::max(r.y, r.w) + margin;
        });
    };
    // Une place libre du lieu, joignable en ligne droite depuis `from` sans traverser d'obstacle (sans `from` : déjà sur
    // place, n'importe quelle place libre ; le centre d'un lieu est souvent une fontaine ou un bassin).
    const auto freeSpot = [&](const world::Lot& lot, std::optional<glm::vec2> from) -> std::optional<glm::vec2> {
        const auto& rects = obstaclesOf(lot);
        for (int attempt = 0; attempt < 24; ++attempt) {
            const glm::vec2 p = lot.center + (glm::vec2(unit(rng), unit(rng)) - 0.5f) * (lot.size - glm::vec2(4.0f));
            if (blocked(rects, p, 0.6f)) continue;
            if (!from) return p;
            bool clear = true;
            for (int k = 1; k < 12 && clear; ++k) clear = !blocked(rects, *from + (p - *from) * (static_cast<float>(k) / 12.0f), 0.4f);
            if (clear) return p;
        }
        return std::nullopt;
    };
    std::vector<std::string> wanted;
    for (auto& p : save_["world"]["people"]) {
        const std::string uid = p.value("uid", std::string()), place = p.value("place", std::string());
        if (place.empty() || place == lotId_ || std::ranges::find(worldLife_.outdoorLots, place) == worldLife_.outdoorLots.end()) continue;
        if (p.value("world", nlohmann::json::object()).contains("travel")) continue;   // en route : updateWalkers
        const auto lot = std::ranges::find(lots, place, &world::Lot::id);
        if (lot == lots.end()) continue;
        wanted.push_back(uid);
        auto& state = p["world"];
        const bool shown = std::ranges::find(present_, uid) != present_.end();
        const bool walkingIn = std::ranges::find(passersby_, uid) != passersby_.end();   // il arrive à pied
        if (!shown) {
            if (walkingIn) {   // arrivé à la porte : il entre dans le lieu jusqu'à une place libre
                std::erase(passersby_, uid);
                present_.push_back(uid);
                const glm::vec2 at = live_->visitorPos(uid) + origin;
                if (const auto spot = freeSpot(*lot, at)) {
                    state["spot"] = {spot->x, spot->y};
                    live_->walkVisitorPath(uid, {at - origin, *spot - origin});
                }
                continue;
            }
            // Déjà là (partie chargée, ou il est arrivé en voiture ou en Cab) : à sa place gardée.
            glm::vec2 spot;
            if (state.contains("spot") && state["spot"].is_array() && state["spot"].size() == 2) {
                spot = {state["spot"][0].get<float>(), state["spot"][1].get<float>()};
            } else if (const auto s = freeSpot(*lot, std::nullopt)) {
                spot = *s;
                state["spot"] = {spot.x, spot.y};
            } else {
                continue;
            }
            if (!live_->addPasserby(uid, p, spot - origin)) continue;
            present_.push_back(uid);
            continue;
        }
        // Il se promène : de temps en temps, vers une autre place libre du lieu.
        float& timer = presenceTimer_[uid];
        timer -= seconds;
        if (timer > 0.0f || live_->visitorWalking(uid) || live_->visitorBusy(uid)) continue;
        timer = 20.0f + unit(rng) * 40.0f;
        const glm::vec2 at = live_->visitorPos(uid) + origin;
        if (const auto spot = freeSpot(*lot, at)) {
            state["spot"] = {spot->x, spot->y};
            live_->walkVisitorPath(uid, {at - origin, *spot - origin});
        }
    }
    static float diagTimer = 0.0f;
    if ((diagTimer -= seconds) <= 0.0f) {
        diagTimer = 60.0f;
        AFL_INFO("Présence : {} attendus dans les lieux en plein air, {} montrés ({})", wanted.size(), present_.size(),
                 [&] { std::string s; for (const auto& u : wanted) s += u + (std::ranges::find(present_, u) != present_.end() ? "+ " : "- "); return s; }());
    }
    // Plus là (ni en route : updateWalkers le reprend s'il marche) : il est parti en voiture ou en Cab.
    std::erase_if(present_, [&](const std::string& uid) {
        if (std::ranges::find(wanted, uid) != wanted.end()) return false;
        bool walking = false;
        for (const auto& p : save_["world"]["people"]) {
            if (p.value("uid", std::string()) == uid) {
                walking = p.value("world", nlohmann::json::object()).value("travel", nlohmann::json::object()).value("mode", std::string()) == "walk";
            }
        }
        if (walking) return false;   // updateWalkers le fait repartir à pied d'où il est
        live_->removeVisitor(uid);
        return true;
    });
}

float LotScreen::pathMeters(const std::string& fromLot, const std::string& toLot, bool walking) {
    if (!city_ || !lotRoads_ || (walking && !cityWalk_)) return -1.0f;
    const std::string key = fromLot + ">" + toLot + (walking ? ":pied" : ":route");
    if (const auto it = pathCache_.find(key); it != pathCache_.end()) return it->second;
    const auto& lots = city_->neighborhood().lots;
    const auto index = [&](const std::string& id) {
        for (size_t k = 0; k < lots.size(); ++k) {
            if (lots[k].id == id) return static_cast<int>(k);
        }
        return -1;
    };
    const int a = index(fromLot), b = index(toLot);
    float meters = -1.0f;
    if (a >= 0 && b >= 0) {
        if (walking) {
            const auto from = cityWalk_->doorstep(a), to = cityWalk_->doorstep(b);
            if (from && to) {
                const auto path = cityWalk_->path(*from, *to);
                if (path.size() >= 2) meters = lengthOf(path);
            }
        } else {
            const auto r = lotRoads_->route(curbOf(lots[static_cast<size_t>(a)]), curbOf(lots[static_cast<size_t>(b)]));
            if (r.found) meters = r.length;
        }
    }
    pathCache_[key] = meters;
    return meters;
}

void LotScreen::updateWalkers() {
    if (!cityWalk_ || !live_ || !time_ || !save_.contains("world") || !save_["world"].contains("people") ||
        !save_["world"]["people"].is_array()) {
        return;
    }
    // Toute la ville : personne ne s'efface au loin. Les habitants ne marchent que sur les petits trajets (au-delà : voiture,
    // Cab), ils sont donc peu à la fois ; hors du champ de la caméra, ils ne sont pas dessinés (Stage3D).
    constexpr float kWalkerView = 1000.0f;
    constexpr size_t kWalkerMax = 40;        // filet de sécurité : les plus proches
    const double now = time_->clock().exactMinutes();
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    const auto& lots = city_->neighborhood().lots;
    const auto lotIndex = [&](const std::string& id) {
        for (size_t k = 0; k < lots.size(); ++k) {
            if (lots[k].id == id) return static_cast<int>(k);
        }
        return -1;
    };
    // Qui marche, et où il en est.
    struct Walker {
        std::string uid;
        const nlohmann::json* person = nullptr;
        std::vector<glm::vec2> path;
        glm::vec2 at{0.0f};
        size_t next = 1;   // prochain point du chemin
        float distance = 0.0f;
    };
    std::vector<Walker> walkers;
    for (auto& p : save_["world"]["people"]) {
        if (!p.contains("world") || !p["world"].contains("travel")) continue;
        auto& travel = p["world"]["travel"];
        const std::string mode = travel.value("mode", std::string("walk"));
        if (mode != "walk") continue;
        const double left = static_cast<double>(travel.value("left", 0LL)), arrive = static_cast<double>(travel.value("arrive", 0LL));
        if (now < left || now >= arrive) continue;
        if (!travel.contains("path")) {   // une fois : son vrai chemin de porte à porte (ou jusqu'au bord de la ville)
            const std::string home = p.value("home_lot", std::string());
            const auto doorOf = [&](const std::string& place, glm::vec2 other) -> std::optional<glm::vec2> {
                const int k = lotIndex(place == "home" ? home : place);
                if (k >= 0) return cityWalk_->doorstep(k);
                return cityWalk_->nearestWalkable(cityExit(other));   // hors de la carte : il part par le bord de la ville
            };
            const auto from = doorOf(travel.value("from", std::string()), lot_.center);
            const auto to = from ? doorOf(travel.value("to", std::string()), *from) : std::nullopt;
            std::vector<glm::vec2> path;
            if (from && to) path = cityWalk_->path(*from, *to);
            travel["path"] = pointsJson(path);
        }
        Walker w;
        w.uid = p.value("uid", std::string());
        w.person = &p;
        w.path = pointsFrom(travel["path"]);
        if (w.path.size() < 2) continue;
        // Où il en est : à la part du trajet écoulée (il marche du départ à l'arrivée, sans s'arrêter).
        const float total = lengthOf(w.path);
        float rest = static_cast<float>((now - left) / std::max(1e-3, arrive - left)) * total;
        w.at = w.path.back();
        w.next = w.path.size();
        for (size_t k = 1; k < w.path.size(); ++k) {
            const float seg = glm::distance(w.path[k - 1], w.path[k]);
            if (rest <= seg) {
                w.at = w.path[k - 1] + (seg > 1e-4f ? (w.path[k] - w.path[k - 1]) / seg * rest : glm::vec2(0.0f));
                w.next = k;
                break;
            }
            rest -= seg;
        }
        w.distance = glm::distance(w.at, lot_.center);
        if (w.distance < kWalkerView) walkers.push_back(std::move(w));
    }
    std::ranges::sort(walkers, {}, &Walker::distance);
    if (walkers.size() > kWalkerMax) walkers.resize(kWalkerMax);
    // Ceux qui ne marchent plus près d'ici (arrivés : entrés dans un bâtiment ; ou partis plus loin) quittent le trottoir.
    std::erase_if(passersby_, [&](const std::string& uid) {
        if (std::ranges::any_of(walkers, [&](const Walker& w) { return w.uid == uid; })) return false;
        if (std::ranges::find(present_, uid) != present_.end()) return false;   // arrivé dans un lieu en plein air
        // Parti d'un lieu en plein air (un peu en retard sur l'heure : il a d'abord traversé le lieu) : il finit son chemin.
        if (std::ranges::find(leaving_, uid) != leaving_.end() && live_->visitorWalking(uid)) return false;
        std::erase(leaving_, uid);
        live_->removeVisitor(uid);
        return true;
    });
    for (const Walker& w : walkers) {
        // Il était dans un lieu en plein air voisin : il en repart à pied, d'où il est (personne ne saute à la porte).
        std::vector<glm::vec2> lead;
        if (const auto it = std::ranges::find(present_, w.uid); it != present_.end()) {
            present_.erase(it);
            passersby_.push_back(w.uid);
            lead.push_back(live_->visitorPos(w.uid));
            leaving_.push_back(w.uid);
        }
        if (live_->isHere(w.uid) && std::ranges::find(passersby_, w.uid) == passersby_.end()) continue;   // déjà sur le terrain
        const bool shown = std::ranges::find(passersby_, w.uid) != passersby_.end();
        if (!lead.empty()) {
            std::vector<glm::vec2> rest = lead;
            for (size_t k = w.next; k < w.path.size(); ++k) rest.push_back(w.path[k] - origin);
            if (rest.size() >= 2) live_->walkVisitorPath(w.uid, rest);
            continue;
        }
        if (!shown) {
            if (!live_->addPasserby(w.uid, *w.person, w.at - origin)) continue;
            passersby_.push_back(w.uid);
        } else if (live_->visitorWalking(w.uid) && (glm::distance(live_->visitorPos(w.uid) + origin, w.at) < 3.0f ||
                                                     std::ranges::find(leaving_, w.uid) != leaving_.end())) {
            continue;   // il suit son chemin, à l'heure
        }
        // Il marche le reste de son vrai chemin (repris là où il en est, s'il a pris de l'avance ou du retard).
        std::vector<glm::vec2> rest{w.at - origin};
        for (size_t k = w.next; k < w.path.size(); ++k) rest.push_back(w.path[k] - origin);
        if (rest.size() >= 2) live_->walkVisitorPath(w.uid, rest);
    }
}

std::vector<Stage3D::Prop> LotScreen::cityVehicleProps() {
    std::vector<Stage3D::Prop> out;
    if (!time_ || !save_.contains("world") || !save_["world"].contains("people")) return out;
    const double now = time_->clock().exactMinutes();
    const auto seen = [&](const glm::mat4& m) { return glm::distance(glm::vec2(m[3].x, m[3].z), lot_.center) < kVehicleView; };
    const auto onTrip = [&](const nlohmann::json& trip, double t0, double t1) {
        const auto pts = pointsFrom(trip.value("points", nlohmann::json::array()));
        const double u = t1 > t0 ? (now - t0) / (t1 - t0) : 1.0;
        return tripPose(trip, pts, u);
    };
    for (const auto& p : save_["world"]["people"]) {
        const auto car = p.value("car", nlohmann::json::object());
        if (car.value("model", std::string()).empty()) continue;
        glm::mat4 m;
        if (car.contains("trip")) {
            m = onTrip(car["trip"], car["trip"].value("left", 0.0), car["trip"].value("arrive", 0.0));
        } else if (car.contains("spot")) {
            m = spotPose(car["spot"]);
        } else {
            continue;   // hors de la ville
        }
        if (!seen(m)) continue;
        if (SkinnedModel* model = vehicleFile("voiture_" + car.value("model", std::string()))) out.push_back({nullptr, m, glm::vec4(1.0f), model});
    }
    for (const auto& cab : save_.value("cabs", nlohmann::json::array())) {
        glm::mat4 m;
        if (cab.contains("legs") && !cab["legs"].empty()) {
            const nlohmann::json* leg = &cab["legs"].back();
            for (const auto& l : cab["legs"]) {
                if (now < l.value("t1", 0.0)) {
                    leg = &l;
                    break;
                }
            }
            m = onTrip(*leg, leg->value("t0", 0.0), leg->value("t1", 0.0));
        } else if (cab.contains("spot")) {
            m = spotPose(cab["spot"]);
        } else {
            continue;
        }
        if (!seen(m)) continue;
        if (SkinnedModel* model = vehicleFile("cab_suv")) out.push_back({nullptr, m, glm::vec4(1.0f), model});
    }
    return out;
}

const std::vector<glm::vec3>& LotScreen::seatsOf(const SkinnedModel* model) {
    if (const auto it = seatCache_.find(model); it != seatCache_.end()) return it->second;
    // Repères « seat_<n> » (suffixe de Blender ignoré), dans l'ordre : conducteur, passager avant, banquettes.
    std::vector<std::pair<int, glm::vec3>> found;
    if (model) {
        for (const auto& [name, m] : model->nodeMatrices("seat_")) {
            const std::string digits = name.substr(5, name.find('.') == std::string::npos ? std::string::npos : name.find('.') - 5);
            if (!digits.empty() && std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; })) {
                found.emplace_back(std::stoi(digits), glm::vec3(m[3]));
            }
        }
    }
    std::ranges::sort(found, {}, &std::pair<int, glm::vec3>::first);
    std::vector<glm::vec3> seats;
    for (const auto& [n, p] : found) seats.push_back(p);
    return seatCache_[model] = std::move(seats);
}

void LotScreen::seatVehicleOccupants() {
    if (!live_) return;
    std::set<std::string> drivers;
    std::set<std::string> riders;
    const auto pose = [](const world::RoadNetwork::Route& path, float travelled) {
        const auto [position, direction] = pointAlong(path, travelled);
        const glm::vec2 p = position + glm::vec2(-direction.y, direction.x) * kCarLane;
        const glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        return glm::rotate(m, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
    };
    const auto seat = [&](const std::string& uid, const SkinnedModel* model, const glm::mat4& car, size_t index) {
        const auto& seats = seatsOf(model);
        if (index >= seats.size()) return false;
        live_->seatInCar(uid, glm::translate(car, seats[index]));
        return true;
    };
    // Chaque voiture a son chauffeur : une personne de la ville, la même tant que la voiture est là.
    const auto driver = [&](const std::string& key, const SkinnedModel* model, const glm::mat4& car) {
        if (seatsOf(model).empty()) return;
        const std::string uid = "chauffeur-" + key;
        if (!drivers_.contains(uid)) {
            const uint32_t seed = static_cast<uint32_t>(std::hash<std::string>{}(uid + lotId_));
            if (!live_->addDriver(uid, live_->randomLook(seed % 3 ? "M" : "F", seed % 2 ? "adult" : "young_adult", seed))) return;
            drivers_.insert(uid);
        }
        if (seat(uid, model, car, 0)) drivers.insert(uid);
    };
    if (taxiRide_ && taxiRide_->vehicle && taxiRide_->path.points.size() >= 2) {
        const TaxiRide& r = *taxiRide_;
        const glm::mat4 car = pose(r.path, r.stage == TaxiRide::Stage::Boarding ? r.path.length : r.travelled);
        // Les Cab sont autonomes : personne au volant. Montés (à mi-geste de la portière), les passagers s'assoient
        // dans l'ordre des places, devant d'abord ; la voiture du foyer : le premier au volant, les autres à côté puis derrière.
        const bool aboard = r.stage == TaxiRide::Stage::Leaving || (r.stage == TaxiRide::Stage::Boarding && r.timer >= 0.6f);
        if (aboard) {
            for (size_t k = 0; k < r.riders.size(); ++k) {
                if (seat(r.riders[k], r.vehicle, car, k)) riders.insert(r.riders[k]);
            }
        }
    }
    for (const Commute& c : commutes_) {
        const SkinnedModel* model = c.vehicle ? c.vehicle : c.school ? busModel_.get() : taxiModel_.get();
        if (!model || !c.taxi || c.path.points.size() < 2 || (c.stage == Commute::Stage::Waiting && c.homeward)) continue;
        const bool stopped = c.stage == Commute::Stage::Waiting || c.stage == Commute::Stage::Boarding;
        const glm::mat4 car = pose(c.path, stopped ? c.path.length : c.travelled);
        // Car scolaire : son chauffeur ; Cab (autonome) : personne au volant ; sa propre voiture : il conduit lui-même.
        if (c.school && c.ownCar < 0) driver("trajet-" + c.uid, model, car);
        // Le passager (ou le conducteur) : en partant (après être monté) ou en rentrant (avant de descendre).
        if ((!c.homeward && c.stage == Commute::Stage::Leaving) || (c.homeward && c.stage == Commute::Stage::Approach)) {
            if (seat(c.uid, model, car, c.school && c.ownCar < 0 ? 2 : 0)) riders.insert(c.uid);
        }
    }
    // Circulation (voitures et Cab des habitants) : personne n'est dessiné dedans, les vitres sont fumées (décision du
    // joueur, 2 décembre 2026) : pas d'habitant fabriqué à chaque voiture qui passe (gels de 0,3 à 1,6 s).
    // Voitures parties : leurs chauffeurs aussi ; passagers descendus ou arrivés : plus assis.
    for (auto it = drivers_.begin(); it != drivers_.end();) {
        if (drivers.contains(*it)) {
            ++it;
            continue;
        }
        live_->removeVisitor(*it);
        it = drivers_.erase(it);
    }
    for (const std::string& uid : seatedRiders_) {
        if (!riders.contains(uid)) live_->seatInCar(uid, std::nullopt);
    }
    seatedRiders_ = std::move(riders);
}
}  // namespace afl::game
