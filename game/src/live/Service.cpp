// Service à table (data/tuning/services.xml) : dans un lieu qui a un comptoir de service et du personnel de salle, le
// client ne se sert pas seul. Il s'assoit à une table (« dine ») et attend ; un serveur (habitant du lieu, ou membre de
// la famille qui y travaille) vient prendre sa commande, la cuisine la prépare (l'assiette apparaît sur le comptoir),
// le serveur la porte à deux mains jusqu'à la table et la pose : le client mange alors seulement. À la fin du repas il
// paie (pourboire selon son attente) et laisse son assiette sale sur la table, que le serveur rapporte au comptoir ; une
// table sale n'accueille personne. Trop attendu : le client se lève et part mécontent, sans payer.
// Tout est visible : chaque étape est une vraie action dans la file du serveur (marcher, parler, prendre, poser), les
// assiettes sont des objets dessinés (comptoir, mains, table). Les tickets sont l'état du service, sauvegardés.
#include "LiveMode.hpp"
#include "LiveSim.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <pugixml.hpp>

#include "afl/core/Log.hpp"
#include "sim/Ledger.hpp"

namespace afl::game::live {

extern bool journalOn;

namespace {
float headingOf(glm::vec2 d) { return std::atan2(d.x, d.y); }
constexpr const char* kDirtyPlate = "assiette_sale";
} // namespace

void LiveMode::loadServices(const std::filesystem::path& root) {
    pugi::xml_document doc;
    const auto file = root / "data" / "tuning" / "services.xml";
    if (!doc.load_file(file.c_str())) {
        AFL_WARN("Service à table : {} illisible", file.string());
        return;
    }
    const pugi::xml_node t = doc.child("Services").child("Table");
    serviceTuning_.counter = t.attribute("counter").as_string();
    std::istringstream roles(t.attribute("staff").as_string());
    for (std::string r; roles >> r;) serviceTuning_.staffRoles.push_back(r);
    serviceTuning_.patience = std::max(5, t.attribute("patience").as_int(serviceTuning_.patience));
    serviceTuning_.prep = std::max(1, t.attribute("prep").as_int(serviceTuning_.prep));
    serviceTuning_.tip = std::clamp(t.attribute("tip").as_float(serviceTuning_.tip), 0.0f, 1.0f);
    // Le comptoir de ce terrain, s'il y en a un.
    const auto& items = blueprint_.furniture();
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].id == serviceTuning_.counter) counter_ = static_cast<int>(i);
    }
    // Tickets sauvegardés (clients à table, assiettes sales) ; une étape en cours repart du dernier état stable.
    if (!save_.contains("service") || !save_["service"].contains(lotId_)) return;
    const auto& saved = save_["service"][lotId_];
    nextTicket_ = saved.value("next", 1);
    for (const auto& j : saved.value("tickets", nlohmann::json::array())) {
        ServiceTicket t2;
        t2.id = j.value("id", 0);
        t2.customer = j.value("customer", std::string());
        t2.servedBy = j.value("served_by", std::string());
        t2.dish = j.value("dish", std::string());
        t2.state = j.value("state", std::string("waiting"));
        t2.table = j.value("table", -1);
        t2.created = j.value("created", 0LL);
        t2.readyAt = j.value("ready_at", 0LL);
        if (const auto p = j.find("plate"); p != j.end() && p->is_array() && p->size() == 3) {
            t2.plate = glm::vec3((*p)[0].get<float>(), (*p)[1].get<float>(), (*p)[2].get<float>());
        }
        t2.plateYaw = j.value("plate_yaw", 0.0f);
        if (const auto p = j.find("seat"); p != j.end() && p->is_array() && p->size() == 2) t2.seat = glm::vec2((*p)[0].get<float>(), (*p)[1].get<float>());
        if (t2.state == "carried") t2.state = "ready";      // l'assiette retourne sur le comptoir
        if (t2.state == "clearing") t2.state = "dirty";     // l'assiette sale retourne sur la table
        tickets_.push_back(std::move(t2));
    }
}

