#include "Relations.hpp"

#include <algorithm>
#include <sstream>

#include <pugixml.hpp>

#include "Social.hpp"

namespace afl::game::sim {

namespace {
std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text ? text : "");
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

void rangeAttr(pugi::xml_node n, const char* name, int& lo, int& hi) {
    const std::string text = n.attribute(name).as_string();
    if (text.empty()) return;
    const auto dash = text.find('-');
    lo = std::stoi(text.substr(0, dash));
    hi = dash == std::string::npos ? lo : std::stoi(text.substr(dash + 1));
}

nlohmann::json appointmentJson(const Appointment& a) {
    return {{"id", a.id}, {"owner", a.owner}, {"contact", a.contact}, {"lot", a.lot}, {"activity", a.activity},
            {"day", a.day}, {"hour", a.hour}, {"status", a.status}};
}

Appointment appointmentFrom(const nlohmann::json& j) {
    Appointment a;
    a.id = j.value("id", std::string());
    a.owner = j.value("owner", std::string());
    a.contact = j.value("contact", std::string());
    a.lot = j.value("lot", std::string());
    a.activity = j.value("activity", std::string());
    a.day = j.value("day", 0LL);
    a.hour = j.value("hour", 19);
    a.status = j.value("status", std::string("pending"));
    return a;
}
} // namespace

const MemoryKind* RelationsTuning::memory(const std::string& id) const {
    const auto it = std::ranges::find(memories, id, &MemoryKind::id);
    return it != memories.end() ? &*it : nullptr;
}

RelationsTuning RelationsTuning::load(const std::filesystem::path& file) {
    RelationsTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto root = doc.child("Relations");
    if (const auto m = root.child("Memories")) {
        t.maxMemories = std::max(1, m.attribute("max_per_pair").as_int(t.maxMemories));
        t.regardCap = std::max(0.0f, m.attribute("regard_cap").as_float(t.regardCap));
        for (pugi::xml_node n : m.children("Memory")) {
            t.memories.push_back({n.attribute("id").as_string(), n.attribute("weight").as_float(0.0f), n.attribute("moodlet").as_string(),
                                  n.attribute("icon").as_string("e19a")});
        }
    }
    if (const auto g = root.child("Grudge")) {
        t.grudgeChance = std::clamp(g.attribute("chance").as_float(t.grudgeChance), 0.0f, 1.0f);
        t.grudgeDays = std::max(1, g.attribute("days").as_int(t.grudgeDays));
    }
    if (const auto i = root.child("Invites")) {
        t.inviteMin = i.attribute("min_friendship").as_float(t.inviteMin);
        t.inviteChance = std::clamp(i.attribute("hourly_chance").as_float(t.inviteChance), 0.0f, 1.0f);
        rangeAttr(i, "ask", t.askFrom, t.askTo);
        rangeAttr(i, "meet", t.meetFrom, t.meetTo);
        t.window = std::max(15, i.attribute("window").as_int(t.window));
        t.activities = words(i.attribute("activities").as_string());
        t.keptFriendship = i.attribute("kept_friendship").as_float(t.keptFriendship);
        t.missedFriendship = i.attribute("missed_friendship").as_float(t.missedFriendship);
    }
    t.lateHour = std::clamp(root.child("Worry").attribute("late_hour").as_int(t.lateHour), 0, 23);
    if (const auto d = root.child("Debts")) {
        t.debtDays = std::max(1, d.attribute("days").as_int(t.debtDays));
        t.debtGrace = std::max(0, d.attribute("grace").as_int(t.debtGrace));
        t.debtHonest = std::clamp(d.attribute("honest").as_float(t.debtHonest), 0.0f, 1.0f);
        t.debtHonestLow = std::clamp(d.attribute("honest_low").as_float(t.debtHonestLow), 0.0f, 1.0f);
    }
    return t;
}

Relations::Relations(nlohmann::json& save) : save_(save) {}

nlohmann::json& Relations::state() {
    auto& s = save_["relations"];
    if (!s.is_object()) s = nlohmann::json::object();
    return s;
}

const nlohmann::json& Relations::state() const {
    static const nlohmann::json empty = nlohmann::json::object();
    const auto it = save_.find("relations");
    return it != save_.end() && it->is_object() ? *it : empty;
}

std::string Relations::pair(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }

// ---------------------------------------------------------------- souvenirs
void Relations::remember(const RelationsTuning& tuning, const std::string& a, const std::string& b, const std::string& kind, long long day,
                         const std::map<std::string, std::string>& params) {
    if (a.empty() || b.empty() || a == b) return;
    auto& list = state()["memories"][pair(a, b)];
    if (!list.is_array()) list = nlohmann::json::array();
    nlohmann::json m = {{"kind", kind}, {"day", day}};
    if (!params.empty()) m["params"] = params;
    list.push_back(std::move(m));
    while (static_cast<int>(list.size()) > tuning.maxMemories) list.erase(list.begin());
}

