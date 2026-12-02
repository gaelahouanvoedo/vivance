#include "sim/LifeApps.hpp"

#include "sim/Ledger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <sstream>
#include <stdexcept>

#include <pugixml.hpp>

namespace afl::game::sim {
namespace {
pugi::xml_node rootOf(pugi::xml_document& doc, const std::filesystem::path& file, const char* name) {
    if (!doc.load_file(file.c_str())) throw std::runtime_error(std::string("Tuning illisible ") + file.string());
    return doc.child(name);
}
nlohmann::json& node(nlohmann::json& parent, const std::string& key) {
    auto& n = parent[key];
    if (!n.is_object()) n = nlohmann::json::object();
    return n;
}
} // namespace

// ================================================================== Santé
HealthTuning HealthTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    const auto r = rootOf(doc, file, "Health");
    HealthTuning t;
    t.consult = r.attribute("consult").as_llong(t.consult);
    t.consultInsured = r.attribute("consult_insured").as_llong(t.consultInsured);
    t.insurance = r.attribute("insurance").as_llong(t.insurance);
    t.sportGoal = r.attribute("sport_goal").as_int(t.sportGoal);
    for (auto s : r.children("Sport")) t.sport[s.attribute("action").as_string()] = s.attribute("minutes").as_int(20);
    for (auto i : r.children("Incident")) t.incidents.push_back(i.attribute("moodlet").as_string());
    return t;
}

void logActivity(nlohmann::json& save, const std::string& uid, const std::string& action, long long day) {
    if (uid.empty() || action.empty()) return;
    auto& log = save["activity_log"][uid];
    if (!log.is_array()) log = nlohmann::json::array();
    log.push_back({{"action", action}, {"day", day}});
    if (log.size() > 80) log.erase(log.begin());
}

int sportMinutes(const nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, long long week) {
    int total = 0;
    const auto log = save.value("activity_log", nlohmann::json::object()).value(uid, nlohmann::json::array());
    for (const auto& e : log) {
        if ((e.value("day", 1LL) - 1) / 7 != week) continue;
        if (const auto it = tuning.sport.find(e.value("action", std::string())); it != tuning.sport.end()) total += it->second;
    }
    return total;
}

bool recordIncident(nlohmann::json& save, const std::string& uid, const std::string& kind, long long day) {
    auto& h = node(node(save, "health"), uid);
    auto& list = h["incidents"];
    if (!list.is_array()) list = nlohmann::json::array();
    for (const auto& i : list) {
        if (i.value("kind", std::string()) == kind && i.value("day", 0LL) == day) return false;
    }
    list.push_back({{"kind", kind}, {"day", day}, {"treated", false}});
    if (list.size() > 20) list.erase(list.begin());
    return true;
}

std::vector<nlohmann::json> openIncidents(const nlohmann::json& save, const std::string& uid) {
    std::vector<nlohmann::json> out;
    const auto h = save.value("health", nlohmann::json::object()).value(uid, nlohmann::json::object());
    for (const auto& i : h.value("incidents", nlohmann::json::array())) {
        if (!i.value("treated", false)) out.push_back(i);
    }
    return out;
}

bool insured(const nlohmann::json& save, const std::string& uid) {
    return save.value("health", nlohmann::json::object()).value(uid, nlohmann::json::object()).value("insured", false);
}

HealthResult setInsurance(nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, bool on, long long month, const std::string& txId) {
    auto& h = node(node(save, "health"), uid);
    if (h.value("insured", false) == on) return HealthResult::Already;
    if (on) {
        if (applyTransaction(save, {txId, "sante", "Assurance santé (premier mois)", "assurance", -tuning.insurance, uid}) != LedgerResult::Applied) {
            return HealthResult::InsufficientFunds;
        }
        h["insured_month"] = month;
    }
    h["insured"] = on;
    return HealthResult::Done;
}

