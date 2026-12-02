// Relations vivantes sur le terrain (sim/Relations) : les amis de la ville invitent la famille à sortir (message à
// accepter ou refuser), les rendez-vous sont tenus ou manqués, le conjoint s'inquiète quand on rentre tard.
#include <algorithm>

#include "Game.hpp"
#include "Screens.hpp"
#include "afl/core/Log.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "live/LiveMode.hpp"
#include "sim/Ledger.hpp"
#include "sim/Relationships.hpp"
#include "world/NeighborhoodView.hpp"

namespace afl::game {

namespace {
const nlohmann::json* personByUid(const nlohmann::json& save, const std::string& uid) {
    for (const char* list : {"sims", "townies"}) {
        for (const auto& p : save.value(list, nlohmann::json::array())) {
            if (p.value("uid", std::string()) == uid) return &p;
        }
    }
    const auto world = save.find("world");
    if (world == save.end() || !world->is_object() || !world->contains("people")) return nullptr;
    for (const auto& p : (*world)["people"]) {
        if (p.value("uid", std::string()) == uid) return &p;
    }
    return nullptr;
}

std::string firstName(const nlohmann::json& save, const std::string& uid) {
    const nlohmann::json* p = personByUid(save, uid);
    return p ? p->value("first_name", std::string()) : std::string();
}
} // namespace

void LotScreen::tickRelations() {
    if (!live_ || !time_ || !city_) return;
    const sim::RelationsTuning& tuning = live_->relationsTuning();
    // Prêts entre amis : à l'échéance, l'habitant rembourse s'il a l'argent (et s'il est honnête avec vous) ; sinon il
    // attend quelques jours, puis la dette reste impayée.
    if (save_.contains("debts") && save_["debts"].is_array()) {
        const long long today = time_->clock().day();
        for (auto& d : save_["debts"]) {
            if (d.value("state", std::string()) != "open" || today < d.value("due", 0LL)) continue;
            const std::string lender = d.value("lender", std::string()), borrower = d.value("borrower", std::string());
            const long long amount = d.value("amount", 0LL);
            nlohmann::json* resident = residentRecord(borrower);
            float friendship = 0.0f;
            if (const sim::Bond* b = live_->social().find(lender, borrower)) friendship = b->friendship;
            uint32_t h = 2166136261u;
            for (const char c : d.value("id", std::string())) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
            const float roll = static_cast<float>(h % 10000u) / 10000.0f;
            const bool honest = roll < (friendship >= 0.0f ? tuning.debtHonest : tuning.debtHonestLow);
            std::string lenderName;
            for (size_t i = 0; i < live_->count(); ++i) {
                if (live_->uid(i) == lender) lenderName = live_->name(i);
            }
            if (honest && resident && resident->value("money", 0LL) >= amount &&
                sim::applyTransaction(save_, {"rembourse-" + d.value("id", std::string()), "remboursement_ami",
                                              "Remboursement de " + d.value("name", std::string()), borrower, amount, lender}) == sim::LedgerResult::Applied) {
                (*resident)["money"] = resident->value("money", 0LL) - amount;
                d["state"] = "repaid";
                live_->remember(lender, borrower, "repaid");
                say(i18n::tr("bankapp.repaid", {{"name", lenderName}, {"other", d.value("name", std::string())}, {"amount", game_.economy().format(amount)}}));
            } else if (today - d.value("due", 0LL) >= tuning.debtGrace) {
                d["state"] = "unpaid";
                live_->remember(lender, borrower, "unpaid_debt");
                live_->befriend(lender, borrower, -10.0f);
                say(i18n::tr("bankapp.unpaid", {{"name", lenderName}, {"other", d.value("name", std::string())}, {"amount", game_.economy().format(amount)}}));
            }
        }
    }
    sim::Relations relations(save_);
    const long long minute = time_->clock().totalMinutes();
    const auto& lots = city_->neighborhood().lots;
    const auto placeName = [&](const std::string& id) {
        const auto it = std::ranges::find(lots, id, &world::Lot::id);
        return it != lots.end() ? i18n::placeText(*it, "name") : id;
    };
    const auto clearResidentDate = [&](const std::string& contact) {
        auto& people = save_["world"]["people"];
        if (!people.is_array()) return;
        for (auto& p : people) {
            if (p.value("uid", std::string()) == contact && p.contains("world") && p["world"].is_object()) p["world"].erase("appointment");
        }
    };
    // Rendez-vous : tenus si l'invité est ici, sur le lieu, à l'heure ; manqués passé le délai ; invitations restées
    // sans réponse expirées.
    const auto here = [&](const std::string& owner, const std::string& lot) {
        if (lot != lotId_) return false;
        for (size_t i = 0; i < live_->count(); ++i) {
            if (live_->uid(i) == owner) return live_->present(i);
        }
        return false;
    };
    bool changed = false;
    for (const sim::RelationEvent& e : relations.settle(tuning, live_->social(), minute, here)) {
        const std::string member = firstName(save_, e.a), contact = firstName(save_, e.b);
        const std::string place = placeName(e.appointment.lot);
        clearResidentDate(e.b);
        if (e.kind == "kept") {
            if (const sim::MemoryKind* k = tuning.memory("outing"); k && !k->moodlet.empty()) live_->addMoodlet(k->moodlet, member);
            say(i18n::tr("relations.toast.kept", {{"name", member}, {"other", contact}, {"place", place}}));
            palabreEvent(e.a, "event_fun", {{"event", i18n::tr("relations.post_outing", {{"other", contact}, {"place", place}})}}, 0.5f);
        } else if (e.kind == "missed") {
            messenger_.post(e.a, e.b, std::string(), "msg.stood_up", {{"place", place}}, minute, false);
            say(i18n::tr("relations.toast.missed", {{"name", member}, {"other", contact}, {"place", place}}));
        }
        changed = true;
    }
    // Une fois par heure de jeu : invitations des amis, conjoint inquiet.
    const long long hourIndex = minute / 60;
    // L'heure déjà vécue est notée dans la partie : recharger ne redonne pas une chance d'invitation la même heure.
    auto& state = save_["relations"];
    if (!state.is_object()) state = nlohmann::json::object();
    if (hourIndex != state.value("hour", -1LL)) {
        state["hour"] = hourIndex;
        // Sorties possibles : les lieux des activités prévues (world_life.xml), avec leurs heures d'ouverture.
        std::vector<sim::Relations::Place> places;
        for (const std::string& id : tuning.activities) {
            if (const sim::WorldActivity* act = worldLife_.find(id)) {
                for (const std::string& lot : act->lots) places.push_back({id, lot, act->open, act->close});
            }
        }
        // Les amis de la ville (habitants rencontrés) de chaque membre en âge de sortir.
        const auto& people = save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array());
        for (const auto& m : save_.value("sims", nlohmann::json::array())) {
            const std::string uid = m.value("uid", std::string());
            const std::string age = m.value("age", std::string());
            if (uid.empty() || age == "baby" || age == "child") continue;
            std::vector<sim::Relations::Candidate> friends;
            for (const auto& p : people) {
                const std::string other = p.value("uid", std::string());
                if (const sim::Bond* b = live_->social().find(uid, other); b && b->friendship > 0.0f) friends.push_back({other, b->friendship});
            }
            const auto invite = relations.maybeInvite(tuning, uid, friends, places, minute, msgRng_);
            if (!invite) continue;
            const std::string place = placeName(invite->lot);
            messenger_.post(uid, invite->contact, "outing_invite", "msg.outing_invite",
                            {{"place", place}, {"hour", std::to_string(invite->hour)}, {"what", i18n::tr("world.activity." + invite->activity)}},
                            minute, true);
            say(i18n::tr("relations.toast.invited", {{"name", firstName(save_, invite->contact)}, {"other", m.value("first_name", std::string())},
                                                     {"place", place}, {"hour", std::to_string(invite->hour)}}));
            AFL_INFO("Relations : {} invite {} à {} à {} h", invite->contact, uid, invite->lot, invite->hour);
            changed = true;
        }
        // Passé l'heure tardive, dehors alors que son conjoint est à la maison : il reçoit un message inquiet (une fois
        // par soir).
        const long long day = time_->clock().day();
        const std::string homeLot = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
        if (time_->clock().hour() == tuning.lateHour && !homeLot.empty()) {
            std::vector<sim::Relation> links;
            for (const auto& r : save_.value("relationships", nlohmann::json::array())) {
                links.push_back({r.value("from", 0), r.value("to", 0), r.value("type", std::string())});
            }
            const auto& members = save_["sims"];
            const auto placeOf = [&](const nlohmann::json& m) {
                const std::string p = m.value("place", std::string());
                return p.empty() ? lotId_ : p;
            };
            for (size_t i = 0; i < members.size(); ++i) {
                const auto& out = members[i];
                if (placeOf(out) == homeLot || out.value("at_work", false) || out.value("worried_day", 0LL) == day) continue;
                for (size_t j = 0; j < members.size(); ++j) {
                    const std::string link = sim::FamilyRules::current(static_cast<int>(i), static_cast<int>(j), links);
                    if (i == j || (link != "spouse" && link != "partner" && link != "fiance")) continue;
                    if (placeOf(members[j]) != homeLot || members[j].value("at_work", false)) continue;
                    messageEvents_[out.value("uid", std::string())].push_back("late_out");
                    live_->addMoodlet("worried_partner", members[j].value("first_name", std::string()));
                    save_["sims"][i]["worried_day"] = day;
                    break;
                }
            }
        }
    }
    if (changed) {
        save_["messages"] = messenger_.toJson();
        updateBell();
        if (relationsOpen_) refreshRelations();
    }
}

void LotScreen::answerInvitation(const std::string& owner, const std::string& contact, bool accept) {
    if (!time_ || !city_) return;
    sim::Relations relations(save_);
    const auto invite = relations.pendingFrom(owner, contact);
    if (!invite || !relations.answer(invite->id, accept)) return;
    const auto& lots = city_->neighborhood().lots;
    const auto it = std::ranges::find(lots, invite->lot, &world::Lot::id);
    const std::string place = it != lots.end() ? i18n::placeText(*it, "name") : invite->lot;
    if (!accept) return;
    // Rendez-vous noté : l'ami y sera (sim/WorldLife le conduit sur le lieu pour l'heure dite).
    auto& people = save_["world"]["people"];
    if (people.is_array()) {
        for (auto& p : people) {
            if (p.value("uid", std::string()) != contact) continue;
            p["world"]["appointment"] = {{"lot", invite->lot}, {"activity", invite->activity}, {"from", invite->start() - 30},
                                         {"until", invite->start() + live_->relationsTuning().window}};
        }
    }
    say(i18n::tr("relations.toast.accepted", {{"other", firstName(save_, contact)}, {"place", place}, {"hour", std::to_string(invite->hour)}}));
}

} // namespace afl::game
