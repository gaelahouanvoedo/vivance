// Applis Santé, Rencontres (Cœur de Lilas) et Immobilier : interface et horloge. Logique pure : sim/LifeApps.
#include "Game.hpp"
#include "IconText.hpp"
#include "SaveSystem.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "live/LiveMode.hpp"
#include "sim/CityCouples.hpp"
#include "sim/Ledger.hpp"
#include "sim/Weather.hpp"
#include "sim/Personality.hpp"
#include "sim/Relationships.hpp"
#include "world/NeighborhoodView.hpp"

#include <algorithm>
#include <glm/geometric.hpp>
#include <cmath>

#include <RmlUi/Core.h>

namespace afl::game {
namespace {
std::string pct(double r) {
    return std::to_string(static_cast<int>(std::clamp(r, 0.0, 1.0) * 100.0)) + "%";
}
bool adultAge(const std::string& age) {
    return age == "young_adult" || age == "adult" || age == "elder";
}
const char* kNeedIcons[][2] = {{"hunger", "e262"}, {"energy", "e2de"}, {"bladder", "e79a"}, {"hygiene", "e81e"}, {"fun", "e6a2"}, {"social", "e68e"}};
} // namespace

// ================================================================== horloge
void LotScreen::tickLifeApps() {
    if (!time_ || !live_) return;
    const long long day = time_->clock().day();
    const int hour = time_->clock().hour();
    const long long month = time_->month();
    // Malaises du mode vie (humeurs « évanoui », « endormi par terre », « accident ») : notés dans l'appli Santé.
    for (size_t i = 0; i < live_->count(); ++i) {
        for (const std::string& m : live_->mood(i).moodlets) {
            if (std::ranges::find(healthTuning_.incidents, m) != healthTuning_.incidents.end() && sim::recordIncident(save_, live_->uid(i), m, day)) {
                say(i18n::tr("health.incident_noted", {{"name", live_->name(i)}}));
            }
        }
    }
    // Crushy : les réponses aux « j'aime » arrivent plus tard ; seuls les matchs se voient (comme une vraie appli).
    const long long now = time_->clock().totalMinutes();
    for (size_t i = 0; i < live_->count(); ++i) {
        const std::string uid = live_->uid(i);
        for (const std::string& other : sim::dueAnswers(save_, uid, now)) {
            live_->befriend(uid, other, 2.0f);   // un lien : le match devient un contact de Messages
            std::string otherName;
            if (const nlohmann::json* p = datingPerson(other)) otherName = p->value("first_name", std::string());
            say(i18n::tr("dating.matched", {{"name", live_->name(i)}, {"partner", otherName}}));
        }
    }
    // Rendez-vous amoureux : sur place, le bon jour, à l'heure (ou après).
    for (size_t i = 0; i < live_->count(); ++i) {
        const std::string uid = live_->uid(i);
        const std::string partner = sim::romancePartner(save_, uid);
        if (partner.empty()) continue;
        std::string partnerName;
        if (const nlohmann::json* p = datingPerson(partner)) partnerName = p->value("first_name", std::string());
        auto& r = save_["romance"][uid];
        const auto date = r.value("date", nlohmann::json::object());
        if (!date.empty() && date.value("day", 0LL) < day) {   // rendez-vous manqué
            r.erase("date");
            live_->befriend(uid, partner, -5.0f);
            say(i18n::tr("dating.missed", {{"name", live_->name(i)}, {"partner", partnerName}}));
        } else if (!live_->away(static_cast<int>(i)) && (!sim::worldPerson(save_, partner) || live_->isHere(partner))) {
            // (un habitant doit être venu en personne : il se rend au rendez-vous, sim/WorldLife)
            const auto d = sim::dateHere(save_, uid, lotId_, day, hour);
            if (!d.is_null()) {
                const sim::DatePlace* place = datingTuning_.place(lotId_);
                sim::Bond& bond = live_->social().bond(uid, partner);
                bond.romance = std::min(100.0f, bond.romance + (place ? place->romance : 8.0f));
                bond.friendship = std::min(100.0f, bond.friendship + 5.0f);
                if (place && place->cost > 0) {
                    sim::applyTransaction(save_, {"rdv-" + uid + "-" + std::to_string(day), "loisirs", "Rendez-vous : " + lotName_, lotId_, -place->cost * 2, uid});
                    fundsLabel_ = game_.economy().format(funds());
                }
                if (r.value("stage", std::string()) == "first_date") {
                    // Premier rendez-vous : a-t-il plu ? (compatibilité, romance du moment ; tirage stable)
                    nlohmann::json mine;
                    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
                        if (m.value("uid", std::string()) == uid) mine = m;
                    }
                    const nlohmann::json* theirs = datingPerson(partner);
                    const int compat = sim::compatibility(mine, theirs ? *theirs : nlohmann::json::object());
                    const float roll = static_cast<float>(std::hash<std::string>{}("first|" + uid + "|" + partner + "|" + std::to_string(day)) % 1000) / 1000.0f;
                    if (sim::firstDateWorks(compat, bond.romance, roll)) {
                        r["stage"] = "dating";
                        r["since"] = day;
                        live_->addMoodlet("lovely_date", live_->name(i));
                        say(i18n::tr("dating.first_date_ok", {{"name", live_->name(i)}, {"partner", partnerName}}));
                    } else {
                        bond.romance = std::max(0.0f, bond.romance - (place ? place->romance : 8.0f));
                        sim::breakUp(save_, uid);
                        sim::endMatch(save_, uid, partner);
                        say(i18n::tr("dating.first_date_bad", {{"name", live_->name(i)}, {"partner", partnerName}}));
                    }
                    continue;
                }
                live_->addMoodlet("lovely_date", live_->name(i));
                say(i18n::tr("dating.date_done", {{"name", live_->name(i)}, {"partner", partnerName}}));
                // Un infidèle finit par être découvert : son conjoint l'appelle pendant le rendez-vous.
                const nlohmann::json* who = sim::worldPerson(save_, partner);
                if (who && sim::unfaithful(*who) && !r.value("cheater_known", false) &&
                    save_["romance"][uid].value("dates", 0) >= datingTuning_.discoverAfter) {
                    r["cheater_known"] = true;
                    std::string spouse;
                    if (const nlohmann::json* s = sim::worldPerson(save_, who->value("couple", nlohmann::json::object()).value("partner", std::string()))) {
                        spouse = s->value("first_name", std::string());
                    }
                    bond.romance = std::max(0.0f, bond.romance - 30.0f);
                    live_->addMoodlet("cheated_on", live_->name(i));
                    live_->remember(uid, partner, "betrayed");   // souvenir : la trahison
                    say(i18n::tr(sim::coupleStatus(*who) == "married" ? "dating.caught_married" : "dating.caught_couple",
                                 {{"name", live_->name(i)}, {"partner", partnerName}, {"spouse", spouse}}));
                } else if (sim::updateStage(save_, datingTuning_, uid, bond.romance, day) == "couple") {
                    sim::bindResidentCouple(save_, partner, uid, "couple");
                    live_->addMoodlet("in_love", live_->name(i));
                    live_->remember(uid, partner, "couple");   // souvenir : « en couple »
                    say(i18n::tr("dating.now_couple", {{"name", live_->name(i)}, {"partner", partnerName}}));
                    palabreEvent(uid, "event_fun", {{"event", i18n::tr("dating.post_couple")}}, 0.0f);
                }
            }
        }
        if (const int n = sim::anniversary(save_, datingTuning_, uid, day); n > 0) {
            live_->addMoodlet("anniversary", live_->name(i));
            say(i18n::tr("dating.anniversary", {{"name", live_->name(i)}, {"partner", partnerName}, {"n", std::to_string(n)}}));
        }
    }
    // Une fois par jour : assurance santé et immobilier du mois (le 1er), objectif de sport de la semaine.
    if (day == lifeDay_) return;
    lifeDay_ = day;
    sim::assignCouples(save_, datingTuning_);
    for (const std::string& uid : sim::payHealthInsurance(save_, healthTuning_, month)) {
        say(i18n::tr("health.insurance_stopped", {{"name", uid}}));
    }
    std::map<std::string, long long> rents;
    if (city_) {
        for (const world::Lot& lot : city_->neighborhood().lots) rents[lot.id] = lot.rent;
    }
    const auto rm = sim::realtyMonth(save_, month, rents);
    if (rm.rents > 0) say(i18n::tr("realty.rents_in", {{"amount", game_.economy().format(rm.rents)}}));
    if (!rm.late.empty()) say(i18n::tr("realty.mortgage_late"));
    const auto tenantName = [&](const std::string& entry) {
        const nlohmann::json* p = sim::worldPerson(save_, entry.substr(entry.find(':') + 1));
        return p ? p->value("first_name", std::string()) + " " + p->value("last_name", std::string()) : std::string();
    };
    for (const auto& t : rm.newTenants) say(i18n::tr("realty.tenant_in", {{"name", tenantName(t)}}));
    for (const auto& t : rm.leftTenants) say(i18n::tr("realty.tenant_left", {{"name", tenantName(t)}}));
    const long long week = (day - 1) / 7;
    for (size_t i = 0; i < live_->count(); ++i) {
        auto& h = save_["health"][live_->uid(i)];
        if (!h.is_object()) h = nlohmann::json::object();
        if (h.value("fit_week", -1LL) != week && sim::sportMinutes(save_, healthTuning_, live_->uid(i), week) >= healthTuning_.sportGoal) {
            h["fit_week"] = week;
            live_->addMoodlet("fit_week", live_->name(i));
            say(i18n::tr("health.goal_reached", {{"name", live_->name(i)}}));
        }
    }
}

