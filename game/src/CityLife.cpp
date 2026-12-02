// Vie de la ville vue du terrain où l'on joue (sim/WorldLife) : la ville avance avec l'horloge, la famille restée
// ailleurs fait ses sorties et revient, les habitants présents sur ce lieu y apparaissent, arrivent et repartent ;
// passants sur les trottoirs et voitures dans les rues autour du terrain.
#include <algorithm>
#include <cmath>
#include <set>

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

// Moins de monde dans les rues au préréglage Faible (petites cartes graphiques).
int ambientCount(int wanted, const GameSettings& settings) {
    return settings.quality == "low" ? (wanted + 1) / 2 : wanted;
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
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    const float radius = worldLife_.ambientRadius;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    static std::mt19937 rng(0xC17E);
    const auto around = [&](float r) {
        const float a = unit(rng) * 6.2831853f;
        return lot_.center + glm::vec2(std::cos(a), std::sin(a)) * (r * (0.35f + 0.65f * unit(rng)) + glm::length(lot_.size) * 0.5f);
    };
    // Passants : apparus un à un (pas d'à-coup), menés de trottoir en trottoir autour du terrain.
    if (cityWalk_) {
        const int count = ambientCount(worldLife_.pedestrians, game_.settings());
        passerbyTimer_ += seconds;
        // Les habitants en route d'un lieu à l'autre (sim/WorldLife) passent vraiment dans la rue : on peut les croiser et leur
        // parler (c'est la même personne, avec ses liens). Ceux qui sont arrivés ailleurs quittent la rue.
        std::erase_if(passersby_, [&](const std::string& uid) {
            if (uid.rfind("passant-", 0) == 0) return false;
            bool travelling = false;
            for (const auto& p : save_["world"]["people"]) {
                if (p.value("uid", std::string()) == uid) travelling = p.value("world", nlohmann::json::object()).contains("travel");
            }
            if (travelling) return false;
            live_->removeVisitor(uid);
            return true;
        });
        if (passerbyTimer_ > 1.5f) {
            passerbyTimer_ = 0.0f;
            const nlohmann::json* walker = nullptr;
            if (save_.contains("world") && save_["world"].contains("people") && save_["world"]["people"].is_array()) {
                const auto& people = save_["world"]["people"];
                const size_t start = static_cast<size_t>(unit(rng) * static_cast<float>(people.size()));
                for (size_t k = 0; k < people.size() && !walker; ++k) {
                    const auto& p = people[(start + k) % people.size()];
                    const std::string uid = p.value("uid", std::string()), age = p.value("age", std::string());
                    if (age == "baby" || age == "child" || !p.value("world", nlohmann::json::object()).contains("travel")) continue;
                    const std::string mode = p["world"]["travel"].value("mode", std::string("walk"));
                    if (mode == "car" || mode == "cab") continue;   // en voiture : dans la circulation, pas sur le trottoir
                    if (std::ranges::find(passersby_, uid) != passersby_.end() || live_->isHere(uid)) continue;
                    // Son trajet passe près d'ici : il part d'un lieu voisin ou s'y rend (à moins de 60 m du terrain).
                    const auto near = [&](const std::string& lot) {
                        for (const world::Lot& l : city_->neighborhood().lots) {
                            if (l.id == lot) return glm::length(l.center - lot_.center) < 60.0f;
                        }
                        return false;
                    };
                    const std::string to = p["world"]["travel"].value("to", std::string());
                    const std::string from = p.value("place", std::string()) == "home" ? p.value("home_lot", std::string()) : p.value("place", std::string());
                    if (!near(to) && !near(from)) continue;
                    walker = &p;
                }
            }
            // Seulement les vrais habitants de la ville (data/tuning/families.xml) en route près d'ici : plus de passants
            // anonymes tirés au hasard (décision du joueur, 1er décembre 2026). Ceux des anciennes parties quittent la rue.
            std::erase_if(passersby_, [&](const std::string& u) {
                if (u.rfind("passant-", 0) != 0) return false;
                live_->removeVisitor(u);
                return true;
            });
            const bool room = static_cast<int>(passersby_.size()) < count;
            if (walker && room) {
                const std::string uid = walker->value("uid", std::string());
                if (const auto start = cityWalk_->nearestWalkable(around(radius))) {
                    if (live_->addPasserby(uid, *walker, *start - origin)) {
                        passersby_.push_back(uid);
                        AFL_INFO("Ville : {} passe dans la rue (en route vers {})", walker->value("first_name", std::string()),
                                 walker->value("world", nlohmann::json::object()).value("travel", nlohmann::json::object()).value("to", std::string()));
                    }
                }
            }
        }
        for (const std::string& uid : passersby_) {
            if (live_->visitorWalking(uid) || live_->visitorBusy(uid)) continue;
            const glm::vec2 here = live_->visitorPos(uid) + origin;
            const auto goal = cityWalk_->nearestWalkable(around(radius));
            if (!goal) continue;
            const auto path = cityWalk_->path(here, *goal);
            if (path.size() < 2) continue;
            std::vector<glm::vec2> local;
            for (size_t i = 1; i < path.size(); ++i) local.push_back(path[i] - origin);
            live_->walkVisitorPath(uid, local);
        }
    }
    // Voitures : celles des habitants en route près d'ici (leur voiture, ou le Cab qu'ils ont pris ; sim/WorldLife) ; plus
    // de voitures anonymes (décision du joueur, 1er décembre 2026). Arrivé, l'habitant laisse la rue : sa voiture finit
    // son chemin puis disparaît.
    if (lotRoads_) {
        std::map<std::string, const nlohmann::json*> driving;
        if (save_.contains("world") && save_["world"].contains("people") && save_["world"]["people"].is_array()) {
            const auto near = [&](const std::string& lot) {
                for (const world::Lot& l : city_->neighborhood().lots) {
                    if (l.id == lot) return glm::length(l.center - lot_.center) < 60.0f;
                }
                return false;
            };
            for (const auto& p : save_["world"]["people"]) {
                const auto w = p.value("world", nlohmann::json::object());
                if (!w.contains("travel")) continue;
                const auto& trip = w["travel"];
                const std::string mode = trip.value("mode", std::string());
                if (mode != "car" && mode != "cab") continue;
                // « home » : sa maison sur la carte (familles de la ville) ; travail et école sont hors de la carte.
                const auto lotOf = [&](const std::string& place) { return place == "home" ? p.value("home_lot", std::string()) : place; };
                if (!near(lotOf(trip.value("to", std::string()))) && !near(lotOf(trip.value("from", std::string())))) continue;
                driving[p.value("uid", std::string())] = &p;
            }
        }
        for (TrafficCar& car : traffic_) {
            if (!driving.contains(car.uid)) car.leaving = true;
        }
        std::erase_if(traffic_, [](const TrafficCar& c) { return c.uid.empty(); });   // voitures anonymes d'avant
        const int count = ambientCount(worldLife_.cars, game_.settings());
        for (const auto& [uid, person] : driving) {
            if (static_cast<int>(traffic_.size()) >= count) break;
            if (std::ranges::any_of(traffic_, [&](const TrafficCar& c) { return c.uid == uid; })) continue;
            const std::string mode = (*person)["world"]["travel"].value("mode", std::string());
            TrafficCar car;
            car.uid = uid;
            car.cab = mode == "cab";
            car.model = vehicleFile(car.cab ? std::string("cab_suv")
                                            : "voiture_" + person->value("car", nlohmann::json::object()).value("model", std::string()));
            if (!car.model) continue;
            const glm::vec2 from = lotRoads_->nearestRoadPoint(around(radius * 1.5f));
            car.path = lotRoads_->route(from, lotRoads_->nearestRoadPoint(around(radius * 1.5f)));
            if (!car.path.found || car.path.points.size() < 2) break;
            // Pas posée sur une autre voiture.
            for (int attempt = 0; attempt < 8; ++attempt) {
                car.travelled = unit(rng) * car.path.length * 0.5f;
                const glm::vec2 here = pointAlong(car.path, car.travelled).first;
                if (std::ranges::none_of(traffic_, [&](const TrafficCar& o) {
                        return glm::distance(pointAlong(o.path, o.travelled).first, here) < 9.0f;
                    })) {
                    break;
                }
            }
            car.speed = kCarSpeed;
            AFL_INFO("Ville : {} passe en {} (en route vers {})", person->value("first_name", std::string()),
                     car.cab ? "Cab" : "voiture", (*person)["world"]["travel"].value("to", std::string()));
            traffic_.push_back(std::move(car));
        }
        // Conduite : chaque voiture regarde devant elle. Même voie, même sens : elle garde ses distances (ralentit puis
        // s'arrête derrière). Croisement : elle cède le passage à celle déjà engagée devant elle ; si chacune voit
        // l'autre devant, la première de la liste passe. Taxis et cars des trajets comptent aussi.
        struct Pose {
            glm::vec2 p, dir;
        };
        std::vector<Pose> poses;
        for (const TrafficCar& car : traffic_) {
            const auto [position, direction] = pointAlong(car.path, car.travelled);
            poses.push_back({position + glm::vec2(-direction.y, direction.x) * kCarLane, direction});
        }
        std::vector<glm::vec2> others;
        for (const auto& prop : commuteProps()) others.emplace_back(prop.transform[3].x, prop.transform[3].z);
        const auto cross2 = [](glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; };
        for (size_t i = 0; i < traffic_.size(); ++i) {
            TrafficCar& car = traffic_[i];
            const Pose& me = poses[i];
            float gap = 1e9f;
            for (size_t j = 0; j < poses.size(); ++j) {
                if (j == i) continue;
                const glm::vec2 d = poses[j].p - me.p;
                const float ahead = glm::dot(d, me.dir);
                const float side = std::abs(cross2(me.dir, d));
                if (ahead < 0.5f || ahead > 16.0f) continue;
                const bool sameWay = glm::dot(me.dir, poses[j].dir) > 0.5f;
                if (sameWay && side < 1.4f) {
                    gap = std::min(gap, ahead);  // la voiture de devant, sur ma voie
                } else if (!sameWay && side < 2.4f && ahead < 10.0f) {
                    // Croisement (ou face à face sur ma voie) : l'autre me voit-il aussi devant lui ?
                    const float hisAhead = glm::dot(-d, poses[j].dir);
                    const bool mutual = hisAhead > 0.5f && hisAhead < 10.0f && std::abs(cross2(poses[j].dir, -d)) < 2.4f;
                    if (!mutual || j < i) gap = std::min(gap, ahead);
                }
            }
            for (const glm::vec2& o : others) {
                const glm::vec2 d = o - me.p;
                const float ahead = glm::dot(d, me.dir);
                if (ahead > 0.5f && ahead < 16.0f && std::abs(cross2(me.dir, d)) < 2.2f) gap = std::min(gap, ahead);
            }
            // Vitesse voulue : pleine à plus de 12,5 m de l'obstacle, nulle à 5,5 m (pare-chocs à ~1 m).
            const float wanted = kCarSpeed * std::clamp((gap - 5.5f) / 7.0f, 0.0f, 1.0f);
            car.speed += std::clamp(wanted - car.speed, -14.0f * seconds, 4.0f * seconds);
            car.blocked = car.speed < 0.2f ? car.blocked + seconds : 0.0f;
            if (car.blocked > 10.0f) {  // coincée : demi-tour par le chemin parcouru
                std::ranges::reverse(car.path.points);
                car.travelled = std::max(0.0f, car.path.length - car.travelled);
                car.blocked = 0.0f;
            }
        }
        std::erase_if(traffic_, [](const TrafficCar& c) { return c.leaving && c.travelled >= c.path.length; });
        for (TrafficCar& car : traffic_) {
            car.travelled += car.speed * seconds;
            if (car.travelled < car.path.length || car.leaving) continue;
            const glm::vec2 from = car.path.points.back();
            auto next = lotRoads_->route(from, lotRoads_->nearestRoadPoint(around(radius * 1.5f)));
            if (next.found && next.points.size() >= 2 && next.length > 5.0f) {
                car.path = std::move(next);
                car.travelled = 0.0f;
            } else {
                car.travelled = 0.0f;
                std::ranges::reverse(car.path.points);  // demi-tour
            }
        }
    }
}

std::vector<Stage3D::Prop> LotScreen::trafficProps() const {
    std::vector<Stage3D::Prop> out;
    for (const TrafficCar& car : traffic_) {
        if (!car.model || car.path.points.size() < 2) continue;
        const auto [position, direction] = pointAlong(car.path, car.travelled);
        const glm::vec2 p = position + glm::vec2(-direction.y, direction.x) * kCarLane;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        m = glm::rotate(m, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
        out.push_back({nullptr, m, glm::vec4(1.0f), car.model});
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
