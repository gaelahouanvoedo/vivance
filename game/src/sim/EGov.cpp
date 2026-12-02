#include "EGov.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

#include <pugixml.hpp>

#include "Ledger.hpp"

namespace afl::game::sim {
namespace {

constexpr long long kMinutesPerDay = 24 * 60;

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text ? text : "");
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

nlohmann::json& state(nlohmann::json& save) {
    auto& e = save["egov"];
    if (!e.is_object()) e = nlohmann::json::object();
    return e;
}

std::string number(nlohmann::json& save, const EGovTuning& tuning) {
    auto& e = state(save);
    const long long n = e.value("next", 1LL);
    e["next"] = n + 1;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s-%06lld", tuning.prefix.c_str(), n);
    return buf;
}

// Carte d'identité et certificat de résidence : aussi là où Monéo les lit (crédit).
void mirrorToBank(nlohmann::json& save, const std::string& uid, const std::string& doc, long long day) {
    if (doc != "id_card" && doc != "residence") return;
    auto& bank = save["bank"];
    if (!bank.is_object()) bank = nlohmann::json::object();
    if (!bank[uid].is_object()) bank[uid] = nlohmann::json::object();
    bank[uid]["docs"][doc] = {{"requested_day", day}, {"ready_day", day}};
}

} // namespace

const Procedure* EGovTuning::procedure(const std::string& id) const {
    const auto it = std::ranges::find(procedures, id, &Procedure::id);
    return it != procedures.end() ? &*it : nullptr;
}

const Procedure* EGovTuning::forDocument(const std::string& doc) const {
    const auto it = std::ranges::find(procedures, doc, &Procedure::doc);
    return it != procedures.end() ? &*it : nullptr;
}

EGovTuning EGovTuning::load(const std::filesystem::path& file) {
    EGovTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto root = doc.child("EGov");
    t.prefix = root.attribute("prefix").as_string(t.prefix.c_str());
    for (auto p : root.children("Procedure")) {
        t.procedures.push_back({p.attribute("id").as_string(), p.attribute("theme").as_string(), p.attribute("icon").as_string("e0e6"),
                                p.attribute("doc").as_string(), p.attribute("fee").as_llong(), std::max(1, p.attribute("hours").as_int(24)),
                                words(p.attribute("ages").as_string()), p.attribute("needs_doc").as_string(), p.attribute("requires").as_string(),
                                std::max(0, p.attribute("valid_days").as_int(0))});
    }
    return t;
}

nlohmann::json documentOf(const nlohmann::json& save, const std::string& uid, const std::string& doc) {
    return save.value("egov", nlohmann::json::object()).value("docs", nlohmann::json::object()).value(uid, nlohmann::json::object())
        .value(doc, nlohmann::json::object());
}

bool hasDocument(const nlohmann::json& save, const std::string& uid, const std::string& doc, long long day) {
    const auto d = documentOf(save, uid, doc);
    if (d.empty()) return false;
    const long long expires = d.value("expires_day", 0LL);
    return expires == 0 || day < expires;
}

std::string requestState(const nlohmann::json& request, long long minute) {
    if (request.value("state", std::string()) == "ready") return "ready";
    return minute - request.value("submitted", 0LL) < 60 ? "submitted" : "processing";
}

RequestResult submitRequest(nlohmann::json& save, const EGovTuning& tuning, const Applicant& who, const std::string& proc,
                            long long minute, const std::string& payer) {
    const Procedure* p = tuning.procedure(proc);
    if (!p) return RequestResult::Unknown;
    const long long day = minute / kMinutesPerDay + 1;
    if (!p->ages.empty() && std::ranges::find(p->ages, who.age) == p->ages.end()) return RequestResult::WrongAge;
    if (hasDocument(save, who.uid, p->doc, day)) return RequestResult::AlreadyValid;
    for (const auto& r : save.value("egov", nlohmann::json::object()).value("requests", nlohmann::json::array())) {
        if (r.value("uid", std::string()) == who.uid && r.value("proc", std::string()) == proc && r.value("state", std::string()) != "ready") {
            return RequestResult::AlreadyPending;
        }
    }
    if (!p->needsDoc.empty() && !hasDocument(save, who.uid, p->needsDoc, day)) return RequestResult::NeedsDocument;
    if (p->condition == "home" && !who.hasHome) return RequestResult::NeedsHome;
    if (p->condition == "married" && !who.married) return RequestResult::NotMarried;
    const std::string no = number(save, tuning);
    if (p->fee > 0 && applyTransaction(save, {"egov-" + no, "papiers", "eGov : " + proc + " (" + no + ")", "mairie", -p->fee, payer.empty() ? who.uid : payer}) !=
                          LedgerResult::Applied) {
        state(save)["next"] = state(save).value("next", 2LL) - 1;   // numéro rendu : rien n'est déposé
        return RequestResult::InsufficientFunds;
    }
    auto& list = state(save)["requests"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back({{"no", no}, {"uid", who.uid}, {"proc", proc}, {"submitted", minute}, {"ready_at", minute + p->hours * 60LL}, {"state", "submitted"}});
    return RequestResult::Submitted;
}

std::vector<nlohmann::json> processRequests(nlohmann::json& save, const EGovTuning& tuning, long long minute) {
    std::vector<nlohmann::json> out;
    if (!save.contains("egov") || !save["egov"].contains("requests")) return out;
    for (auto& r : save["egov"]["requests"]) {
        if (r.value("state", std::string()) == "ready" || minute < r.value("ready_at", 0LL)) continue;
        const Procedure* p = tuning.procedure(r.value("proc", std::string()));
        r["state"] = "ready";
        if (!p) continue;
        const long long day = r.value("ready_at", minute) / kMinutesPerDay + 1;
        const std::string uid = r.value("uid", std::string());
        state(save)["docs"][uid][p->doc] = {{"no", r.value("no", std::string())}, {"issued_day", day},
                                            {"expires_day", p->validDays > 0 ? day + p->validDays : 0LL}};
        mirrorToBank(save, uid, p->doc, day);
        out.push_back(r);
    }
    return out;
}

void importBankDocuments(nlohmann::json& save, const EGovTuning& tuning) {
    if (!save.contains("bank") || !save["bank"].is_object()) return;
    std::vector<std::pair<std::string, std::string>> found;
    for (const auto& [uid, s] : save["bank"].items()) {
        if (!s.is_object() || !s.contains("docs") || !s["docs"].is_object()) continue;
        for (const auto& [doc, d] : s["docs"].items()) {
            if (documentOf(save, uid, doc).empty() && tuning.forDocument(doc)) found.emplace_back(uid, doc);
        }
    }
    for (const auto& [uid, doc] : found) {
        const long long day = save["bank"][uid]["docs"][doc].value("ready_day", 1LL);
        state(save)["docs"][uid][doc] = {{"no", number(save, tuning)}, {"issued_day", day}, {"expires_day", 0LL}};
    }
}

} // namespace afl::game::sim