bool LiveMode::isStaff(const Sim& sim) const {
    if (counter_ < 0 || sim.away || sim.elsewhere) return false;
    if (sim.post) return true;   // membre de la famille au travail ici
    return sim.townie && sim.behavior != "leaving" && sim.behavior != "visitor" &&
           std::ranges::find(serviceTuning_.staffRoles, sim.role) != serviceTuning_.staffRoles.end();
}

bool LiveMode::serviceOpen() const {
    return counter_ >= 0 && std::ranges::any_of(sims_, [&](const auto& s) { return isStaff(*s); });
}

LiveMode::ServiceTicket* LiveMode::ticket(int id) {
    const auto it = std::ranges::find(tickets_, id, &ServiceTicket::id);
    return it != tickets_.end() ? &*it : nullptr;
}

bool LiveMode::tableDirty(int table) const {
    return std::ranges::any_of(tickets_, [&](const ServiceTicket& t) { return t.table == table && (t.state == "dirty" || t.state == "clearing"); });
}

void LiveMode::servicePriority(const std::string& staff, int id) {
    if (Sim* s = byUid(staff)) s->priority = id;
}

std::pair<glm::vec2, float> LiveMode::counterSpot(const Sim& staff) const {
    // Le passe : devant le comptoir, côté salle (là où les clients commandent leur boisson), une place libre le long du
    // comptoir. Personne ne se croise derrière (le couloir du personnel est étroit).
    (void)staff;
    const build::Furniture& f = blueprint_.furniture()[static_cast<size_t>(counter_)];
    glm::vec2 use{0.0f, 1.0f};
    switch (f.rotation % 4) {
    case 1: use = {-1.0f, 0.0f}; break;
    case 2: use = {0.0f, -1.0f}; break;
    case 3: use = {1.0f, 0.0f}; break;
    default: break;
    }
    const glm::vec2 center{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f, static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
    const bool acrossX = use.x != 0.0f;
    const float halfDepth = static_cast<float>(acrossX ? f.spanX() : f.spanZ()) * 0.5f;
    const float halfLength = static_cast<float>(acrossX ? f.spanZ() : f.spanX()) * 0.5f;
    const glm::vec2 along = acrossX ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
    const glm::vec2 front = center + use * (halfDepth + 0.45f);
    const float face = std::atan2(-use.x, -use.y);   // tourné vers le comptoir
    for (float k : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f}) {
        const glm::vec2 p = front + along * std::clamp(k, -halfLength, halfLength);
        if (canStandAt(p, f.level)) return {p, face};
    }
    return {front, face};
}

bool LiveMode::walkThenDo(Sim& sim, glm::vec2 spot, int level, float face, const std::string& action, const std::string& choice) {
    sim.queue.push_back({action, -1, {}, true, choice});
    if (glm::distance(sim.pos, spot) > 0.35f || sim.level != level) {
        // Jusqu'à la case libre la plus proche (le comptoir, une chaise occupée ne sont pas des cases de passage), puis
        // le dernier pas exact.
        const auto near = nav_->nearestFree(cellAt(spot, level));
        const auto route = near ? nav_->pathAvoiding(onLot(sim.pos, sim.level), *near, occupiedCells(sim, false)) : std::nullopt;
        if (journalOn) {
            AFL_INFO("[service] {} va de ({:.1f}, {:.1f}) niv {} vers ({:.1f}, {:.1f}) pour {} : case libre {}, chemin {}", sim.name, sim.pos.x, sim.pos.y,
                     sim.level, spot.x, spot.y, action, near.has_value(), route ? route->size() : 0);
        }
        if (route) {
            follow(sim, *route);
            sim.path.push_back({spot, level});
            sim.next = 0;
            sim.walking = true;
            sim.autonomousNow = true;   // un ordre du joueur passe avant
            return true;
        }
        AFL_WARN("Service : {} ne peut pas aller en ({:.1f}, {:.1f})", sim.name, spot.x, spot.y);
    }
    sim.heading = face;
    startNext(sim);
    return true;
}