// ================================================================== emménager ensemble
void LotScreen::moveInPartner(const std::string& uid) {
    // Le conjoint (habitant de la ville) rejoint la famille : sa fiche devient un membre ; son poste sera repris par
    // un nouvel habitant à la prochaine visite du lieu.
    const std::string partner = sim::romancePartner(save_, uid);
    if (nlohmann::json* p = sim::worldPerson(save_, partner)) {   // un habitant de la ville : sa fiche devient un membre
        nlohmann::json member = *p;
        const long long money = member.value("money", 0LL);
        for (const char* k : {"world", "place", "job", "profession", "portfolio", "assets", "money", "couple", "likes", "home"}) member.erase(k);
        member["age_since_day"] = time_->clock().day();
        // Un infidèle marié qui emménage quitte son ancien conjoint (divorce).
        if (nlohmann::json* ex = sim::worldPerson(save_, p->value("couple", nlohmann::json::object()).value("partner", std::string())); ex && ex != p) {
            (*ex)["couple"] = {{"status", "single"}};
        }
        auto& people = save_["world"]["people"];
        for (size_t k = 0; k < people.size(); ++k) {
            if (people[k].value("uid", std::string()) == partner) {
                people.erase(k);
                break;
            }
        }
        auto& sims = save_["sims"];
        int self = -1;
        for (size_t i = 0; i < sims.size(); ++i) {
            if (sims[i].value("uid", std::string()) == uid) self = static_cast<int>(i);
        }
        sims.push_back(member);
        auto& rel = save_["relationships"];
        if (!rel.is_array()) rel = nlohmann::json::array();
        if (self >= 0) rel.push_back({{"from", static_cast<int>(sims.size()) - 1}, {"to", self}, {"type", "spouse"}});
        save_["romance"][uid]["stage"] = "together";
        sim::ensureAccounts(save_);
        if (money > 0) sim::applyTransaction(save_, {"apport-" + partner, "apport", "Économies de " + member.value("first_name", std::string()), "", money, partner});
        say(i18n::tr("dating.moved_in", {{"partner", member.value("first_name", std::string())}}));
        storeLive();
        game_.saves().write(save_);
        game_.showLoading<LotScreen>("loading.lot", save_, lotId_);
        return;
    }
    auto& townies = save_["townies"];
    for (auto& t : townies) {
        if (t.value("uid", std::string()) != partner) continue;
        nlohmann::json member = t;
        for (const char* k : {"lot", "slot", "role", "alive", "parent", "skin_family"}) member.erase(k);
        member["age_since_day"] = time_->clock().day();
        t["alive"] = false;
        t["moved_in"] = true;
        auto& sims = save_["sims"];
        int self = -1;
        for (size_t i = 0; i < sims.size(); ++i) {
            if (sims[i].value("uid", std::string()) == uid) self = static_cast<int>(i);
        }
        sims.push_back(member);
        auto& rel = save_["relationships"];
        if (!rel.is_array()) rel = nlohmann::json::array();
        if (self >= 0) rel.push_back({{"from", static_cast<int>(sims.size()) - 1}, {"to", self}, {"type", "spouse"}});
        save_["romance"][uid]["stage"] = "together";
        sim::ensureAccounts(save_);
        say(i18n::tr("dating.moved_in", {{"partner", member.value("first_name", std::string())}}));
        storeLive();
        game_.saves().write(save_);
        // On recharge la maison pour qu'il (ou elle) y soit.
        game_.showLoading<LotScreen>("loading.lot", save_, lotId_);
        return;
    }
}