std::vector<std::string> payHealthInsurance(nlohmann::json& save, const HealthTuning& tuning, long long month) {
    std::vector<std::string> stopped;
    if (!save.contains("health") || !save["health"].is_object()) return stopped;
    std::vector<std::string> uids;
    for (auto it = save["health"].begin(); it != save["health"].end(); ++it) uids.push_back(it.key());
    for (const std::string& uid : uids) {
        auto& h = save["health"][uid];
        if (!h.value("insured", false) || h.value("insured_month", 0LL) >= month) continue;
        if (applyTransaction(save, {"assurance-sante-" + uid + "-m" + std::to_string(month), "sante", "Assurance santé du mois", "assurance",
                                    -tuning.insurance, uid}) == LedgerResult::Applied) {
            h["insured_month"] = month;
        } else {
            h["insured"] = false;
            stopped.push_back(uid);
        }
    }
    return stopped;
}

long long consultFee(const nlohmann::json& save, const HealthTuning& tuning, const std::string& uid) {
    return insured(save, uid) ? tuning.consultInsured : tuning.consult;
}

HealthResult consult(nlohmann::json& save, const HealthTuning& tuning, const std::string& uid, long long day, const std::string& txId) {
    auto& h = node(node(save, "health"), uid);
    if (h.value("checkup_day", 0LL) == day && openIncidents(save, uid).empty()) return HealthResult::Already;
    if (applyTransaction(save, {txId, "sante", "Consultation médicale", "medecin", -consultFee(save, tuning, uid), uid}) != LedgerResult::Applied) {
        return HealthResult::InsufficientFunds;
    }
    auto& hh = save["health"][uid];
    hh["checkup_day"] = day;
    for (auto& i : hh["incidents"]) i["treated"] = true;
    return HealthResult::Done;
}

std::vector<std::string> healthAdvice(const std::map<std::string, float>& needs, int incidents) {
    std::vector<std::string> out;
    if (incidents > 0) out.push_back("doctor");
    const auto low = [&](const char* id, float limit) {
        const auto it = needs.find(id);
        return it != needs.end() && it->second < limit;
    };
    if (low("energy", 25)) out.push_back("sleep");
    if (low("hunger", 30)) out.push_back("eat");
    if (low("bladder", 25)) out.push_back("toilet");
    if (low("hygiene", 30)) out.push_back("shower");
    if (low("fun", 30)) out.push_back("fun");
    if (low("social", 30)) out.push_back("social");
    if (out.empty()) out.push_back("great");
    return out;
}

int healthScore(const std::map<std::string, float>& needs, int incidents) {
    if (needs.empty()) return 100;
    float sum = 0;
    for (const auto& [id, v] : needs) sum += v;
    return std::clamp(static_cast<int>(sum / static_cast<float>(needs.size())) - incidents * 15, 0, 100);
}

// ================================================================== Rencontres
DatingTuning DatingTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    const auto r = rootOf(doc, file, "Dating");
    DatingTuning t;
    t.coupleAt = r.attribute("couple_at").as_float(t.coupleAt);
    t.proposeAt = r.attribute("propose_at").as_float(t.proposeAt);
    t.weddingFee = r.attribute("wedding_fee").as_llong(t.weddingFee);
    t.anniversaryDays = r.attribute("anniversary_days").as_int(t.anniversaryDays);
    t.proposeCompat = r.attribute("propose_compat").as_int(t.proposeCompat);
    t.discoverAfter = std::max(1, r.attribute("discover_after").as_int(t.discoverAfter));
    if (const auto c = r.child("Crushy")) {
        t.answerMin = std::max(1LL, c.attribute("answer_min").as_llong(t.answerMin));
        t.answerMax = std::max(t.answerMin, c.attribute("answer_max").as_llong(t.answerMax));
        t.selectivityMin = std::clamp(c.attribute("selectivity_min").as_float(t.selectivityMin), 0.0f, 1.0f);
        t.selectivityMax = std::clamp(c.attribute("selectivity_max").as_float(t.selectivityMax), t.selectivityMin, 1.0f);
    }
    if (const auto c = r.child("Couples")) {
        t.single = std::clamp(c.attribute("single").as_float(t.single), 0.0f, 1.0f);
        t.unmarried = std::clamp(c.attribute("unmarried").as_float(t.unmarried), 0.0f, 1.0f);
        t.singleElder = std::clamp(c.attribute("single_elder").as_float(t.singleElder), 0.0f, 1.0f);
        t.unfaithful = std::clamp(c.attribute("unfaithful").as_float(t.unfaithful), 0.0f, 1.0f);
    }
    for (auto p : r.children("Place")) {
        t.places.push_back({p.attribute("lot").as_string(), p.attribute("kind").as_string(), p.attribute("icon").as_string("e2a8"),
                            p.attribute("cost").as_llong(), p.attribute("romance").as_float(10.0f)});
    }
    return t;
}

