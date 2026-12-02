// eGov, le portail des démarches de Lilas-sur-Mer : catalogue des démarches (pour soi ou un membre de la famille), suivi
// des demandes (numéro de dossier, état, échéance), documents délivrés. Logique : sim/EGov, tuning data/tuning/egov.xml.
#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "live/LiveMode.hpp"
#include "sim/EGov.hpp"
#include "sim/Ledger.hpp"
#include "sim/LifeApps.hpp"
#include "sim/Ventures.hpp"

#include <algorithm>

namespace afl::game {
namespace {

std::string hourText(long long minute) {
    const long long day = minute / (24 * 60) + 1;
    const int h = static_cast<int>((minute / 60) % 24);
    return i18n::tr("egov.when", {{"day", std::to_string(day)}, {"hour", std::to_string(h)}});
}

} // namespace

bool LotScreen::hasIdCard(const std::string& uid) const {
    return time_ && sim::hasDocument(save_, uid, "id_card", time_->clock().day());
}

void LotScreen::tickEGov() {
    if (!time_ || !live_) return;
    for (const auto& r : sim::processRequests(save_, egovTuning_, time_->clock().totalMinutes())) {
        std::string name;
        for (const auto& m : save_.value("sims", nlohmann::json::array())) {
            if (m.value("uid", std::string()) == r.value("uid", std::string())) name = m.value("first_name", std::string());
        }
        say(i18n::tr("egov.ready", {{"name", name}, {"proc", i18n::tr("egov.proc." + r.value("proc", std::string()))}, {"no", r.value("no", std::string())}}));
    }
}

void LotScreen::refreshEGov() {
    appRows_.clear();
    appRows2_.clear();
    appRows3_.clear();
    appChips3_.clear();
    appNote_.clear();
    if (!time_ || !live_) return;
    if (appTab_.empty()) appTab_ = "procs";
    const auto& eco = game_.economy();
    const long long minute = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    // Pour qui : la personne choisie (vous par défaut), ou un autre membre de la famille.
    if (appSel_.empty()) appSel_ = actorUid();
    std::map<std::string, std::string> names;
    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
        const std::string uid = m.value("uid", std::string());
        names[uid] = m.value("first_name", std::string());
        if (m.value("age", std::string()) == "baby") continue;
        appChips3_.push_back({uid, m.value("first_name", std::string()), uid == appSel_});
    }
    // ---------------------------------------------------------- Démarches
    for (const sim::Procedure& p : egovTuning_.procedures) {
        bool pending = false;
        for (const auto& r : save_.value("egov", nlohmann::json::object()).value("requests", nlohmann::json::array())) {
            pending |= r.value("uid", std::string()) == appSel_ && r.value("proc", std::string()) == p.id && r.value("state", std::string()) != "ready";
        }
        const bool have = sim::hasDocument(save_, appSel_, p.doc, day);
        std::string detail = i18n::tr("egov.proc." + p.id + ".desc") + " · " + i18n::tr("egov.delay", {{"hours", std::to_string(p.hours)}});
        if (!p.needsDoc.empty()) {
            const sim::Procedure* before = egovTuning_.forDocument(p.needsDoc);
            detail += " · " + i18n::tr("egov.needs", {{"doc", i18n::tr("egov.proc." + (before ? before->id : p.needsDoc))}});
        }
        appRows_.push_back({p.id, iconChar(p.icon), i18n::tr("egov.proc." + p.id), detail, p.fee > 0 ? eco.format(p.fee) : i18n::tr("egov.free"),
                            i18n::tr(have ? "egov.have" : pending ? "egov.pending" : "egov.request"), i18n::tr("egov.theme." + p.theme), {}, have || pending});
    }
    // ---------------------------------------------------------- Mes demandes (les plus récentes d'abord)
    const auto requests = save_.value("egov", nlohmann::json::object()).value("requests", nlohmann::json::array());
    for (auto it = requests.rbegin(); it != requests.rend(); ++it) {
        const auto& r = *it;
        const std::string state = sim::requestState(r, minute);
        const std::string who = names[r.value("uid", std::string())];
        appRows2_.push_back({r.value("no", std::string()), iconChar(state == "ready" ? "e182" : "e19a"),
                             i18n::tr("egov.proc." + r.value("proc", std::string())) + " · " + who,
                             state == "ready" ? i18n::tr("egov.issued_at", {{"when", hourText(r.value("ready_at", 0LL))}})
                                              : i18n::tr("egov.expected", {{"when", hourText(r.value("ready_at", 0LL))}}),
                             r.value("no", std::string()), i18n::tr("egov.state." + state), state, {}, state == "ready"});
    }
    // ---------------------------------------------------------- Mes documents
    const auto docs = save_.value("egov", nlohmann::json::object()).value("docs", nlohmann::json::object());
    for (const auto& [uid, list] : docs.items()) {
        if (!names.contains(uid)) continue;
        for (const auto& [doc, d] : list.items()) {
            const sim::Procedure* p = egovTuning_.forDocument(doc);
            const long long expires = d.value("expires_day", 0LL);
            const bool valid = expires == 0 || day < expires;
            appRows3_.push_back({doc, iconChar(p ? p->icon : "e0e6"), i18n::tr("egov.doc." + doc) + " · " + names[uid],
                                 i18n::tr("egov.doc_line", {{"no", d.value("no", std::string())}, {"day", std::to_string(d.value("issued_day", 0LL))}}) +
                                     (expires > 0 ? " · " + i18n::tr(valid ? "egov.valid_until" : "egov.expired", {{"day", std::to_string(expires)}}) : std::string()),
                                 {}, i18n::tr(valid ? "egov.valid" : "egov.expired_short"), {}, {}, valid});
        }
    }
    appNote_ = i18n::tr("egov.for", {{"name", names[appSel_]}});
    // Trésorerie de la ville : ce qu'elle reçoit (taxes, factures, loyers, papiers) moins ce qu'elle paie (salaires
    // publics, pensions, coupons) ; négative, c'est sa dette.
    appValue_ = i18n::tr("egov.treasury", {{"amount", eco.format(sim::cityTreasury(save_))}});
    if (model_) {
        for (const char* v : {"app_tab", "app_sel", "app_rows", "app_rows2", "app_rows3", "app_chips3", "app_note", "app_flag", "app_value"}) model_.DirtyVariable(v);
    }
}