// ================================================================== actions
void LotScreen::lifeAction(const std::string& action, const std::string& a) {
    const auto& eco = game_.economy();
    const std::string me = actorUid();
    const std::string myName = live_->name(live_->selected());
    const long long day = time_->clock().day();
    const long long month = time_->month();
    const int hour = time_->clock().hour();
    const i18n::Params who{{"name", myName}};
    float roll = std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_);
    bool persist = true;
    if (phoneApp_ == "health") {
        if (action == "consult") {
            const long long fee = sim::consultFee(save_, healthTuning_, me);
            const auto r = sim::consult(save_, healthTuning_, me, day, sim::newTransactionId("sante"));
            if (r == sim::HealthResult::Done) {
                // Le médecin (un habitant médecin de la ville) est payé ; il soigne les malaises et donne ses conseils,
                // mais ne remplace ni un repas ni une nuit de sommeil.
                if (const auto w = save_.find("world"); w != save_.end() && w->contains("people")) {
                    for (auto& p : (*w)["people"]) {
                        if (p.value("profession", std::string()) == "doctor") {
                            p["money"] = p.value("money", 0LL) + fee;
                            break;
                        }
                    }
                }
                live_->startAnywhere("phone_call", i18n::tr("health.doctor"));
                live_->addMoodlet("treated", myName);
                say(i18n::tr("health.consulted", who));
            } else {
                say(i18n::tr(r == sim::HealthResult::Already ? "health.already" : "phone.not_enough", who));
            }
        } else if (action == "insurance") {
            const auto r = sim::setInsurance(save_, healthTuning_, me, !sim::insured(save_, me), month, sim::newTransactionId("sante"));
            if (r == sim::HealthResult::InsufficientFunds) say(i18n::tr("phone.not_enough", who));
            else say(i18n::tr(sim::insured(save_, me) ? "health.insured_on" : "health.insured_off", who));
        } else {
            persist = false;
        }
    } else if (phoneApp_ == "dating") {
        const std::string partner = sim::romancePartner(save_, me);
        float romance = 0.0f, friendship = 0.0f;
        const std::string target = action == "date" || action == "write" || action == "sel" || action == "like" || action == "pass" ? appSel_ : partner;
        if (const sim::Bond* b = live_->social().find(me, target)) {
            romance = b->romance;
            friendship = b->friendship;
        }
        nlohmann::json mine, theirs;
        for (const auto& m : save_.value("sims", nlohmann::json::array())) {
            if (m.value("uid", std::string()) == me) mine = m;
        }
        if (const nlohmann::json* t = datingPerson(target)) theirs = *t;
        const std::string name = theirs.value("first_name", std::string());
        if (action == "like" || action == "pass") {
            const long long now = time_->clock().totalMinutes();
            if (action == "like") {
                const nlohmann::json* t = datingPerson(appSel_);
                const float picky = sim::selectivity(datingTuning_, t ? *t : nlohmann::json::object());
                if (sim::like(save_, datingTuning_, me, appSel_, sim::compatibility(mine, theirs), picky, now)) {
                    say(i18n::tr("dating.liked", {{"partner", name}}));
                }
            } else {
                sim::pass(save_, me, appSel_, now);
            }
            appSel_.clear();
        } else if (action == "date" && partner != appSel_ && !chattedSinceMatch(me, appSel_)) {
            say(i18n::tr("dating.write_first", {{"partner", name}}));
        } else if (action == "date") {
            // Rendez-vous aujourd'hui (dans deux heures) ou demain soir s'il est tard.
            const bool late = hour >= 20;
            const long long when = late ? day + 1 : day;
            const int at = late ? 18 : std::max(hour + 2, 12);
            const bool ok = sim::proposeDate(save_, me, appSel_, a, when, at, friendship, romance, sim::compatibility(mine, theirs), roll);
            const sim::DatePlace* p = datingTuning_.place(a);
            std::string place = a;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == a) place = i18n::placeText(lot, "name");
                }
            }
            if (ok) {
                live_->befriend(me, appSel_, 1.0f);
                // Un habitant y va vraiment : la ville le fait venir au lieu, à l'heure (sim/WorldLife).
                meetAt(appSel_, a, (when - 1) * 24 * 60 + at * 60, 180);
                say(i18n::tr("dating.date_yes", {{"partner", name}, {"place", place}, {"hour", std::to_string(at)},
                                                 {"when", late ? i18n::tr("phone.tomorrow") : i18n::tr("phone.today")}}));
                appSel_.clear();
                appTab_ = "us";
            } else {
                say(i18n::tr(sim::takenBySomeoneElse(save_, me, appSel_) || (!partner.empty() && partner != appSel_ && sim::romanceStage(save_, me) != "dating")
                                 ? "dating.date_faithful"
                                 : "dating.date_no",
                             {{"partner", name}}));
            }
            (void)p;
        } else if (action == "write") {
            chatContact_ = appSel_;
            phoneApp_ = "chat";
            refreshPhone();
            return;
        } else if (action == "go") {
            const auto d = save_.value("romance", nlohmann::json::object()).value(me, nlohmann::json::object()).value("date", nlohmann::json::object());
            if (!d.empty()) {
                phoneOpen_ = false;
                openCompanions(d.value("lot", std::string()));
            }
            return;
        } else if (action == "propose") {
            // Sa réponse, sans hasard : la romance, la compatibilité, et s'il est libre de se marier.
            const auto answer = sim::proposeMarriage(save_, datingTuning_, me, romance, sim::compatibility(mine, theirs), sim::worldPerson(save_, partner));
            static const char* kAnswers[] = {"dating.yes", "dating.not_couple", "dating.not_yet", "dating.low_compat", "dating.already_married"};
            say(i18n::tr(kAnswers[static_cast<int>(answer)], {{"partner", name}, {"n", std::to_string(static_cast<int>(datingTuning_.proposeAt))}}));
            if (answer == sim::ProposalAnswer::Yes) live_->addMoodlet("engaged", myName);
            if (answer == sim::ProposalAnswer::AlreadyMarried) live_->addMoodlet("cheated_on", myName);
        } else if (action == "wedding") {
            // Le mariage est célébré à la mairie, hors écran (la mairie n'est plus un lieu de la carte, 1er décembre 2026).
            const auto r = sim::wedding(save_, datingTuning_, me, true, day, sim::newTransactionId("mariage"));
            if (r == sim::WeddingResult::Done) sim::bindResidentCouple(save_, partner, me, "married");
            if (r == sim::WeddingResult::Done) {
                live_->addMoodlet("married", myName);
                live_->remember(me, sim::romancePartner(save_, me), "married");   // souvenir : le mariage
                palabreEvent(me, "event_fun", {{"event", i18n::tr("dating.post_wedding")}}, 1.0f);
                reportNews("family_wedding", {{"id", me + ":" + std::to_string(day)}, {"name", familyName(me)}, {"partner", name}});
            }
            say(i18n::tr(r == sim::WeddingResult::Done ? "dating.wedding_done" : r == sim::WeddingResult::NotAtTownHall ? "dating.go_townhall" : "phone.not_enough",
                         {{"name", myName}, {"partner", name}, {"amount", eco.format(datingTuning_.weddingFee)}}));
        } else if (action == "move_in") {
            if (!hasHomeLot()) {
                say(i18n::tr("food.no_home"));
                return;
            }
            if (sim::romanceStage(save_, me) == "married" && save_.value("sims", nlohmann::json::array()).size() < 8) {
                moveInPartner(me);
                return;
            }
        } else if (action == "break") {
            live_->befriend(me, partner, -20.0f);
            sim::breakUp(save_, me);
            sim::endMatch(save_, me, partner);
            live_->addMoodlet("heartbroken", myName);
            say(i18n::tr("dating.broke_up", who));
        } else {
            persist = false;
        }
    } else if (phoneApp_ == "services") {
        // Factures : payer la facture d'électricité ou d'eau du mois (depuis le compte du personnage choisi).
        sim::Utilities* bills = time_->utilities();
        if (!bills) return;
        if (action == "pay" && (a == "power" || a == "water")) {
            const sim::Meter which = a == "power" ? sim::Meter::Power : sim::Meter::Water;
            const auto due = bills->bill(which);
            const bool paid = due && bills->pay(which, day, me);
            say(paid ? i18n::tr("billsapp." + a + "_paid", {{"name", myName}, {"amount", eco.format(due->amount)}})
                     : i18n::tr("phone.not_enough", who));
        } else {
            persist = false;
        }
    } else if (phoneApp_ == "taxi") {
        if (action == "pick") {
            appSel_ = a;
        } else if (action == "class") {
            rideClassSel_ = a;
        } else if (action == "order" && !appSel_.empty()) {
            if (live_->away(static_cast<int>(live_->selected()))) {
                say(i18n::tr("live.toast.at_work", who));
                return;
            }
            // Courses récentes (raccourcis de l'accueil de l'appli), puis la commande continue sur le plan.
            auto& recent = save_["ride_recent"];
            if (!recent.is_array()) recent = nlohmann::json::array();
            for (size_t i = 0; i < recent.size(); ++i) {
                if (recent[i] == appSel_) {
                    recent.erase(i);
                    break;
                }
            }
            recent.insert(recent.begin(), appSel_);
            while (recent.size() > 3) recent.erase(recent.size() - 1);
            save_["pending_ride_class"] = rideClassSel_;
            const std::string to = appSel_;
            appSel_.clear();
            openCompanions(to);
            return;
        }
        persist = false;
    } else if (phoneApp_ == "realty") {
        const world::Lot* lot = nullptr;
        if (city_) {
            for (const world::Lot& l : city_->neighborhood().lots) {
                if (l.id == appSel_) lot = &l;
            }
        }
        if (action == "offer_pct") {
            offerIndex_ = static_cast<size_t>(std::stoul(a));
            persist = false;
        } else if (action == "years") {
            yearsIndex_ = static_cast<size_t>(std::stoul(a));
            persist = false;
        } else if (action == "cash") {
            payCash_ = a == "1";
            persist = false;
        } else if (action == "keep") {
            sim::keepHomeOnMove(save_, !save_.value("keep_home", false));
        } else if (action == "rent") {
            sim::setRented(save_, a, true);
            say(i18n::tr("realty.rented"));
        } else if (action == "unrent") {
            sim::setRented(save_, a, false);
        } else if (action == "visit" && lot) {
            phoneOpen_ = false;
            openCompanions(lot->id);
            return;
        } else if (action == "offer" && lot && !realtyTuning_.offers.empty()) {
            const int percent = realtyTuning_.offers[offerIndex_ % realtyTuning_.offers.size()];
            const long long value = eco.landValue(lot->price, month);
            const bool ok = sim::makeOffer(save_, realtyTuning_, lot->id, percent, day, roll);
            say(i18n::tr(sim::acceptedOffer(save_, lot->id, day) > 0 ? "realty.offer_yes" : ok ? "realty.offer_yes" : "realty.offer_no",
                         {{"amount", eco.format(value * percent / 100)}}));
        } else if (action == "buy" && lot) {
            if (!payCash_ && !hasIdCard(me)) {   // crédit immobilier : pièce d'identité (eGov)
                say(i18n::tr("egov.need_id_mortgage"));
                return;
            }
            const int percent = sim::acceptedOffer(save_, lot->id, day);
            if (percent == 0) {
                say(i18n::tr("realty.need_offer"));
                return;
            }
            const long long price = eco.landValue(lot->price, month) * percent / 100;
            const int years = realtyTuning_.years.empty() ? 15 : realtyTuning_.years[yearsIndex_ % realtyTuning_.years.size()];
            const auto r = sim::buyProperty(save_, realtyTuning_, lot->id, price, me, month, !payCash_, years, sim::newTransactionId("achat_logement"));
            if (r == sim::BuyResult::Done) {
                live_->addMoodlet("homeowner", myName);
                say(i18n::tr("realty.bought", {{"name", myName}, {"place", i18n::placeText(*lot, "name")}}));
                appSel_.clear();
                appTab_ = "mine";
            } else {
                say(i18n::tr("phone.not_enough", who));
            }
        } else {
            persist = false;
        }
    }
    fundsLabel_ = eco.format(funds());
    if (persist) {
        storeLive();
        game_.saves().write(save_);
    }
    refreshPhone();
    refresh();
}