const DatePlace* DatingTuning::place(const std::string& lot) const {
    const auto it = std::ranges::find(places, lot, &DatePlace::lot);
    return it != places.end() ? &*it : nullptr;
}

int compatibility(const nlohmann::json& a, const nlohmann::json& b) {
    int score = 40;
    const auto list = [](const nlohmann::json& j, const char* k) {
        std::vector<std::string> out;
        if (const auto it = j.find(k); it != j.end() && it->is_array()) {
            for (const auto& x : *it) {
                if (x.is_string()) out.push_back(x.get<std::string>());
            }
        }
        return out;
    };
    const auto ta = list(a, "traits");
    const auto tb = list(b, "traits");
    for (const auto& t : ta) score += std::ranges::find(tb, t) != tb.end() ? 12 : 0;
    const auto obj = [](const nlohmann::json& j, const char* k) {
        const auto it = j.find(k);
        return it != j.end() && it->is_object() ? *it : nlohmann::json::object();
    };
    const auto pa = obj(a, "preferences");
    const auto pb = obj(b, "preferences");
    for (auto it = pa.begin(); it != pa.end(); ++it) {
        if (!pb.contains(it.key())) continue;
        score += pb[it.key()] == *it ? 6 : -6;
    }
    // (champs absents ou vides, « null » chez les habitants : rien)
    const auto text = [](const nlohmann::json& j, const char* k) {
        const auto it = j.find(k);
        return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    if (!text(a, "aspiration").empty() && text(a, "aspiration") == text(b, "aspiration")) score += 10;
    const auto h = std::hash<std::string>{}(a.value("uid", std::string()) + "|" + b.value("uid", std::string()));
    score += static_cast<int>(h % 31) - 10;
    return std::clamp(score, 5, 99);
}

std::string romanceStage(const nlohmann::json& save, const std::string& uid) {
    return save.value("romance", nlohmann::json::object()).value(uid, nlohmann::json::object()).value("stage", std::string());
}
std::string romancePartner(const nlohmann::json& save, const std::string& uid) {
    return save.value("romance", nlohmann::json::object()).value(uid, nlohmann::json::object()).value("partner", std::string());
}
bool takenBySomeoneElse(const nlohmann::json& save, const std::string& uid, const std::string& person) {
    const auto r = save.value("romance", nlohmann::json::object());
    for (auto it = r.begin(); it != r.end(); ++it) {
        if (it.key() != uid && it->value("partner", std::string()) == person && !it->value("stage", std::string()).empty()) return true;
    }
    return false;
}

bool proposeDate(nlohmann::json& save, const std::string& uid, const std::string& partner, const std::string& lot, long long day, int hour,
                 float friendship, float romance, int compat, float roll) {
    auto& r = node(node(save, "romance"), uid);
    const std::string current = r.value("partner", std::string());
    const std::string stage = r.value("stage", std::string());
    if (!current.empty() && current != partner && stage != "dating" && stage != "first_date") return false;   // fidèle
    const float chance = std::clamp(0.25f + friendship / 200.0f + romance / 150.0f + static_cast<float>(compat - 50) / 200.0f, 0.05f, 0.95f);
    if (roll >= chance) return false;
    // Nouvelle personne : d'abord un premier rendez-vous ; « on se fréquente » seulement s'il a plu.
    if (current != partner) r = {{"partner", partner}, {"stage", "first_date"}, {"since", day}, {"dates", 0}, {"anniversaries", 0}};
    r["date"] = {{"lot", lot}, {"day", day}, {"hour", hour}};
    return true;
}

nlohmann::json dateHere(nlohmann::json& save, const std::string& uid, const std::string& lot, long long day, int hour) {
    auto& r = node(node(save, "romance"), uid);
    const auto d = r.value("date", nlohmann::json::object());
    if (d.empty() || d.value("lot", std::string()) != lot || d.value("day", 0LL) != day || hour < d.value("hour", 0)) return nlohmann::json();
    r.erase("date");
    r["dates"] = r.value("dates", 0) + 1;
    return d;
}

std::string updateStage(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, float romance, long long day) {
    auto& r = node(node(save, "romance"), uid);
    if (r.value("stage", std::string()) == "dating" && romance >= tuning.coupleAt) {
        r["stage"] = "couple";
        r["since"] = day;
        r["anniversaries"] = 0;
        return "couple";
    }
    return {};
}

ProposalAnswer proposeMarriage(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, float romance, int compat,
                               const nlohmann::json* partner) {
    auto& r = node(node(save, "romance"), uid);
    if (r.value("stage", std::string()) != "couple") return ProposalAnswer::NotCouple;
    if (partner && coupleStatus(*partner) == "married" && partner->value("couple", nlohmann::json::object()).value("partner", std::string()) != uid) {
        r["cheater_known"] = true;   // il est déjà marié : la vérité éclate
        return ProposalAnswer::AlreadyMarried;
    }
    if (romance < tuning.proposeAt) return ProposalAnswer::NotYet;
    if (compat < tuning.proposeCompat) return ProposalAnswer::LowCompat;
    r["stage"] = "engaged";
    return ProposalAnswer::Yes;
}

// ================================================================== Crushy
namespace {
float stableRoll(const std::string& key) {
    return static_cast<float>(std::hash<std::string>{}(key) % 10000) / 10000.0f;
}
} // namespace

float selectivity(const DatingTuning& tuning, const nlohmann::json& person) {
    float s = tuning.selectivityMin + (tuning.selectivityMax - tuning.selectivityMin) * stableRoll("picky|" + person.value("uid", std::string()));
    if (const auto it = person.find("traits"); it != person.end() && it->is_array()) {
        for (const auto& t : *it) {
            if (t == "passionate" || t == "outgoing" || t == "carefree" || t == "party_animal") s -= 0.12f;   // ouverts
            if (t == "serious" || t == "ambitious" || t == "selfish" || t == "loner") s += 0.12f;            // exigeants
        }
    }
    return std::clamp(s, 0.0f, 1.0f);
}

std::string likeState(const nlohmann::json& save, const std::string& uid, const std::string& other) {
    return save.value("crushy", nlohmann::json::object()).value(uid, nlohmann::json::object()).value("likes", nlohmann::json::object())
        .value(other, nlohmann::json::object()).value("state", std::string());
}

long long matchedAt(const nlohmann::json& save, const std::string& uid, const std::string& other) {
    const auto l = save.value("crushy", nlohmann::json::object()).value(uid, nlohmann::json::object()).value("likes", nlohmann::json::object())
        .value(other, nlohmann::json::object());
    return l.value("state", std::string()) == "match" ? l.value("answer", 0LL) : -1;
}

bool like(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, const std::string& other, int compat, float picky,
          long long minute) {
    if (!likeState(save, uid, other).empty()) return false;
    const std::string key = uid + "|" + other + "|" + std::to_string(minute);
    const float chance = std::clamp(static_cast<float>(compat) / 100.0f * (1.5f - picky) - 0.1f, 0.03f, 0.95f);
    const long long span = tuning.answerMax - tuning.answerMin;
    const long long delay = tuning.answerMin + (span > 0 ? static_cast<long long>(stableRoll("delay|" + key) * static_cast<float>(span)) : 0);
    node(node(node(save, "crushy"), uid), "likes")[other] = {{"state", "pending"}, {"at", minute}, {"answer", minute + delay},
                                                               {"yes", stableRoll("yes|" + key) < chance}};
    return true;
}

void pass(nlohmann::json& save, const std::string& uid, const std::string& other, long long minute) {
    if (likeState(save, uid, other).empty()) node(node(node(save, "crushy"), uid), "likes")[other] = {{"state", "passed"}, {"at", minute}};
}

std::vector<std::string> dueAnswers(nlohmann::json& save, const std::string& uid, long long minute) {
    std::vector<std::string> matched;
    auto& likes = node(node(node(save, "crushy"), uid), "likes");
    for (auto it = likes.begin(); it != likes.end(); ++it) {
        auto& l = it.value();
        if (l.value("state", std::string()) != "pending" || l.value("answer", 0LL) > minute) continue;
        const bool yes = l.value("yes", false);
        l["state"] = yes ? "match" : "no";
        if (yes) matched.push_back(it.key());
    }
    return matched;
}

void endMatch(nlohmann::json& save, const std::string& uid, const std::string& other) {
    auto& likes = node(node(node(save, "crushy"), uid), "likes");
    if (likes.contains(other)) likes[other]["state"] = "ended";
}

bool firstDateWorks(int compat, float romance, float roll) {
    return roll < std::clamp(static_cast<float>(compat) / 100.0f + romance / 200.0f, 0.15f, 0.95f);
}

// ================================================================== couples des habitants

namespace {
double unitOf(const std::string& text, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<double>(h % 1000003u) / 1000003.0;
}
bool grownUp(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }
int ageRank(const std::string& age) { return age == "young_adult" ? 0 : age == "adult" ? 1 : 2; }
} // namespace

nlohmann::json* worldPerson(nlohmann::json& save, const std::string& uid) {
    if (!save.contains("world") || !save["world"].is_object() || !save["world"].contains("people") || !save["world"]["people"].is_array()) return nullptr;
    for (auto& p : save["world"]["people"]) {
        if (p.value("uid", std::string()) == uid) return &p;
    }
    return nullptr;
}

const nlohmann::json* worldPerson(const nlohmann::json& save, const std::string& uid) {
    const auto w = save.find("world");
    if (w == save.end() || !w->is_object() || !w->contains("people") || !(*w)["people"].is_array()) return nullptr;
    for (const auto& p : (*w)["people"]) {
        if (p.value("uid", std::string()) == uid) return &p;
    }
    return nullptr;
}

std::string coupleStatus(const nlohmann::json& person) {
    return person.value("couple", nlohmann::json::object()).value("status", std::string("single"));
}

bool unfaithful(const nlohmann::json& person) { return person.value("couple", nlohmann::json::object()).value("unfaithful", false); }

bool onCrushy(const nlohmann::json& person) {
    if (!grownUp(person.value("age", std::string()))) return false;
    return coupleStatus(person) == "single" || (person.value("sex", std::string()) == "M" && unfaithful(person));
}

void assignCouples(nlohmann::json& save, const DatingTuning& tuning) {
    if (!save.contains("world") || !save["world"].is_object() || !save["world"].contains("people") || !save["world"]["people"].is_array()) return;
    auto& people = save["world"]["people"];
    // Ceux qui n'ont pas encore de situation (nouvelle ville, nouveaux habitants) : ce qu'ils voudraient être.
    std::vector<nlohmann::json*> men, women;
    std::map<std::string, std::string> wish;
    for (auto& p : people) {
        const std::string age = p.value("age", std::string());
        if (p.contains("couple") || !grownUp(age)) continue;
        const std::string uid = p.value("uid", std::string());
        const double r = unitOf(uid, 0x51u);
        wish[uid] = age == "elder" ? (r < tuning.singleElder ? "single" : "married")
                                   : (r < tuning.single ? "single" : r < tuning.single + tuning.unmarried ? "couple" : "married");
        (p.value("sex", std::string()) == "M" ? men : women).push_back(&p);
    }
    // Couples : chaque homme qui veut une vie à deux trouve la première femme de même envie, d'âge proche.
    for (nlohmann::json* m : men) {
        const std::string mu = m->value("uid", std::string());
        if (wish[mu] == "single") continue;
        for (nlohmann::json* w : women) {
            const std::string wu = w->value("uid", std::string());
            if (w->contains("couple") || wish[wu] != wish[mu]) continue;
            if (std::abs(ageRank(m->value("age", std::string())) - ageRank(w->value("age", std::string()))) > 1) continue;
            const bool cheats = unitOf(mu, 0x77u) < tuning.unfaithful;
            (*m)["couple"] = {{"status", wish[mu]}, {"partner", wu}, {"unfaithful", cheats}};
            (*w)["couple"] = {{"status", wish[mu]}, {"partner", mu}};
            break;
        }
    }
    for (nlohmann::json* p : men) {
        if (!p->contains("couple")) (*p)["couple"] = {{"status", "single"}};
    }
    for (nlohmann::json* p : women) {
        if (!p->contains("couple")) (*p)["couple"] = {{"status", "single"}};
    }
}

void bindResidentCouple(nlohmann::json& save, const std::string& resident, const std::string& member, const std::string& status) {
    nlohmann::json* p = worldPerson(save, resident);
    if (!p || unfaithful(*p)) return;   // l'infidèle garde sa vraie situation (et son conjoint)
    (*p)["couple"] = {{"status", status}, {"partner", member}};
}

WeddingResult wedding(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, bool atTownHall, long long day, const std::string& txId) {
    auto& r = node(node(save, "romance"), uid);
    if (r.value("stage", std::string()) != "engaged") return WeddingResult::NotEngaged;
    if (!atTownHall) return WeddingResult::NotAtTownHall;
    if (applyTransaction(save, {txId, "mariage", "Mariage à la mairie", "mairie", -tuning.weddingFee, uid}) != LedgerResult::Applied) {
        return WeddingResult::InsufficientFunds;
    }
    auto& rr = save["romance"][uid];
    rr["stage"] = "married";
    rr["married_day"] = day;
    return WeddingResult::Done;
}

int anniversary(nlohmann::json& save, const DatingTuning& tuning, const std::string& uid, long long day) {
    auto& r = node(node(save, "romance"), uid);
    const std::string stage = r.value("stage", std::string());
    if (stage.empty() || stage == "dating") return 0;
    const int n = static_cast<int>((day - r.value("since", day)) / std::max(1, tuning.anniversaryDays));
    if (n <= r.value("anniversaries", 0)) return 0;
    r["anniversaries"] = n;
    return n;
}

void breakUp(nlohmann::json& save, const std::string& uid) {
    if (save.contains("romance") && save["romance"].is_object()) save["romance"].erase(uid);
}

// ================================================================== Immobilier
RealtyTuning RealtyTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    const auto r = rootOf(doc, file, "Realty");
    RealtyTuning t;
    t.downPayment = r.attribute("down_payment").as_double(t.downPayment);
    t.mortgageRate = r.attribute("monthly_rate").as_double(t.mortgageRate);
    std::istringstream ys(r.attribute("years").as_string("10 15 20"));
    t.years.clear();
    for (int y; ys >> y;) t.years.push_back(y);
    if (r.child("Offer")) {
        t.offers.clear();
        t.acceptance.clear();
    }
    for (auto o : r.children("Offer")) {
        t.offers.push_back(o.attribute("percent").as_int());
        t.acceptance[o.attribute("percent").as_int()] = o.attribute("chance").as_double();
    }
    return t;
}