bool LiveMode::serviceWork(Sim& sim) {
    if (journalOn && !tickets_.empty() && sim.post) {
        static long long told = -1;
        if (told != minute_ / 10) {
            told = minute_ / 10;
            AFL_INFO("[service] {} {} : personnel={} comptoir={} tickets={} job={}", clockText(), sim.name, isStaff(sim), counter_, tickets_.size(), sim.job);
        }
    }
    if (!isStaff(sim)) return false;
    ServiceTicket* t = sim.job >= 0 ? ticket(sim.job) : nullptr;
    if (t && t->staff != sim.uid) t = nullptr;
    if (!t) {
        sim.job = -1;
        // Ce que le joueur a demandé d'abord ; sinon les assiettes prêtes (elles refroidissent), puis les clients qui
        // attendent, puis les tables sales ; à chaque fois le plus ancien.
        if (ServiceTicket* p = sim.priority >= 0 ? ticket(sim.priority) : nullptr; p && p->staff.empty() &&
                                                                                    (p->state == "waiting" || p->state == "ready" || p->state == "dirty")) {
            t = p;
        }
        sim.priority = -1;
        for (const char* want : {"ready", "waiting", "dirty"}) {
            if (t) break;
            for (ServiceTicket& c : tickets_) {
                if (c.state == want && c.staff.empty() && (!t || c.created < t->created)) t = &c;
            }
        }
        if (!t) return false;
        t->staff = sim.uid;
        sim.job = t->id;
        if (journalOn) AFL_INFO("[service] {} {} s'occupe du ticket {} ({}, {})", clockText(), sim.name, t->id, t->state, t->customer);
    }
    const Sim* customer = byUidConst(t->customer);
    const auto near = [&](glm::vec2 target, int level) {
        // Une place à un pas de la cible (le client assis, l'assiette sur la table), de son côté d'abord.
        const glm::vec2 away = sim.pos - target;
        const float base = glm::length(away) > 1e-3f ? std::atan2(away.y, away.x) : 0.0f;
        for (int k = 0; k < 8; ++k) {
            const float a = base + static_cast<float>((k + 1) / 2) * (k % 2 ? 1.0f : -1.0f) * glm::quarter_pi<float>();
            const glm::vec2 p = target + glm::vec2(std::cos(a), std::sin(a)) * 0.75f;
            if (!outsideLot(p) && canStandAt(p, level)) return std::optional<glm::vec2>(p);
        }
        return std::optional<glm::vec2>();
    };
    if (t->state == "waiting" || t->state == "carried") {
        if (!customer) return false;   // parti : le ticket tombe (serviceTick)
        const auto spot = near(customer->pos, customer->level);
        if (!spot) {
            if (journalOn) AFL_INFO("[service] {} pas de place debout près de {}", sim.name, customer->name);
            t->staff.clear();
            sim.job = -1;
            return false;
        }
        return walkThenDo(sim, *spot, customer->level, headingOf(customer->pos - *spot), t->state == "waiting" ? "take_order" : "serve_plate",
                          t->customer);
    }
    if (t->state == "ready" || t->state == "clearing") {
        const auto [spot, face] = counterSpot(sim);
        return walkThenDo(sim, spot, blueprint_.furniture()[static_cast<size_t>(counter_)].level, face,
                          t->state == "ready" ? "pick_plate" : "drop_plate", {});
    }
    if (t->state == "dirty") {
        const auto spot = near(t->seat, 0);
        if (!spot) return false;
        return walkThenDo(sim, *spot, 0, headingOf(t->seat - *spot), "clear_table", {});
    }
    // En cuisine ou en train de manger : rien à faire pour lui maintenant.
    t->staff.clear();
    sim.job = -1;
    return false;
}

void LiveMode::openTicket(Sim& customer) {
    if (counter_ < 0) return;
    // Un plat de la carte (choisi dans la fenêtre du menu, ou au hasard pour un habitant).
    if (customer.choice.empty()) {
        const auto menu = food_.menu("restaurant");
        if (!menu.empty()) customer.choice = menu[std::uniform_int_distribution<size_t>(0, menu.size() - 1)(random_)]->id;
    }
    ServiceTicket t;
    t.id = nextTicket_++;
    t.customer = customer.uid;
    t.dish = customer.choice;
    t.table = customer.target >= 0 ? customer.target : customer.furniture;
    t.created = minute_;
    tickets_.push_back(std::move(t));
    customer.endMinute = minute_ + serviceTuning_.patience;   // sa patience : servi d'ici là, ou il s'en va
    if (journalOn) AFL_INFO("[service] {} {} s'assoit et attend (plat : {})", clockText(), customer.name, customer.choice);
}

