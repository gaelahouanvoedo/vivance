#include "CityCouples.hpp"

#include <algorithm>
#include <map>

#include <pugixml.hpp>

namespace afl::game::sim {
namespace {

double chance(const std::string& uid, long long day, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    for (const char c : uid + "#" + std::to_string(day)) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    h ^= h >> 15;
    h *= 0x2c1b3c6dU;
    h ^= h >> 12;
    return static_cast<double>(h % 1000000u) / 1000000.0;
}

int ageRank(const std::string& age) {
    return age == "young_adult" ? 0 : age == "adult" ? 1 : age == "elder" ? 2 : -1;
}

bool related(const nlohmann::json& a, const nlohmann::json& b) {
    const auto parents = [](const nlohmann::json& p) { return p.value("parents", nlohmann::json::array()); };
    const std::string ua = a.value("uid", std::string()), ub = b.value("uid", std::string());
    for (const auto& x : parents(a)) {
        if (x == ub) return true;
        for (const auto& y : parents(b)) {
            if (x == y) return true;   // frère et sœur
        }
    }
    for (const auto& y : parents(b)) {
        if (y == ua) return true;
    }
    return false;
}

} // namespace

CoupleLifeTuning CoupleLifeTuning::load(const std::filesystem::path& file) {
    CoupleLifeTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto c = doc.first_child().child("CoupleLife");
    if (!c) return t;
    t.date = std::clamp(c.attribute("date").as_float(t.date), 0.0f, 1.0f);
    t.marry = std::clamp(c.attribute("marry").as_float(t.marry), 0.0f, 1.0f);
    t.marryAfter = std::max(0, c.attribute("marry_after").as_int(t.marryAfter));
    t.pregnancy = std::clamp(c.attribute("pregnancy").as_float(t.pregnancy), 0.0f, 1.0f);
    t.pregnancyDays = std::max(1, c.attribute("pregnancy_days").as_int(t.pregnancyDays));
    t.maxChildren = std::max(0, c.attribute("max_children").as_int(t.maxChildren));
    t.caught = std::clamp(c.attribute("caught").as_float(t.caught), 0.0f, 1.0f);
    if (const auto m = doc.first_child().child("Moves")) {
        t.moveOut = std::clamp(m.attribute("out").as_float(t.moveOut), 0.0f, 1.0f);
        t.moveIn = std::clamp(m.attribute("in").as_float(t.moveIn), 0.0f, 1.0f);
        t.newcomers = std::clamp(m.attribute("newcomers").as_float(t.newcomers), 0.0f, 1.0f);
        t.maxGrowth = std::max(1.0f, m.attribute("max_growth").as_float(t.maxGrowth));
    }
    return t;
}

void ensureHouseholds(nlohmann::json& save, const std::vector<std::string>& lots, const std::vector<std::string>& taken) {
    if (!save.contains("world") || !save["world"].is_object() || !save["world"].contains("people") || !save["world"]["people"].is_array()) return;
    auto& world = save["world"];
    auto& households = world["households"];
    if (!households.is_object()) households = nlohmann::json::object();
    auto& people = world["people"];
    std::map<std::string, size_t> index;
    for (size_t i = 0; i < people.size(); ++i) index[people[i].value("uid", std::string())] = i;
    for (const std::string& lot : lots) {
        if (households.contains(lot) || std::ranges::find(taken, lot) != taken.end()) continue;
        // Le premier couple marié (homme jeune adulte ou adulte) dont personne n'a encore de maison.
        for (auto& man : people) {
            const auto& c = man.value("couple", nlohmann::json::object());
            if (man.value("sex", std::string()) != "M" || c.value("status", std::string()) != "married" || man.contains("home_lot")) continue;
            const std::string age = man.value("age", std::string());
            if (age != "young_adult" && age != "adult") continue;
            const auto wife = index.find(c.value("partner", std::string()));
            if (wife == index.end() || people[wife->second].contains("home_lot")) continue;
            std::vector<std::string> members{man.value("uid", std::string()), people[wife->second].value("uid", std::string())};
            for (const auto& kid : man.value("children", nlohmann::json::array())) {
                if (index.contains(kid.get<std::string>())) members.push_back(kid.get<std::string>());
            }
            for (const std::string& uid : members) people[index[uid]]["home_lot"] = lot;
            households[lot] = {{"name", man.value("last_name", std::string())}, {"members", members}};
            break;
        }
    }
}

std::vector<CoupleEvent> moveLife(nlohmann::json& save, const CoupleLifeTuning& t, const std::vector<std::string>& houses,
                                  const std::vector<std::string>& taken, int population, long long today,
                                  const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make) {
    std::vector<CoupleEvent> events;
    if (!save.contains("world") || !save["world"].is_object() || !save["world"].contains("people") || !save["world"]["people"].is_array()) return events;
    auto& world = save["world"];
    long long day = std::max(world.value("moves_day", today - 1), today - 7);
    if (day >= today) return events;
    auto& households = world["households"];
    if (!households.is_object()) households = nlohmann::json::object();
    for (++day; day <= today; ++day) {
        auto& people = world["people"];
        const auto byUid = [&](const std::string& uid) -> nlohmann::json* {
            for (auto& p : people) {
                if (p.value("uid", std::string()) == uid) return &p;
            }
            return nullptr;
        };
        // 1. Une famille quitte sa maison (elle reste en ville).
        for (auto it = households.begin(); it != households.end();) {
            const std::string lot = it.key();
            if (chance(lot, day, 0x201u) >= t.moveOut) {
                ++it;
                continue;
            }
            const auto members = it.value().value("members", nlohmann::json::array());
            for (const auto& m : members) {
                if (nlohmann::json* p = byUid(m.get<std::string>())) p->erase("home_lot");
            }
            events.push_back({"moved_out", members.empty() ? std::string() : members[0].get<std::string>(),
                              members.size() > 1 ? members[1].get<std::string>() : std::string(), {}, lot});
            it = households.erase(it);
        }
        // Maisons libres : ni au joueur, ni habitées.
        std::vector<std::string> free;
        for (const std::string& h : houses) {
            if (!households.contains(h) && std::ranges::find(taken, h) == taken.end()) free.push_back(h);
        }
        // 2. Une nouvelle famille arrive en ville (couple marié, parfois un enfant).
        if (chance("arrivee", day, 0x203u) < t.newcomers && static_cast<float>(people.size()) < static_cast<float>(population) * t.maxGrowth) {
            const std::string base = "hab-a" + std::to_string(day);
            const auto person = [&](const std::string& uid, const std::string& sex, const std::string& age) {
                nlohmann::json p = make ? make(static_cast<uint32_t>(chance(uid, day, 0x205u) * 4294967295.0), sex, age) : nlohmann::json::object();
                if (!p.is_object()) p = nlohmann::json::object();
                p["uid"] = uid;
                p["sex"] = sex;
                p["age"] = age;
                p["place"] = "home";
                p["job"] = age != "child";
                p["arrived_day"] = day;
                if (!p.contains("money")) p["money"] = 0;
                return p;
            };
            const std::string age = chance(base, day, 0x207u) < 0.5 ? "young_adult" : "adult";
            nlohmann::json man = person(base + "-m", "M", age), woman = person(base + "-f", "F", age);
            woman["last_name"] = man.value("last_name", std::string());
            man["couple"] = {{"status", "married"}, {"partner", base + "-f"}, {"unfaithful", false}};
            woman["couple"] = {{"status", "married"}, {"partner", base + "-m"}};
            std::vector<nlohmann::json> family{man, woman};
            if (age == "adult" && chance(base, day, 0x209u) < 0.6) {
                nlohmann::json kid = person(base + "-e", chance(base, day, 0x20bu) < 0.5 ? "F" : "M", "child");
                kid["last_name"] = man.value("last_name", std::string());
                kid["parents"] = {base + "-f", base + "-m"};
                kid["born_day"] = day;
                kid["age_since_day"] = day;
                kid["job"] = false;
                family[0]["children"] = {kid["uid"]};
                family[1]["children"] = {kid["uid"]};
                family.push_back(kid);
            }
            std::string lot;
            if (!free.empty()) {
                lot = free[static_cast<size_t>(chance(base, day, 0x20du) * static_cast<double>(free.size())) % free.size()];
                std::erase(free, lot);
                nlohmann::json members = nlohmann::json::array();
                for (auto& f : family) {
                    f["home_lot"] = lot;
                    members.push_back(f["uid"]);
                }
                households[lot] = {{"name", man.value("last_name", std::string())}, {"members", members}};
            }
            for (auto& f : family) people.push_back(f);
            events.push_back({"arrived", base + "-f", base + "-m", {}, lot});
        }
        // 3. Un couple marié sans maison s'installe dans une maison libre.
        if (!free.empty() && chance("installation", day, 0x20fu) < t.moveIn) {
            const std::string lot = free[static_cast<size_t>(chance("maison", day, 0x211u) * static_cast<double>(free.size())) % free.size()];
            const size_t start = static_cast<size_t>(chance("couple", day, 0x213u) * static_cast<double>(people.size()));
            for (size_t k = 0; k < people.size(); ++k) {
                nlohmann::json& man = people[(start + k) % people.size()];
                const auto& c = man.value("couple", nlohmann::json::object());
                if (man.value("sex", std::string()) != "M" || c.value("status", std::string()) != "married" || man.contains("home_lot")) continue;
                if (man.value("age", std::string()) != "young_adult" && man.value("age", std::string()) != "adult") continue;
                nlohmann::json* wife = byUid(c.value("partner", std::string()));
                if (!wife || wife->contains("home_lot")) continue;
                nlohmann::json members = {man.value("uid", std::string()), wife->value("uid", std::string())};
                for (const auto& kid : man.value("children", nlohmann::json::array())) {
                    if (nlohmann::json* child = byUid(kid.get<std::string>()); child && !child->contains("home_lot")) members.push_back(kid);
                }
                for (const auto& m : members) {
                    if (nlohmann::json* p = byUid(m.get<std::string>())) (*p)["home_lot"] = lot;
                }
                households[lot] = {{"name", man.value("last_name", std::string())}, {"members", members}};
                events.push_back({"moved_in", wife->value("uid", std::string()), man.value("uid", std::string()), {}, lot});
                break;
            }
        }
    }
    world["moves_day"] = today;
    return events;
}

std::string householdName(const nlohmann::json& save, const std::string& lot) {
    return save.value("world", nlohmann::json::object()).value("households", nlohmann::json::object()).value(lot, nlohmann::json::object()).value("name", std::string());
}

std::vector<std::string> householdMembers(const nlohmann::json& save, const std::string& lot) {
    std::vector<std::string> out;
    const auto h = save.value("world", nlohmann::json::object()).value("households", nlohmann::json::object()).value(lot, nlohmann::json::object());
    for (const auto& m : h.value("members", nlohmann::json::array())) out.push_back(m.get<std::string>());
    return out;
}

std::string residentName(const nlohmann::json& save, const std::string& uid) {
    for (const auto& p : save.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
        if (p.value("uid", std::string()) == uid) return p.value("first_name", std::string()) + " " + p.value("last_name", std::string());
    }
    return {};
}

std::vector<CoupleEvent> coupleLife(nlohmann::json& save, const CoupleLifeTuning& t, const AgingTuning& aging, const std::string& lifespan,
                                    long long today, const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make) {
    std::vector<CoupleEvent> events;
    if (!save.contains("world") || !save["world"].is_object() || !save["world"].contains("people") || !save["world"]["people"].is_array()) return events;
    auto& world = save["world"];
    long long day = std::max(world.value("couples_day", today - 1), today - 7);
    if (day >= today) return events;
    for (++day; day <= today; ++day) {
        auto& people = world["people"];
        std::map<std::string, size_t> index;
        for (size_t i = 0; i < people.size(); ++i) index[people[i].value("uid", std::string())] = i;
        const auto person = [&](const std::string& uid) -> nlohmann::json* {
            const auto it = index.find(uid);
            return it != index.end() ? &people[it->second] : nullptr;
        };
        std::vector<nlohmann::json> born;
        for (size_t i = 0; i < people.size(); ++i) {
            nlohmann::json& p = people[i];
            const std::string uid = p.value("uid", std::string());
            const std::string age = p.value("age", std::string());
            // Enfants nés en ville : ils grandissent (bébé, enfant, ado, puis la vie d'un habitant).
            if ((age == "baby" || age == "child") && p.contains("born_day")) {
                const int days = aging.daysIn(age, lifespan);
                if (days > 0 && day - p.value("age_since_day", day) >= days) {
                    p["age"] = aging.next(age);
                    p["age_since_day"] = day;
                    events.push_back({"grew_up", uid, {}, {}, p["age"].get<std::string>()});
                }
                continue;
            }
            if (ageRank(age) < 0 || !p.contains("couple") || !p["couple"].is_object()) continue;
            auto& c = p["couple"];
            const std::string status = c.value("status", std::string("single"));
            const std::string partnerUid = c.value("partner", std::string());
            nlohmann::json* partner = partnerUid.empty() ? nullptr : person(partnerUid);
            const bool man = p.value("sex", std::string()) == "M";
            // Rencontre : un célibataire (l'homme fait le premier pas) trouve une célibataire d'âge proche, hors famille.
            if (status == "single" && man && chance(uid, day, 0x101u) < t.date) {
                const size_t start = static_cast<size_t>(chance(uid, day, 0x103u) * static_cast<double>(people.size()));
                for (size_t k = 0; k < people.size(); ++k) {
                    nlohmann::json& w = people[(start + k) % people.size()];
                    if (w.value("sex", std::string()) != "F" || ageRank(w.value("age", std::string())) < 0) continue;
                    if (!w.contains("couple") || w["couple"].value("status", std::string()) != "single") continue;
                    if (std::abs(ageRank(w.value("age", std::string())) - ageRank(age)) > 1 || related(p, w)) continue;
                    const std::string wu = w.value("uid", std::string());
                    c = {{"status", "couple"}, {"partner", wu}, {"since", day}};
                    w["couple"] = {{"status", "couple"}, {"partner", uid}, {"since", day}};
                    events.push_back({"met", wu, uid});
                    break;
                }
                continue;
            }
            if (!partner || !man) continue;   // le reste se décide une fois par couple (du côté de l'homme)
            auto& pc = (*partner)["couple"];
            // Infidèle démasqué : séparation (divorce s'ils étaient mariés).
            if (c.value("unfaithful", false) && chance(uid, day, 0x107u) < t.caught) {
                events.push_back({status == "married" ? "divorce" : "breakup", partnerUid, uid});
                c = {{"status", "single"}};
                pc = {{"status", "single"}};
                continue;
            }
            // Mariage, après quelques jours ensemble.
            if (status == "couple" && day - c.value("since", day) >= t.marryAfter && chance(uid, day, 0x109u) < t.marry) {
                c["status"] = "married";
                pc["status"] = "married";
                events.push_back({"married", partnerUid, uid});
            }
            // Grossesse, puis naissance (un nouvel habitant, enfant de la mère et du père).
            nlohmann::json& mother = *partner;
            const std::string motherAge = mother.value("age", std::string());
            if (mother.contains("pregnant_since")) {
                if (day - mother.value("pregnant_since", day) >= t.pregnancyDays) {
                    mother.erase("pregnant_since");
                    const std::string childUid = "hab-n" + std::to_string(day) + "-" + partnerUid;
                    const std::string sex = chance(childUid, day, 0x10bu) < 0.5 ? "F" : "M";
                    nlohmann::json child = make ? make(static_cast<uint32_t>(chance(childUid, day, 0x10du) * 4294967295.0), sex, "baby")
                                                : nlohmann::json::object();
                    if (!child.is_object()) child = nlohmann::json::object();
                    child["uid"] = childUid;
                    child["sex"] = sex;
                    child["age"] = "baby";
                    child["born_day"] = day;
                    child["age_since_day"] = day;
                    child["parents"] = {partnerUid, uid};
                    child["last_name"] = p.value("last_name", child.value("last_name", std::string()));
                    child["place"] = "home";
                    child["job"] = false;
                    child["money"] = 0;
                    for (nlohmann::json* parent : {&p, &mother}) (*parent)["children"].push_back(childUid);
                    if (const std::string home = mother.value("home_lot", std::string()); !home.empty()) {
                        child["home_lot"] = home;
                        auto& h = world["households"][home];
                        if (h.is_object()) h["members"].push_back(childUid);
                    }
                    events.push_back({"birth", partnerUid, uid, childUid});
                    born.push_back(std::move(child));
                }
            } else if ((motherAge == "young_adult" || motherAge == "adult") && (status == "couple" || status == "married") &&
                       static_cast<int>(mother.value("children", nlohmann::json::array()).size()) < t.maxChildren &&
                       chance(partnerUid, day, 0x10fu) < t.pregnancy) {
                mother["pregnant_since"] = day;
                events.push_back({"pregnant", partnerUid, uid});
            }
        }
        for (auto& child : born) people.push_back(std::move(child));
    }
    world["couples_day"] = today;
    return events;
}

} // namespace afl::game::sim