long long mortgagePayment(long long principal, int months, double rate) {
    if (months <= 0) return principal;
    if (rate <= 0.0) return (principal + months - 1) / months;
    const double m = static_cast<double>(principal) * rate / (1.0 - std::pow(1.0 + rate, -months));
    return static_cast<long long>(std::ceil(m / 100.0)) * 100;
}

int sellerFloor(const std::string& lot, long long day, int daysPerWeek) {
    // Chaque vendeur a son prix plancher, qui change d'une semaine à l'autre (pressé de vendre ou non).
    uint32_t h = 2166136261u;
    const std::string key = lot + "/" + std::to_string((day - 1) / std::max(1, daysPerWeek));
    for (const char c : key) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    h ^= h >> 13;
    return 85 + static_cast<int>(h % 4) * 5;   // 85, 90, 95 ou 100 %
}

bool makeOffer(nlohmann::json& save, const RealtyTuning& tuning, const std::string& lot, int percent, long long day, float) {
    (void)tuning;
    auto& offers = node(save, "offers");
    if (offers.value(lot, nlohmann::json::object()).value("day", 0LL) == day) return false;   // une offre par jour
    const bool ok = percent >= sellerFloor(lot, day);
    offers[lot] = {{"day", day}, {"percent", percent}, {"accepted", ok}};
    return ok;
}