void LiveMode::serviceCompleted(Sim& sim) {
    const Interaction* in = interactions_.find(sim.action);
    if (!in) return;
    // Le client : son attente est allée au bout sans assiette (il part mécontent), ou il a fini son repas.
    if (in->service == "table" || sim.action == "eat") {
        const auto it = std::ranges::find_if(tickets_, [&](const ServiceTicket& t) {
            return t.customer == sim.uid && t.state != "dirty" && t.state != "clearing";
        });
        if (it == tickets_.end()) return;
        if (sim.action == "eat" && it->state == "eating") {
            const long long price = food_.find(it->dish) ? food_.find(it->dish)->price : 0;
            const int waited = static_cast<int>(std::max(0LL, it->readyAt - it->created));
            const float quick = std::clamp(1.0f - static_cast<float>(waited) / static_cast<float>(serviceTuning_.patience), 0.0f, 1.0f);
            long long tip = static_cast<long long>(static_cast<float>(price) * serviceTuning_.tip * quick);
            tip -= tip % 50;
            // La famille paie son repas (et le pourboire) sur son compte ; un habitant a payé sa sortie de sa poche (l'écran
            // prend le pourboire sur sa fortune).
            if (!sim.townie && price > 0) {
                const auto paid = sim::applyTransaction(save_, {sim::newTransactionId("conso"), "loisirs", "Restaurant : " + it->dish, lotId_,
                                                                -(price + tip), sim.uid});
                if (paid == sim::LedgerResult::InsufficientFunds) tip = 0;
            }
            it->seat = sim.pos;
            if (const auto place = mealPlace(sim)) {
                it->plate = place->first;
                it->plateYaw = place->second;
            }
            serviceEvents_.push_back({"paid", sim.uid, it->servedBy, it->dish, price, tip, waited});
            it->state = "dirty";
            it->staff.clear();
            if (journalOn) AFL_INFO("[service] {} {} a fini et paie ({} d'attente, pourboire {})", clockText(), sim.name, waited, tip);
            return;
        }
        if (in->service == "table") {   // patience épuisée : il se lève sans avoir mangé
            serviceEvents_.push_back({"left", sim.uid, it->staff, it->dish, 0, 0, static_cast<int>(minute_ - it->created)});
            sim.mood.add(emotionsTuning_, "kept_waiting", minute_);
            notices_.push_back({sim.name, "live.toast.kept_waiting"});
            if (Sim* staff = byUid(it->staff); staff && staff->carrying == it->dish) staff->carrying.clear();   // l'assiette repart en cuisine
            if (journalOn) AFL_INFO("[service] {} {} attend depuis trop longtemps : part sans manger", clockText(), sim.name);
            tickets_.erase(it);
        }
        return;
    }
    if (!in->staff) return;
    ServiceTicket* t = sim.job >= 0 ? ticket(sim.job) : nullptr;
    if (!t || t->staff != sim.uid) return;
    if (journalOn) AFL_INFO("[service] {} {} : {} fait ({}, ticket {})", clockText(), sim.name, sim.action, t->customer, t->id);
    if (sim.action == "take_order" && t->state == "waiting") {
        t->state = "cooking";
        t->readyAt = minute_ + serviceTuning_.prep;
        t->staff.clear();
        sim.job = -1;
    } else if (sim.action == "pick_plate" && t->state == "ready") {
        sim.carrying = t->dish;   // l'assiette à deux mains, jusqu'à la table
        t->state = "carried";
    } else if (sim.action == "serve_plate" && t->state == "carried") {
        sim.carrying.clear();
        t->state = "eating";
        t->servedBy = sim.uid;
        t->readyAt = minute_;   // fin de son attente
        t->staff.clear();
        sim.job = -1;
        // Le client mange enfin : il garde sa place, son assiette est devant lui.
        if (Sim* c = byUid(t->customer); c && c->action == "dine") {
            if (const Interaction* eat = interactions_.find("eat")) {
                c->action = eat->id;
                c->anim = eat->anim;
                c->dish = t->dish;
                c->choice.clear();
                c->startMinute = minute_;
                c->endMinute = minute_ + plannedMinutes(*c, *eat, {});
                c->introTime = 0.0f;
            }
        }
    } else if (sim.action == "clear_table" && t->state == "dirty") {
        sim.carrying = kDirtyPlate;
        t->state = "clearing";
    } else if (sim.action == "drop_plate" && t->state == "clearing") {
        sim.carrying.clear();
        sim.job = -1;
        tickets_.erase(std::ranges::find(tickets_, t->id, &ServiceTicket::id));
    }
}