std::vector<Memory> Relations::memories(const std::string& a, const std::string& b) const {
    std::vector<Memory> out;
    const auto all = state().value("memories", nlohmann::json::object());
    for (const auto& m : all.value(pair(a, b), nlohmann::json::array())) {
        out.push_back({m.value("kind", std::string()), m.value("day", 0LL), m.value("params", std::map<std::string, std::string>{})});
    }
    return out;
}

bool Relations::has(const std::string& a, const std::string& b, const std::string& kind) const {
    return std::ranges::any_of(memories(a, b), [&](const Memory& m) { return m.kind == kind; });
}

float Relations::regard(const RelationsTuning& tuning, const std::string& a, const std::string& b) const {
    float total = 0.0f;
    for (const Memory& m : memories(a, b)) {
        if (const MemoryKind* k = tuning.memory(m.kind)) total += k->weight;
    }
    return std::clamp(total, -tuning.regardCap, tuning.regardCap);
}

std::map<std::string, float> Relations::regards(const RelationsTuning& tuning, const std::string& uid) const {
    std::map<std::string, float> out;
    for (const auto& [key, list] : state().value("memories", nlohmann::json::object()).items()) {
        const auto bar = key.find('|');
        if (bar == std::string::npos) continue;
        const std::string x = key.substr(0, bar), y = key.substr(bar + 1);
        if (x != uid && y != uid) continue;
        const std::string other = x == uid ? y : x;
        if (const float r = regard(tuning, uid, other); r != 0.0f) out[other] = r;
    }
    return out;
}

// ---------------------------------------------------------------- brouilles
void Relations::holdGrudge(const std::string& holder, const std::string& other, long long untilDay) {
    auto& g = state()["grudges"];
    if (!g.is_object()) g = nlohmann::json::object();
    g[holder + ">" + other] = std::max(untilDay, g.value(holder + ">" + other, 0LL));
}

long long Relations::grudgeUntil(const std::string& holder, const std::string& other) const {
    return state().value("grudges", nlohmann::json::object()).value(holder + ">" + other, 0LL);
}

bool Relations::grudge(const std::string& holder, const std::string& other, long long day) const {
    return grudgeUntil(holder, other) >= day;
}

void Relations::forgive(const std::string& holder, const std::string& other) {
    auto& g = state()["grudges"];
    if (g.is_object()) g.erase(holder + ">" + other);
}

std::vector<std::string> Relations::grudgesOf(const std::string& holder, long long day) const {
    std::vector<std::string> out;
    for (const auto& [key, until] : state().value("grudges", nlohmann::json::object()).items()) {
        const auto arrow = key.find('>');
        if (arrow != std::string::npos && key.substr(0, arrow) == holder && until.get<long long>() >= day) out.push_back(key.substr(arrow + 1));
    }
    return out;
}

// ---------------------------------------------------------------- paliers
std::vector<RelationEvent> Relations::noticeLevels(const RelationsTuning& tuning, const SocialTuning& social, const SocialGraph& graph,
                                                   const std::vector<std::pair<std::string, std::string>>& pairs, long long day) {
    std::vector<RelationEvent> out;
    auto& levels = state()["levels"];
    if (!levels.is_object()) levels = nlohmann::json::object();
    for (const auto& [a, b] : pairs) {
        const Bond* bond = graph.find(a, b);
        if (!bond) continue;
        const std::string key = pair(a, b);
        const std::string friendship = social.friendshipLevel(bond->friendship);
        const std::string romance = social.romanceLevel(bond->romance);
        const bool known = levels.contains(key);
        const std::string before = known ? levels[key].value("f", std::string()) : friendship;
        const std::string beforeRomance = known ? levels[key].value("r", std::string()) : romance;
        levels[key] = {{"f", friendship}, {"r", romance}};
        if (!known) continue;   // premier relevé : on note le palier, sans souvenir rétroactif
        std::string kind;
        if (friendship == "best_friend" && before != "best_friend") kind = "best_friends";
        else if (friendship == "enemy" && before != "enemy") kind = "enemies";
        else if (romance == "in_love" && beforeRomance != "in_love" && !has(a, b, "fell_in_love")) kind = "fell_in_love";
        if (kind.empty()) continue;
        remember(tuning, a, b, kind, day);
        out.push_back({"memory", a, b, kind, {}});
    }
    return out;
}

