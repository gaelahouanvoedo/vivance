// Travail sur place (sim/Shift, careers.xml OnSite) : sur son lieu de travail pendant ses heures, le personnage de la
// famille reprend le poste d'un membre du personnel (LiveMode::takePost) et fait le vrai travail du lieu, de lui-même
// (live/Service.cpp : il prend les commandes des clients assis, porte les assiettes du comptoir aux tables, débarrasse).
// Le panneau « Au travail » montre l'état réel du service (chaque client, où en est sa commande, depuis combien de temps
// il attend, les tables sales) ; « D'abord » fait passer une table en premier. Chaque client servi par lui fait sa
// journée et lui laisse un pourboire selon son attente ; un client parti sans être servi la fait baisser.
// Option « Le suivre au travail » (appli Emploi) : à l'heure du départ, le jeu part avec lui (Cab, ou la voiture du foyer).
#include <algorithm>

#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "afl/core/Log.hpp"
#include "i18n/Localization.hpp"
#include "live/LiveMode.hpp"
#include "sim/Household.hpp"
#include "sim/Ledger.hpp"
#include "sim/Shift.hpp"

#include <RmlUi/Core.h>

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {

namespace {
nlohmann::json* memberByUid(nlohmann::json& save, const std::string& uid) {
    if (!save.contains("sims") || !save["sims"].is_array()) return nullptr;
    for (auto& m : save["sims"]) {
        if (m.value("uid", std::string()) == uid) return &m;
    }
    return nullptr;
}

std::string firstArg(const Rml::VariantList& args) { return args.empty() ? std::string() : args[0].Get<Rml::String>(); }
} // namespace

void LotScreen::bindShift(Rml::DataModelConstructor& model) {
    if (auto row = model.RegisterStruct<ShiftRow>()) {
        row.RegisterMember("id", &ShiftRow::id);
        row.RegisterMember("icon", &ShiftRow::icon);
        row.RegisterMember("text", &ShiftRow::text);
        row.RegisterMember("left", &ShiftRow::left);
        row.RegisterMember("urgent", &ShiftRow::urgent);
        row.RegisterMember("ordered", &ShiftRow::ordered);
    }
    model.RegisterArray<std::vector<ShiftRow>>();
    model.Bind("shift_open", &shiftOpen_);
    model.Bind("shift_rows", &shiftRows_);
    model.Bind("shift_title", &shiftTitle_);
    model.Bind("shift_stats", &shiftStats_);
    model.Bind("shift_worker", &shiftWorker_);
    model.BindEventCallback("shift_go", AFL_EVENT { shiftGo(firstArg(args)); });
    model.BindEventCallback("job_follow", AFL_EVENT {
        (void)args;
        if (!live_) return;
        auto& member = save_["sims"][live_->member(live_->selected())];
        const sim::Career* job = careers_.find(member.value("job", std::string()));
        if (!job || !job->onSite) return;
        const bool follow = !member["career"].value("follow", false);
        member["career"]["follow"] = follow;
        say(i18n::tr(follow ? "shift.toast.follow_on" : "shift.toast.follow_off", {{"name", live_->name(live_->selected())}}));
        refreshJobsApp();
    });
}

void LotScreen::tickShifts() {
    if (!live_ || !time_) return;
    const long long now = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    // Ce que le service vient de vivre : repas payés (pourboires), clients partis sans être servis.
    for (const auto& e : live_->takeServiceEvents()) {
        nlohmann::json* worker = memberByUid(save_, e.staff);
        const sim::Career* job = worker ? careers_.find(worker->value("job", std::string())) : nullptr;
        const bool onDuty = worker && job && job->onSite && sim::onShift(*worker, day, lotId_);
        // Le pourboire d'un habitant sort de sa poche (sa fortune) ; celui de la famille est déjà payé sur son compte.
        if (e.kind == "paid" && e.tip > 0 && e.customer.rfind("hab-", 0) == 0 && save_.contains("world")) {
            for (auto& p : save_["world"]["people"]) {
                if (p.value("uid", std::string()) == e.customer) p["money"] = std::max(0LL, p.value("money", 0LL) - e.tip);
            }
        }
        if (!onDuty) continue;
        const std::string name = worker->value("first_name", std::string());
        if (e.kind == "paid") {
            if (e.tip > 0) {
                sim::applyTransaction(save_, {"pourboire-" + e.customer + "-" + std::to_string(now), "pourboire",
                                              i18n::tr("shift.tip_label", {{"job", i18n::tr("career." + job->id + ".name")}}), lotId_, e.tip, e.staff});
                fundsLabel_ = game_.economy().format(funds());
            }
            sim::recordServed(*worker, *job->onSite, e.tip);
            say(e.tip > 0 ? i18n::tr("shift.toast.tip", {{"name", name}, {"amount", game_.economy().format(e.tip)}})
                          : i18n::tr("shift.toast.served", {{"name", name}}));
        } else if (e.kind == "left") {
            sim::recordLost(*worker, *job->onSite);
            say(i18n::tr("shift.toast.lost", {{"name", name}, {"customer", live_->displayName(e.customer)}}));
        }
    }
    if (now == shiftMinute_) return;
    shiftMinute_ = now;
    const int minuteOfDay = static_cast<int>(now % (24 * 60));
    for (auto& m : save_["sims"]) {
        const std::string uid = m.value("uid", std::string());
        const sim::Career* job = careers_.find(m.value("job", std::string()));
        if (!job || !job->onSite) continue;
        bool here = false;
        for (size_t i = 0; i < live_->count(); ++i) {
            if (live_->uid(i) == uid) here = live_->present(i);
        }
        // Pas (ou plus) au service ici : le personnel reprend son poste.
        if (job->place != lotId_ || !here || !m.value("at_work", false)) {
            if (live_->hasPost(uid)) live_->leavePost(uid);
            continue;
        }
        const sim::Career::OnSite& site = *job->onSite;
        if (!sim::onShift(m, day, lotId_)) {
            const auto& career = m["career"];
            const bool servedToday = career.contains("shift") && career["shift"].is_object() && career["shift"].value("day", -1LL) == day;
            if (servedToday) continue;   // journée déjà comptée (ou jouée ailleurs)
            const int late = std::max(0, minuteOfDay - (job->startHour * 60 + job->startMinute));
            sim::startShift(m, day, lotId_, now, late, site);
            const std::string name = m.value("first_name", std::string());
            say(late >= 10 ? i18n::tr("shift.toast.late", {{"name", name}, {"minutes", std::to_string(late)}})
                           : i18n::tr("shift.toast.start", {{"name", name}}));
            AFL_INFO("Travail sur place : {} prend son poste {} ({} min de retard)", name, site.slot, late);
        }
        if (!live_->hasPost(uid) && !live_->takePost(uid, site.slot, site.anim)) {
            AFL_WARN("Travail sur place : poste {} absent du lieu {}", site.slot, lotId_);
        }
    }
    refreshShift();
}

void LotScreen::refreshShift() {
    shiftRows_.clear();
    shiftOpen_ = false;
    if (live_ && time_) {
        const long long now = time_->clock().totalMinutes();
        const long long day = time_->clock().day();
        // Le personnage choisi s'il est au service ici, sinon le premier qui l'est.
        const nlohmann::json* worker = nullptr;
        const std::string chosen = live_->count() > 0 ? live_->uid(live_->selected()) : std::string();
        for (const auto& m : save_["sims"]) {
            if (!sim::onShift(m, day, lotId_)) continue;
            if (!worker || m.value("uid", std::string()) == chosen) worker = &m;
        }
        const sim::Career* job = worker ? careers_.find(worker->value("job", std::string())) : nullptr;
        if (worker && job && job->onSite) {
            const nlohmann::json& m = *worker;
            shiftOpen_ = true;
            shiftWorker_ = m.value("uid", std::string());
            shiftTitle_ = i18n::tr("shift.title", {{"name", m.value("first_name", std::string())}, {"job", i18n::tr("career." + job->id + ".name")}});
            const sim::ShiftSummary s = sim::shiftSummary(m);
            const int gain = static_cast<int>(std::lround(s.gain));
            shiftStats_ = i18n::tr("shift.stats", {{"done", std::to_string(s.served)}, {"missed", std::to_string(s.lost)},
                                                   {"tips", game_.economy().format(s.tips)}, {"perf", (gain >= 0 ? "+" : "") + std::to_string(gain)}});
            // L'état réel du service : chaque client et où en est sa commande, les tables sales.
            const int patience = live_->servicePatience();
            for (const auto& t : live_->serviceTickets()) {
                ShiftRow row;
                row.id = std::to_string(t.id);
                const std::string who = live_->displayName(t.customer);
                const std::string dish = i18n::tr("food." + t.dish);
                row.icon = iconChar(t.state == "dirty" || t.state == "clearing" ? "e4a6" : t.state == "eating" ? "e262" : "e4c2");
                row.text = i18n::tr("shift.state." + t.state, {{"name", who}, {"dish", dish}});
                if (t.state == "waiting" || t.state == "cooking" || t.state == "ready" || t.state == "carried") {
                    const long long left = std::max(0LL, t.created + patience - now);
                    row.left = i18n::tr("shift.left", {{"minutes", std::to_string(left)}});
                    row.urgent = left * 4 < patience;
                }
                row.ordered = !t.staff.empty();   // quelqu'un s'en occupe déjà
                // On ne peut faire passer en premier que ce qui attend un serveur.
                if (t.state != "waiting" && t.state != "ready" && t.state != "dirty") row.ordered = true;
                shiftRows_.push_back(std::move(row));
            }
        }
    }
    if (model_) {
        for (const char* v : {"shift_open", "shift_rows", "shift_title", "shift_stats", "shift_worker"}) model_.DirtyVariable(v);
    }
}

void LotScreen::shiftGo(const std::string& ticket) {
    if (!live_ || shiftWorker_.empty() || ticket.empty()) return;
    live_->servicePriority(shiftWorker_, std::atoi(ticket.c_str()));
    say(i18n::tr("shift.toast.priority", {{"name", live_->displayName(shiftWorker_)}}));
}

void LotScreen::shiftDayEnd(const std::string& uid, const std::string& name) {
    const nlohmann::json* m = memberByUid(save_, uid);
    if (!m || !time_) return;
    const auto career = m->value("career", nlohmann::json::object());
    const auto shift = career.value("shift", nlohmann::json::object());
    if (shift.value("day", -1LL) != time_->clock().day() || shift.value("lot", std::string()) != lotId_) return;
    const sim::ShiftSummary s = sim::shiftSummary(*m);
    const int gain = static_cast<int>(std::lround(s.gain));
    say(i18n::tr("shift.toast.day_end", {{"name", name}, {"done", std::to_string(s.served)}, {"missed", std::to_string(s.lost)},
                                         {"tips", game_.economy().format(s.tips)}, {"perf", (gain >= 0 ? "+" : "") + std::to_string(gain)}}));
    if (live_) live_->leavePost(uid);
    refreshShift();
}

bool LotScreen::followToWork(const std::string& uid) {
    if (!live_ || !city_ || taxiRide_) return false;
    const nlohmann::json* m = memberByUid(save_, uid);
    if (!m) return false;
    const sim::Career* job = careers_.find(m->value("job", std::string()));
    if (!job || !job->onSite || job->place == lotId_ || !m->value("career", nlohmann::json::object()).value("follow", false)) return false;
    int index = -1;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) == uid && live_->present(i) && !live_->outside(i)) index = static_cast<int>(i);
    }
    if (index < 0) return false;
    // Il part seul, avec la voiture du foyer si elle est garée ici (sinon une course Cab), comme si le joueur l'avait commandée.
    live_->select(static_cast<size_t>(index));
    companions_.clear();
    rideDestination_ = job->place;
    if (sim::drivableCarAt(save_, lotId_) >= 0) save_["pending_ride_class"] = kOwnCar;
    say(i18n::tr("shift.toast.follow_leave", {{"name", m->value("first_name", std::string())}}));
    departRide();
    if (!taxiRide_ || std::ranges::find(taxiRide_->riders, uid) == taxiRide_->riders.end()) return false;
    refreshLive();
    return true;
}

} // namespace afl::game