void LiveMode::serviceInterrupted(Sim& sim) {
    const Interaction* in = interactions_.find(sim.action);
    if (!in) return;
    if (in->service == "table" || sim.action == "eat") {   // le client se lève avant (ordre du joueur, départ)
        std::erase_if(tickets_, [&](const ServiceTicket& t) { return t.customer == sim.uid && t.state != "dirty" && t.state != "clearing"; });
        return;
    }
    if (!in->staff) return;
    // Le serveur est appelé ailleurs : ce qu'il tenait retourne à sa place, un autre reprendra.
    if (ServiceTicket* t = sim.job >= 0 ? ticket(sim.job) : nullptr; t && t->staff == sim.uid) {
        if (t->state == "carried") t->state = "ready";
        if (t->state == "clearing") t->state = "dirty";
        t->staff.clear();
    }
    if (sim.carrying == kDirtyPlate || std::ranges::any_of(tickets_, [&](const ServiceTicket& t) { return t.dish == sim.carrying; })) {
        sim.carrying.clear();
    }
    sim.job = -1;
}

void LiveMode::serviceTick() {
    if (counter_ < 0) return;
    for (auto it = tickets_.begin(); it != tickets_.end();) {
        // Client parti (habitant reparti, membre de la famille sorti) : sa commande tombe.
        const bool needsCustomer = it->state != "dirty" && it->state != "clearing";
        const Sim* c = byUidConst(it->customer);
        if (needsCustomer && (!c || c->away || (c->action != "dine" && c->action != "eat"))) {
            if (Sim* staff = byUid(it->staff)) {
                if (staff->carrying == it->dish) staff->carrying.clear();
                staff->job = -1;
            }
            it = tickets_.erase(it);
            continue;
        }
        if (it->state == "cooking" && minute_ >= it->readyAt) it->state = "ready";
        // Serveur parti (fin de service) : un autre reprendra.
        if (!it->staff.empty()) {
            const Sim* s = byUidConst(it->staff);
            if (!s || !isStaff(*s)) {
                if (it->state == "carried") it->state = "ready";
                if (it->state == "clearing") it->state = "dirty";
                it->staff.clear();
            }
        }
        ++it;
    }
}

void LiveMode::serviceProps(std::vector<Prop>& out) const {
    if (counter_ < 0) return;
    // Assiettes prêtes, alignées sur le plateau du comptoir (côté salle), en attente du serveur.
    const glm::mat4 counter = furnitureFrame(counter_);
    int k = 0;
    for (const ServiceTicket& t : tickets_) {
        if (t.state != "ready") continue;
        if (const SkinnedModel* meal = foodModel(t.dish)) {
            const float along = -0.45f + 0.3f * static_cast<float>(k++ % 4);
            out.push_back({nullptr, glm::translate(counter, glm::vec3(along, 1.0f, 0.12f)), glm::vec4(1.0f), meal});
        }
    }
    // Assiettes sales restées sur les tables.
    if (const SkinnedModel* dirty = foodModel(kDirtyPlate)) {
        for (const ServiceTicket& t : tickets_) {
            if (t.state != "dirty") continue;
            out.push_back({nullptr, glm::rotate(glm::translate(glm::mat4(1.0f), t.plate), t.plateYaw, glm::vec3(0, 1, 0)), glm::vec4(1.0f), dirty});
        }
    }
}

} // namespace afl::game::live