// ================================================================== vues
void LotScreen::refreshLifeApp() {
    const auto& eco = game_.economy();
    const std::string me = actorUid();
    const long long day = time_->clock().day();
    const long long month = time_->month();
    const auto& member = save_["sims"][live_->member(live_->selected())];
    const size_t self = live_->selected();
    appRows_.clear();
    appRows2_.clear();
    appRows3_.clear();
    appChips_.clear();
    appChips2_.clear();
    appChips3_.clear();
    appChart_.clear();
    appTitle_.clear();
    appSub_.clear();
    appValue_.clear();
    appValue2_.clear();
    appNote_.clear();
    lifeA_.clear();
    lifeB_.clear();
    lifeC_.clear();
    appFlag_ = appFlag2_ = false;

    if (phoneApp_ == "health") {
        std::map<std::string, float> needs;
        for (const auto& n : live_->needs(self)) needs[n.id] = n.value;
        const auto incidents = sim::openIncidents(save_, me);
        const int score = sim::healthScore(needs, static_cast<int>(incidents.size()));
        appTitle_ = live_->name(self);
        const auto mood = live_->mood(self);
        appSub_ = i18n::tr("emotion." + mood.emotion);
        appColor_ = mood.color.empty() ? "#A77BC4" : mood.color;
        appValue_ = std::to_string(score);
        appWidth_ = pct(score / 100.0);
        for (const auto& [id, icon] : kNeedIcons) {
            const auto it = needs.find(id);
            if (it == needs.end()) continue;
            appRows_.push_back({id, iconChar(icon), i18n::tr(std::string("need.") + id), {}, std::to_string(static_cast<int>(it->second)), {},
                                pct(it->second / 100.0), {}, it->second < 30.0f});
        }
        for (const std::string& adv : sim::healthAdvice(needs, static_cast<int>(incidents.size()))) {
            appRows2_.push_back({adv, iconChar(adv == "great" ? "e182" : adv == "doctor" ? "e7ea" : "e4e0"), i18n::tr("health.advice." + adv)});
        }
        for (const auto& i : incidents) {
            appRows3_.push_back({{}, iconChar("e56e"), i18n::tr("moodlet." + i.value("kind", std::string())),
                                 i18n::tr("bankapp.day", {{"day", std::to_string(i.value("day", 0LL))}})});
        }
        appFlag_ = sim::insured(save_, me);
        appValue2_ = i18n::tr("health.consult_fee", {{"amount", eco.format(sim::consultFee(save_, healthTuning_, me))}});
        appNote_ = i18n::tr(appFlag_ ? "health.insurance_yes" : "health.insurance_no", {{"amount", eco.format(healthTuning_.insurance)},
                                                                                       {"consult", eco.format(healthTuning_.consultInsured)}});
        const long long week = (day - 1) / 7;
        const int minutes = sim::sportMinutes(save_, healthTuning_, me, week);
        lifeA_ = i18n::tr("health.sport_week", {{"n", std::to_string(minutes)}, {"goal", std::to_string(healthTuning_.sportGoal)}});
        lifeWidth_ = pct(static_cast<double>(minutes) / std::max(1, healthTuning_.sportGoal));
        const auto log = save_.value("activity_log", nlohmann::json::object()).value(me, nlohmann::json::array());
        for (auto it = log.rbegin(); it != log.rend() && appChips_.size() < 6; ++it) {
            const std::string act = it->value("action", std::string());
            if (healthTuning_.sport.contains(act)) appChips_.push_back({act, i18n::actionText(act) + " · " + i18n::tr("bankapp.day", {{"day", std::to_string(it->value("day", 0LL))}}), false});
        }
    } else if (phoneApp_ == "dating") {
        if (appTab_.empty()) appTab_ = sim::romancePartner(save_, me).empty() ? "discover" : "us";
        appNote_.clear();
        int waiting = 0;   // « j'aime » envoyés sans réponse (on ne sait pas lesquels n'en auront jamais)
        const std::string mySex = member.value("sex", std::string());
        const bool canDate = adultAge(member.value("age", std::string()));
        appFlag2_ = canDate;
        const std::string partner = sim::romancePartner(save_, me);
        // Sur Crushy : les célibataires de la ville (adultes, de l'autre sexe) et quelques hommes infidèles, qui se disent
        // célibataires ; pas ceux déjà en couple avec quelqu'un de la famille. Le partenaire du moment y reste.
        sim::assignCouples(save_, datingTuning_);
        std::vector<const nlohmann::json*> pool;
        if (const auto tw = save_.find("townies"); tw != save_.end() && tw->is_array()) {
            for (const auto& t : *tw) {
                if (t.value("alive", true)) pool.push_back(&t);
            }
        }
        if (const auto w = save_.find("world"); w != save_.end() && w->is_object() && w->contains("people") && (*w)["people"].is_array()) {
            for (const auto& p : (*w)["people"]) {
                if (sim::onCrushy(p) || p.value("uid", std::string()) == partner) pool.push_back(&p);
            }
        }
        const bool known = save_.value("romance", nlohmann::json::object()).value(me, nlohmann::json::object()).value("cheater_known", false);
        for (const nlohmann::json* tp : pool) {
            const nlohmann::json& t = *tp;
            if (!adultAge(t.value("age", std::string())) || t.value("sex", std::string()) == mySex) continue;
            const std::string uid = t.value("uid", std::string());
            if (sim::takenBySomeoneElse(save_, me, uid)) continue;
            const int compat = sim::compatibility(member, t);
            const std::string state = sim::likeState(save_, me, uid);
            if (state == "pending" || state == "no") ++waiting;
            if (state == "passed" || state == "ended" || ((state == "pending" || state == "no") && uid != appSel_)) continue;
            std::string traits;
            for (const auto& tr : t.contains("traits") && t["traits"].is_array() ? t["traits"].get<std::vector<std::string>>() : std::vector<std::string>{}) {
                const auto* def = personality_ ? personality_->characterTrait(tr) : nullptr;
                traits += (traits.empty() ? "" : " · ") + i18n::trData("trait." + tr + ".name", def ? def->name : tr);
            }
            // Métier (habitant) ou poste (personnel) ; un infidèle démasqué : sa vraie situation.
            std::string role = t.contains("profession") ? i18n::tr("world.job." + t.value("profession", std::string()))
                                                        : i18n::tr("townie.role." + t.value("role", std::string()));
            if (uid == partner && known && sim::unfaithful(t)) role += " · " + i18n::tr(sim::coupleStatus(t) == "married" ? "dating.is_married" : "dating.is_taken");
            BankRow row{uid, t.value("first_name", std::string()).substr(0, 1), t.value("first_name", std::string()) + ", " + i18n::tr("age." + t.value("age", std::string())),
                        role, std::to_string(compat) + " %", traits, pct(compat / 100.0), contactPhoto(uid), uid == partner};
            if (uid == appSel_) {
                appTitle_ = row.title;
                appSub_ = row.detail;
                lifeA_ = i18n::tr("dating.compat", {{"n", std::to_string(compat)}});
                lifeWidth_ = row.width;
                lifeB_ = traits;
                std::string likes;
                const auto prefsOf = t.contains("preferences") && t["preferences"].is_object() ? t["preferences"] : nlohmann::json::object();
                for (auto it = prefsOf.begin(); it != prefsOf.end(); ++it) {
                    if (!it->is_number()) continue;
                    if (it->get<int>() <= 0 || !personality_) continue;
                    const auto& prefs = personality_->preferences();
                    const auto pref = std::ranges::find(prefs, it.key(), &sim::Preference::id);
                    likes += (likes.empty() ? "" : " · ") + i18n::trData("preference." + it.key() + ".name", pref != prefs.end() ? pref->name : it.key());
                }
                lifeC_ = likes;
                appValue_ = contactPhoto(uid);
            }
            const bool matched = state == "match" || uid == partner;
            if (uid == appSel_) {
                // Fiche : aimer ou passer un nouveau profil ; avec un match, s'écrire d'abord, puis l'inviter.
                if (state.empty() && uid != partner) {
                    appChips3_.push_back({"like", i18n::tr("dating.like"), true, "\ue2a8"});
                    appChips3_.push_back({"pass", i18n::tr("dating.pass"), false, "\ue4f6"});
                } else if (state == "pending" || state == "no") {
                    appNote_ = i18n::tr("dating.waiting_answer", {{"partner", t.value("first_name", std::string())}});
                } else if (matched) {
                    appChips3_.push_back({"write", i18n::tr("dating.write"), true, "\ue168"});
                    if (uid != partner && !chattedSinceMatch(me, uid)) {
                        appNote_ = i18n::tr("dating.write_first", {{"partner", t.value("first_name", std::string())}});
                    } else {
                        appFlag_ = true;   // les lieux de rendez-vous s'affichent
                    }
                }
            }
            if (matched) {
                BankRow m = row;
                m.detail = uid == partner ? i18n::tr("dating.stage." + sim::romanceStage(save_, me))
                                          : chattedSinceMatch(me, uid) ? i18n::tr("dating.chatting") : i18n::tr("dating.new_match");
                appRows2_.push_back(std::move(m));
            }
            if (state.empty() && uid != partner) appRows_.push_back(std::move(row));
        }
        if (waiting > 0) appValue2_ = i18n::tr("dating.likes_waiting", {{"n", std::to_string(waiting)}});
        std::ranges::stable_sort(appRows_, [](const BankRow& x, const BankRow& y) { return std::stoi(x.amount) > std::stoi(y.amount); });
        // Photos manquantes demandées dans l'ordre affiché (les plus compatibles, en haut, d'abord) : prises une par une,
        // puis gardées avec la sauvegarde (on ne les reprend plus).
        for (const BankRow& row : appRows_) {
            if (row.photo.empty()) wantPhoto(row.id);
        }
        for (const sim::DatePlace& p : datingTuning_.places) {
            if (!appFlag_) break;   // inviter : seulement un match à qui l'on a écrit, ou son partenaire
            std::string place = p.lot;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == p.lot) place = i18n::placeText(lot, "name");
                }
            }
            appRows3_.push_back({p.lot, iconChar(p.icon), place, i18n::tr("dating.kind." + p.kind),
                                 p.cost > 0 ? eco.format(p.cost * 2) : i18n::tr("dating.free")});
        }
        // Mon couple.
        if (!partner.empty()) {
            const auto r = save_["romance"][me];
            std::string name;
            for (const auto& t : save_.value("townies", nlohmann::json::array())) {
                if (t.value("uid", std::string()) == partner) name = t.value("first_name", std::string());
            }
            for (const auto& m : save_.value("sims", nlohmann::json::array())) {
                if (m.value("uid", std::string()) == partner) name = m.value("first_name", std::string());
            }
            const std::string stage = r.value("stage", std::string());
            const sim::Bond* b = live_->social().find(me, partner);
            const float romance = b ? b->romance : 0.0f;
            appValue2_ = name;
            if (appSel_.empty()) appNote_ = i18n::tr("dating.stage." + stage);
            appColor_ = contactPhoto(partner);
            lifeB_ = i18n::tr("dating.since", {{"n", std::to_string(day - r.value("since", day))}, {"dates", std::to_string(r.value("dates", 0))}});
            lifeWidth_ = pct(romance / 100.0);
            lifeA_ = i18n::tr("dating.romance", {{"n", std::to_string(static_cast<int>(romance))}});
            const auto d = r.value("date", nlohmann::json::object());
            if (!d.empty()) {
                std::string place = d.value("lot", std::string());
                if (city_) {
                    for (const world::Lot& lot : city_->neighborhood().lots) {
                        if (lot.id == place) place = i18n::placeText(lot, "name");
                    }
                }
                lifeC_ = i18n::tr("dating.next_date", {{"place", place}, {"hour", std::to_string(d.value("hour", 18))},
                                                       {"when", d.value("day", 0LL) == day ? i18n::tr("phone.today") : i18n::tr("phone.tomorrow")}});
            }
            appChips_.push_back({"stage", stage, false});
            if (stage == "couple" && romance >= datingTuning_.proposeAt) appChips2_.push_back({"propose", i18n::tr("dating.propose"), true});
            if (stage == "couple" && romance < datingTuning_.proposeAt) appChips2_.push_back({"wait", i18n::tr("dating.propose_later", {{"n", std::to_string(static_cast<int>(datingTuning_.proposeAt))}}), false});
            if (stage == "engaged") appChips2_.push_back({"wedding", i18n::tr("dating.wedding", {{"amount", eco.format(datingTuning_.weddingFee)}}), true});
            if (stage == "married") appChips2_.push_back({"move_in", i18n::tr("dating.move_in"), true});
            appFlag_ = true;
        }
    } else if (phoneApp_ == "services") {
        // Factures au réel, chaque mois : par service, la facture en attente (montant, échéance, coupure), la
        // consommation du mois en cours et l'estimation de la prochaine facture (relevé le 1er du mois).
        sim::Utilities* bills = time_->utilities();
        appFlag2_ = bills != nullptr;
        if (bills) {
            const int perMonth = time_->daysPerMonth();
            const long long dayInMonth = (day - 1) % perMonth + 1;
            const long long untilReading = perMonth - dayInMonth + 1;   // jours avant le prochain relevé
            for (const sim::Meter which : sim::kMeters) {
                const std::string id = sim::meterId(which);
                const auto due = bills->bill(which);
                const bool isCut = bills->cut(which);
                const std::string unit = i18n::tr("billsapp.unit." + id);
                const auto usage = [&](double v) { return std::to_string(static_cast<long long>(std::llround(v))) + " " + unit; };
                BankRow row;
                row.id = id;
                row.title = i18n::tr("billsapp." + id);
                row.amount = due ? eco.format(due->amount) : i18n::tr("billsapp.nothing");
                row.action = isCut ? i18n::tr("billsapp." + id + "_cut")
                             : due ? i18n::tr("billsapp.due_in", {{"n", std::to_string(std::max(0LL, due->dueDay - day))}, {"usage", usage(due->usage)}})
                                   : i18n::tr("billsapp.none_due");
                row.width = isCut ? "cut" : due ? "low" : "ok";
                row.detail = i18n::tr("billsapp.month_so_far", {{"usage", usage(bills->usageSoFar(which, perMonth))},
                                                                {"amount", eco.format(bills->estimate(which, perMonth))},
                                                                {"n", std::to_string(untilReading)}});
                if (const long long credit = bills->advance(which); credit > 0) {
                    row.detail += " " + i18n::tr("billsapp.advance", {{"amount", eco.format(credit)}});
                }
                row.flag = due.has_value();
                appRows_.push_back(std::move(row));
            }
            // Tarifs : le kWh, le mètre cube d'eau (1 000 litres), les abonnements.
            const auto& power = utilitiesTuning_.power;
            const auto& water = utilitiesTuning_.water;
            lifeB_ = i18n::tr("billsapp.tariffs", {{"kwh", eco.format(static_cast<long long>(std::llround(power.tariff)))},
                                                   {"m3", eco.format(static_cast<long long>(std::llround(water.tariff * 1000.0)))},
                                                   {"power_fixed", eco.format(power.fixed)}, {"water_fixed", eco.format(water.fixed)}});
            appTitle_ = live_->name(self);
        }
    } else if (phoneApp_ == "weather" && weather_) {
        // Météo : grande carte du moment (couleur selon le ciel), heure par heure, 5 jours, détails, saison, conseil.
        const long long now = time_->clock().totalMinutes();
        const auto skyIcon = [](sim::Sky sky, int hour) {
            const bool night = hour < 6 || hour >= 19;
            switch (sky) {
                case sim::Sky::Sunny: return iconChar(night ? "e330" : "e472");
                case sim::Sky::Cloudy: return iconChar(night ? "e330" : "e540");
                case sim::Sky::Harmattan: return iconChar("e5d2");
                case sim::Sky::Rain: return iconChar("e1b4");
                case sim::Sky::Storm: return iconChar("e1b2");
                case sim::Sky::Heat: return iconChar("e5ca");
            }
            return iconChar("e472");
        };
        const auto deg = [](float t) { return std::to_string(static_cast<int>(std::lround(t))) + "°"; };
        const sim::WeatherNow w = weather_->at(now);
        const int hour = time_->clock().hour();
        appTitle_ = i18n::tr("phone.city");
        appValue_ = deg(w.temperatureC);
        appSub_ = i18n::tr(std::string("weather.") + sim::skyName(w.sky));
        appColor_ = sim::skyName(w.sky);
        appFlag2_ = hour < 6 || hour >= 19;
        appValue2_ = skyIcon(w.sky, hour);
        float lo = 99.0f, hi = -99.0f;
        for (int h = 0; h < 24; ++h) {
            const float t = weather_->at((day - 1) * 24 * 60 + h * 60).temperatureC;
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        lifeA_ = i18n::tr("weatherapp.minmax", {{"max", deg(hi)}, {"min", deg(lo)}});
        // Heure par heure (les 8 prochaines heures).
        for (int k = 0; k < 8; ++k) {
            const long long m = (now / 60 + k) * 60;
            const sim::WeatherNow hw = weather_->at(m);
            const int hh = static_cast<int>((m / 60) % 24);
            appRows_.push_back({std::to_string(k), skyIcon(hw.sky, hh), k == 0 ? i18n::tr("weatherapp.now") : std::to_string(hh) + " h", {}, deg(hw.temperatureC), {}, {}, {},
                                hw.rain > 0.2f});
        }
        // 5 jours : icône, ciel, minimum -> maximum, et une barre de plage de température.
        const auto days = weather_->forecast(day, 5);
        for (size_t i = 0; i < days.size(); ++i) {
            const long long d = day + static_cast<long long>(i);
            float dlo = 99.0f, dhi = -99.0f;
            for (int h = 0; h < 24; h += 3) {
                const float t = weather_->at((d - 1) * 24 * 60 + h * 60).temperatureC;
                dlo = std::min(dlo, t);
                dhi = std::max(dhi, t);
            }
            const std::string when = i == 0 ? i18n::tr("phone.today") : i == 1 ? i18n::tr("phone.tomorrow") : i18n::tr("weekday." + std::to_string((d - 1) % 7));
            appRows2_.push_back({std::to_string(i), skyIcon(days[i], 13), when, i18n::tr(std::string("weather.") + sim::skyName(days[i])), deg(dlo), deg(dhi),
                                 pct((dhi - 18.0) / 24.0), pct((dlo - 18.0) / 24.0)});
        }
        // Détails du moment.
        appRows3_.push_back({{}, iconChar("e210"), i18n::tr("weatherapp.rain"), {}, std::to_string(static_cast<int>(w.rain * 100.0f)) + " %"});
        appRows3_.push_back({{}, iconChar("e1aa"), i18n::tr("weatherapp.clouds"), {}, std::to_string(static_cast<int>(w.clouds * 100.0f)) + " %"});
        appRows3_.push_back({{}, iconChar("e5d2"), i18n::tr("weatherapp.haze"), {}, std::to_string(static_cast<int>(w.haze * 100.0f)) + " %"});
        appRows3_.push_back({{}, iconChar("e474"), i18n::tr("weatherapp.uv"), {},
                             i18n::tr(hour >= 11 && hour <= 15 && w.clouds < 0.5f ? "weatherapp.uv_high" : "weatherapp.uv_low")});
        // Saison (climat de l'Afrique de l'Ouest) et conseil du jour.
        const int month = w.month;
        lifeB_ = i18n::tr(month >= 7 && month <= 10 ? "weatherapp.season.rain" : (month >= 11 || month <= 2) ? "weatherapp.season.harmattan" : "weatherapp.season.dry");
        lifeC_ = i18n::tr(std::string("weatherapp.advice.") + sim::skyName(w.sky));
    } else if (phoneApp_ == "taxi" && city_) {
        // Tukki : où allons-nous ? Lieux de la ville (et la maison), distance et durée par la route ; puis les gammes.
        const auto& lots = city_->neighborhood().lots;
        const std::string homeLot = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
        const auto here = std::ranges::find(lots, lotId_, &world::Lot::id);
        appTitle_ = here != lots.end() ? i18n::placeText(*here, "name") : lotName_;
        const auto kmTo = [&](const world::Lot& to) {
            if (!lotRoads_) return 0.0;
            const auto route = lotRoads_->route(lot_.center, to.center);
            return static_cast<double>((route.found ? route.length : glm::distance(lot_.center, to.center)) * city_->neighborhood().realScale) / 1000.0;
        };
        const auto kmText = [](double km) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.1f", km);
            std::string k = buf;
            std::ranges::replace(k, '.', ',');
            return k;
        };
        const auto kindIcon = [](const std::string& kind) {
            return iconChar(kind == "home" ? "e2c4" : kind == "shop" ? "e416" : kind == "leisure" ? "e6a2" : kind == "education" ? "e600" : "e316");
        };
        const auto lowerText = [](const std::string& t) {
            std::string out;
            for (const char ch : t) out += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return out;
        };
        const std::string q = lowerText(appSearch_);
        const sim::RideClass* eco = transport_.classes.empty() ? nullptr : &transport_.classes.front();
        // Raccourcis : maison, travail, courses récentes.
        const auto chip = [&](const std::string& id, const std::string& label, const std::string& icon) {
            if (id.empty() || id == lotId_ || std::ranges::any_of(appChips_, [&](const BankChip& c) { return c.id == id; })) return;
            if (std::ranges::find(lots, id, &world::Lot::id) != lots.end()) appChips_.push_back({id, label, false, icon});
        };
        appValue_ = live_->name(self);   // « Bonjour Awa »
        chip(homeLot, i18n::tr("taxiapp.home"), iconChar("e2c4"));
        if (const sim::Career* job = careers_.find(member.value("job", std::string()))) chip(job->place, i18n::tr("taxiapp.work"), iconChar("e0ee"));
        for (const auto& r : save_.value("ride_recent", nlohmann::json::array())) {
            const auto it = std::ranges::find(lots, r.get<std::string>(), &world::Lot::id);
            if (it != lots.end()) chip(it->id, i18n::placeText(*it, "name"), iconChar("e19a"));
        }
        for (const world::Lot& lot : lots) {
            if (lot.id == lotId_ || (lot.residential() && lot.id != homeLot && sim::householdName(save_, lot.id).empty())) continue;
            const std::string name = lot.id == homeLot ? i18n::tr("phone.taxi_home") : i18n::placeText(lot, "name");
            if (!q.empty() && lowerText(name).find(q) == std::string::npos) continue;
            const double km = kmTo(lot);
            const int minutes = eco ? transport_.quote(*eco, km, 1).minutes : 0;
            appRows_.push_back({lot.id, kindIcon(lot.kind), name, lot.id == homeLot ? std::string() : i18n::placeText(lot, "activities"),
                                kmText(km) + " km", i18n::tr("taxiapp.minutes", {{"n", std::to_string(minutes)}}),
                                lot.id == homeLot ? std::string("home") : lot.kind, {}, lot.id == homeLot});
        }
        std::ranges::stable_sort(appRows_, [](const BankRow& x, const BankRow& y) { return x.flag && !y.flag; });
        if (const auto to = std::ranges::find(lots, appSel_, &world::Lot::id); to != lots.end()) {
            const double km = kmTo(*to);
            appSub_ = to->id == homeLot ? i18n::tr("phone.taxi_home") : i18n::placeText(*to, "name");
            const unsigned seed = static_cast<unsigned>(std::hash<std::string>{}(lotId_ + to->id) + static_cast<size_t>(day));
            // La voiture du foyer garée ici : en tête, au prix du carburant, sans attente (on va jusqu'à elle).
            if (const int car = sim::drivableCarAt(save_, lotId_); car >= 0 && eco) {
                const auto& carJson = save_["cars"][static_cast<size_t>(car)];
                const sim::CarModel* m = householdTuning_.car(carJson.value("model", std::string()));
                const long long fuel = sim::fuelCost(householdTuning_, carJson, km);
                const int minutes = transport_.quote(*eco, km, 1).minutes;
                std::string photo = carPhoto(car);
                if (photo.empty()) wantPhoto("voiture:" + std::to_string(car));
                appRows3_.push_back({kOwnCar, iconChar(m ? m->icon : "e112"), i18n::tr("ride.class.own", {{"model", m ? i18n::tr("car." + m->id + ".name") : std::string()}}),
                                     i18n::tr("taxiapp.own_detail", {{"seats", std::to_string(m ? m->seats : 4)}}), game_.economy().format(fuel), {}, {},
                                     photo, rideClassSel_ == kOwnCar});
                if (rideClassSel_ == kOwnCar) {
                    const long long at = time_->clock().totalMinutes() + minutes;
                    const int h = static_cast<int>((at / 60) % 24), mi = static_cast<int>(at % 60);
                    lifeA_ = i18n::tr("taxiapp.eta", {{"time", std::to_string(h) + " h " + (mi < 10 ? "0" : "") + std::to_string(mi)}});
                    lifeB_ = i18n::tr("taxiapp.trip", {{"km", kmText(km)}, {"minutes", std::to_string(minutes)}});
                    lifeC_ = i18n::tr("taxiapp.drive", {{"price", game_.economy().format(fuel)}});
                }
            }
            for (const sim::RideClass& c : transport_.classes) {
                const auto quote = transport_.quote(c, km, 1);
                const int pickup = transport_.pickupMinutes(seed + static_cast<unsigned>(c.seats));
                appRows3_.push_back({c.id, iconChar(c.id == "van" ? "e4b4" : "e112"), i18n::tr("ride.class." + c.id),
                                     i18n::tr("taxiapp.class_detail", {{"seats", std::to_string(c.seats)}, {"pickup", std::to_string(pickup)}}),
                                     game_.economy().format(quote.price), {}, {}, "../../assets/ui/apps/tukki_" + c.id + ".png", c.id == rideClassSel_});
                if (c.id == rideClassSel_) {
                    // Heure d'arrivée : maintenant + attente du chauffeur + trajet.
                    const long long at = time_->clock().totalMinutes() + pickup + quote.minutes;
                    const int h = static_cast<int>((at / 60) % 24), mi = static_cast<int>(at % 60);
                    lifeA_ = i18n::tr("taxiapp.eta", {{"time", std::to_string(h) + " h " + (mi < 10 ? "0" : "") + std::to_string(mi)}});
                    lifeB_ = i18n::tr("taxiapp.trip", {{"km", kmText(quote.km)}, {"minutes", std::to_string(quote.minutes)}});
                    lifeC_ = i18n::tr("taxiapp.order", {{"class", i18n::tr("ride.class." + c.id)}, {"price", game_.economy().format(quote.price)}});
                }
            }
            appNote_ = i18n::tr("taxiapp.payer", {{"name", live_->name(self)}});
        }
    } else if (phoneApp_ == "realty") {
        if (appTab_.empty()) appTab_ = "market";
        const std::string homeLot = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
        appFlag2_ = save_.value("keep_home", false);
        if (city_) {
            for (const world::Lot& lot : city_->neighborhood().lots) {
                if (lot.kind != "home" || lot.price <= 0 || !lot.units.empty()) continue;
                if (!sim::householdName(save_, lot.id).empty()) continue;   // habitée par une famille de la ville
                const long long value = eco.landValue(lot.price, month);
                const long long before = eco.landValue(lot.price, std::max(1LL, month - 12));
                const bool owned = sim::owns(save_, lot.id) || lot.id == homeLot;
                BankRow row{lot.id, iconChar("e2c4"), i18n::placeText(lot, "name"),
                            i18n::tr("realty.rent_line", {{"rent", eco.format(lot.rent)}}), eco.format(value),
                            "+" + std::to_string(before > 0 ? static_cast<int>((static_cast<double>(value) / static_cast<double>(before) - 1.0) * 100.0) : 0) + " %",
                            {}, {}, owned};
                if (lot.id == appSel_) {
                    appTitle_ = row.title;
                    appSub_ = i18n::placeText(lot, "description");
                    appValue_ = row.amount;
                    for (long long m = std::max(1LL, month - 11); m <= month; ++m) {
                        appChart_.push_back({{}, {}, {}, {}, {}, {}, std::to_string(20 + static_cast<int>(40.0 * static_cast<double>(eco.landValue(lot.price, m) - lot.price) /
                                                                                                    std::max(1.0, static_cast<double>(value - lot.price + 1)))) + "dp", {}, true});
                    }
                    for (size_t i = 0; i < realtyTuning_.offers.size(); ++i) {
                        const int p = realtyTuning_.offers[i];
                        appChips_.push_back({std::to_string(i), std::to_string(p) + " % · " + eco.format(value * p / 100), i == offerIndex_ % realtyTuning_.offers.size()});
                    }
                    for (size_t i = 0; i < realtyTuning_.years.size(); ++i) {
                        appChips2_.push_back({std::to_string(i), i18n::tr("realty.years", {{"n", std::to_string(realtyTuning_.years[i])}}), i == yearsIndex_ % realtyTuning_.years.size()});
                    }
                    const int accepted = sim::acceptedOffer(save_, lot.id, day);
                    appFlag_ = accepted > 0;
                    const long long price = value * (accepted > 0 ? accepted : realtyTuning_.offers[offerIndex_ % realtyTuning_.offers.size()]) / 100;
                    const long long down = static_cast<long long>(std::ceil(static_cast<double>(price) * realtyTuning_.downPayment / 1000.0)) * 1000;
                    const int years = realtyTuning_.years[yearsIndex_ % realtyTuning_.years.size()];
                    lifeA_ = accepted > 0 ? i18n::tr("realty.accepted", {{"amount", eco.format(price)}}) : i18n::tr("realty.make_offer");
                    lifeB_ = payCash_ ? i18n::tr("realty.cash_line", {{"amount", eco.format(price)}})
                                      : i18n::tr("realty.mortgage_line", {{"down", eco.format(down)}, {"monthly", eco.format(sim::mortgagePayment(price - down, years * 12, realtyTuning_.mortgageRate))},
                                                                          {"years", std::to_string(years)}});
                    lifeC_ = payCash_ ? "1" : "0";
                    appFlag2_ = owned;
                }
                if (owned && appTab_ == "mine") {
                    bool rented = false;
                    for (const auto& p : save_.value("properties", nlohmann::json::array())) {
                        if (p.value("lot", std::string()) == lot.id) rented = p.value("rented", false);
                    }
                    // Loué : le nom du locataire (un habitant), ou « en recherche » tant qu'il n'y en a pas.
                    std::string tenant;
                    if (const nlohmann::json* t = sim::worldPerson(save_, sim::tenantOf(save_, lot.id))) tenant = t->value("first_name", std::string()) + " " + t->value("last_name", std::string());
                    row.detail = lot.id == homeLot ? i18n::tr("realty.my_home")
                                 : rented ? (tenant.empty() ? i18n::tr("realty.rented_searching", {{"rent", eco.format(lot.rent)}})
                                                            : i18n::tr("realty.rented_to", {{"rent", eco.format(lot.rent)}, {"name", tenant}}))
                                          : i18n::tr("realty.empty_line");
                    row.action = lot.id == homeLot ? std::string() : rented ? "unrent" : "rent";
                    appRows2_.push_back(row);
                } else if (!owned && appTab_ == "market") {
                    appRows_.push_back(row);
                }
            }
        }
        appNote_ = i18n::tr("realty.debt", {{"amount", eco.format(sim::mortgageLeft(save_, me))}});
    }
    if (model_) {
        for (const char* v : {"app_tab", "app_sel", "app_title", "app_sub", "app_value", "app_value2", "app_note", "app_color", "app_width", "app_flag", "app_flag2",
                              "app_rows", "app_rows2", "app_rows3", "app_chart", "app_chips", "app_chips2", "app_chips3", "life_a", "life_b", "life_c", "life_width"}) {
            model_.DirtyVariable(v);
        }
    }
}