int acceptedOffer(const nlohmann::json& save, const std::string& lot, long long day) {
    const auto o = save.value("offers", nlohmann::json::object()).value(lot, nlohmann::json::object());
    return o.value("day", 0LL) == day && o.value("accepted", false) ? o.value("percent", 0) : 0;
}

bool owns(const nlohmann::json& save, const std::string& lot) {
    for (const auto& p : save.value("properties", nlohmann::json::array())) {
        if (p.value("lot", std::string()) == lot) return true;
    }
    return false;
}

BuyResult buyProperty(nlohmann::json& save, const RealtyTuning& tuning, const std::string& lot, long long price, const std::string& owner,
                      long long month, bool mortgage, int years, const std::string& txId) {
    if (owns(save, lot)) return BuyResult::Owned;
    const long long down = mortgage ? static_cast<long long>(std::ceil(static_cast<double>(price) * tuning.downPayment / 1000.0)) * 1000 : price;
    if (applyTransaction(save, {txId, "achat_logement", mortgage ? "Achat immobilier (apport)" : "Achat immobilier", lot, -down, owner}) !=
        LedgerResult::Applied) {
        return BuyResult::InsufficientFunds;
    }
    auto& props = save["properties"];
    if (!props.is_array()) props = nlohmann::json::array();
    props.push_back({{"lot", lot}, {"kind", "house"}, {"paid", price}, {"month", month}, {"owner", owner}, {"rented", false}});
    if (mortgage && price > down) {
        auto& m = save["mortgages"];
        if (!m.is_array()) m = nlohmann::json::array();
        const int months = years * 12;
        const long long monthly = mortgagePayment(price - down, months, tuning.mortgageRate);
        m.push_back({{"lot", lot}, {"owner", owner}, {"principal", price - down}, {"monthly", monthly}, {"left", monthly * months},
                     {"first_month", month + 1}, {"late", 0}});
    }
    return BuyResult::Done;
}