// ---------------------------------------------------------------- invitations
std::optional<Appointment> Relations::maybeInvite(const RelationsTuning& tuning, const std::string& owner, const std::vector<Candidate>& friends,
                                                  const std::vector<Place>& places, long long minute, std::mt19937& rng) {
    const int hour = static_cast<int>((minute / 60) % 24);
    const long long day = minute / 1440 + 1;
    if (hour < tuning.askFrom || hour > tuning.askTo || friends.empty() || places.empty()) return std::nullopt;
    // Un rendez-vous (ou une invitation sans réponse) à la fois par jour.
    for (const auto& j : state().value("appointments", nlohmann::json::array())) {
        const Appointment a = appointmentFrom(j);
        if (a.owner == owner && a.day == day && (a.status == "pending" || a.status == "accepted")) return std::nullopt;
    }
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    if (unit(rng) >= tuning.inviteChance) return std::nullopt;
    // L'ami qui invite : les plus proches plus souvent ; pas un ami fâché contre lui.
    std::vector<const Candidate*> ok;
    float total = 0.0f;
    for (const Candidate& c : friends) {
        if (c.friendship < tuning.inviteMin || grudge(c.uid, owner, day)) continue;
        ok.push_back(&c);
        total += c.friendship;
    }
    if (ok.empty()) return std::nullopt;
    float pick = unit(rng) * total;
    const Candidate* who = ok.back();
    for (const Candidate* c : ok) {
        if ((pick -= c->friendship) <= 0.0f) {
            who = c;
            break;
        }
    }
    // L'heure du rendez-vous, puis un lieu ouvert à cette heure-là (et pendant le rendez-vous).
    const int meet = std::uniform_int_distribution<int>(tuning.meetFrom, std::max(tuning.meetFrom, tuning.meetTo))(rng);
    std::vector<const Place*> open;
    for (const Place& p : places) {
        if (p.open <= meet && meet + tuning.window / 60 < std::max(p.close, p.open + 1)) open.push_back(&p);
    }
    if (open.empty()) return std::nullopt;
    const Place* where = open[std::uniform_int_distribution<size_t>(0, open.size() - 1)(rng)];
    Appointment a;
    a.id = "rdv-" + owner + "-" + std::to_string(minute);
    a.owner = owner;
    a.contact = who->uid;
    a.lot = where->lot;
    a.activity = where->activity;
    a.day = day;
    a.hour = meet;
    auto& list = state()["appointments"];
    if (!list.is_array()) list = nlohmann::json::array();
    list.push_back(appointmentJson(a));
    return a;
}

std::optional<Appointment> Relations::find(const std::string& id) const {
    for (const auto& j : state().value("appointments", nlohmann::json::array())) {
        if (j.value("id", std::string()) == id) return appointmentFrom(j);
    }
    return std::nullopt;
}

std::optional<Appointment> Relations::pendingFrom(const std::string& owner, const std::string& contact) const {
    for (const auto& j : state().value("appointments", nlohmann::json::array())) {
        const Appointment a = appointmentFrom(j);
        if (a.owner == owner && a.contact == contact && a.status == "pending") return a;
    }
    return std::nullopt;
}

bool Relations::answer(const std::string& id, bool accept) {
    auto& list = state()["appointments"];
    if (!list.is_array()) return false;
    for (auto& j : list) {
        if (j.value("id", std::string()) != id || j.value("status", std::string()) != "pending") continue;
        j["status"] = accept ? "accepted" : "declined";
        return true;
    }
    return false;
}

std::vector<Appointment> Relations::appointments(const std::string& owner) const {
    std::vector<Appointment> out;
    for (const auto& j : state().value("appointments", nlohmann::json::array())) {
        const Appointment a = appointmentFrom(j);
        if (a.owner == owner && a.status == "accepted") out.push_back(a);
    }
    std::ranges::sort(out, {}, &Appointment::start);
    return out;
}

std::vector<RelationEvent> Relations::settle(const RelationsTuning& tuning, SocialGraph& graph, long long minute,
                                             const std::function<bool(const std::string&, const std::string&)>& here) {
    std::vector<RelationEvent> out;
    auto& list = state()["appointments"];
    if (!list.is_array()) return out;
    const long long day = minute / 1440 + 1;
    for (auto& j : list) {
        Appointment a = appointmentFrom(j);
        const long long start = a.start();
        if (a.status == "pending" && minute >= start) {   // pas de réponse à temps : l'invitation tombe
            a.status = "expired";
            out.push_back({"expired", a.owner, a.contact, {}, a});
        } else if (a.status == "accepted" && minute >= start && minute <= start + tuning.window && here(a.owner, a.lot)) {
            a.status = "kept";
            Bond& b = graph.bond(a.owner, a.contact);
            b.friendship = std::clamp(b.friendship + tuning.keptFriendship, -100.0f, 100.0f);
            remember(tuning, a.owner, a.contact, "outing", day, {{"place", a.lot}});
            out.push_back({"kept", a.owner, a.contact, "outing", a});
        } else if (a.status == "accepted" && minute > start + tuning.window) {   // il n'est pas venu
            a.status = "missed";
            Bond& b = graph.bond(a.owner, a.contact);
            b.friendship = std::clamp(b.friendship + tuning.missedFriendship, -100.0f, 100.0f);
            remember(tuning, a.owner, a.contact, "stood_up", day, {{"place", a.lot}});
            out.push_back({"missed", a.owner, a.contact, "stood_up", a});
        }
        j = appointmentJson(a);
    }
    // Les rendez-vous finis depuis plus de deux jours s'effacent.
    std::erase_if(*list.get_ptr<nlohmann::json::array_t*>(), [&](const nlohmann::json& j) {
        const std::string s = j.value("status", std::string());
        return s != "pending" && s != "accepted" && j.value("day", 0LL) + 2 < day;
    });
    return out;
}

} // namespace afl::game::sim