void LotScreen::egovAction(const std::string& action, const std::string& a) {
    if (!time_ || !live_) return;
    const auto& eco = game_.economy();
    if (action == "egov_who") {
        appSel_ = a;
    } else if (action == "egov_request") {
        nlohmann::json member;
        for (const auto& m : save_.value("sims", nlohmann::json::array())) {
            if (m.value("uid", std::string()) == appSel_) member = m;
        }
        if (member.empty()) return;
        // Marié : un mariage enregistré (Crushy) ou un conjoint dans la famille.
        const std::string stage = sim::romanceStage(save_, appSel_);
        bool married = stage == "married" || stage == "together";
        const auto sims = save_.value("sims", nlohmann::json::array());
        for (const auto& rel : save_.value("relationships", nlohmann::json::array())) {
            if (rel.value("type", std::string()) != "spouse") continue;
            for (const char* side : {"from", "to"}) {
                const int i = rel.value(side, -1);
                if (i >= 0 && static_cast<size_t>(i) < sims.size() && sims[static_cast<size_t>(i)].value("uid", std::string()) == appSel_) married = true;
            }
        }
        const sim::Applicant who{appSel_, member.value("age", std::string()), hasHomeLot(), married};
        // Les frais : payés par le demandeur s'il a un compte, sinon par celui qui fait la démarche (pour un enfant).
        const std::string payer = sim::accountKind(who.age) == sim::AccountKind::Bank ? appSel_ : actorUid();
        const auto r = sim::submitRequest(save_, egovTuning_, who, a, time_->clock().totalMinutes(), payer);
        static const char* kKeys[] = {"egov.submitted", "egov.already_valid", "egov.already_pending", "egov.wrong_age", "egov.needs_doc",
                                      "egov.needs_home", "egov.not_married", "phone.not_enough", "egov.unknown"};
        std::string no;
        const auto requests = save_.value("egov", nlohmann::json::object()).value("requests", nlohmann::json::array());
        if (!requests.empty()) no = requests.back().value("no", std::string());
        const sim::Procedure* p = egovTuning_.procedure(a);
        say(i18n::tr(kKeys[static_cast<int>(r)], {{"name", member.value("first_name", std::string())}, {"no", no},
                                                  {"proc", i18n::tr("egov.proc." + a)}, {"hours", std::to_string(p ? p->hours : 0)},
                                                  {"doc", p && !p->needsDoc.empty() ? i18n::tr("egov.doc." + p->needsDoc) : std::string()}}));
        if (r == sim::RequestResult::Submitted) appTab_ = "requests";
    } else {
        return;
    }
    fundsLabel_ = eco.format(funds());
    storeLive();
    game_.saves().write(save_);
    refreshPhone();
    refresh();
}

void LotScreen::retireOldFeatures() {
    // Comptoir (gestion d'entreprise) et personnel de maison ne font plus partie du jeu : une entreprise encore ouverte
    // est rachetée à sa valeur (versée à son propriétaire, une seule fois) ; le personnel engagé s'en va.
    if (save_.contains("companies") && save_["companies"].is_array()) {
        for (const auto& c : save_["companies"]) {
            if (c.value("closed", false)) continue;
            const long long value = sim::companyValue(c, businessTuning_);
            const std::string owner = c.value("owner", std::string());
            if (value > 0 && !owner.empty()) {
                sim::applyTransaction(save_, {"rachat-entreprise-" + owner + "-" + c.value("name", std::string()), "revente",
                                              "Rachat de l'entreprise « " + c.value("name", std::string()) + " »", "", value, owner});
            }
        }
        save_.erase("companies");
    }
    save_.erase("staff");
}

} // namespace afl::game