bool setRented(nlohmann::json& save, const std::string& lot, bool rented) {
    auto& props = save["properties"];
    if (!props.is_array()) return false;
    for (auto& p : props) {
        if (p.value("lot", std::string()) == lot && p.value("kind", std::string()) == "house") {
            p["rented"] = rented;
            if (!rented) {   // plus loué : le locataire s'en va
                if (nlohmann::json* t = worldPerson(save, p.value("tenant", std::string()))) t->erase("tenant_of");
                p.erase("tenant");
            }
            return true;
        }
    }
    return false;
}

std::string tenantOf(const nlohmann::json& save, const std::string& lot) {
    for (const auto& p : save.value("properties", nlohmann::json::array())) {
        if (p.value("lot", std::string()) == lot) return p.value("tenant", std::string());
    }
    return {};
}

RealtyMonth realtyMonth(nlohmann::json& save, long long month, const std::map<std::string, long long>& rents) {
    RealtyMonth out;
    auto& props = save["properties"];
    if (props.is_array()) {
        for (auto& p : props) {
            const std::string lot = p.value("lot", std::string());
            const auto it = rents.find(lot);
            if (!p.value("rented", false) || it == rents.end() || it->second <= 0) continue;
            const long long rent = it->second;
            // Un vrai locataire : un habitant sans logement à lui, qui a de quoi payer deux mois.
            nlohmann::json* tenant = worldPerson(save, p.value("tenant", std::string()));
            if (!tenant && save.contains("world") && save["world"].contains("people")) {
                for (auto& person : save["world"]["people"]) {
                    const std::string age = person.value("age", std::string());
                    if (age != "young_adult" && age != "adult" && age != "elder") continue;
                    if (person.contains("tenant_of") || person.value("assets", nlohmann::json::object()).value("home", 0LL) > 0) continue;
                    if (person.value("money", 0LL) < rent * 2) continue;
                    tenant = &person;
                    break;
                }
                if (tenant) {
                    p["tenant"] = tenant->value("uid", std::string());
                    (*tenant)["tenant_of"] = lot;
                    out.newTenants.push_back(lot + ":" + tenant->value("uid", std::string()));
                }
            }
            if (!tenant) continue;   // pas encore de locataire : pas de loyer ce mois-ci
            // Le loyer sort de ses économies et va au propriétaire ; s'il ne peut plus payer, il s'en va.
            const std::string id = "loyer-recu-" + lot + "-m" + std::to_string(month);
            if (hasTransaction(save, id)) continue;
            if (tenant->value("money", 0LL) < rent) {
                out.leftTenants.push_back(lot + ":" + tenant->value("uid", std::string()));
                tenant->erase("tenant_of");
                p.erase("tenant");
                continue;
            }
            if (applyTransaction(save, {id, "loyer_recu", "Loyer encaissé", lot, rent, p.value("owner", std::string())}) == LedgerResult::Applied) {
                (*tenant)["money"] = tenant->value("money", 0LL) - rent;
                out.rents += rent;
            }
        }
    }
    auto& ms = save["mortgages"];
    if (ms.is_array()) {
        for (size_t i = 0; i < ms.size();) {
            auto& m = ms[i];
            if (month < m.value("first_month", 0LL)) {
                ++i;
                continue;
            }
            const long long due = std::min(m.value("monthly", 0LL), m.value("left", 0LL));
            const auto r = applyTransaction(save, {"credit-immo-" + m.value("lot", std::string()) + "-m" + std::to_string(month), "credit",
                                                   "Mensualité du crédit immobilier", m.value("lot", std::string()), -due, m.value("owner", std::string())});
            if (r == LedgerResult::Applied) {
                m["left"] = m.value("left", 0LL) - due;
                out.paid += due;
                if (m.value("left", 0LL) <= 0) {
                    ms.erase(i);
                    continue;
                }
            } else if (r == LedgerResult::InsufficientFunds) {
                m["late"] = m.value("late", 0) + 1;
                out.late.push_back(m.value("lot", std::string()));
            }
            ++i;
        }
    }
    return out;
}

long long mortgageLeft(const nlohmann::json& save, const std::string& owner) {
    long long left = 0;
    for (const auto& m : save.value("mortgages", nlohmann::json::array())) {
        if (m.value("owner", std::string()) == owner) left += m.value("left", 0LL);
    }
    return left;
}

void keepHomeOnMove(nlohmann::json& save, bool keep) {
    save["keep_home"] = keep;
}

} // namespace afl::game::sim
