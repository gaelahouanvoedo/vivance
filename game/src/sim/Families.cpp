#include "Families.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>

#include <pugixml.hpp>

namespace afl::game::sim {
namespace {

std::vector<std::string> words(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

// « friendship:80 romance:85 » -> {friendship: 80, romance: 85}
std::map<std::string, float> pairsOf(const std::string& text) {
    std::map<std::string, float> out;
    for (const std::string& w : words(text)) {
        const auto colon = w.find(':');
        if (colon == std::string::npos) continue;
        try {
            out[w.substr(0, colon)] = std::stof(w.substr(colon + 1));
        } catch (const std::exception&) {
        }
    }
    return out;
}

uint32_t seedOf(const std::string& text) {
    uint32_t seed = 2166136261u;   // FNV-1a : la même apparence d'une partie à l'autre
    for (const unsigned char c : text) seed = (seed ^ c) * 16777619u;
    return seed;
}

std::string keyOf(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }

// Pose (ou renforce) un lien dans save["social"] : les valeurs données remplacent celles du lien.
void setBond(nlohmann::json& social, const std::string& a, const std::string& b, const std::map<std::string, float>& values) {
    if (a.empty() || b.empty() || a == b) return;
    nlohmann::json& bond = social[keyOf(a, b)];
    if (!bond.is_object()) bond = nlohmann::json::object();
    for (const auto& [k, v] : values) bond[k] = v;
    bond["peak"] = std::max(bond.value("peak", 0.0f), bond.value("friendship", 0.0f));
    if (!bond.contains("talks")) bond["talks"] = static_cast<int>(bond.value("familiarity", 0.0f) / 4.0f);
    if (!bond.contains("last_day")) bond["last_day"] = -1;
}

} // namespace

FamilyCounts ensureFamilies(nlohmann::json& save, const std::filesystem::path& file, const WorldLifeTuning& tuning,
                            const std::function<nlohmann::json(uint32_t, const std::string&, const std::string&)>& make,
                            const std::vector<std::string>& taken) {
    FamilyCounts counts;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return counts;
    const pugi::xml_node root = doc.child("Families");
    const int version = root.attribute("version").as_int(1);
    if (!save["world"].is_object()) save["world"] = nlohmann::json::object();
    auto& world = save["world"];
    if (world.value("families_version", 0) >= version) return counts;

    // La ville repart de zéro : plus d'habitants tirés au hasard, plus de maisons attribuées au hasard.
    nlohmann::json people = nlohmann::json::array();
    nlohmann::json households = nlohmann::json::object();
    std::map<std::string, std::vector<std::string>> childrenOf;  // parent -> enfants
    std::map<std::string, std::string> partnerOf;
    std::map<std::string, std::string> statusOf;                 // married / couple

    for (pugi::xml_node fam : root.children("Family")) {
        const std::string home = fam.attribute("home").as_string();
        const std::string unit = fam.attribute("unit").as_string();
        const std::string key = unit.empty() ? home : home + ":" + unit;
        const bool housed = !home.empty() && std::ranges::find(taken, home) == taken.end();
        nlohmann::json members = nlohmann::json::array();
        for (pugi::xml_node n : fam.children("Person")) {
            const std::string uid = n.attribute("uid").as_string();
            const std::string sex = n.attribute("sex").as_string("F");
            const std::string age = n.attribute("age").as_string("adult");
            nlohmann::json person = make ? make(seedOf(uid), sex, age) : nlohmann::json::object();
            if (!person.is_object()) person = nlohmann::json::object();
            person["uid"] = uid;
            person["first_name"] = n.attribute("first").as_string();
            person["last_name"] = n.attribute("last").as_string(fam.attribute("name").as_string());
            person["sex"] = sex;
            person["age"] = age;
            person["place"] = "home";
            person["family"] = fam.attribute("id").as_string();
            if (housed) person["home_lot"] = home;
            if (!unit.empty()) person["home_unit"] = unit;
            // Métier, épargne et patrimoine : d'après son métier (<Job> de world_life.xml), sinon selon son âge.
            const std::string jobId = n.attribute("job").as_string();
            const WorldJob* job = tuning.job(jobId);
            std::string profession = jobId;
            long long monthly = job ? job->monthly : 0;
            if (jobId.empty()) {
                profession = age == "elder" ? "retired" : age == "teen" ? "student" : (age == "child" || age == "baby") ? "child" : "unemployed";
                monthly = age == "elder" ? tuning.pension : profession == "unemployed" ? tuning.pension / 2 : 0;
            }
            person["job"] = job && job->monthly > 0;
            person["profession"] = profession;
            person["money"] = startingSavings(uid, age, monthly, tuning);
            person["assets"] = residentAssets(uid, age, profession, monthly, tuning);
            // Fortune d'un habitant des familles = son compte + ses parts d'entreprises (docs/fortunes-depart.md) : son
            // compte de départ peut être écrit (money, centièmes d'ance), sans autre patrimoine tiré au hasard.
            if (const long long money = n.attribute("money").as_llong(-1); money >= 0) {
                person["money"] = money;
                person["assets"] = nlohmann::json::object();
            }
            // Sa voiture (modèle d'AutoRent, household.xml) : garée chez lui au départ (at vide = son logement) ; elle le suit
            // quand il la prend (sim/WorldLife). Sans voiture : Cab ou à pied.
            if (const std::string car = n.attribute("car").as_string(); !car.empty()) {
                person["car"] = {{"model", car}, {"at", ""}};
            }
            // Personnalité : traits, aspiration, goûts découverts en parlant ; goûts des sorties (la vie qu'il mène).
            person["traits"] = words(n.attribute("traits").as_string());
            person["aspiration"] = n.attribute("aspiration").as_string();
            nlohmann::json prefs = nlohmann::json::object();
            for (const std::string& p : words(n.attribute("prefs").as_string())) prefs[p] = 1;
            person["preferences"] = prefs;
            nlohmann::json likes = nlohmann::json::object();
            for (const auto& [taste, weight] : pairsOf(n.attribute("likes").as_string())) likes[taste] = weight;
            person["likes"] = likes;
            // Couple, parents, enfants.
            if (const std::string partner = n.attribute("partner").as_string(); !partner.empty()) {
                partnerOf[uid] = partner;
                statusOf[uid] = n.attribute("couple").as_string("married");
                person["couple"] = {{"status", statusOf[uid]}, {"partner", partner}};
            } else {
                person["couple"] = {{"status", "single"}};
            }
            nlohmann::json parents = nlohmann::json::array();
            for (const std::string& p : words(n.attribute("parents").as_string())) {
                parents.push_back(p);
                childrenOf[p].push_back(uid);
            }
            for (const std::string& c : words(n.attribute("children").as_string())) childrenOf[uid].push_back(c);
            if (!parents.empty()) person["parents"] = parents;
            members.push_back(uid);
            people.push_back(std::move(person));
            ++counts.people;
        }
        if (housed) {
            households[key] = {{"name", fam.attribute("name").as_string()}, {"members", members}};
            ++counts.households;
        }
    }
    // Enfants (et parents posés par l'enfant ou par le parent, comme le grand-père Bonvivant).
    for (auto& person : people) {
        const std::string uid = person.value("uid", std::string());
        if (const auto it = childrenOf.find(uid); it != childrenOf.end()) person["children"] = it->second;
        for (const auto& [parent, kids] : childrenOf) {
            if (std::ranges::find(kids, uid) == kids.end()) continue;
            auto& parents = person["parents"];
            if (!parents.is_array()) parents = nlohmann::json::array();
            if (std::ranges::find(parents, nlohmann::json(parent)) == parents.end()) parents.push_back(parent);
        }
    }
    world["people"] = people;
    world["households"] = households;
    // Ancien personnel des lieux tiré au hasard (serveurs, patrons d'avant...) : il quitte la ville ; les postes sont repris
    // par les familles (townies.xml resident) ou par quelqu'un de nouveau.
    if (save.contains("townies") && save["townies"].is_array()) {
        for (auto& t : save["townies"]) {
            if (!t.value("resident", false)) t["alive"] = false;
        }
    }
    world["families_version"] = version;
    world["ages_version"] = 1;   // pas de rééquilibrage des âges : la ville est celle des familles

    // Relations de départ : familles (couples, parents, frères et sœurs, grands-parents) puis liens entre familles.
    auto& social = save["social"];
    if (!social.is_object()) social = nlohmann::json::object();
    const pugi::xml_node fb = root.child("FamilyBonds");
    const auto kind = [&](const char* k) { return pairsOf(fb.attribute(k).as_string()); };
    std::set<std::string> done;
    const auto link = [&](const std::string& a, const std::string& b, const std::map<std::string, float>& v) {
        if (done.insert(keyOf(a, b)).second) ++counts.bonds;
        setBond(social, a, b, v);
    };
    for (const auto& [a, b] : partnerOf) link(a, b, kind(statusOf[a] == "married" ? "spouse" : "partner"));
    for (const auto& [parent, kids] : childrenOf) {
        for (size_t i = 0; i < kids.size(); ++i) {
            link(parent, kids[i], kind("parent"));
            for (size_t j = i + 1; j < kids.size(); ++j) link(kids[i], kids[j], kind("sibling"));
            if (const auto grand = childrenOf.find(kids[i]); grand != childrenOf.end()) {
                for (const std::string& g : grand->second) link(parent, g, kind("grandparent"));
            }
        }
    }
    for (pugi::xml_node n : root.children("Bond")) {
        std::map<std::string, float> v;
        for (const char* k : {"friendship", "romance", "trust", "respect", "familiarity"}) {
            if (const pugi::xml_attribute a = n.attribute(k)) v[k] = a.as_float();
        }
        link(n.attribute("a").as_string(), n.attribute("b").as_string(), v);
    }

    // Parts des entreprises : chaque <Owner> donne à un habitant sa part (share) ; le patron est celui qui en a le plus
    // (person["owns"]). La Bourse remet les actions d'après person["stakes"] (sim/CityEconomy assignOwners).
    for (pugi::xml_node n : root.children("Owner")) {
        const std::string company = n.attribute("company").as_string();
        const std::string uid = n.attribute("uid").as_string();
        const double share = n.attribute("share").as_double(0.0);
        for (auto& p : world["people"]) {
            if (p.value("uid", std::string()) != uid) continue;
            if (share > 0.0) {
                if (!p.contains("stakes") || !p["stakes"].is_object()) p["stakes"] = nlohmann::json::object();
                p["stakes"][company] = share;
                if (!n.attribute("main").as_bool(true)) continue;   // simple associé : pas le patron
            }
            // Un patron peut tenir plusieurs entreprises (Cab, Dlivr, AutoRent) : person["owns"] est une liste.
            if (!p.contains("owns") || !p["owns"].is_array()) p["owns"] = nlohmann::json::array();
            if (std::ranges::find(p["owns"], nlohmann::json(company)) == p["owns"].end()) p["owns"].push_back(company);
        }
        // Ancien propriétaire (un habitant d'avant) : retiré ; la Bourse donne la part du patron à son vrai patron.
        if (save.contains("stocks") && save["stocks"].is_object() && save["stocks"].contains("owner") && save["stocks"]["owner"].is_object()) {
            save["stocks"]["owner"].erase(company);
            if (save["stocks"].contains("staked") && save["stocks"]["staked"].is_object()) save["stocks"]["staked"].erase(company);
        }
    }
    return counts;
}

} // namespace afl::game::sim