bool LotScreen::chattedSinceMatch(const std::string& me, const std::string& other) const {
    const long long since = sim::matchedAt(save_, me, other);
    const sim::Thread* t = messenger_.find(me, other);
    if (since < 0 || !t) return false;
    bool mine = false, theirs = false;
    for (const sim::ChatMessage& m : t->messages) {
        if (m.minute < since) continue;
        (m.mine ? mine : theirs) = true;
    }
    return mine && theirs;
}

const nlohmann::json* LotScreen::datingPerson(const std::string& uid) const {
    if (uid.empty()) return nullptr;
    if (const auto t = save_.find("townies"); t != save_.end() && t->is_array()) {   // pointeur dans la sauvegarde même
        for (const auto& x : *t) {
            if (x.value("uid", std::string()) == uid) return &x;
        }
    }
    return sim::worldPerson(save_, uid);
}

void LotScreen::meetAt(const std::string& resident, const std::string& lot, long long startMinute, int minutes) {
    // L'habitant s'y rend à l'heure (sim/WorldLife : un rendez-vous passe avant tout le reste) ; l'activité de la ville
    // qui se fait à ce lieu (repas, plage, musée, mairie...).
    nlohmann::json* p = sim::worldPerson(save_, resident);
    if (!p) return;
    std::string activity = "park";
    for (const sim::WorldActivity& act : worldLife_.activities) {
        if (std::ranges::find(act.lots, lot) != act.lots.end()) {
            activity = act.id;
            break;
        }
    }
    (*p)["world"]["appointment"] = {{"lot", lot}, {"activity", activity}, {"from", startMinute - 30}, {"until", startMinute + minutes}};
}

} // namespace afl::game
