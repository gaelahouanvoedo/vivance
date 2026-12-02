// Habitants de la ville (PNJ) d'un lieu : propriétaire qui se promène, personnel à son poste (buffet, bar...).
// Les postes sont décrits par data/tuning/townies.xml ; les personnes qui les tiennent ont une fiche dans
// save["townies"] (prénom, nom, âge qui avance avec le temps, apparence, poste). Quand l'une d'elles s'éteint
// (sim/TimeSession : vieillissement), son poste est repris à la visite suivante : par une nouvelle personne, ou par
// son fils (succession="heir" : le propriétaire).
#include "LiveMode.hpp"
#include "LoadingPulse.hpp"
#include "LiveSim.hpp"

#include <chrono>
#include <set>
#include <algorithm>
#include <cmath>
#include <functional>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <pugixml.hpp>

#include "afl/core/Log.hpp"
#include "cas/Appearance.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"
#include "afl/scene/SkinnedModel.hpp"
#include "cas/NameBank.hpp"

namespace afl::game::live {

namespace {

// Direction d'où l'on utilise un meuble selon sa rotation (0 : +Z, 1 : -X, 2 : -Z, 3 : +X).
glm::vec2 useDirection(int rotation) {
    switch (rotation % 4) {
    case 1: return {-1.0f, 0.0f};
    case 2: return {0.0f, -1.0f};
    case 3: return {1.0f, 0.0f};
    default: return {0.0f, 1.0f};
    }
}

float headingOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

uint32_t seedOf(const std::string& text) { return static_cast<uint32_t>(std::hash<std::string>{}(text)); }

} // namespace

void LiveMode::loadTownies(const std::filesystem::path& root, const std::filesystem::path& library,
                           const std::filesystem::path& mocap) {
    townLibrary_ = library;
    townMocap_ = mocap;
    // Animations transposées d'avance sur chaque squelette (homme / femme, enfant à senior), en arrière-plan : le
    // premier habitant de chaque squelette ne gèle plus le jeu plusieurs secondes. Une fois par lancement.
    static bool warmed = false;
    if (!warmed) {
        warmed = true;
        for (const char* sex : {"m", "f"}) {
            for (const char* age : {"child", "teen", "young_adult", "adult", "elder"}) {
                // Corps, yeux et cils ont chacun leur squelette (os de repos un peu différents) ; les vêtements suivent
                // celui du corps.
                for (const char* part : {"body.glb", "eyes.glb", "lashes.glb"}) {
                    const auto model = root / "assets" / "cas" / (std::string(sex) + "_" + age) / part;
                    if (!std::filesystem::exists(model)) continue;
                    for (const auto& lib : {library, mocap}) {
                        if (std::filesystem::exists(lib)) SkinnedModel::warmAnimationLibrary(model, lib);
                    }
                }
            }
        }
    }
    pugi::xml_document doc;
    if (!cas_ || !doc.load_file((root / "data" / "tuning" / "townies.xml").c_str())) return;
    const cas::NameBank names(root);
    const long long today = save_.value("time", nlohmann::json::object()).value("minutes", 0LL) / (24 * 60) + 1;
    if (!save_.contains("townies") || !save_["townies"].is_array()) save_["townies"] = nlohmann::json::array();
    // Noms français (banque de noms du 25 novembre 2026) : habitants de la ville et personnel des lieux des parties plus
    // anciennes renommés une fois, d'après leur identifiant ; un fils qui a succédé garde le nom de son père, un nom
    // imposé par le poste (townies.xml last_name) est remis plus bas. La famille du joueur garde ses noms.
    if (save_.value("names_version", 1) < 2) {
        const auto rename = [&](nlohmann::json& person) {
            std::mt19937 rng(seedOf(person.value("uid", std::string()) + "-nom"));
            person["first_name"] = names.firstName(person.value("sex", std::string("F")), rng);
            person["last_name"] = names.lastName(rng);
        };
        if (save_.contains("world") && save_["world"].contains("people") && save_["world"]["people"].is_array()) {
            for (auto& p : save_["world"]["people"]) rename(p);
        }
        auto& staff = save_["townies"];
        for (auto& t : staff) rename(t);
        for (auto& t : staff) {
            const std::string parent = t.value("parent", std::string());
            for (const auto& father : staff) {
                if (!parent.empty() && father.value("uid", std::string()) == parent) t["last_name"] = father.value("last_name", std::string());
            }
        }
        save_["names_version"] = 2;
    }
    // Personnel de maison engagé avant la banque de noms française : un prénom de la banque, d'après son poste.
    if (save_.value("names_version", 1) < 3) {
        if (save_.contains("staff") && save_["staff"].is_object()) {
            for (auto& [role, person] : save_["staff"].items()) {
                if (!person.is_object()) continue;
                std::mt19937 rng(seedOf(role + "-personnel"));
                person["name"] = names.firstName(seedOf(role) % 2 == 0 ? "F" : "M", rng);
            }
        }
        save_["names_version"] = 3;
    }
    // Tenue imposée par le poste (townies.xml : outfit, top, bottom, shoes, hair), si disponible pour son âge.
    const auto dress = [&](cas::Appearance& look, const pugi::xml_node& t) {
        if (std::string(t.attribute("hair").as_string()) == "none") look.hair.clear();  // crâne rasé
        for (const char* category : {"outfit", "top", "bottom", "shoes", "hair", "hat"}) {
            const std::string v = t.attribute(category).as_string();
            if (v.empty() || !cas_->available(category, v, look.sex, look.age)) continue;
            const std::string c = category;
            if (c == "outfit") {
                look.outfit = v;
                look.top.clear();
                look.bottom.clear();
            } else if (c == "top" || c == "bottom") {
                (c == "top" ? look.top : look.bottom) = v;
                look.outfit.clear();
            } else if (c == "hat") {
                look.hat = v;
            } else {
                (c == "shoes" ? look.shoes : look.hair) = v;
            }
        }
    };
    auto& people = save_["townies"];
    // Places nommées du lieu (x, z dans le repère du terrain ; hauteur d'assise ; cap) : assets/city/lieux/<lieu>.ambient.json.
    auto& spots = spots_;
    std::map<std::string, glm::ivec4> zones;
    if (std::ifstream in(root / "assets" / "city" / "lieux" / (lotId_ + ".ambient.json")); in) {
        try {
            const auto json = nlohmann::json::parse(in);
            const glm::vec2 half{static_cast<float>(blueprint_.width()) * 0.5f, static_cast<float>(blueprint_.depth()) * 0.5f};
            // Zones nommées (promenade d'un habitant limitée à l'intérieur...) : [x0, z0, x1, z1], repère centré, m.
            for (const auto& [name, z] : json.value("zones", nlohmann::json::object()).items()) {
                if (!z.is_array() || z.size() != 4) continue;
                zones[name] = glm::ivec4(static_cast<int>(std::ceil(z[0].get<float>() + half.x - 0.1f)),
                                         static_cast<int>(std::ceil(z[1].get<float>() + half.y - 0.1f)),
                                         static_cast<int>(std::floor(z[2].get<float>() + half.x + 0.1f)),
                                         static_cast<int>(std::floor(z[3].get<float>() + half.y + 0.1f)));
            }
            for (const auto& [name, p] : json.value("spots", nlohmann::json::object()).items()) {
                spots[name] = glm::vec4(p.value("x", 0.0f) + half.x, p.value("z", 0.0f) + half.y,
                                        p.value("seat", p.value("floor", 0.0f)), p.value("yaw", 0.0f));
            }
        } catch (const std::exception& e) {
            AFL_WARN("Places du lieu {} illisibles : {}", lotId_, e.what());
        }
    }
    for (pugi::xml_node lot : doc.child("Townies").children("Lot")) {
        if (lotId_ != lot.attribute("id").as_string()) continue;
        for (pugi::xml_node here : lot.children("Townie")) {
            // La même personne peut fréquenter plusieurs lieux (person="lieu/poste" : le propriétaire du bar au carré
            // VIP de la boîte) : sa fiche et sa description viennent de son poste d'origine ; ici, sa place.
            pugi::xml_node t = here;
            std::string slot = lotId_ + "/" + here.attribute("slot").as_string();
            if (const std::string ref = here.attribute("person").as_string(); !ref.empty()) {
                slot = ref;
                const auto cut = ref.find('/');
                for (pugi::xml_node other : doc.child("Townies").children("Lot")) {
                    if (ref.substr(0, cut) != other.attribute("id").as_string()) continue;
                    for (pugi::xml_node n : other.children("Townie")) {
                        if (ref.substr(cut + 1) == n.attribute("slot").as_string()) t = n;
                    }
                }
            }
            // Poste tenu par un habitant de la ville (families.xml, resident) : sa fiche vient de lui (apparence, nom,
            // personnalité), on le retrouve chez lui comme au travail. Sinon, la personne qui tient ce poste ; personne
            // (première visite, ou elle s'est éteinte) : on la crée plus bas.
            auto holder = people.end();
            if (const std::string resident = t.attribute("resident").as_string(); !resident.empty()) {
                const nlohmann::json* person = nullptr;
                if (save_.contains("world") && save_["world"].contains("people") && save_["world"]["people"].is_array()) {
                    for (const auto& p : save_["world"]["people"]) {
                        if (p.value("uid", std::string()) == resident) person = &p;
                    }
                }
                if (person) {
                    holder = std::ranges::find_if(people, [&](const nlohmann::json& p) { return p.value("uid", std::string()) == resident; });
                    if (holder == people.end()) {
                        cas::Appearance look = cas::Appearance::fromJson(*person);
                        look.hat.clear();
                        nlohmann::json record = look.toJson();
                        record["uid"] = resident;
                        record["last_name"] = person->value("last_name", std::string());
                        record["lot"] = slot.substr(0, slot.find('/'));
                        record["slot"] = slot;
                        record["role"] = t.attribute("role").as_string();
                        record["alive"] = true;
                        record["age_since_day"] = today;
                        record["resident"] = true;
                        AFL_INFO("PNJ {} {} : {} du lieu {} (habitant de la ville)", record.value("first_name", std::string()),
                                 record.value("last_name", std::string()), record.value("role", std::string()), lotId_);
                        people.push_back(std::move(record));
                        holder = people.end() - 1;
                    }
                }
            }
            if (holder == people.end()) {
                holder = std::ranges::find_if(people, [&](const nlohmann::json& p) {
                    return p.value("slot", std::string()) == slot && p.value("alive", true) && !p.value("resident", false);
                });
            }
            if (holder == people.end()) {
                const nlohmann::json* before = nullptr;  // celle qui le tenait avant (la dernière éteinte)
                int held = 0;
                for (const auto& p : people) {
                    if (p.value("slot", std::string()) != slot) continue;
                    ++held;
                    if (!before || p.value("died_day", 0LL) >= before->value("died_day", 0LL)) before = &p;
                }
                const std::string uid = "pnj-" + slot + "-" + std::to_string(held + 1);
                std::mt19937 rng(seedOf(uid));
                // Succession : le fils reprend (propriétaire) ; sinon quelqu'un de nouveau, selon le poste.
                const bool heir = before && std::string(t.attribute("succession").as_string()) == "heir";
                const std::string sex = heir ? "M" : t.attribute("sex").as_string();
                const std::string age = heir ? "young_adult" : t.attribute("age").as_string("young_adult");
                cas::Appearance look = cas::Appearance::random(*cas_, names, rng, sex, age);
                const std::string family = heir ? before->value("skin_family", std::string()) : t.attribute("skin").as_string();
                if (!family.empty()) {
                    for (const char* stage : {"young_", "middleage_", "old_"}) {
                        if (cas_->skin(stage + family)) {
                            look.skin = cas_->skinForAge(stage + family, look.sex, look.age);
                            break;
                        }
                    }
                }
                look.hat.clear();
                dress(look, t);
                nlohmann::json record = look.toJson();
                record["uid"] = uid;
                const std::string fixedName = t.attribute("last_name").as_string();  // nom imposé par le poste
                record["last_name"] = heir ? before->value("last_name", std::string()) : !fixedName.empty() ? fixedName : names.lastName(rng);
                record["lot"] = slot.substr(0, slot.find('/'));
                record["slot"] = slot;
                record["role"] = t.attribute("role").as_string();
                record["alive"] = true;
                record["age_since_day"] = today;
                record["skin_family"] = family;
                if (heir) record["parent"] = before->value("uid", std::string());
                AFL_INFO("PNJ {} {} : nouveau {} du lieu {}{}", record.value("first_name", std::string()),
                         record.value("last_name", std::string()), record.value("role", std::string()), lotId_,
                         heir ? " (succède à son père)" : "");
                people.push_back(std::move(record));
                holder = people.end() - 1;
            }
            // Nom de famille imposé par le poste (ajouté après coup) : le titulaire d'origine le prend ; ses héritiers
            // le gardent (ils portent celui de leur père).
            if (const std::string fixedName = t.attribute("last_name").as_string();
                !fixedName.empty() && !holder->contains("parent") && holder->value("last_name", std::string()) != fixedName) {
                (*holder)["last_name"] = fixedName;
            }
            (*holder)["role"] = t.attribute("role").as_string();  // le rôle du poste fait foi (il peut changer dans le tuning)
            const nlohmann::json& who = *holder;
            cas::Appearance look = cas::Appearance::fromJson(who);
            look.hat.clear();  // un chapeau seulement si le poste en donne un
            dress(look, t);  // la tenue du poste (uniforme, costume...), à chaque visite : on peut la changer dans le tuning
            // Teint du poste (townies.xml skin), s'il est donné et que ce n'est pas un fils qui a succédé (il a celui de
            // son père) : appliqué à chaque visite, on peut le changer dans le tuning.
            if (const std::string family = t.attribute("skin").as_string(); !family.empty() && !holder->contains("parent")) {
                if (cas_->skin("young_" + family)) {
                    look.skin = "young_" + family;
                    (*holder)["skin_family"] = family;
                }
            }
            look.skin = cas_->skinForAge(look.skin, look.sex, look.age);  // la peau de son âge (il vieillit)
            auto sim = std::make_unique<Sim>();
            sim->townie = true;
            sim->member = std::numeric_limits<size_t>::max();
            sim->uid = who.value("uid", std::string());
            sim->name = look.firstName;
            sim->lastName = who.value("last_name", std::string());
            sim->role = who.value("role", std::string());
            sim->behavior = here.attribute("behavior").as_string("wander");
            sim->age = look.age;
            const auto slider = look.sliders.find("height");
            sim->height = cas_->heightCm(look.sex, look.age, slider != look.sliders.end() ? slider->second : 0.0f).value_or(165.0f) / 100.0f;
            sim->body = std::make_unique<cas::CharacterAssembly>(scene_, *cas_);
            sim->body->setVariantKey(sim->uid);
            sim->body->apply(look);
            sim->dayLook = look;
            sim->profile = profileOf(look);
            sim->needs = sim::Needs::fromJson(needsTuning_, nlohmann::json::object());
            if (std::filesystem::exists(library)) sim->body->addAnimationLibrary(library);
            if (std::filesystem::exists(mocap)) sim->body->addAnimationLibrary(mocap);
            loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
            std::mt19937 rng(seedOf(sim->uid + "-place"));
            if (const std::string area = here.attribute("area").as_string(); !area.empty()) {
                if (const auto z = zones.find(area); z != zones.end()) sim->area = z->second;
                else AFL_WARN("PNJ {} : zone {} absente du lieu {}", sim->uid, area, lotId_);
            }
            if (sim->behavior == "seat" || sim->behavior == "spot") {
                // Assis à une place nommée du lieu (banquette du carré VIP...) : <lieu>.ambient.json « spots ».
                const std::string spot = here.attribute("spot").as_string();
                const auto it = spots.find(spot);
                if (it == spots.end()) {
                    AFL_WARN("PNJ {} : place {} absente du lieu {}", sim->uid, spot, lotId_);
                    continue;
                }
                sim->pos = glm::vec2(it->second.x, it->second.y);
                sim->seatPos = sim->pos;
                sim->roams = here.attribute("wander").as_bool(false);
                sim->seatY = it->second.z;
                sim->face = it->second.w;
                sim->heading = sim->face;
                sim->posture = sim->behavior == "seat" ? "sit" : "stand";
                std::istringstream words(here.attribute("anims").as_string());
                for (std::string w; words >> w;) sim->spotAnims.push_back(w);
                if (!sim->spotAnims.empty()) sim->anim = sim->spotAnims.front();
            } else if (sim->behavior == "post") {
                // Derrière l'élément fixe du poste (côté opposé aux clients), tourné vers eux ; il va et vient le long.
                const std::string fixture = here.attribute("fixture").as_string();
                const auto& items = blueprint_.furniture();
                const auto it = std::ranges::find_if(items, [&](const build::Furniture& f) { return f.id == fixture; });
                if (it == items.end()) {
                    AFL_WARN("PNJ {} : élément {} absent du lieu {}", sim->uid, fixture, lotId_);
                    continue;
                }
                glm::vec2 use = useDirection(it->rotation);
                // side="x+" / "x-" / "z+" / "z-" : le côté de l'élément où il se tient (bord d'un bassin), tourné vers lui.
                if (const std::string side = here.attribute("side").as_string(); side.size() == 2) {
                    const float sgn = side[1] == '+' ? 1.0f : -1.0f;
                    use = side[0] == 'x' ? glm::vec2(-sgn, 0.0f) : glm::vec2(0.0f, -sgn);
                }
                const glm::vec2 center{static_cast<float>(it->x) + static_cast<float>(it->spanX()) * 0.5f,
                                       static_cast<float>(it->z) + static_cast<float>(it->spanZ()) * 0.5f};
                const bool acrossX = use.x != 0.0f;
                const float halfDepth = static_cast<float>(acrossX ? it->spanX() : it->spanZ()) * 0.5f;
                const float halfLength = static_cast<float>(acrossX ? it->spanZ() : it->spanX()) * 0.5f;
                const glm::vec2 along = acrossX ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
                const float span = std::max(0.0f, halfLength - 0.6f) * std::clamp(here.attribute("roam").as_float(0.8f), 0.0f, 1.0f);
                const glm::vec2 base = center - use * (halfDepth + here.attribute("behind").as_float(0.55f));
                sim->postA = base - along * span;
                sim->postB = base + along * span;
                sim->pos = base + along * (std::clamp(here.attribute("at").as_float(0.0f), -1.0f, 1.0f) * span);
                sim->face = headingOf(use);
                sim->heading = sim->face;
                sim->level = it->level;
            } else {  // se promène : départ sur une case libre au hasard du rez-de-chaussée
                const glm::ivec4 box = sim->area.value_or(glm::ivec4(0, 0, blueprint_.width(), blueprint_.depth()));
                for (int tries = 0; tries < 300; ++tries) {
                    const build::Cell c{std::uniform_int_distribution<int>(box.x, std::max(box.x, box.z - 1))(rng),
                                        std::uniform_int_distribution<int>(box.y, std::max(box.y, box.w - 1))(rng), 0};
                    if (nav_->walkable(c) && nav_->stairOf(c) < 0) {
                        sim->pos = glm::vec2(c.x, c.z) + 0.5f;
                        break;
                    }
                }
            }
            sim->standPos = sim->pos;
            // Sa place de travail (reprise par un personnage de la famille qui travaille ici) : devant sa chaise (assis),
            // à sa place (debout), au milieu de son comptoir, ou là où il commence sa ronde.
            sim->staffSlot = lotId_ + "/" + here.attribute("slot").as_string();
            sim->workPos = sim->behavior == "seat" ? sim->seatPos + glm::vec2(std::sin(sim->face), std::cos(sim->face)) * 0.45f
                         : sim->behavior == "post" ? (sim->postA + sim->postB) * 0.5f
                                                   : sim->pos;
            sim->workFace = sim->face;
            sim->workLevel = sim->level;
            // Lien avec une autre personne du lieu (partner="poste" : sa compagne) : une romance déjà là.
            if (const std::string partner = here.attribute("partner").as_string(); !partner.empty()) {
                for (const auto& p : people) {
                    if (p.value("slot", std::string()) != partner || !p.value("alive", true)) continue;
                    sim::Bond& bond = social_.bond(sim->uid, p.value("uid", std::string()));
                    if (bond.romance < 40.0f) bond.romance = 60.0f, bond.friendship = std::max(bond.friendship, 45.0f);
                }
            }
            sims_.push_back(std::move(sim));
        }
    }
}

// ------------------------------------------------------------------ personnes de passage
std::unique_ptr<LiveMode::Sim> LiveMode::townPerson(const std::string& uid, const nlohmann::json& lookJson, const std::string& role) {
    if (!cas_) return nullptr;
    const auto started = std::chrono::steady_clock::now();
    cas::Appearance look = cas::Appearance::fromJson(lookJson);
    look.skin = cas_->skinForAge(look.skin, look.sex, look.age);
    // Terrain chargé : pas prêt -> préparé en arrière-plan, l'appelant réessaiera (le livreur passe toujours).
    if (deferTownies_ && role != "courier" && !cas::CharacterAssembly::prepare(*cas_, look)) {
        static std::set<std::string> announced;
        if (announced.insert(uid).second) AFL_INFO("Habitant {} ({}) : fichiers préparés en arrière-plan", uid, role);
        return nullptr;
    }
    // Un seul par image : les autres attendent l'image suivante (ils sont prêts, l'appelant réessaie).
    if (deferTownies_ && role != "courier" && townBuiltThisFrame_ > 0) return nullptr;
    ++townBuiltThisFrame_;
    auto sim = std::make_unique<Sim>();
    sim->townie = true;
    sim->member = std::numeric_limits<size_t>::max();
    sim->uid = uid;
    sim->name = look.firstName;
    sim->lastName = lookJson.value("last_name", std::string());
    sim->role = role;
    sim->behavior = "visitor";
    sim->age = look.age;
    const auto slider = look.sliders.find("height");
    sim->height = cas_->heightCm(look.sex, look.age, slider != look.sliders.end() ? slider->second : 0.0f).value_or(170.0f) / 100.0f;
    sim->body = std::make_unique<cas::CharacterAssembly>(scene_, *cas_);
    sim->body->setVariantKey(uid);
    sim->body->apply(look);
    sim->dayLook = look;
    sim->profile = profileOf(look);
    sim->needs = sim::Needs::fromJson(needsTuning_, nlohmann::json::object());
    dressForPlace(*sim, look);  // maillot prêt pour nager, tenue de sport au gym
    if (std::filesystem::exists(townLibrary_)) sim->body->addAnimationLibrary(townLibrary_);
    if (std::filesystem::exists(townMocap_)) sim->body->addAnimationLibrary(townMocap_);
    loadingPulse();
    AFL_INFO("Habitant {} ({}) fabriqué en {:.0f} ms", uid, role,
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    return sim;
}

bool LiveMode::addVisitor(const std::string& uid, const nlohmann::json& lookJson, glm::vec2 local, float heading) {
    removeVisitor(uid);
    auto sim = townPerson(uid, lookJson, "courier");
    if (!sim) return false;
    sim->pos = local;
    sim->heading = heading;
    sim->face = heading;
    sims_.push_back(std::move(sim));
    return true;
}

bool LiveMode::addResident(const std::string& uid, const nlohmann::json& look, bool entering, const std::vector<std::string>& uses) {
    if (std::ranges::any_of(sims_, [&](const auto& s) { return s->uid == uid; })) return false;
    auto sim = townPerson(uid, look, "resident");
    if (!sim) return false;
    // Il vient pour une activité (manger, nager, faire du sport...) : il prend les actions du lieu qui vont avec, au
    // meuble qui les propose, comme la famille ; entre deux, il se promène (comme les habitants « wander » de
    // townies.xml). Il arrive par l'entrée, ou il est déjà là (sur une case libre au hasard) quand on arrive.
    sim->behavior = "wander";
    sim->uses = uses;
    const glm::vec2 door = entry();
    sim->pos = door;
    if (!entering) {
        std::mt19937 rng(seedOf(uid + "-place"));
        for (int tries = 0; tries < 300; ++tries) {
            const build::Cell c{std::uniform_int_distribution<int>(0, std::max(0, blueprint_.width() - 1))(rng),
                                std::uniform_int_distribution<int>(0, std::max(0, blueprint_.depth() - 1))(rng), 0};
            if (nav_->walkable(c) && nav_->stairOf(c) < 0) {
                sim->pos = glm::vec2(c.x, c.z) + 0.5f;
                break;
            }
        }
    }
    sim->standPos = sim->pos;
    sim->townWait = minute_ + (entering ? 0 : std::uniform_int_distribution<long long>(0, 20)(random_));
    sims_.push_back(std::move(sim));
    return true;
}

void LiveMode::residentLeave(const std::string& uid) {
    for (auto& s : sims_) {
        if (!s->townie || s->role != "resident" || s->uid != uid || s->behavior == "leaving") continue;
        // Il repart par l'entrée ; arrivé, il disparaît (update). Ce qu'il faisait s'arrête d'abord (il se lève, se
        // rhabille après la baignade, laisse son assiette).
        s->queue.clear();
        s->pendingAction.clear();
        s->pendingFurniture = -1;
        if (!s->action.empty()) finish(*s);
        s->carrying.clear();
        s->behavior = "leaving";
        s->seated = false;
        const auto route = nav_->path(onLot(s->pos, s->level), doorCell());
        s->path.clear();
        if (route && !route->empty()) follow(*s, *route);
        s->path.push_back({entry(), 0});
        s->next = 0;
        s->walking = true;
    }
}

std::vector<std::string> LiveMode::residents() const {
    std::vector<std::string> out;
    for (const auto& s : sims_) {
        if (s->townie && s->role == "resident" && s->behavior != "leaving") out.push_back(s->uid);
    }
    return out;
}

bool LiveMode::addPasserby(const std::string& uid, const nlohmann::json& look, glm::vec2 local) {
    if (std::ranges::any_of(sims_, [&](const auto& s) { return s->uid == uid; })) return false;
    auto sim = townPerson(uid, look, "passerby");
    if (!sim) return false;
    sim->pos = local;
    sim->standPos = local;
    sims_.push_back(std::move(sim));
    return true;
}

bool LiveMode::addDriver(const std::string& uid, const nlohmann::json& look) {
    if (std::ranges::any_of(sims_, [&](const auto& s) { return s->uid == uid; })) return false;
    auto sim = townPerson(uid, look, "driver");
    if (!sim) return false;
    sim->away = true;  // pas sur le terrain : ni collisions, ni discussions ; dessiné seulement assis dans sa voiture
    sims_.push_back(std::move(sim));
    return true;
}

void LiveMode::seatInCar(const std::string& uid, const std::optional<glm::mat4>& seat) {
    Sim* sim = byUid(uid);
    if (!sim) return;
    if (!seat) {
        sim->carSeat.reset();
        return;
    }
    // Bassin de l'animation assise posé à sa hauteur au-dessus de l'assise (fesses SUR le coussin : mesure de
    // l'animation, comme sur une chaise ; repli 10 cm), tourné vers l'avant de la voiture (le modèle du personnage
    // regarde vers +Z), à l'échelle du personnage.
    const float scale = sim->body->scale();
    const auto fit = seatFits_.find(sim->body->variantOf("Sit"));
    const float above = fit != seatFits_.end() ? fit->second.below * scale : 0.1f;
    glm::mat4 m = glm::translate(*seat, glm::vec3(0.0f, above, 0.0f));
    m = glm::rotate(m, glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
    if (const auto pelvis = sim->body->jointAt("Sit", 0.0f, "pelvis")) m = glm::translate(m, -*pelvis * scale);
    if (!sim->carSeat) sim->body->play("Sit", 0.3f);
    sim->carSeat = glm::scale(m, glm::vec3(scale));
}
bool LiveMode::arriveFromElsewhere(const std::string& uid, glm::vec2 curb, const nlohmann::json& needs) {
    Sim* sim = byUid(uid);
    if (!sim || !sim->elsewhere) return false;
    // Il revient avec les besoins qu'il a maintenant (la ville les a fait vivre), puis rentre comme du travail.
    sim->needs = sim::Needs::fromJson(needsTuning_, needs);
    sim->elsewhere = false;
    sim->away = true;
    sim->awayFor = "outing";
    comeBack(uid, curb, entry());
    return true;
}

std::map<std::string, float> LiveMode::tastesOf(const std::string& uid) const {
    for (const auto& s : sims_) {
        if (!s->townie && s->uid == uid) return s->profile.bonus;
    }
    return {};
}

nlohmann::json LiveMode::randomLook(const std::string& sex, const std::string& age, unsigned seed) const {
    if (!cas_) return nlohmann::json::object();
    static const cas::NameBank names(root_);   // lue une fois (data/tuning/names.xml) : passants et chauffeurs en tirent sans cesse
    std::mt19937 rng(seed);
    nlohmann::json look = cas::Appearance::random(*cas_, names, rng, sex, age).toJson();
    look["last_name"] = names.lastName(rng);  // prénom et nom (banque de noms), comme le personnel des lieux
    return look;
}

bool LiveMode::lookReady(const nlohmann::json& lookJson) const {
    if (!cas_) return true;
    cas::Appearance look = cas::Appearance::fromJson(lookJson);
    look.skin = cas_->skinForAge(look.skin, look.sex, look.age);
    return cas::CharacterAssembly::prepare(*cas_, look);
}

std::unique_ptr<cas::CharacterAssembly> LiveMode::portraitBody(const std::string& uid, const nlohmann::json& lookJson) {
    if (!cas_) return nullptr;
    cas::Appearance look = cas::Appearance::fromJson(lookJson);
    look.skin = cas_->skinForAge(look.skin, look.sex, look.age);
    auto body = std::make_unique<cas::CharacterAssembly>(scene_, *cas_);
    body->setVariantKey(uid);
    body->apply(look);
    if (std::filesystem::exists(townLibrary_)) body->addAnimationLibrary(townLibrary_);
    if (std::filesystem::exists(townMocap_)) body->addAnimationLibrary(townMocap_);
    body->play("Idle");
    body->update(0.0f);
    return body;
}

void LiveMode::removeVisitor(const std::string& uid) {
    std::erase_if(sims_, [&](const std::unique_ptr<Sim>& s) { return s->townie && (s->role == "courier" || s->role == "passerby" || s->role == "resident" || s->role == "driver") && s->uid == uid; });
}

namespace {
template <typename List>
auto* visitorIn(List& sims, const std::string& uid) {
    for (auto& s : sims) {
        if (s->townie && (s->role == "courier" || s->role == "passerby" || s->role == "driver") && s->uid == uid) return s.get();
    }
    return static_cast<decltype(sims.front().get())>(nullptr);
}
} // namespace

void LiveMode::rideVisitor(const std::string& uid, glm::vec2 local, float heading, float seatY) {
    Sim* s = visitorIn(sims_, uid);
    if (!s) return;
    // Assis : comme un habitant sur sa banquette (bassin posé sur l'assise), sans se lever tout seul.
    s->behavior = "seat";
    s->seated = true;
    s->roams = false;
    s->spotAnims = {"Sit"};
    s->anim = "Sit";
    s->seatY = seatY;
    s->path.clear();
    s->walking = false;
    s->pos = local;
    s->heading = heading;
    s->face = heading;
}

bool LiveMode::walkVisitor(const std::string& uid, glm::vec2 local) {
    Sim* s = visitorIn(sims_, uid);
    if (!s) return false;
    s->behavior = "visitor";
    s->seated = false;
    s->spotAnims.clear();
    s->anim.clear();
    const build::Cell from = onLot(s->pos, 0);
    const build::Cell to{static_cast<int>(std::floor(local.x)), static_cast<int>(std::floor(local.y)), 0};
    const auto route = nav_->path(from, to);
    s->path.clear();
    if (route && !route->empty()) follow(*s, *route);
    s->path.push_back({local, 0});   // le dernier pas : exactement là
    s->next = 0;
    s->walking = true;
    return route.has_value();
}

void LiveMode::walkVisitorStraight(const std::string& uid, glm::vec2 local) {
    Sim* s = visitorIn(sims_, uid);
    if (!s) return;
    s->behavior = "visitor";
    s->seated = false;
    s->spotAnims.clear();
    s->anim.clear();
    s->path = {{local, 0}};
    s->next = 0;
    s->walking = true;
}

void LiveMode::walkVisitorPath(const std::string& uid, const std::vector<glm::vec2>& points) {
    Sim* s = visitorIn(sims_, uid);
    if (!s || points.empty()) return;
    s->behavior = "visitor";
    s->seated = false;
    s->spotAnims.clear();
    s->anim.clear();
    s->path.clear();
    for (const glm::vec2 p : points) s->path.push_back({p, 0});
    s->next = 0;
    s->walking = true;
}

bool LiveMode::visitorWalking(const std::string& uid) const {
    const Sim* s = visitorIn(sims_, uid);
    return s && !s->path.empty();
}

bool LiveMode::visitorBusy(const std::string& uid) const {
    const Sim* s = visitorIn(sims_, uid);
    if (!s) return false;
    if (!s->action.empty()) return true;   // on lui parle
    // Quelqu'un vient lui parler (saluer, discuter) : il l'attend.
    return std::ranges::any_of(sims_, [&](const auto& o) {
        return o.get() != s && !o->pendingAction.empty() && o->pendingChoice == s->name;
    });
}

glm::vec2 LiveMode::visitorPos(const std::string& uid) const {
    const Sim* s = visitorIn(sims_, uid);
    return s ? s->pos : glm::vec2(0.0f);
}

void LiveMode::visitorCarry(const std::string& uid, const std::string& item) {
    if (Sim* s = visitorIn(sims_, uid)) s->carrying = item;
}

void LiveMode::visitorGesture(const std::string& uid, const std::string& anim, float seconds) {
    if (Sim* s = visitorIn(sims_, uid)) {
        s->forcedAnim = anim;
        s->forcedUntil = time_ + seconds;
    }
}

void LiveMode::townieStep(Sim& sim) {
    if (sim.behavior == "visitor" || sim.behavior == "leaving") return;   // personne de passage, ou qui repart : c'est l'écran qui la mène
    if (sim.behavior == "post" || sim.behavior == "spot" || (sim.behavior == "seat" && sim.seated)) sim.heading = sim.face;
    if (sim.action.empty() && serviceWork(sim)) return;   // personnel de salle : le service passe avant sa ronde
    if (minute_ < sim.townWait) return;
    if (sim.behavior == "seat") {
        // Assise sans se lever (caissière...) : elle change de geste assis de temps en temps (taper, parler, se détendre).
        if (sim.seated && sim.spotAnims.size() > 1) {
            sim.anim = sim.spotAnims[std::uniform_int_distribution<size_t>(0, sim.spotAnims.size() - 1)(random_)];
            if (!sim.roams) sim.townWait = minute_ + 6 + std::uniform_int_distribution<long long>(0, 14)(random_);
        }
        if (!sim.roams) return;
        std::uniform_int_distribution<int> chance(0, 99);
        if (sim.seated) {  // il se lève (souvent) : un tour de deux ou trois étapes dans la salle
            // Il se lève comme à une chaise : debout juste devant la banquette, face à la salle (fondu d'animation).
            sim.seated = false;
            sim.posture = "stand";
            sim.pos = sim.seatPos + glm::vec2(std::sin(sim.face), std::cos(sim.face)) * 0.45f;
            sim.heading = sim.face;
            sim.trips = 2 + chance(random_) % 2;
            sim.townWait = minute_ + 1;
            return;
        }
        if (sim.trips > 0) {  // étape suivante : un endroit libre au hasard
            --sim.trips;
            const build::Cell from = onLot(sim.pos, sim.level);
            const glm::ivec4 box = sim.area.value_or(glm::ivec4(0, 0, blueprint_.width(), blueprint_.depth()));
            for (int tries = 0; tries < 40; ++tries) {
                const build::Cell c{std::uniform_int_distribution<int>(box.x, std::max(box.x, box.z - 1))(random_),
                                    std::uniform_int_distribution<int>(box.y, std::max(box.y, box.w - 1))(random_), sim.level};
                if (!nav_->walkable(c) || std::abs(c.x - from.x) + std::abs(c.z - from.z) < 4) continue;
                if (const auto route = nav_->path(from, c); route && !route->empty()) {
                    follow(sim, *route);
                    sim.next = 0;
                    sim.walking = true;
                    break;
                }
            }
            sim.townWait = minute_ + 4 + chance(random_) % 8;  // il s'arrête un instant, regarde la salle
            return;
        }
        // Retour à sa place, comme on va s'asseoir sur une chaise : jusqu'à la case libre la plus proche, puis juste
        // devant la banquette ; il se tourne vers la salle et s'assoit (fondu de l'animation assise).
        const glm::vec2 front = sim.seatPos + glm::vec2(std::sin(sim.face), std::cos(sim.face)) * 0.45f;
        if (glm::distance(sim.pos, front) > 0.1f) {
            const auto near = nav_->nearestFree(onLot(front, sim.level));
            const build::Cell here = onLot(sim.pos, sim.level);
            if (near) {
                const auto route = nav_->path(here, *near);
                if (route) follow(sim, *route);
                else sim.path.clear();
                sim.path.push_back({front, sim.level});  // le dernier pas : devant l'assise
                sim.next = 0;
                sim.walking = true;
                return;
            }
        }
        // Devant l'assise : il s'assoit (comme sur une chaise : l'animation assise passe en fondu, bassin sur l'assise).
        sim.pos = sim.seatPos;
        sim.heading = sim.face;
        sim.posture = "sit";
        sim.seated = true;
        sim.townWait = minute_ + 20 + chance(random_) % 30;  // assis un moment avant de se relever
        return;
    }
    if (sim.behavior == "spot") {  // à sa place : il change de geste de temps en temps (mixer, danser...)
        if (sim.spotAnims.size() > 1) sim.anim = sim.spotAnims[std::uniform_int_distribution<size_t>(0, sim.spotAnims.size() - 1)(random_)];
        sim.townWait = minute_ + 6 + std::uniform_int_distribution<long long>(0, 14)(random_);
        return;
    }
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    // Habitant venu pour une activité : le plus souvent il la fait (s'asseoir et manger, nager, courir sur le tapis...).
    if (sim.role == "resident" && !sim.uses.empty() && unit(random_) < 0.8f && residentUse(sim)) return;
    if (sim.behavior == "post") {
        // Quelques pas le long du comptoir (en ligne droite : c'est son espace de travail).
        const glm::vec2 to = glm::mix(sim.postA, sim.postB, unit(random_));
        if (glm::distance(to, sim.pos) > 0.3f) {
            sim.path = {{to, sim.level}};
            sim.next = 0;
            sim.walking = true;
        }
        sim.townWait = minute_ + 8 + static_cast<long long>(unit(random_) * 25.0f);
        return;
    }
    // Promenade : une case libre au hasard du lieu (étages compris), par les chemins, puis une pause.
    const build::Cell from = onLot(sim.pos, sim.level);
    const glm::ivec4 box = sim.area.value_or(glm::ivec4(0, 0, blueprint_.width(), blueprint_.depth()));
    for (int tries = 0; tries < 40; ++tries) {
        const build::Cell c{std::uniform_int_distribution<int>(box.x, std::max(box.x, box.z - 1))(random_),
                            std::uniform_int_distribution<int>(box.y, std::max(box.y, box.w - 1))(random_),
                            std::uniform_int_distribution<int>(0, std::max(0, blueprint_.levels() - 1))(random_)};
        if (!nav_->walkable(c) || nav_->stairOf(c) >= 0) continue;
        if (std::abs(c.x - from.x) + std::abs(c.z - from.z) < 4) continue;
        if (const auto route = nav_->path(from, c); route && !route->empty() && route->size() < 60) {
            follow(sim, *route);
            sim.next = 0;
            sim.walking = true;
            break;
        }
    }
    sim.townWait = minute_ + 10 + static_cast<long long>(unit(random_) * 30.0f);
}

bool LiveMode::residentUse(Sim& sim) {
    // Toutes les actions de son activité possibles ici maintenant (meuble libre, place disponible), la plus proche
    // pesant le plus : il ne traverse pas tout le lieu quand une table est à côté.
    struct Candidate {
        int furniture;
        std::string action;
        float weight;
    };
    std::vector<Candidate> found;
    const glm::vec3 me = world(sim.pos);
    for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
        const int f = static_cast<int>(i);
        const auto actions = actionsFor(sim, f);
        for (const std::string& a : sim.uses) {
            const Interaction* in = interactions_.find(a);
            if (!in || std::ranges::find(actions, a) == actions.end() || !feasible(sim, f, *in)) continue;
            const glm::vec3 c = furnitureFrame(f)[3];
            const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(me.x, me.z));
            found.push_back({f, a, 1.0f / (2.0f + d)});
        }
    }
    if (found.empty()) return false;
    float total = 0.0f;
    for (const Candidate& k : found) total += k.weight;
    float pick = std::uniform_real_distribution<float>(0.0f, total)(random_);
    const Candidate* chosen = &found.back();
    for (const Candidate& k : found) {
        if ((pick -= k.weight) <= 0.0f) {
            chosen = &k;
            break;
        }
    }
    // Un plat, une boisson : au hasard de la carte (il a payé sa sortie de sa poche, sim/WorldLife).
    std::string choice;
    if (const Interaction* in = interactions_.find(chosen->action); in && !in->menu.empty() && in->menu != "fridge") {
        const auto menu = food_.menu(in->menu);
        if (!menu.empty()) choice = menu[std::uniform_int_distribution<size_t>(0, menu.size() - 1)(random_)]->id;
    }
    sim.queue.push_back({chosen->action, chosen->furniture, {}, true, choice});
    return true;
}

std::string LiveMode::fullName(size_t index) const {
    if (index >= sims_.size()) return {};
    const Sim& s = *sims_[index];
    std::string last = s.lastName;
    if (last.empty() && !s.townie && s.member < save_["sims"].size()) {
        last = save_["sims"][s.member].value("last_name", save_.value("family_name", std::string()));
    }
    return last.empty() ? s.name : s.name + " " + last;
}

std::string LiveMode::roleOf(size_t index) const {
    return index < sims_.size() ? sims_[index]->role : std::string();
}

} // namespace afl::game::live
