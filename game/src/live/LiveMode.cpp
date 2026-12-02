#include "sim/School.hpp"
#include "sim/LifeApps.hpp"
#include "LiveMode.hpp"
#include "LoadingPulse.hpp"
#include "LiveSim.hpp"
#include "HeldPose.hpp"
#include "world/CityWalk.hpp"

#include <algorithm>
#include <limits>
#include <array>
#include <set>
#include <string_view>
#include <cmath>
#include <deque>
#include <fstream>
#include <numbers>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <pugixml.hpp>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "cas/Appearance.hpp"
#include "sim/Relationships.hpp"
#include "sim/Personality.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"
#include "IconText.hpp"
#include "afl/scene/ColorMesh.hpp"
#include "sim/Ledger.hpp"
#include "sim/WorldLife.hpp"
#include "afl/scene/SkinnedModel.hpp"

namespace afl::game::live {
namespace {
// Arroser : cycle de 5 s (il incline l'arrosoir, verse, le redresse, souffle) ; 0 : droit, 1 : versé.
float wateringPour(float t) {
    const float u = std::fmod(std::max(t, 0.0f) / 5.0f, 1.0f);
    const auto ease = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    if (u < 0.15f) return ease(u / 0.15f);
    if (u < 0.8f) return 1.0f;
    if (u < 0.95f) return 1.0f - ease((u - 0.8f) / 0.15f);
    return 0.0f;
}
} // namespace

namespace {

// Allures et tempo : data/tuning/interactions.xml (racine). Un enfant, plus petit, va moins vite ; la marche est jouée
// plus ou moins vite pour que ses pas couvrent exactement la distance (pas de pieds qui glissent).
constexpr float kFloor = 0.05f;     // sol des pièces
constexpr float kPoolSurface = 0.025f;  // eau des piscines, au-dessus de kFloor (modèles Blender : 7,5 cm du sol)
// Coucher en étapes : secondes de jeu par étape (accélérées avec le temps) ; un geste capturé impose sa durée.
constexpr glm::vec3 kPot{-0.17f, 0.92f, -0.02f};  // poêle sur le feu (repère de la cuisinière)
constexpr glm::vec3 kStir{0.17f, 0.92f, -0.02f};  // marmite qui fume : on y remue
constexpr float kStirAbove = 0.26f;               // main au-dessus du feu : la cuillère plonge dans la marmite
constexpr float kStirRadius = 0.045f;             // cercle décrit en remuant
constexpr float kForkAbove = 0.09f;               // main au-dessus de l'assiette : la fourchette y pique

float headingTo(glm::vec2 d) {
    return std::atan2(d.x, d.y);  // le modèle regarde +Z à 0
}

} // namespace

// ---------------------------------------------------------------- interactions
const Interaction* Interactions::find(const std::string& id) const {
    const auto it = std::ranges::find(list, id, &Interaction::id);
    return it != list.end() ? &*it : nullptr;
}

Interactions Interactions::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    Interactions out;
    const auto root = doc.child("Interactions");
    out.tempo = std::clamp(root.attribute("tempo").as_float(1.2f), 0.5f, 2.0f);
    out.walkSpeed = std::clamp(root.attribute("walk_speed").as_float(1.7f), 0.5f, 3.0f);
    out.runSpeed = std::clamp(root.attribute("run_speed").as_float(4.2f), 1.0f, 8.0f);
    // Discussions entre personnes : social.xml, à côté de ce fichier.
    if (const auto social = file.parent_path() / "social.xml"; std::filesystem::exists(social)) {
        out.social = sim::SocialTuning::load(social);
    }
    for (auto n : root.children("Interaction")) {
        out.list.push_back({n.attribute("id").as_string(), n.attribute("posture").as_string("stand"),
                            n.attribute("anim").as_string("Use"), std::max(1, n.attribute("minutes").as_int(30)),
                            n.attribute("seat").as_string(""), iconChar(n.attribute("icon").as_string("e4c2")),
                            n.attribute("censor").as_bool(false), std::string(n.attribute("undress").as_string("")) == "true",
                            n.attribute("inside").as_bool(false)});
        {
            std::istringstream words(n.attribute("anims").as_string());
            for (std::string w; words >> w;) out.list.back().anims.push_back(w);
        }
        // « energy:15 hunger:3 » : points par heure de jeu pendant l'action.
        std::istringstream effects(n.attribute("needs").as_string());
        for (std::string pair; effects >> pair;) {
            const auto colon = pair.find(':');
            if (colon == std::string::npos) continue;
            try {
                out.list.back().needs[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
            } catch (const std::exception&) {
                AFL_WARN("Interaction {} : effet illisible « {} »", out.list.back().id, pair);
            }
        }
        out.list.back().autonomous = n.attribute("autonomous").as_bool(true);
        out.list.back().menu = n.attribute("menu").as_string("");
        out.list.back().opens = n.attribute("opens").as_string("");
        out.list.back().kw = std::max(0.0f, n.attribute("kw").as_float(0.0f));
        out.list.back().liters = std::max(0.0f, n.attribute("liters").as_float(0.0f));
        out.list.back().moodlet = n.attribute("moodlet").as_string("");
        out.list.back().anywhere = n.attribute("anywhere").as_bool(false);
        out.list.back().prop = n.attribute("prop").as_string("");
        out.list.back().otherMoodlet = n.attribute("other_moodlet").as_string("");
        std::istringstream ages(n.attribute("ages").as_string());
        for (std::string a; ages >> a;) out.list.back().ages.push_back(a);
        out.list.back().care = n.attribute("care").as_string("");
        out.list.back().untilFull = n.attribute("until_full").as_string("");
        out.list.back().minMinutes = std::max(0, n.attribute("min_minutes").as_int(0));
        out.list.back().toggles = n.attribute("toggles").as_string("");
        out.list.back().withPerson = n.attribute("with_person").as_bool(false);
        // Relu explicitement : ne dépend pas de l'ordre des champs dans l'initialisation ci-dessus.
        out.list.back().inside = n.attribute("inside").as_bool(false);
        out.list.back().floor = n.attribute("floor").as_string();
        out.list.back().spot = n.attribute("spot").as_string();
        out.list.back().game = n.attribute("game").as_string();
        out.list.back().undressBottom = std::string(n.attribute("undress").as_string("")) == "bottom";
        out.list.back().intro = n.attribute("intro").as_string("");
        out.list.back().hand = n.attribute("hand").as_string("both");
        out.list.back().water = n.attribute("water").as_string("");
        out.list.back().activity = n.attribute("activity").as_string(out.list.back().id.c_str());
        out.list.back().cooldown = std::max(0, n.attribute("cooldown").as_int(0));
        out.list.back().dayBelow = n.attribute("day_below").as_float(-1.0f);
        out.list.back().requirement = n.attribute("requires").as_string("");
        out.list.back().then = n.attribute("then").as_string("");
        out.list.back().portions = std::max(0, n.attribute("portions").as_int(0));
        out.list.back().hidden = n.attribute("hidden").as_bool(false);
        out.list.back().held = n.attribute("held").as_bool(false);
        out.list.back().service = n.attribute("service").as_string("");
        out.list.back().staff = n.attribute("staff").as_bool(false);
        out.list.back().bucket = n.attribute("bucket").as_bool(false);
        out.list.back().company = n.attribute("company").as_bool(false);
    }
    for (const sim::SocialInteraction& si : out.social.interactions) {
        if (out.find(si.id)) continue;  // déjà décrite dans interactions.xml
        Interaction in;
        in.id = si.id;
        in.posture = "stand";
        in.anim = si.anim;
        in.minutes = si.minutes;
        const auto cat = std::ranges::find(out.social.categories, si.category, &sim::SocialCategory::id);
        in.icon = cat != out.social.categories.end() ? cat->icon : iconChar("e16e");
        in.needs = si.needs;
        in.autonomous = si.autonomous;
        in.cooldown = si.cooldown;
        in.activity = si.activity;
        in.withPerson = true;
        out.list.push_back(std::move(in));
    }
    return out;
}

bool journalOn = false;   // --journal-vie (aussi lu par Service.cpp)

void LiveMode::setJournal(bool on) { journalOn = on; }

// ---------------------------------------------------------------- personnages

LiveMode::LiveMode(SceneRenderer& scene, const std::filesystem::path& root, nlohmann::json& save, std::string lotId,
                   const build::BuildCatalog& catalog, const Interactions& interactions,
                   const build::Blueprint& blueprint, glm::vec2 origin, std::optional<glm::ivec2> arrival)
    : scene_(scene), save_(save), lotId_(std::move(lotId)), catalog_(catalog), interactions_(interactions),
      blueprint_(blueprint), nav_(std::make_unique<build::NavGrid>(blueprint)), origin_(origin) {
    if (!cas::Catalog::exists(root)) return;
    cas_ = std::make_unique<cas::Catalog>(root);
    root_ = root;
    const auto library = root / "assets" / "anims" / "life.glb";
    const auto mocap = root / "assets" / "anims" / "mocap.glb";  // capture de mouvement (Mixamo), prioritaire
    const bool animated = std::filesystem::exists(library);
    if (!animated) AFL_WARN("Animations de vie absentes ({}) : lancer tools/blender/build_animations.py", library.string());
    loadOutfits(root / "data" / "tuning" / "outfits.xml");
    loadSeatFits(root / "assets" / "anims" / "mocap.json");
    needsTuning_ = sim::NeedsTuning::load(root / "data" / "tuning" / "needs.xml");
    food_ = FoodCatalog::load(root);
    emotionsTuning_ = sim::EmotionsTuning::load(root / "data" / "tuning" / "emotions.xml");
    relationsTuning_ = sim::RelationsTuning::load(root / "data" / "tuning" / "relations.xml");
    loadServices(root);   // service à table (restaurants) : réglage et tickets sauvegardés de ce terrain
    personality_ = std::make_unique<sim::Personality>(root);
    social_ = sim::SocialGraph::fromJson(save_.value("social", nlohmann::json::object()));
    // Frigo : parts des plats cuisinés. Anciennes parties : les plats laissés sur les tables y sont rangés.
    if (save_.contains("stains") && save_["stains"].is_object() && save_["stains"].contains(lotId_)) {
        for (const auto& s : save_["stains"][lotId_]) {
            stains_.push_back({s.value("kind", std::string("food")), {s.value("x", 0.0f), s.value("z", 0.0f)}, s.value("level", 0),
                               s.value("size", 0.3f), s.value("rot", 0.0f), s.value("born", 0LL)});
        }
    }
    if (save_.contains("fridge") && save_["fridge"].contains(lotId_)) {
        for (const auto& s : save_["fridge"][lotId_]) storePortions(s.value("dish", std::string()), s.value("portions", 0));
    }
    if (save_.contains("served") && save_["served"].contains(lotId_)) {
        for (const auto& s : save_["served"][lotId_]) storePortions(s.value("dish", std::string()), s.value("portions", 0));
        save_["served"].erase(lotId_);
    }
    grips_ = loadGripTuning(root / "data" / "tuning" / "props.xml");
    if (grips_.empty()) AFL_WARN("Préhension des objets absente : {}", (root / "data" / "tuning" / "props.xml").string());
    if (save_.contains("lamps") && save_["lamps"].contains(lotId_)) {
        for (const auto& i : save_["lamps"][lotId_]) {
            if (i.is_number_integer() && i.get<int>() >= 0 && i.get<int>() < static_cast<int>(blueprint_.furniture().size())) {
                lampsOn_.push_back(i.get<int>());
            }
        }
    }
    const auto& members = save_["sims"];
    for (size_t i = 0; i < members.size(); ++i) {
        auto sim = std::make_unique<Sim>();
        const cas::Appearance look = cas::Appearance::fromJson(members[i]);
        sim->member = i;
        sim->uid = members[i].value("uid", std::string("sim-") + std::to_string(i + 1));
        sim->name = members[i].value("first_name", std::string());
        sim->age = look.age;
        const auto slider = look.sliders.find("height");
        sim->height = cas_->heightCm(look.sex, look.age, slider != look.sliders.end() ? slider->second : 0.0f).value_or(160.0f) / 100.0f;
        sim->body = std::make_unique<cas::CharacterAssembly>(scene_, *cas_);
        sim->body->setVariantKey(sim->uid);
        // Besoins : ceux enregistrés avec le personnage, sinon ceux d'une personne qui arrive.
        sim->needs = sim::Needs::fromJson(needsTuning_, members[i].value("needs", nlohmann::json::object()));
        sim->mood = sim::Mood::fromJson(members[i].value("moodlets", nlohmann::json::array()));
        sim->body->apply(look);
        setupLooks(*sim, look);   // jour, nuit, école, lieu
        if (animated) sim->body->addAnimationLibrary(library);
        if (std::filesystem::exists(mocap)) sim->body->addAnimationLibrary(mocap);
        loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
        // Tenues de nuit, maillot, uniforme : chargées au moment où il les met (pièces partagées entre personnages).
        sims_.push_back(std::move(sim));
    }
    // État enregistré (positions, actions en cours) sinon arrivée devant la porte.
    const auto saved = save_.contains("live") && save_["live"].contains(lotId_) ? save_["live"][lotId_] : nlohmann::json::array();
    bool restored = false;
    for (const auto& s : saved) {
        for (auto& sim : sims_) {
            if (sim->uid != s.value("uid", std::string())) continue;
            sim->pos = {s.value("x", 0.0f), s.value("z", 0.0f)};
            sim->level = std::clamp(s.value("level", 0), 0, blueprint_.levels() - 1);
            sim->heading = s.value("heading", 0.0f);
            sim->standPos = {s.value("stand_x", sim->pos.x), s.value("stand_z", sim->pos.y)};
            sim->action = s.value("action", std::string());
            sim->choice = s.value("choice", std::string());
            sim->dish = s.value("dish", std::string());
            if (const FoodItem* item = food_.find(sim->dish)) sim->dish = item->id;
            if (const FoodItem* item = food_.find(sim->choice)) sim->choice = item->id;
            sim->carrying = s.value("carrying", std::string());
            sim->furniture = s.value("furniture", -1);
            sim->target = s.value("target", -1);
            sim->slot = s.value("slot", 0);
            sim->endMinute = s.value("end", 0LL);
            // Relu même sans action en cours (celui de sa dernière action) : sauvegarder puis recharger = identique.
            sim->startMinute = s.value("start", 0LL);
            sim->wakeNotBefore = s.value("wake", 0LL);  // couché la nuit : lever du matin
            // Un besoin à zéro ne fait plus tomber personne : une partie enregistrée « par terre » repart debout.
            sim->collapsedUntil = 0;
            sim->collapse.clear();
            if (const Interaction* in = interactions_.find(sim->action)) {
                sim->posture = s.value("posture", in->posture);
                sim->anim = in->anim;
                sim->startMinute = s.value("start", sim->endMinute - in->minutes);
                sim->stage = s.value("stage", std::string());
                sim->forNight = s.value("night", s.value("sheet", false));  // « sheet » : anciennes sauvegardes
                if (!sim->stage.empty()) sim->stage = "asleep";  // on reprend dans le lit
                if (sim->posture == "swim") {  // partie enregistrée en pleine baignade : il reprend au bord du bassin
                    sim->action.clear();
                    sim->stage.clear();
                    sim->posture.clear();
                    sim->furniture = -1;
                }
                if (s.value("nightwear", false)) {
                    sim->body->apply(sim->nightLook);
                    sim->inNightwear = true;
                }
                if (in->undress || in->undressBottom) undress(*sim, !in->undress);  // partie enregistrée sous la douche, aux toilettes
            } else {
                sim->action.clear();
            }
            for (const auto& o : s.value("queue", nlohmann::json::array())) {
                if (sim->queue.size() >= kMaxQueue) break;
                if (o.contains("walk")) {
                    sim->queue.push_back({std::string(), -1, {o["walk"][0].get<float>(), o["walk"][1].get<float>()}, false, {},
                                          std::clamp(o.value("level", 0), 0, blueprint_.levels() - 1)});
                }
                else sim->queue.push_back({o.value("action", std::string()), o.value("furniture", -1), {}, false, o.value("choice", std::string())});
            }
            restored = true;
        }
    }
    if (!restored) spawn(arrival);
    // Lieu de la ville où se trouve la famille (save["location"]) mais où personne n'est noté : sauvegarde incohérente
    // (trajet sans passager...). Ceux qui ne sont pas au travail y sont, plutôt qu'une famille « absente » partout.
    if (const auto loc = save_.find("location"); loc != save_.end() && loc->is_object() && loc->value("lot", std::string()) == lotId_ &&
                                                  save_.contains("sims") && save_["sims"].is_array()) {
        auto& members = save_["sims"];
        const bool anyoneHere = std::ranges::any_of(members, [&](const nlohmann::json& m) {
            const std::string place = m.value("place", std::string());
            return place.empty() || place == lotId_;
        });
        if (!anyoneHere) {
            for (auto& m : members) {
                if (!m.value("at_work", false) && !m.value("at_school", false)) m["place"] = lotId_;
            }
        }
    }
    // Au travail au moment de la sauvegarde : pas sur le terrain (il rentrera à la fin de sa journée). Resté sur un
    // autre terrain (save["sims"][i]["place"]) : pas ici non plus.
    for (auto& sim : sims_) {
        if (sim->member >= save_["sims"].size()) continue;
        const auto& member = save_["sims"][sim->member];
        if (member.value("at_work", false)) sim->away = true;
        if (member.value("at_school", false)) {  // en classe au moment de la sauvegarde
            sim->away = true;
            sim->awayFor = "school";
        }
        const std::string place = member.value("place", std::string());
        if (!place.empty() && place != lotId_) {
            sim->away = true;
            sim->elsewhere = true;
        }
    }
    // Le personnage choisi la dernière fois (c'est aussi celui qui paie ses achats).
    for (size_t i = 0; i < sims_.size(); ++i) {
        if (sims_[i]->uid == save_.value("active_sim", std::string())) selected_ = i;
    }
    setBlueprint(blueprint);
    familyCount_ = sims_.size();
    loadStands(root);
    loadTownies(root, library, mocap);
    if (const auto it = spots_.find("penalty_ball"); it != spots_.end()) {  // un ballon au point de penalty
        hasBall_ = true;
        ball_.home = world(glm::vec2(it->second.x, it->second.y), kFloor + 0.11f);
        ball_.pos = ball_.home;
    }  // habitants du lieu (PNJ), après la famille
    buildPropMeshes();
}

LiveMode::~LiveMode() = default;

glm::ivec2 LiveMode::cellOf(glm::vec2 local) const {
    return {static_cast<int>(std::floor(local.x)), static_cast<int>(std::floor(local.y))};
}

build::Cell LiveMode::onLot(glm::vec2 local, int level) const {
    // Case de départ d'un chemin : sur le trottoir (sorti attendre son taxi, déposé en rentrant du travail), on part
    // de la case du terrain la plus proche (libre). Sur le terrain : sa case, telle quelle (même sous un meuble).
    const glm::ivec2 here = cellOf(local);
    const glm::ivec2 c = glm::clamp(here, glm::ivec2(0), glm::ivec2(blueprint_.width() - 1, blueprint_.depth() - 1));
    if (c == here) return {here.x, here.y, level};
    const build::Cell cell{c.x, c.y, level};
    if (nav_ && !nav_->walkable(cell)) {
        if (const auto free = nav_->nearestFree(cell)) return *free;
    }
    return cell;
}

float LiveMode::levelY(int level) const {
    const float h = blueprint_.levelHeight() > 0.0f ? blueprint_.levelHeight() : catalog_.wallHeight;
    return static_cast<float>(level) * h;
}

float LiveMode::groundY(glm::vec2 local, int level) const {
    // Sur les marches (ou sur la case de sortie, le temps d'y passer au niveau du dessus) : la hauteur monte avec
    // la position le long de l'escalier ; ailleurs, le sol du niveau.
    const glm::ivec2 c = cellOf(local);
    for (const build::Stair& st : blueprint_.stairs()) {
        const auto [ex, ez] = st.exit();
        const bool onSteps = st.covers(c.x, c.y) && (level == st.level || level == st.level + 1);
        const bool landing = level == st.level && c.x == ex && c.y == ez;
        if (onSteps || landing) return levelY(st.level) + st.rise(local.x, local.y) * (levelY(st.level + 1) - levelY(st.level));
    }
    return levelY(level);
}

float LiveMode::treadY(glm::vec2 local, int level) const {
    const glm::ivec2 c = cellOf(local);
    for (const build::Stair& st : blueprint_.stairs()) {
        if (level != st.level && level != st.level + 1) continue;
        const auto [ex, ez] = st.exit();
        if (st.covers(c.x, c.y) || (c.x == ex && c.y == ez)) {
            const float rise = levelY(st.level + 1) - levelY(st.level);
            return levelY(st.level) + st.treadRise(local.x, local.y, rise) * rise;
        }
    }
    return levelY(level);
}

int LiveMode::stepLevel(const build::Cell& from, glm::ivec2 to) const {
    for (const build::Stair& st : blueprint_.stairs()) {
        const auto [ex, ez] = st.exit();
        const int topX = st.x + st.dx() * (st.length - 1), topZ = st.z + st.dz() * (st.length - 1);
        if (from.level == st.level && from.x == topX && from.z == topZ && to.x == ex && to.y == ez) return st.level + 1;
        if (from.level == st.level + 1 && from.x == ex && from.z == ez && to.x == topX && to.y == topZ) return st.level;
    }
    return from.level;
}

void LiveMode::follow(Sim& sim, const std::vector<build::Cell>& route) {
    // Chemin de cases, puis lissé comme dans un jeu de simulation de vie : d'un point, on file en ligne droite vers le
    // plus lointain qu'on voit sans rien frôler (murs, meubles, d'un corps un peu élargi). On ne lisse ni à travers une
    // porte (on la franchit droit, elle s'ouvre devant), ni dans un escalier, ni d'un niveau à l'autre.
    constexpr float kClearance = 0.3f;
    std::vector<Sim::Waypoint> raw;
    for (const build::Cell& c : route) raw.push_back({anchorOf(c), c.level});
    sim.path.clear();
    if (raw.size() <= 2) {
        sim.path = std::move(raw);
        return;
    }
    const auto onStair = [&](const Sim::Waypoint& w) { return nav_->stairOf(cellAt(w.at, w.level)) >= 0; };
    size_t i = 0;
    sim.path.push_back(raw[0]);
    while (i + 1 < raw.size()) {
        size_t j = i + 1;
        const bool pastDoor = i > 0 && doorBetween(raw[i - 1].at, raw[i].at, raw[i].level);
        if (!onStair(raw[i]) && !pastDoor) {
            for (size_t k = i + 2; k < raw.size(); ++k) {
                if (raw[k].level != raw[i].level || onStair(raw[k]) || onStair(raw[k - 1])) break;
                if (doorBetween(raw[k - 1].at, raw[k].at, raw[k].level) || doorBetween(raw[j - 1].at, raw[j].at, raw[j].level)) break;
                if (!collision_.clearPath(raw[i].at, raw[k].at, kClearance, raw[i].level)) break;
                j = k;
            }
        }
        sim.path.push_back(raw[j]);
        i = j;
    }
}

glm::vec3 LiveMode::world(glm::vec2 local, float y) const {
    return {origin_.x + local.x, y, origin_.y + local.y};
}

build::Cell LiveMode::doorCell() const {
    // Devant la porte d'entrée (côté dehors, au rez-de-chaussée), sinon le bord avant du terrain.
    glm::ivec2 start(blueprint_.width() / 2, blueprint_.depth() - 1);
    const auto rooms = blueprint_.roomMap();
    for (const auto& wall : blueprint_.walls()) {
        if (wall.opening != build::Opening::Door || wall.edge.level != 0) continue;
        const build::Edge& e = wall.edge;
        const glm::ivec2 a = e.horizontal ? glm::ivec2(e.x, e.z) : glm::ivec2(e.x, e.z);
        const glm::ivec2 b = e.horizontal ? glm::ivec2(e.x, e.z - 1) : glm::ivec2(e.x - 1, e.z);
        for (const glm::ivec2 c : {a, b}) {
            if (nav_->inside({c.x, c.y, 0}) && rooms[static_cast<size_t>(c.y * blueprint_.width() + c.x)] < 0) start = c;
        }
        break;
    }
    return {start.x, start.y, 0};
}

void LiveMode::spawn(std::optional<glm::ivec2> arrival) {
    // Point d'arrivée imposé (côté rue d'un lieu), sinon devant la porte d'entrée, sinon le bord avant du terrain.
    const build::Cell door = doorCell();
    const glm::ivec2 start = arrival.value_or(glm::ivec2(door.x, door.z));
    std::vector<glm::ivec2> used;
    for (auto& sim : sims_) {
        glm::ivec2 cell = start;
        for (int r = 0; r < 6; ++r) {  // chacun sa case, autour de l'entrée
            bool found = false;
            for (int dz = -r; dz <= r && !found; ++dz) {
                for (int dx = -r; dx <= r && !found; ++dx) {
                    const glm::ivec2 c = start + glm::ivec2(dx, dz);
                    if (nav_->walkable({c.x, c.y, 0}) && std::ranges::find(used, c) == used.end()) {
                        cell = c;
                        found = true;
                    }
                }
            }
            if (found) break;
        }
        used.push_back(cell);
        sim->pos = glm::vec2(cell) + 0.5f;
        sim->level = 0;
        sim->standPos = sim->pos;
        sim->heading = std::numbers::pi_v<float>;  // tourné vers la maison (-Z)
    }
}

void LiveMode::loadStands(const std::filesystem::path& root) {
    std::ifstream in(root / "assets" / "city" / "lieux" / (lotId_ + ".fixtures.json"));
    if (!in) return;
    const auto json = nlohmann::json::parse(in, nullptr, false);
    if (!json.is_object()) return;
    const glm::vec2 half{static_cast<float>(blueprint_.width()) * 0.5f, static_cast<float>(blueprint_.depth()) * 0.5f};
    const auto& items = blueprint_.furniture();
    for (const auto& fx : json.value("fixtures", nlohmann::json::array())) {
        if (!fx.contains("stands")) continue;
        for (const auto& s : fx["stands"]) {
            const glm::vec2 p{s.value("x", 0.0f) + half.x, s.value("z", 0.0f) + half.y};
            for (size_t i = 0; i < items.size(); ++i) {  // le meuble qui contient cette place
                const build::Furniture& f = items[i];
                if (f.id != fx.value("id", std::string())) continue;
                if (p.x >= static_cast<float>(f.x) - 0.5f && p.x <= static_cast<float>(f.x + f.spanX()) + 0.5f &&
                    p.y >= static_cast<float>(f.z) - 0.5f && p.y <= static_cast<float>(f.z + f.spanZ()) + 0.5f) {
                    stands_[static_cast<int>(i)].push_back(glm::vec3(p, s.value("yaw", 0.0f)));
                    break;
                }
            }
        }
    }
}

glm::vec3 LiveMode::standOf(const Sim& sim) const {
    const auto it = stands_.find(sim.furniture);
    if (it == stands_.end() || sim.stand < 0 || sim.stand >= static_cast<int>(it->second.size())) return glm::vec3(-1.0f);
    return it->second[static_cast<size_t>(sim.stand)];
}

void LiveMode::rebuildNav() {
    nav_ = std::make_unique<build::NavGrid>(blueprint_);
    for (const build::Furniture& f : blueprint_.furniture()) {  // pistes de danse : on y marche
        if (const build::FurnitureType* t = catalog_.find(f.id); t && t->walkable) nav_->open(f.x, f.z, f.x + f.spanX(), f.z + f.spanZ(), f.level);
    }
    for (const build::Zone& a : closedAreas_) nav_->close(a.rect.x, a.rect.y, a.rect.z, a.rect.w, a.level);
    // Formes réelles : murs pleins, meubles qui bloquent (pas les pistes de danse).
    collision_ = build::CollisionWorld::fromBlueprint(blueprint_, [&](int i) {
        const build::Furniture& f = blueprint_.furniture()[static_cast<size_t>(i)];
        const build::FurnitureType* t = catalog_.find(f.id);
        return !(t && t->walkable);
    });
    // Décor modélisé : il bloque le corps comme les murs et les meubles.
    for (const build::Occupancy& g : decorGrids_) collision_.add(g);
    for (const build::CollisionBox& b : decorBoxes_) collision_.add(b);
    // La navigation suit le corps : chaque case a son point de passage (le centre, ou le point le plus proche où le
    // corps tient) ; une case où il ne tient nulle part est fermée ; un passage entre deux cases voisines où le corps ne
    // va pas en glissant est coupé. Ainsi un chemin trouvé est toujours un chemin que le corps peut faire.
    const int w = blueprint_.width(), d = blueprint_.depth(), levels = blueprint_.levels();
    const auto index = [&](const build::Cell& c) { return static_cast<size_t>((c.level * d + c.z) * w + c.x); };
    anchors_.assign(static_cast<size_t>(w * d * levels), glm::vec2(std::numeric_limits<float>::quiet_NaN()));
    static const std::vector<glm::vec2> kOffsets = [] {
        std::vector<glm::vec2> v;
        for (int j = -4; j <= 4; ++j) {
            for (int i = -4; i <= 4; ++i) v.push_back(glm::vec2(i, j) * 0.09f);
        }
        std::ranges::sort(v, {}, [](const glm::vec2& o) { return glm::dot(o, o); });
        return v;
    }();
    int closed = 0, moved = 0, cut = 0;
    for (int level = 0; level < levels; ++level) {
        for (int z = 0; z < d; ++z) {
            for (int x = 0; x < w; ++x) {
                const build::Cell c{x, z, level};
                if (!nav_->walkable(c) || nav_->stairOf(c) >= 0) continue;
                const glm::vec2 centre = glm::vec2(x, z) + 0.5f;
                bool found = false;
                for (const glm::vec2& o : kOffsets) {
                    if (!collision_.overlaps(centre + o, kBodyRadius, level)) {
                        if (glm::dot(o, o) > 0.0f) anchors_[index(c)] = centre + o, ++moved;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    nav_->close(x, z, x + 1, z + 1, level);
                    ++closed;
                }
            }
        }
    }
    for (int level = 0; level < levels; ++level) {
        for (int z = 0; z < d; ++z) {
            for (int x = 0; x < w; ++x) {
                const build::Cell a{x, z, level};
                if (!nav_->walkable(a) || nav_->stairOf(a) >= 0) continue;
                for (const build::Cell b : {build::Cell{x + 1, z, level}, build::Cell{x, z + 1, level}}) {
                    if (!nav_->inside(b) || !nav_->walkable(b) || nav_->stairOf(b) >= 0 || !nav_->canStep(a, b)) continue;
                    if (!bodyWalks(anchorOf(a), anchorOf(b), level) || !bodyWalks(anchorOf(b), anchorOf(a), level)) {
                        nav_->block(a, b);
                        ++cut;
                    }
                }
            }
        }
    }
    AFL_INFO("Collisions : {} formes de décor ; {} cases fermées, {} points de passage décalés, {} passages coupés (corps de {} cm)",
             decorBoxes_.size(), closed, moved, cut, static_cast<int>(kBodyRadius * 100.0f + 0.5f));
}

glm::vec2 LiveMode::anchorOf(const build::Cell& c) const {
    const glm::vec2 centre = glm::vec2(c.x, c.z) + 0.5f;
    if (!nav_ || !nav_->inside(c) || anchors_.empty()) return centre;
    const glm::vec2 a = anchors_[static_cast<size_t>((c.level * blueprint_.depth() + c.z) * blueprint_.width() + c.x)];
    return std::isnan(a.x) ? centre : a;
}

bool LiveMode::bodyWalks(glm::vec2 a, glm::vec2 b, int level, const std::vector<build::CollisionBox>* extra) const {
    if (!extra && collision_.clearPath(a, b, kBodyRadius, level)) return true;
    glm::vec2 p = a;
    for (int i = 0; i < 60; ++i) {  // pas de 6 cm, repoussé hors des formes à chaque pas (comme update)
        const glm::vec2 d = b - p;
        const float len = glm::length(d);
        if (len < 0.05f) return true;
        p += d / len * std::min(0.06f, len);
        p = collision_.resolve(p, kBodyRadius, level, -1, extra);
    }
    return glm::distance(p, b) < 0.05f;
}

std::vector<std::string> LiveMode::auditWalk(glm::vec2 curb, const std::vector<build::DoorSwing>& doors) const {
    std::vector<std::string> out;
    const int w = blueprint_.width(), d = blueprint_.depth(), levels = blueprint_.levels();
    const auto index = [&](const build::Cell& c) { return static_cast<size_t>((c.level * d + c.z) * w + c.x); };
    const auto name = [](const build::Cell& c) { return fmt::format("({},{}{})", c.x, c.z, c.level ? fmt::format(" étage {}", c.level) : ""); };
    const auto centre = [](const build::Cell& c) { return glm::vec2(static_cast<float>(c.x), static_cast<float>(c.z)) + 0.5f; };
    // Le corps passe-t-il d'un centre de case à l'autre (formes des murs, meubles, décor modélisé, battant en plus) ?
    // La navigation suit déjà le corps (rebuildNav) ; un battant ouvert en plus : le corps doit passer en glissant.
    const auto passes = [&](const build::Cell& a, const build::Cell& b, const std::vector<build::CollisionBox>* extra) {
        if (!extra || a.level != b.level || nav_->stairOf(a) >= 0 || nav_->stairOf(b) >= 0) return true;
        return bodyWalks(anchorOf(a), anchorOf(b), a.level, extra);
    };
    const build::Cell start = nav_->exitToward(curb);
    const auto flood = [&](const std::vector<build::CollisionBox>* extra) {
        std::vector<char> reached(static_cast<size_t>(w * d * levels), 0);
        if (!nav_->walkable(start)) return reached;
        std::vector<build::Cell> todo{start};
        reached[index(start)] = 1;
        while (!todo.empty()) {
            const build::Cell c = todo.back();
            todo.pop_back();
            std::vector<build::Cell> next;
            for (const auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) next.push_back({c.x + dx, c.z + dz, c.level});
            for (int dl : {-1, 1}) {  // escaliers : canStep décide
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) next.push_back({c.x + dx, c.z + dz, c.level + dl});
                }
            }
            for (const build::Cell& n : next) {
                if (!nav_->inside(n) || reached[index(n)] || !nav_->canStep(c, n) || !passes(c, n, extra)) continue;
                reached[index(n)] = 1;
                todo.push_back(n);
            }
        }
        return reached;
    };
    if (!nav_->walkable(start)) {
        out.push_back(fmt::format("entrée {} : case bloquée, personne n'entre", name(start)));
        return out;
    }
    const std::vector<char> reached = flood(nullptr);
    // Poches praticables hors d'atteinte : regroupées (cases voisines) pour une ligne par poche.
    std::vector<char> seen(reached.size(), 0);
    for (int level = 0; level < levels; ++level) {
        for (int z = 0; z < d; ++z) {
            for (int x = 0; x < w; ++x) {
                const build::Cell c{x, z, level};
                if (reached[index(c)] || seen[index(c)] || !nav_->walkable(c) || nav_->stairOf(c) >= 0) continue;
                std::vector<build::Cell> todo{c};
                seen[index(c)] = 1;
                int count = 0;
                bool cramped = false;
                while (!todo.empty()) {
                    const build::Cell p = todo.back();
                    todo.pop_back();
                    ++count;
                    cramped |= collision_.overlaps(anchorOf(p), kBodyRadius, p.level);
                    for (const auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                        const build::Cell n{p.x + dx, p.z + dz, p.level};
                        if (!nav_->inside(n) || seen[index(n)] || reached[index(n)] || !nav_->walkable(n) || !nav_->canStep(p, n)) continue;
                        seen[index(n)] = 1;
                        todo.push_back(n);
                    }
                }
                out.push_back(fmt::format("zone de {} case(s) autour de {} hors d'atteinte{}", count, name(c),
                                          cramped ? " (le corps n'y tient pas)" : " (aucun passage assez large pour le corps)"));
            }
        }
    }
    // Chaque meuble qui propose une action : sa case d'accès (celle que prend le jeu) doit être atteinte.
    const auto& items = blueprint_.furniture();
    for (size_t i = 0; i < items.size(); ++i) {
        const build::Furniture& f = items[i];
        const build::FurnitureType* type = catalog_.find(f.id);
        if (!type || type->walkable || type->actions.empty() || nav_->closed({f.x, f.z, f.level})) continue;
        const auto at = nav_->approach(static_cast<int>(i), start);
        if (!at) {
            out.push_back(fmt::format("{} en {} : aucune case d'accès libre", f.id, name({f.x, f.z, f.level})));
        } else if (!reached[index(*at)]) {
            out.push_back(fmt::format("{} en {} : sa case d'accès {} est hors d'atteinte du corps", f.id, name({f.x, f.z, f.level}), name(*at)));
        }
    }
    // Battants grand ouverts : rien de ce qui était atteint ne doit devenir inaccessible.
    for (const build::DoorSwing& door : doors) {
        for (int side = 0; side < 2; ++side) {
            const std::vector<build::CollisionBox> extra{door.open[side]};
            const std::vector<char> with = flood(&extra);
            int lost = 0;
            build::Cell example{};
            for (int level = 0; level < levels; ++level) {
                for (int z = 0; z < d; ++z) {
                    for (int x = 0; x < w; ++x) {
                        const build::Cell c{x, z, level};
                        if (reached[index(c)] && !with[index(c)]) {
                            if (lost++ == 0) example = c;
                        }
                    }
                }
            }
            if (lost > 0) {
                out.push_back(fmt::format("porte ({},{}{}) ouverte côté {} : le battant coupe {} case(s), dont {}", door.edge.x, door.edge.z,
                                          door.edge.horizontal ? " horiz." : " vert.", side, lost, name(example)));
            }
        }
    }
    // Plan du terrain quand il y a des défauts : E entrée, . atteinte, o praticable hors d'atteinte, # fermée (décor, corps),
    // m meuble, ~ sans sol ; une ligne par z, x de gauche à droite.
    if (!out.empty()) {
        for (int level = 0; level < levels; ++level) {
            out.push_back(fmt::format("plan niveau {} ({} x {}) :", level, w, d));
            for (int z = 0; z < d; ++z) {
                std::string row = fmt::format("{:>4} ", z);
                for (int x = 0; x < w; ++x) {
                    const build::Cell c{x, z, level};
                    char ch = '#';
                    if (c == start) ch = 'E';
                    else if (!blueprint_.hasFloor(x, z, level)) ch = '~';
                    else if (blueprint_.furnitureAt(x, z, level) >= 0 && !nav_->walkable(c)) ch = 'm';
                    else if (reached[index(c)]) ch = '.';
                    else if (nav_->walkable(c)) ch = 'o';
                    row += ch;
                }
                out.push_back(row);
            }
        }
    }
    return out;
}

void LiveMode::setDecor(std::vector<build::Occupancy> grids, std::vector<build::CollisionBox> boxes) {
    decorGrids_ = std::move(grids);
    decorBoxes_ = std::move(boxes);
    rebuildNav();
}

std::optional<build::Edge> LiveMode::doorBetween(glm::vec2 a, glm::vec2 b, int level) const {
    const glm::ivec2 ca = cellOf(a);
    const glm::ivec2 cb = cellOf(b);
    build::Edge e;
    if (ca.y == cb.y && std::abs(ca.x - cb.x) == 1) {
        e = {std::max(ca.x, cb.x), ca.y, false, level};
    } else if (ca.x == cb.x && std::abs(ca.y - cb.y) == 1) {
        e = {ca.x, std::max(ca.y, cb.y), true, level};
    } else {
        return std::nullopt;
    }
    const build::WallSegment* w = blueprint_.wall(e);
    if (!w || w->opening != build::Opening::Door) return std::nullopt;
    return e;
}

float LiveMode::doorOpenness(const build::Edge& e) const {
    for (const auto& [edge, open] : doorOpen_) {
        if (edge == e) return open;
    }
    return 1.0f;  // pas de battant dessiné (passage ouvert)
}

std::vector<build::DoorRequest> LiveMode::doorRequests() const {
    // Chaque marcheur demande les portes de son chemin dans les 3 prochains mètres : elles s'ouvrent avant lui.
    std::vector<build::DoorRequest> out;
    for (const auto& s : sims_) {
        if (s->away || s->next >= s->path.size()) continue;
        glm::vec2 prev = s->pos;
        float ahead = 0.0f;
        for (size_t k = s->next; k < s->path.size() && ahead < 3.0f; ++k) {
            const glm::vec2 to = s->path[k].at;
            if (const auto door = doorBetween(prev, to, s->path[k].level)) out.push_back({*door, s->pos});
            ahead += glm::distance(prev, to);
            prev = to;
        }
    }
    return out;
}

void LiveMode::setClosedAreas(std::vector<build::Zone> areas) {
    closedAreas_ = std::move(areas);
    rebuildNav();
    for (auto& sim : sims_) {
        if (outsideLot(sim->pos)) continue;   // dans la rue : la ville à pied, pas la grille du terrain
        if (!nav_->walkable(cellAt(sim->pos, sim->level))) {
            if (const auto free = nav_->nearestFree(cellAt(sim->pos, sim->level))) sim->pos = glm::vec2(free->x, free->z) + 0.5f;
        }
    }
}

bool LiveMode::hasGround(glm::vec2 local, int level) const {
    const glm::ivec2 c = cellOf(local);
    if (c.x < 0 || c.y < 0 || c.x >= blueprint_.width() || c.y >= blueprint_.depth()) return level == 0;
    return blueprint_.hasFloor(c.x, c.y, level);
}

bool LiveMode::closedCell(int x, int z, int level) const {
    return std::ranges::any_of(closedAreas_, [&](const build::Zone& a) { return a.contains(x, z, level); });
}

void LiveMode::setBlueprint(const build::Blueprint& blueprint) {
    const auto same = [](const build::Furniture& a, const build::Furniture& b) {
        return a.id == b.id && a.x == b.x && a.z == b.z && a.rotation == b.rotation;
    };
    const bool furnitureChanged = !std::ranges::equal(blueprint_.furniture(), blueprint.furniture(), same);
    if (furnitureChanged) lampsOn_.clear();  // les meubles ont bougé (leur rang a changé) : lampes éteintes
    blueprint_ = blueprint;
    // Comptoir du service à table (posé avec les éléments fixes du lieu).
    counter_ = -1;
    for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
        if (!serviceTuning_.counter.empty() && blueprint_.furniture()[i].id == serviceTuning_.counter) counter_ = static_cast<int>(i);
    }
    rebuildNav();
    for (auto& sim : sims_) {
        const auto& items = blueprint_.furniture();
        if (sim->furniture >= static_cast<int>(items.size())) finish(*sim);  // meuble retiré pendant l'action
        if (furnitureChanged) {
            // Les meubles ont bougé ou disparu : les actions en attente sur un meuble (désignés par leur rang) sont
            // abandonnées, le trajet vers un meuble aussi ; les déplacements « aller ici » restent.
            std::erase_if(sim->queue, [](const Order& o) { return !o.action.empty(); });
            if (sim->action.empty() && !sim->pendingAction.empty()) {
                sim->pendingAction.clear();
                sim->pendingFurniture = -1;
                sim->pendingSlot = -1;
                sim->path.clear();
            }
        }
        if (!sim->action.empty() || !sim->pendingAction.empty() || sim->leaving || sim->away) continue;
        // Trajet « aller ici » en cours : recalculé sur le nouveau plan (remis en tête de file).
        if (sim->walking && !sim->path.empty()) {
            sim->queue.push_front({std::string(), -1, sim->path.back().at, false, {}, sim->path.back().level});
        }
        sim->path.clear();
        sim->walking = false;
        if (sim->level >= blueprint_.levels()) sim->level = 0;  // étage supprimé
        // Sur une case fermée du terrain (meuble posé dessus...) : la case libre la plus proche. Dans la rue, rien à
        // corriger (la ville à pied, pas la grille du terrain).
        if (!outsideLot(sim->pos) && !nav_->walkable(cellAt(sim->pos, sim->level))) {
            if (const auto free = nav_->nearestFree(cellAt(sim->pos, sim->level))) sim->pos = glm::vec2(free->x, free->z) + 0.5f;
        }
    }
}

bool LiveMode::busy(const Sim& sim) const {
    return !sim.action.empty() || !sim.pendingAction.empty() || sim.walking || sim.leaving || sim.away;
}

namespace {
bool standing(const std::string& posture) { return posture.empty() || posture == "stand"; }
} // namespace

std::vector<build::Cell> LiveMode::occupiedCells(const Sim& sim, bool movingToo) const {
    std::vector<build::Cell> out;
    for (const auto& other : sims_) {
        if (other.get() == &sim || !standing(other->posture) || other->away) continue;  // assis, couché : sur le meuble
        const bool moving = !other->path.empty();
        if (moving && !movingToo) continue;
        out.push_back(cellAt(other->pos, other->level));
    }
    return out;
}

void LiveMode::stepAside(Sim& idle, const Sim& walker) {
    if (!idle.path.empty()) return;
    // Une case voisine libre, hors du chemin du marcheur, la plus proche.
    const glm::ivec2 here = cellOf(idle.pos);
    std::optional<glm::vec2> best;
    float bestDist = std::numeric_limits<float>::max();
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dz == 0) continue;
            const glm::vec2 spot = glm::vec2(here.x + dx, here.y + dz) + 0.5f;
            if (!canStandAt(spot, idle.level) || collision_.overlaps(spot, kBodyRadius, idle.level, -1, &leaves_)) continue;
            bool onWay = glm::distance(spot, walker.pos) < 0.6f;
            for (size_t k = walker.next; k < walker.path.size() && !onWay; ++k) onWay = glm::distance(walker.path[k].at, spot) < 0.75f;
            if (onWay) continue;
            if (std::ranges::any_of(sims_, [&](const auto& o) { return o.get() != &idle && glm::distance(o->pos, spot) < 0.6f; })) continue;
            if (const float d = glm::distance(spot, idle.pos); d < bestDist) {
                bestDist = d;
                best = spot;
            }
        }
    }
    if (!best) return;
    idle.queue.push_front({std::string(), -1, *best, true, {}, idle.level});
    if (journalOn) AFL_INFO("[collision] {} s'écarte pour laisser passer {}", idle.name, walker.name);
}

const LiveMode::Sim* LiveMode::blocker(const Sim& sim, glm::vec2 heading) const {
    constexpr float kBody = 0.55f;  // deux personnes ne s'approchent pas plus (centre à centre)
    const glm::vec2 ahead = sim.pos + heading * 0.45f;
    const Sim* closest = nullptr;
    float best = kBody;
    for (const auto& other : sims_) {
        if (other.get() == &sim || !standing(other->posture) || other->away || other->level != sim.level) continue;
        const glm::vec2 d = other->pos - sim.pos;
        if (glm::dot(d, heading) <= 0.05f) continue;  // derrière ou à côté : pas sur le chemin
        const float gap = glm::distance(other->pos, ahead);
        if (gap < best) {
            best = gap;
            closest = other.get();
        }
    }
    return closest;
}

void LiveMode::steer(glm::vec2 move, bool run) {
    const float len = glm::length(move);
    steer_ = len > 1.0f ? move / len : move;
    steerRun_ = run;
}

int LiveMode::furnitureAhead() const {
    if (sims_.empty()) return -1;
    const Sim& sim = *sims_[selected_];
    const glm::vec2 facing{std::sin(sim.heading), std::cos(sim.heading)};  // le modèle regarde +Z à 0
    for (const float d : {0.45f, 0.8f, 1.2f}) {
        if (const int f = furnitureAt(sim.pos + facing * d, sim.level); f >= 0) return f;
    }
    return -1;
}

float LiveMode::gait(Sim& sim, const std::string& anim) const {
    const float scale = sim.body->scale();
    const float pace = (anim == "Run" ? interactions_.runSpeed : interactions_.walkSpeed) * scale;
    // Cadence de l'animation : allure voulue / allure capturée (mesurée par import_mixamo.py), bornée pour rester
    // naturelle (une démarche lente jouée trop vite paraîtrait saccadée).
    const auto clip = clipSpeeds_.find(sim.body->variantOf(anim));
    sim.stride = clip != clipSpeeds_.end() && clip->second > 0.0f ? std::clamp(pace / (clip->second * scale), 0.6f, 2.2f) : 1.0f;
    return pace;
}

bool LiveMode::canStandAt(glm::vec2 local, int level) const {
    // Case libre pour se tenir debout : dans le terrain, sur un sol, pas dans un meuble ni sur un escalier.
    const build::Cell c = cellAt(local, level);
    return nav_->walkable(c) && nav_->stairOf(c) < 0;
}

bool LiveMode::canStand(const Sim& sim, glm::vec2 from, glm::vec2 to) const {
    // Le corps (rayon 22 cm) ne déborde ni sur un meuble ni à travers un mur (une porte laisse passer).
    constexpr float kRadius = kBodyRadius;  // largeur des épaules
    const build::Cell start = cellAt(from, sim.level);
    const bool startOutside = outsideLot(from);
    for (const glm::vec2 offset : {glm::vec2(0.0f), glm::vec2(kRadius, 0.0f), glm::vec2(-kRadius, 0.0f),
                                   glm::vec2(0.0f, kRadius), glm::vec2(0.0f, -kRadius)}) {
        // Dans la rue : la ville à pied (trottoirs, rues ; ni les autres parcelles, ni l'eau). Sur le terrain, on n'y
        // entre que par un passage libre (le portail d'une clôture).
        if (outsideLot(to + offset)) {
            if (sim.level != 0 || !cityWalk_ || !cityWalk_->walkable(to + offset + origin_)) return false;
            continue;
        }
        const glm::ivec2 xz = cellOf(to + offset);
        if (startOutside) {
            if (!nav_->walkable({xz.x, xz.y, 0})) return false;
            continue;
        }
        const build::Cell cell{xz.x, xz.y, stepLevel(start, xz)};  // en haut de l'escalier : niveau du dessus
        if (!nav_->walkable(cell)) return false;
        if (cell != start && !nav_->canStep(start, cell)) return false;
    }
    // Ni à travers un mur ou un meuble (formes réelles), sauf dans un escalier.
    if (nav_->stairOf(start) < 0 && collision_.overlaps(to, kRadius, sim.level, -1, &leaves_)) return false;
    // Ni à travers les autres personnes debout.
    for (const auto& other : sims_) {
        if (other.get() == &sim || !standing(other->posture) || other->away || other->level != sim.level) continue;
        const float now = glm::distance(other->pos, from);
        const float next = glm::distance(other->pos, to);
        if (next < 0.5f && next < now) return false;  // s'en éloigner reste permis
    }
    return true;
}

bool LiveMode::drive(Sim& sim, float seconds, std::string& anim) {
    if (glm::length(steer_) < 0.05f) {
        sim.released += seconds;
        return false;
    }
    sim.released = 0.0f;
    // Prendre la main interrompt ce qu'il faisait (il se lève) et le trajet en cours ; la file attend.
    if (!sim.action.empty()) finish(sim);
    sim.path.clear();
    sim.walking = false;
    sim.pendingAction.clear();
    sim.pendingFurniture = -1;
    sim.pendingSlot = -1;
    anim = steerRun_ ? "Run" : "Walk";
    const float pace = gait(sim, anim);
    const glm::vec2 step = steer_ * pace * seconds;
    // Glisse le long des obstacles : d'abord le pas entier, sinon chaque axe séparément.
    for (const glm::vec2 tryStep : {step, glm::vec2(step.x, 0.0f), glm::vec2(0.0f, step.y)}) {
        if (canStand(sim, sim.pos, sim.pos + tryStep)) {
            const build::Cell before = cellAt(sim.pos, sim.level);
            sim.pos += tryStep;
            sim.level = stepLevel(before, cellOf(sim.pos));  // en haut ou en bas d'un escalier
            break;
        }
    }
    sim.standPos = sim.pos;
    // Il se tourne vers où il va, sans pivoter d'un coup.
    const float wanted = headingTo(steer_);
    const float turn = std::remainder(wanted - sim.heading, glm::two_pi<float>());
    sim.heading += turn * (1.0f - std::exp(-seconds * 12.0f));
    return true;
}

void LiveMode::reroute(Sim& sim, bool aroundMoving) {
    if (sim.path.empty()) return;
    const Sim::Waypoint goal = sim.path.back();
    const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), cellAt(goal.at, goal.level), occupiedCells(sim, aroundMoving));
    sim.rerouted = 0.0f;
    if (!route || route->empty()) return;
    follow(sim, *route);
    sim.path.back() = goal;  // même point d'arrivée exact
    sim.next = 0;
}

bool LiveMode::outsideLot(glm::vec2 local) const {
    return local.x < 0.0f || local.y < 0.0f || local.x >= static_cast<float>(blueprint_.width()) ||
           local.y >= static_cast<float>(blueprint_.depth());
}

bool LiveMode::outside(size_t index) const {
    return index < sims_.size() && !sims_[index]->away && outsideLot(sims_[index]->pos);
}

glm::vec2 LiveMode::positionOf(size_t index) const {
    return index < sims_.size() ? sims_[index]->pos : glm::vec2(0.0f);
}

bool LiveMode::idle(size_t index) const {
    return index < sims_.size() && !busy(*sims_[index]) && sims_[index]->queue.empty() && sims_[index]->path.empty();
}

glm::vec2 LiveMode::doorstepOf(const build::Cell& exit) const {
    // Clôture : on sort par le portail (côté rue, comme au départ au travail). Sans clôture : on franchit le bord du
    // terrain le plus proche de la case. Puis le point praticable de la rue le plus proche.
    const glm::vec2 c = glm::vec2(exit.x, exit.z) + 0.5f;
    const float w = static_cast<float>(blueprint_.width()), d = static_cast<float>(blueprint_.depth());
    glm::vec2 out{c.x, d + 0.6f};
    if (!blueprint_.fenced()) {
        const float left = c.x, right = w - c.x, top = c.y, bottom = d - c.y;
        const float nearest = std::min({left, right, top, bottom});
        out = nearest == left ? glm::vec2(-0.6f, c.y) : nearest == right ? glm::vec2(w + 0.6f, c.y) : nearest == top ? glm::vec2(c.x, -0.6f) : glm::vec2(c.x, d + 0.6f);
    }
    if (cityWalk_) {
        if (const auto free = cityWalk_->nearestWalkable(out + origin_)) out = *free - origin_;
    }
    return out;
}

bool LiveMode::walkAcross(Sim& sim, glm::vec2 goal, int level) {
    // Trois tronçons au plus : du personnage au passage du bord du terrain (grille du terrain), la ville à pied
    // (trottoirs, allées, traversées), du passage au but (grille du terrain).
    if (!cityWalk_) return false;
    const bool fromOutside = outsideLot(sim.pos);
    const bool toOutside = outsideLot(goal);
    std::vector<Sim::Waypoint> path;
    glm::vec2 street = sim.pos;  // départ du tronçon dans la ville
    if (!fromOutside) {
        const build::Cell exit = nav_->exitToward(goal);
        const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), exit, occupiedCells(sim, false));
        if (!route) return false;
        follow(sim, *route);
        path = sim.path;
        path.push_back({glm::vec2(exit.x, exit.z) + 0.5f, 0});
        street = doorstepOf(exit);
        path.push_back({street, 0});
    }
    if (toOutside) {
        const auto walk = cityWalk_->path(street + origin_, goal + origin_);
        if (walk.empty()) return false;
        for (size_t i = 1; i < walk.size(); ++i) path.push_back({walk[i] - origin_, 0});
    } else {
        // Il rentre : par le passage le plus proche de lui (le portail d'une maison clôturée), puis jusqu'au but.
        const build::Cell entrance = nav_->exitToward(sim.pos);
        const glm::vec2 step = doorstepOf(entrance);
        const auto walk = cityWalk_->path(sim.pos + origin_, step + origin_);
        if (walk.empty()) return false;
        for (size_t i = 1; i < walk.size(); ++i) path.push_back({walk[i] - origin_, 0});
        path.push_back({glm::vec2(entrance.x, entrance.z) + 0.5f, 0});
        // But sur une case fermée (bande de la clôture, meuble) : la case libre la plus proche.
        build::Cell target = cellAt(goal, level);
        if (!nav_->walkable(target)) {
            if (const auto free = nav_->nearestFree(target)) {
                target = *free;
                goal = glm::vec2(target.x, target.z) + 0.5f;
            }
        }
        const auto route = nav_->pathAvoiding(entrance, target, occupiedCells(sim, false));
        if (!route) return false;
        const auto outsidePart = std::move(path);
        follow(sim, *route);
        path = outsidePart;
        path.insert(path.end(), sim.path.begin(), sim.path.end());
        if (!path.empty()) path.back().at = glm::clamp(goal, glm::vec2(cellOf(goal)) + 0.2f, glm::vec2(cellOf(goal)) + 0.8f);
    }
    sim.path = std::move(path);
    sim.next = 0;
    sim.walking = !sim.path.empty();
    if (journalOn) {
        float length = 0.0f;
        for (size_t i = 1; i < sim.path.size(); ++i) length += glm::distance(sim.path[i - 1].at, sim.path[i].at);
        AFL_INFO("[vie] {} {} : à pied par la ville, {} points, {:.0f} m", clockText(), sim.name, sim.path.size(), length);
    }
    return true;
}

bool LiveMode::walkTo(glm::vec2 local, int level) {
    if (sims_.empty()) return false;
    Sim& sim = *sims_[selected_];
    if (unavailable(sim)) return false;
    yieldToPlayer(sim);
    if (sim.queue.size() >= kMaxQueue) return false;
    // Libre : il y va tout de suite ; occupé : « aller ici » rejoint la file, comme toute commande.
    sim.queue.push_back({std::string(), -1, local, false, {}, level});
    if (!busy(sim)) startNext(sim);
    return true;
}

std::string LiveMode::launch(Sim& sim, const Order& order) {
    if (order.action.empty()) {  // aller à un endroit
        // Dans la rue, ou de la rue vers la maison : à pied par la ville.
        if (cityWalk_ && (outsideLot(order.walk) || outsideLot(sim.pos))) {
            return walkAcross(sim, order.walk, order.level) ? std::string() : std::string("live.toast.unreachable");
        }
        const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), cellAt(order.walk, order.level), occupiedCells(sim, false));
        if (!route) return "live.toast.unreachable";
        follow(sim, *route);
        if (!sim.path.empty()) {
            sim.path.back().at = glm::clamp(order.walk, glm::vec2(cellOf(order.walk)) + 0.2f, glm::vec2(cellOf(order.walk)) + 0.8f);
        }
        sim.next = 0;
        sim.walking = !sim.path.empty();
        return {};
    }
    const auto& items = blueprint_.furniture();
    const Interaction* in = interactions_.find(order.action);
    sim.pendingChoice = order.choice;
    // Avec une personne (saluer, discuter) : il marche jusqu'à elle (à un pas, face à elle).
    if (in && in->withPerson) {
        const auto other = std::ranges::find_if(sims_, [&](const auto& s) { return s.get() != &sim && s->name == order.choice; });
        if (other == sims_.end()) return "live.toast.gone";
        // Il sent très mauvais : un habitant de la ville refuse de lui parler.
        if ((*other)->townie && sim.needs.value(needsTuning_, "hygiene") < interactions_.social.filthy) return "live.toast.refuses_smell";
        // Une place à un pas de l'autre : d'abord de son côté, puis tout autour (8 directions), la première qu'il
        // peut atteindre (pas dans un mur ni dans un meuble).
        const glm::vec2 away = sim.pos - (*other)->pos;
        const float base = glm::length(away) > 1e-3f ? std::atan2(away.y, away.x) : 0.0f;
        const int level = (*other)->level;
        // Dans la rue (l'un ou l'autre hors du terrain) : à pied par la ville, comme une promenade. Un passant
        // s'arrête et l'attend (l'écran ne lui redonne pas de trajet : visitorBusy).
        const bool street = cityWalk_ && (outsideLot(sim.pos) || outsideLot((*other)->pos));
        if (street && (*other)->townie && (*other)->role == "passerby") {
            (*other)->path.clear();
            (*other)->walking = false;
        }
        std::vector<build::Cell> blocked = occupiedCells(sim, false);
        std::erase(blocked, cellAt((*other)->pos, level));
        glm::vec2 goal{0.0f};
        bool found = false;
        for (int k = 0; k < 8 && !found; ++k) {
            const float a = base + static_cast<float>((k + 1) / 2) * (k % 2 ? 1.0f : -1.0f) * glm::quarter_pi<float>();
            const glm::vec2 spot = (*other)->pos + glm::vec2(std::cos(a), std::sin(a)) * 0.8f;
            if (outsideLot(spot)) {
                if (!street || level != 0 || !cityWalk_->walkable(spot + origin_)) continue;
            } else if (cellOf(spot) != cellOf((*other)->pos) && !canStandAt(spot, level)) {
                continue;
            }
            if (street && (outsideLot(spot) || outsideLot(sim.pos))) {
                if (glm::distance(sim.pos, spot) < 0.3f) {
                    sim.path.clear();
                    found = true;
                } else if (walkAcross(sim, spot, level)) {
                    found = true;
                }
            } else if (const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), cellAt(spot, level), blocked)) {
                follow(sim, *route);
                found = true;
            }
            if (found) goal = spot;
        }
        if (!found) return "live.toast.unreachable";
        if (!sim.path.empty()) sim.path.back().at = goal;
        sim.next = 0;
        sim.pendingFurniture = -1;
        sim.pendingTarget = -1;
        sim.pendingAction = order.action;
        sim.pendingSlot = -1;
        if (sim.path.empty() || (glm::distance(sim.pos, goal) < 0.3f && sim.level == level)) {
            sim.path.clear();
            begin(sim, minute_);
        }
        return {};
    }
    // Sans meuble (appel, message) : tout de suite, là où il est.
    if (in && in->anywhere && order.furniture < 0) {
        sim.path.clear();
        sim.next = 0;
        sim.pendingFurniture = -1;
        sim.pendingTarget = -1;
        sim.pendingAction = order.action;
        sim.pendingSlot = -1;
        begin(sim, minute_);
        return {};
    }
    if (!in || order.furniture < 0 || order.furniture >= static_cast<int>(items.size())) return "live.toast.gone";
    if (std::string cut = blockedBy(*in); !cut.empty()) return cut;  // courant ou eau coupés
    if (!allowed(sim, catalog_.find(items[static_cast<size_t>(order.furniture)].id), *in)) return "live.toast.not_for_age";
    if (!in->care.empty() && !caredFor(sim, order.furniture, *in)) return "live.toast.nobody_to_care";  // pas de bébé
    // Prendre son repas : il faut des parts au frigo (celles du plat choisi) ; manger à table : l'assiette en main.
    if (in->requirement == "stored" && (stock_.empty() || (!order.choice.empty() && !std::ranges::any_of(stock_, [&](const Stored& s) {
                                                               return s.dish == order.choice && s.portions > 0;
                                                           })))) {
        return "live.toast.fridge_empty";
    }
    if (in->requirement == "carried" && sim.carrying.empty()) return "live.toast.no_food";
    if (in->requirement == "parcel" && sim.carrying != "delivery_bag") return "live.toast.no_parcel";
    if (in->requirement == "homework" && (sim.townie || sim.member >= save_["sims"].size() || !sim::homeworkPending(save_["sims"][sim.member]))) {
        return "live.toast.no_homework";
    }
    if (in->portions > 0 && fridgeFor(sim) < 0) return "live.toast.no_fridge";  // cuisiner : où ranger les parts ?
    // À une place nommée (la marque du tireur de penalty) : il y va, puis commence là, tourné comme la place.
    if (!in->spot.empty()) {
        const auto it = spots_.find(in->spot);
        if (it == spots_.end()) return "live.toast.unreachable";
        const glm::vec2 goal{it->second.x, it->second.y};
        const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), cellAt(goal, sim.level), occupiedCells(sim, false));
        if (!route) return "live.toast.unreachable";
        follow(sim, *route);
        sim.path.push_back({goal, sim.level});
        sim.next = 0;
        sim.walking = true;
        sim.pendingFurniture = -1;
        sim.pendingTarget = -1;
        sim.pendingAction = order.action;
        sim.pendingSlot = -1;
        return {};
    }
    // Sur une piste (danser) : il monte dessus, sur une dalle libre au hasard ; depuis une enceinte, la piste la plus
    // proche. Pas de piste : devant le meuble, comme d'habitude.
    if (!in->floor.empty()) {
        int floorIndex = items[static_cast<size_t>(order.furniture)].id == in->floor ? order.furniture : -1;
        if (floorIndex < 0) {
            float nearest = std::numeric_limits<float>::max();
            for (size_t i = 0; i < items.size(); ++i) {
                if (items[i].id != in->floor || items[i].level != sim.level) continue;
                const glm::vec2 c{static_cast<float>(items[i].x) + static_cast<float>(items[i].spanX()) * 0.5f,
                                  static_cast<float>(items[i].z) + static_cast<float>(items[i].spanZ()) * 0.5f};
                if (const float d = glm::distance(c, sim.pos); d < nearest) {
                    nearest = d;
                    floorIndex = static_cast<int>(i);
                }
            }
        }
        if (floorIndex >= 0) {
            const build::Furniture& fl = items[static_cast<size_t>(floorIndex)];
            const std::vector<build::Cell> taken = occupiedCells(sim, true);
            std::vector<build::Cell> free;
            for (int x = fl.x; x < fl.x + fl.spanX(); ++x) {
                for (int z = fl.z; z < fl.z + fl.spanZ(); ++z) {
                    const build::Cell c{x, z, fl.level};
                    if (nav_->walkable(c) && std::ranges::find(taken, c) == taken.end()) free.push_back(c);
                }
            }
            std::shuffle(free.begin(), free.end(), random_);
            for (const build::Cell& c : free) {
                const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), c, occupiedCells(sim, false));
                if (!route) continue;
                follow(sim, *route);
                sim.next = 0;
                sim.walking = !sim.path.empty();
                sim.pendingFurniture = -1;  // sur la piste : là où il est arrivé (comme « n'importe où »)
                sim.pendingTarget = -1;
                sim.pendingAction = order.action;
                sim.pendingSlot = -1;
                if (sim.path.empty()) begin(sim, minute_);
                return {};
            }
            return "live.toast.occupied";
        }
    }
    // Regarder la télé, manger à table : on s'assoit sur un siège tourné vers le meuble (s'il y en a un).
    int seat = order.furniture;
    int target = -1;
    const auto* type = catalog_.find(items[static_cast<size_t>(order.furniture)].id);
    if (!in->seat.empty() && (!type || type->seatHeight <= 0.0f)) {
        if (const int found = seatFor(order.furniture, in->seat, onLot(sim.pos, sim.level)); found >= 0) {
            seat = found;
            target = order.furniture;
        }
    } else if (!in->seat.empty()) {
        target = targetFor(order.furniture, order.action);  // choisi depuis la chaise : sa table, sa télé
    }
    // Place réservée dès le départ : siège (canapé : la plus proche), côté du lit.
    const auto* seatType = catalog_.find(items[static_cast<size_t>(seat)].id);
    int slot = -1;
    if (in->posture == "sit" && seatType && seatType->seatHeight > 0.0f) {
        slot = freePlace(sim, seat);
        if (slot < 0) return "live.toast.occupied";
    } else if (in->posture == "lie" && seatType && seatType->bedHeight > 0.0f) {
        slot = freeBedSlot(sim, seat);
        if (slot < 0) return "live.toast.occupied";
    }
    const auto spot = nav_->approach(seat, onLot(sim.pos, sim.level));
    if (!spot) return "live.toast.unreachable";
    const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), *spot, occupiedCells(sim, false));
    if (!route) return "live.toast.unreachable";
    follow(sim, *route);
    // Debout à un lavabo, un évier, une cuisinière : il s'avance contre le meuble (pas au milieu de la case devant).
    if (seatType && seatType->standGap >= 0.0f && !in->inside && in->posture != "sit" && in->posture != "lie") {
        const glm::vec2 from = sim.path.empty() ? sim.pos : sim.path.back().at;
        const int fromLevel = sim.path.empty() ? sim.level : sim.path.back().level;
        const build::Furniture& f = items[static_cast<size_t>(seat)];
        const glm::vec2 center{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f,
                               static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
        const glm::vec2 half{static_cast<float>(f.spanX()) * 0.5f, static_cast<float>(f.spanZ()) * 0.5f};
        const glm::vec2 edge = center + glm::clamp(from - center, -half, half);  // bord le plus proche
        const float gap = glm::distance(from, edge);
        if (gap > seatType->standGap + 0.02f) {
            const glm::vec2 close = from + (edge - from) / gap * (gap - seatType->standGap);
            if (sim.path.empty()) sim.path.push_back({sim.pos, sim.level});
            sim.path.push_back({close, fromLevel});
        }
    }
    sim.next = 0;
    sim.pendingFurniture = seat;
    sim.pendingTarget = target;
    sim.pendingAction = order.action;
    sim.pendingSlot = slot;
    if (sim.path.empty()) begin(sim, minute_);  // déjà sur place
    return {};
}

void LiveMode::startNext(Sim& sim) {
    while (!busy(sim) && !sim.queue.empty()) {
        // Dans la rue, une action sur le terrain (un meuble, quelqu'un de la maison) : il rentre d'abord, par le
        // portail, puis s'en occupe. Un appel, un message se font sur place ; saluer, discuter : il va droit vers
        // la personne, dans la rue ou sur le terrain (launch).
        if (cityWalk_ && !sim.townie && outsideLot(sim.pos) && !sim.queue.front().action.empty()) {
            const Interaction* in = interactions_.find(sim.queue.front().action);
            if (!in || (!in->anywhere && !in->withPerson)) {
                const build::Cell entrance = nav_->exitToward(sim.pos);
                if (walkAcross(sim, glm::vec2(entrance.x, entrance.z) + 0.5f, 0)) return;
            }
        }
        const Order order = sim.queue.front();
        sim.queue.pop_front();
        const std::string failure = launch(sim, order);
        if (journalOn && !failure.empty()) AFL_INFO("[vie] {} {} : « {} » impossible ({})", clockText(), sim.name, order.action, failure);
        if (!failure.empty() && order.autonomous) sim.retryWait = std::max(sim.retryWait, 15.0f);  // pas d'essais en boucle
        sim.autonomousNow = failure.empty() && order.autonomous;
        // Un choix de l'autonomie qui échoue ne dérange pas le joueur : il en choisira un autre.
        if (!failure.empty() && !order.autonomous) notices_.push_back({sim.name, failure});
    }
}

bool LiveMode::unavailable(const Sim& sim) {
    if (!sim.away && !sim.leaving) return false;
    notices_.push_back({sim.name, sim.awayFor == "school" ? "live.toast.at_school" : "live.toast.at_work"});
    return true;
}

LiveMode::Sim* LiveMode::byUid(const std::string& uid) {
    for (auto& s : sims_) {
        if (s->uid == uid) return s.get();
    }
    return nullptr;
}

bool LiveMode::leaveHome(const std::string& uid, glm::vec2 curb, const std::string& purpose) {
    Sim* found = byUid(uid);
    if (!found || found->away || found->leaving || found->elsewhere) return false;
    Sim& sim = *found;
    sim.awayFor = purpose;
    if (journalOn) AFL_INFO("[vie] {} {} : part au travail", clockText(), sim.name);
    // Ce qu'il faisait s'arrête (il se lève, se rhabille) ; la file est vidée : il a mieux à faire.
    sim.queue.clear();
    sim.path.clear();
    sim.pendingFurniture = -1;
    sim.pendingTarget = -1;
    sim.pendingAction.clear();
    sim.pendingSlot = -1;
    finish(sim);
    // Par terre au moment de partir : il se relève, mais l'incident compte (humeur, appli Santé).
    if (sim.collapsedUntil > 0) sim.mood.add(emotionsTuning_, sim.collapse == "energy" ? "passed_out" : "fainted", minute_);
    sim.collapsedUntil = 0;
    sim.collapse.clear();
    if (sim.carrying == "delivery_bag") dropParcel(sim);
    else if (!sim.carrying.empty()) storePortions(std::exchange(sim.carrying, {}), 1);
    // En classe : il part en uniforme (s'il y en a un à sa taille).
    if (purpose == "school" && (!sim.schoolLook.outfit.empty() || !sim.schoolLook.top.empty())) {
        sim.body->apply(sim.schoolLook);
        sim.inUniform = true;
    }
    sim.leaving = true;
    sim.atCurb = false;
    sim.curb = curb;
    // Déjà dans la rue (en promenade) : il va droit au trottoir du taxi, par la ville.
    if (cityWalk_ && outsideLot(sim.pos)) {
        const auto target = cityWalk_->nearestWalkable(curb + origin_);
        const auto walk = target ? cityWalk_->path(sim.pos + origin_, *target) : std::vector<glm::vec2>{};
        sim.path.clear();
        for (size_t i = 1; i < walk.size(); ++i) sim.path.push_back({walk[i] - origin_, 0});
        if (!sim.path.empty()) sim.path.push_back({curb, 0});
        sim.next = 0;
        sim.walking = !sim.path.empty();
        if (sim.path.empty()) sim.atCurb = true;
        return true;
    }
    // Jusqu'au portail le plus proche du trottoir (ou au bord du terrain, sans clôture), on le franchit tout droit,
    // puis on rejoint le trottoir.
    const build::Cell exit = nav_->exitToward(streetWalk_.empty() ? curb : streetWalk_.front());
    const glm::vec2 edge = glm::vec2(exit.x, exit.z) + 0.5f;
    const auto route = nav_->pathAvoiding(onLot(sim.pos, sim.level), exit, occupiedCells(sim, false));
    if (!route) {  // enfermé : il sort quand même (le taxi l'attend)
        sim.atCurb = true;
        return true;
    }
    follow(sim, *route);
    sim.path.push_back({edge, 0});
    if (blueprint_.fenced()) sim.path.push_back({glm::vec2(edge.x, static_cast<float>(blueprint_.depth()) + 0.6f), 0});
    for (const glm::vec2 p : streetWalk_) sim.path.push_back({p, 0});   // par les trottoirs et les allées
    sim.path.push_back({curb, 0});
    sim.next = 0;
    sim.walking = true;
    return true;
}

std::string LiveMode::awayFor(size_t index) const {
    return index < sims_.size() && sims_[index]->away ? sims_[index]->awayFor : std::string();
}

void LiveMode::debugShapes(afl::ColorMeshBuilder& out, glm::vec2 origin, float levelHeight) const {
    const glm::vec4 red{0.95f, 0.15f, 0.15f, 0.85f}, dark{0.55f, 0.05f, 0.05f, 0.5f}, yellow{1.0f, 0.85f, 0.1f, 0.9f}, green{0.2f, 0.9f, 0.35f, 0.9f};
    // Segment épais posé à plat (hauteur y), du point a au point b (repère local du terrain).
    const auto line = [&](glm::vec2 a, glm::vec2 b, float y, float w, const glm::vec4& c) {
        const glm::vec2 d = b - a;
        const float len = glm::length(d);
        if (len < 1e-4f) return;
        const glm::vec2 n = glm::vec2(-d.y, d.x) / len * (w * 0.5f);
        const glm::vec2 A = origin + a, B = origin + b;
        out.quad({A.x - n.x, y, A.y - n.y}, {B.x - n.x, y, B.y - n.y}, {B.x + n.x, y, B.y + n.y}, {A.x + n.x, y, A.y + n.y}, c);
    };
    for (const build::CollisionBox& box : collision_.boxes()) {
        const float y = static_cast<float>(box.level) * levelHeight + 0.05f;
        const glm::vec2 ax{std::cos(box.angle), std::sin(box.angle)}, az{-ax.y, ax.x};
        const glm::vec2 c0 = box.center - ax * box.half.x - az * box.half.y, c1 = box.center + ax * box.half.x - az * box.half.y;
        const glm::vec2 c2 = box.center + ax * box.half.x + az * box.half.y, c3 = box.center - ax * box.half.x + az * box.half.y;
        line(c0, c1, y, 0.03f, red);
        line(c1, c2, y, 0.03f, red);
        line(c2, c3, y, 0.03f, red);
        line(c3, c0, y, 0.03f, red);
    }
    for (const build::Occupancy& g : collision_.grids()) {
        const float y = static_cast<float>(g.level) * levelHeight + 0.04f;
        for (int z = 0; z < g.depth; ++z) {
            for (int x = 0; x < g.width; ++x) {
                if (!g.at(x, z)) continue;
                const glm::vec2 p = origin + g.origin + glm::vec2(static_cast<float>(x), static_cast<float>(z)) * g.cell;
                const float e = g.cell * 0.9f;
                out.quad({p.x, y, p.y}, {p.x + e, y, p.y}, {p.x + e, y, p.y + e}, {p.x, y, p.y + e}, dark);
            }
        }
    }
    for (const auto& s : sims_) {
        if (s->away) continue;
        const float y = static_cast<float>(s->level) * levelHeight + 0.07f;
        constexpr int kSeg = 20;
        for (int k = 0; k < kSeg; ++k) {   // le corps (cercle de kBodyRadius)
            const float a0 = 6.2831853f * static_cast<float>(k) / kSeg, a1 = 6.2831853f * static_cast<float>(k + 1) / kSeg;
            line(s->pos + glm::vec2(std::cos(a0), std::sin(a0)) * kBodyRadius, s->pos + glm::vec2(std::cos(a1), std::sin(a1)) * kBodyRadius, y, 0.025f, yellow);
        }
        glm::vec2 from = s->pos;   // son chemin, point par point
        for (size_t i = s->next; i < s->path.size(); ++i) {
            line(from, s->path[i].at, y, 0.04f, green);
            from = s->path[i].at;
        }
    }
}

bool LiveMode::isHere(const std::string& uid) const {
    const Sim* s = byUidConst(uid);
    return s && !s->away;
}

void LiveMode::cancelLeave(const std::string& uid) {
    // Le départ n'a pas lieu (pas de taxi, journée finie, partie rechargée) : il reste à la maison, libre.
    Sim* sim = byUid(uid);
    if (!sim || !sim->leaving) return;
    sim->leaving = false;
    sim->atCurb = false;
    sim->path.clear();
    sim->walking = false;
    sim->idleMinutes = 0.0f;
    if (std::exchange(sim->inUniform, false)) sim->body->apply(sim->dayLook);  // il ne part pas : tenue du jour
}

int LiveMode::levelOf(size_t index) const {
    return index < sims_.size() ? sims_[index]->level : 0;
}

bool LiveMode::present(size_t index) const {
    if (index >= sims_.size()) return false;
    const Sim& s = *sims_[index];
    return !s.away && !s.leaving && !s.elsewhere;
}

bool LiveMode::isAway(const std::string& uid) const {
    return std::ranges::any_of(sims_, [&](const auto& s) { return s->uid == uid && s->away; });
}

std::vector<std::string> LiveMode::leavingUids() const {
    std::vector<std::string> out;
    for (const auto& s : sims_) {
        if (s->leaving) out.push_back(s->uid);
    }
    return out;
}

bool LiveMode::atCurb(const std::string& uid) const {
    for (const auto& s : sims_) {
        if (s->uid == uid) return s->atCurb;
    }
    return false;
}

bool LiveMode::away(int index) const {
    return index >= 0 && index < static_cast<int>(sims_.size()) && sims_[static_cast<size_t>(index)]->away;
}

void LiveMode::setAway(const std::string& uid, const sim::NeedRates& rates, const std::string& purpose) {
    Sim* sim = byUid(uid);
    if (!sim) return;
    if (!purpose.empty()) sim->awayFor = purpose;
    if (!sim->action.empty()) finish(*sim);
    sim->queue.clear();
    sim->path.clear();
    sim->walking = false;
    sim->leaving = false;
    sim->atCurb = false;
    sim->away = true;
    sim->workRates = rates;
}

void LiveMode::sendElsewhere(const std::string& uid) {
    Sim* sim = byUid(uid);
    if (!sim) return;
    if (!sim->action.empty()) finish(*sim);
    sim->queue.clear();
    sim->path.clear();
    sim->walking = false;
    sim->leaving = false;
    sim->atCurb = false;
    sim->away = true;
    sim->elsewhere = true;
    if (std::exchange(sim->inUniform, false)) sim->body->apply(sim->dayLook);
}

void LiveMode::comeBack(const std::string& uid, glm::vec2 curb, glm::vec2 facing) {
    Sim* sim = byUid(uid);
    if (!sim || !sim->away || sim->elsewhere) return;  // resté sur un autre terrain : il y rentre, pas ici
    sim->carSeat.reset();
    if (journalOn) AFL_INFO("[vie] {} {} : rentre du travail", clockText(), sim->name);
    sim->away = false;
    sim->leaving = false;
    sim->atCurb = false;
    sim->pos = curb;
    sim->level = 0;
    sim->standPos = curb;
    sim->heading = headingTo(facing - curb);
    sim->path.clear();
    sim->next = 0;
    sim->walking = false;
    sim->idleMinutes = 0.0f;
    if (sim->awayFor == "school" || sim->awayFor == "work") {  // une sortie en ville n'est pas une journée de travail
        sim->mood.add(emotionsTuning_, sim->awayFor == "school" ? "school_done" : "work_done", minute_);
    }
    if (std::exchange(sim->inUniform, false)) sim->body->apply(sim->dayLook);  // rentré : il se change
    // Il rentre à la maison (du trottoir au portail, ou au bord du terrain sans clôture, puis l'entrée), puis reprend
    // sa vie.
    const build::Cell gate = nav_->exitToward(streetWalk_.empty() ? curb : streetWalk_.front());
    const glm::vec2 edge = glm::vec2(gate.x, gate.z) + 0.5f;
    for (auto it = streetWalk_.rbegin(); it != streetWalk_.rend(); ++it) sim->path.push_back({*it, 0});   // le même chemin, à l'envers
    if (blueprint_.fenced()) sim->path.push_back({glm::vec2(edge.x, static_cast<float>(blueprint_.depth()) + 0.6f), 0});
    sim->path.push_back({edge, 0});
    if (const auto route = nav_->pathAvoiding(gate, doorCell(), occupiedCells(*sim, false))) {
        for (const build::Cell& c : *route) sim->path.push_back({anchorOf(c), c.level});
    }
    sim->walking = true;
    // Rentré sale (chantier, journée chaude) : il passe à la douche en arrivant.
    if (sim->needs.value(needsTuning_, "hygiene") < needsTuning_.afterWorkShower) {
        if (const int shower = nearestFor(*sim, "shower"); shower >= 0) sim->queue.push_back({"shower", shower, {}, true, {}});
    }
}

void LiveMode::yieldToPlayer(Sim& sim) {
    std::erase_if(sim.queue, [](const Order& o) { return o.autonomous; });
    if (!sim.autonomousNow || !busy(sim)) return;
    // Ce qu'il faisait de lui-même s'arrête (il se lève, se rhabille...) : l'ordre du joueur passe avant.
    if (sim.stage == "asleep") {
        sim.endMinute = minute_;  // il se relève normalement ; l'ordre attend dans la file
    } else {
        sim.path.clear();
        sim.walking = false;
        sim.pendingFurniture = -1;
        sim.pendingAction.clear();
        sim.pendingSlot = -1;
        finish(sim);
    }
    sim.autonomousNow = false;
}

glm::mat4 LiveMode::bodyFrame(const Sim& sim) const {
    return glm::scale(transformOf(sim), glm::vec3(1.0f / std::max(sim.body->scale(), 0.05f)));
}

std::optional<glm::mat4> LiveMode::palmMeters(const Sim& sim, char side) const {
    auto frame = sim.body->palmFrame(side);
    if (!frame) return std::nullopt;
    (*frame)[3] = glm::vec4(glm::vec3((*frame)[3]) * sim.body->scale(), 1.0f);
    return frame;
}

std::optional<glm::mat4> LiveMode::heldTransform(const Sim& sim) const {
    if (!sim.heldModel) return std::nullopt;
    if (!sim.heldInPalm) return bodyFrame(sim) * sim.heldLocal;
    const auto palm = palmMeters(sim, sim.heldHand);
    if (!palm) return std::nullopt;
    return bodyFrame(sim) * *palm * sim.heldLocal;
}

const PropRig& LiveMode::rigOf(const SkinnedModel& model) const {
    if (const auto it = rigs_.find(&model); it != rigs_.end()) return it->second;
    auto nodes = model.nodeMatrices("grip");
    auto shapes = model.nodeMatrices("contact");
    nodes.insert(nodes.end(), shapes.begin(), shapes.end());
    return rigs_[&model] = makeRig(nodes, model.boundsMin(), model.boundsMax());
}

std::optional<LiveMode::HeldChoice> LiveMode::heldChoice(const Sim& sim) const {
    // L'assiette (ou le colis) emportée du frigo : à deux mains, pendant tout le trajet.
    if (!sim.carrying.empty()) {
        if (const SkinnedModel* meal = foodModel(sim.carrying)) return HeldChoice{"plate", meal, 'b'};
        return std::nullopt;
    }
    const Interaction* in = interactions_.find(sim.action);
    if (!in) return std::nullopt;
    const char hand = in->hand == "both" ? 'b' : in->hand == "l" ? 'l' : 'r';
    // Accessoire de l'action : une fois pris (pas pendant le geste d'entrée ni le coucher) ; le téléphone dès qu'il le
    // sort, même pendant les gestes d'entrée.
    if (!in->prop.empty() && (sim.stage.empty() || in->prop == "phone")) {
        if (const SkinnedModel* held = propModel(in->prop)) return HeldChoice{in->prop, held, in->prop == "phone" && hand == 'b' ? 'r' : hand};
        return std::nullopt;
    }
    if (!sim.stage.empty() || sim.choice.empty()) return std::nullopt;
    // Boisson (frigo, bar) : le verre dans la main droite ; en-cas : l'assiette dans la main gauche, la droite mange.
    if (in->menu == "drinks" || in->menu == "cocktails" || in->menu == "restaurant_drinks") {
        if (const SkinnedModel* glass = foodModel(sim.choice)) return HeldChoice{"glass", glass, 'r'};
    }
    if (in->menu == "snacks") {
        if (const SkinnedModel* snack = foodModel(sim.choice)) return HeldChoice{"snack", snack, 'l'};
    }
    return std::nullopt;
}

const SkinnedModel* LiveMode::propModel(const std::string& id) const {
    if (const auto it = propModels_.find(id); it != propModels_.end()) return it->second.get();
    std::unique_ptr<SkinnedModel> model;
    if (const auto file = root_ / "assets" / "props" / (id + ".glb"); std::filesystem::exists(file)) {
        try {
            model = std::make_unique<SkinnedModel>(scene_, file);
            loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
        } catch (const std::exception& e) {
            AFL_WARN("Accessoire {} : modèle illisible : {}", id, e.what());
        }
    }
    return (propModels_[id] = std::move(model)).get();
}

const SkinnedModel* LiveMode::foodModel(const std::string& id) const {
    if (const auto it = foodModels_.find(id); it != foodModels_.end()) return it->second.get();
    std::unique_ptr<SkinnedModel> model;
    std::filesystem::path file;
    if (const FoodItem* item = food_.find(id); item && std::filesystem::exists(item->model)) file = item->model;
    else if (std::filesystem::exists(root_ / "assets" / "props" / (id + ".glb"))) file = root_ / "assets" / "props" / (id + ".glb");   // sac de livraison
    if (!file.empty()) {
        try {
            model = std::make_unique<SkinnedModel>(scene_, file);
            loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
        } catch (const std::exception& e) {
            AFL_WARN("Plat {} : modèle illisible : {}", id, e.what());
        }
    }
    return (foodModels_[id] = std::move(model)).get();
}

double LiveMode::kwInUse() const {
    double total = 0.0;
    for (const auto& sim : sims_) {
        if (const Interaction* in = interactions_.find(sim->action)) total += in->kw;
    }
    total += 0.06 * static_cast<double>(lampsOn_.size());  // lampes allumées
    return total;
}

std::vector<LiveMode::Light> LiveMode::lights(float darkness, int maxLevel) const {
    std::vector<Light> out;
    if (powerCut_) return out;  // coupure : plus aucune lumière
    const auto& items = blueprint_.furniture();
    const int shown = std::clamp(maxLevel, 0, blueprint_.levels() - 1);  // étage affiché
    for (const int i : lampsOn_) {  // lampes : lumière chaude et douce autour d'elles
        if (i < 0 || i >= static_cast<int>(items.size())) continue;
        const build::Furniture& f = items[static_cast<size_t>(i)];
        if (f.level != shown) continue;  // seulement à l'étage affiché (les autres n'éclairent pas à travers les planchers)
        const glm::vec2 c{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f, static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
        out.push_back({world(c, kFloor + levelY(f.level) + 1.5f), 3.5f, glm::vec3(1.0f, 0.76f, 0.48f) * (0.35f + 0.45f * darkness)});
    }
    if (darkness > 0.05f) {
        // Plafonniers : chaque pièce fermée de chaque niveau est éclairée le soir (lumière au centre de la pièce,
        // portée selon sa taille).
        for (int level = shown; level <= shown; ++level) {
            const std::vector<int> rooms = blueprint_.roomMap(level);
            std::map<int, std::pair<glm::vec2, int>> sum;
            for (int z = 0; z < blueprint_.depth(); ++z) {
                for (int x = 0; x < blueprint_.width(); ++x) {
                    const int room = rooms[static_cast<size_t>(z * blueprint_.width() + x)];
                    if (room < 0) continue;
                    auto& [total, count] = sum[room];
                    total += glm::vec2(static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
                    ++count;
                }
            }
            for (const auto& [room, acc] : sum) {
                const glm::vec2 centre = acc.first / static_cast<float>(acc.second);
                // Plafonnier doux : on voit la pièce le soir sans éblouir (murs clairs, sols clairs).
                out.push_back({world(centre, kFloor + levelY(level) + 2.4f), 2.2f + std::sqrt(static_cast<float>(acc.second)) * 0.6f,
                               glm::vec3(1.0f, 0.87f, 0.68f) * 0.5f * darkness});
            }
        }
    }
    return out;
}

std::string LiveMode::blockedBy(const Interaction& in) const {
    if (powerCut_ && in.kw > 0.0f) return "live.toast.no_power";
    if (waterCut_ && in.liters > 0.0f && !in.bucket) return "live.toast.no_water";  // au seau : possible quand même
    return {};
}

sim::NeedRates LiveMode::activityRates(const Sim& sim) const {
    sim::NeedRates rates = baseRates(sim);
    const Interaction* in = interactions_.find(sim.action);
    // Saluer quelqu'un déjà salué aujourd'hui : politesse, mais plus rien pour le social.
    if (sim.action == "greet") {
        if (const auto g = sim.greeted.find(sim.choice); g != sim.greeted.end() && g->second == minute_ / (24 * 60)) {
            rates.erase("social");
            rates.erase("fun");
        }
    }
    const auto fun = rates.find("fun");
    if (!in || fun == rates.end() || fun->second <= 0.0f) return rates;
    // Goûts du créateur : ce qu'il aime l'amuse plus, ce qu'il déteste moins.
    if (const auto like = sim.profile.likes.find(in->activity); !in->activity.empty() && like != sim.profile.likes.end()) {
        fun->second *= like->second > 0 ? needsTuning_.likeScale : needsTuning_.dislikeScale;
    }
    // Lassitude : refaite peu après, la même activité amuse de moins en moins.
    if (const auto last = sim.lastDone.find(sim.action); last != sim.lastDone.end() && minute_ - last->second < needsTuning_.wearyMinutes) {
        const auto s = sim.streak.find(sim.action);
        fun->second *= (s == sim.streak.end() || s->second <= 1) ? needsTuning_.wearySecond : needsTuning_.wearyMore;
    }
    return rates;
}

sim::NeedRates LiveMode::baseRates(const Sim& sim) const {
    const Interaction* in = interactions_.find(sim.action);
    // Manger sa part : les effets de l'action (social à table) plus ceux du plat.
    if (in && in->requirement == "carried") {
        sim::NeedRates rates = in->needs;
        if (const FoodItem* item = food_.find(sim.dish)) {
            for (const auto& [need, rate] : item->needs) rates[need] += rate;
        }
        return rates;
    }
    // La boisson choisie (un plat à cuisiner ne nourrit pas pendant qu'on le prépare).
    if (const FoodItem* item = food_.find(sim.choice); item && item->menu != "dishes") return item->needs;
    return in ? in->needs : sim::NeedRates{};
}

int LiveMode::plannedMinutes(const Sim& sim, const Interaction& in, const std::string& choice) const {
    if (in.untilFull.empty()) return minutesOf(in.id, choice);
    // Jusqu'à ce que le besoin soit plein (estimé au rythme de l'action), entre la durée minimale et la maximale.
    const float rate = sim.needs.trend(needsTuning_, in.untilFull, in.needs);  // points par heure
    const float missing = 100.0f - sim.needs.value(needsTuning_, in.untilFull);
    const int needed = rate > 0.1f ? static_cast<int>(std::ceil(missing / rate * 60.0f)) : in.minutes;
    return std::clamp(needed, in.minMinutes, in.minutes);
}

int LiveMode::minutesOf(const std::string& action, const std::string& choice) const {
    const Interaction* in = interactions_.find(action);
    // Le choix fixe la durée dans sa propre fenêtre (cuisson d'un plat, boisson) ; prendre son repas reste court.
    if (const FoodItem* item = food_.find(choice); item && in && item->menu == in->menu && (in->menu != "dishes" || in->portions > 0)) {
        return item->minutes;
    }
    return in ? in->minutes : 30;
}

std::string LiveMode::bestChoice(const Sim& sim, const std::string& action) const {
    // Autonomie : dans la fenêtre de l'action, ce qui lui fait le plus de bien maintenant (sinon le premier).
    const Interaction* in = interactions_.find(action);
    if (!in || in->menu.empty()) return {};
    std::string best;
    float bestScore = -1e9f;
    if (in->menu == "fridge") {  // ce qu'il y a au frigo : la part qui lui fera le plus de bien
        for (const Stored& s : stock_) {
            const FoodItem* item = food_.find(s.dish);
            const float score = item ? sim.needs.utility(needsTuning_, item->needs, 0.5f) : 0.0f;
            if (best.empty() || score > bestScore) {
                best = s.dish;
                bestScore = score;
            }
        }
        return best;
    }
    for (const FoodItem* item : food_.menu(in->menu)) {
        // Cuisiner : seulement une recette dont il peut payer les ingrédients.
        if (item->price > 0 && sim::hasAccounts(save_) && sim::balance(save_, sim.uid) < item->price) continue;
        const float score = sim.needs.utility(needsTuning_, item->needs, static_cast<float>(item->minutes) / 60.0f);
        if (best.empty() || score > bestScore) {
            best = item->id;
            bestScore = score;
        }
    }
    return best;
}

LiveMode::Stored* LiveMode::stored(const std::string& dish) {
    const auto it = std::ranges::find_if(stock_, [&](const Stored& s) { return s.dish == dish && s.portions > 0; });
    return it != stock_.end() ? &*it : nullptr;
}

void LiveMode::stowParcel(Sim& sim) {
    // Le colis rangé : ses portions au frigo (un panier de courses va dans la réserve), le sac disparaît.
    if (sim.carrying != "delivery_bag") return;
    auto& list = save_["parcels"];
    for (size_t i = 0; list.is_array() && i < list.size(); ++i) {
        if (list[i].value("carrier", std::string()) != sim.uid || !list[i].value("picked", false)) continue;
        if (list[i].value("kind", std::string()) == "grocery") save_["pantry"] = save_.value("pantry", 0) + list[i].value("portions", 0);
        else storePortions(list[i].value("dish", std::string()), list[i].value("portions", 0));
        list[i]["stored"] = true;
        break;
    }
    sim.carrying.clear();
    parcelsStored_ = true;
    notices_.push_back({sim.name, "live.toast.parcel_stored"});
}

void LiveMode::dropParcel(Sim& sim) {
    // Interrompu avec le sac en main : il le repose là où il l'avait pris (on pourra le récupérer).
    if (sim.carrying != "delivery_bag") return;
    for (auto& p : save_["parcels"]) {
        if (p.value("carrier", std::string()) == sim.uid && p.value("picked", false) && !p.value("stored", false)) {
            p["picked"] = false;
            p.erase("carrier");
        }
    }
    sim.carrying.clear();
}

void LiveMode::storePortions(const std::string& name, int portions) {
    // Ancien plat d'une partie enregistrée : rangé sous le plat qui le remplace (food.xml <Renamed>).
    const FoodItem* item = food_.find(name);
    const std::string dish = item ? item->id : name;
    if (dish.empty() || portions <= 0) return;
    if (Stored* s = stored(dish)) s->portions += portions;
    else stock_.push_back({dish, portions});
}

bool LiveMode::takePortion(const std::string& dish) {
    Stored* s = stored(dish);
    if (!s) return false;
    if (--s->portions <= 0) std::erase_if(stock_, [](const Stored& x) { return x.portions <= 0; });
    return true;
}

int LiveMode::fridgeFor(const Sim& sim) const {
    // Le frigo (un meuble qui propose de prendre son repas) le plus proche du personnage.
    int best = -1;
    float nearest = std::numeric_limits<float>::max();
    const auto& items = blueprint_.furniture();
    for (size_t i = 0; i < items.size(); ++i) {
        const build::FurnitureType* type = catalog_.find(items[i].id);
        if (!type) continue;
        const bool fridge = std::ranges::any_of(type->actions, [&](const std::string& a) {
            const Interaction* in = interactions_.find(a);
            return in && in->requirement == "stored";
        });
        if (!fridge) continue;
        const glm::vec3 c = furnitureFrame(static_cast<int>(i))[3];
        const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(world(sim.pos).x, world(sim.pos).z));
        if (d < nearest) {
            nearest = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

sim::SocialPerson LiveMode::personOf(const Sim& sim) const {
    sim::SocialPerson p;
    p.uid = sim.uid;
    if (sim.townie || sim.member < save_["sims"].size()) {
        const cas::Appearance look = sim.townie ? sim.dayLook : cas::Appearance::fromJson(save_["sims"][sim.member]);
        p.sex = look.sex;
        p.age = look.age;
        p.traits = look.traits;
        p.aspiration = look.aspiration;
        p.preferences = look.preferences;
        // Habitant sans personnalité enregistrée (passants, habitants de la ville) : traits, aspiration et goûts tirés
        // de son identifiant, toujours les mêmes pour lui ; sinon il n'y aurait rien à découvrir en lui parlant.
        if (sim.townie && personality_ && p.traits.empty() && p.aspiration.empty() && p.preferences.empty()) {
            uint32_t seed = 2166136261u;   // FNV-1a : même tirage d'une partie à l'autre
            for (const unsigned char c : sim.uid) seed = (seed ^ c) * 16777619u;
            std::mt19937 rng(seed);
            p.traits = personality_->randomTraits(p.age, rng);
            p.aspiration = personality_->randomAspiration(p.age, rng);
            p.preferences = personality_->randomPreferences(rng);
        }
    }
    p.emotion = sim.mood.dominant(emotionsTuning_);
    p.hygiene = sim.needs.value(needsTuning_, "hygiene");
    p.fun = sim.needs.value(needsTuning_, "fun");
    p.social = sim.needs.value(needsTuning_, "social");
    // École : devoirs à faire, bulletin de la semaine (sim/School) : ouvrent « Aider aux devoirs », « Féliciter »...
    if (!sim.townie && sim.member < save_["sims"].size()) {
        const auto& member = save_["sims"][sim.member];
        if (sim::homeworkPending(member)) p.flags.push_back("homework");
        const auto report = member.value("school", nlohmann::json::object()).value("report", nlohmann::json::object());
        const long long today = minute_ / (24 * 60) + 1;
        if (report.contains("day") && today - report.value("day", 0LL) <= 2 && !report.value("discussed", false)) {
            p.flags.push_back(report.value("average", 12.0f) >= 12.0f ? "report_good" : "report_bad");
        }
    }
    // Relations vivantes : ce qu'il garde de ses souvenirs avec chacun, et à qui il en veut.
    const sim::Relations relations(save_);
    p.regard = relations.regards(relationsTuning_, sim.uid);
    for (const std::string& other : relations.grudgesOf(sim.uid, minute_ / (24 * 60) + 1)) p.flags.push_back("grudge:" + other);
    return p;
}

void LiveMode::noticeRelationLevels(const std::vector<std::pair<std::string, std::string>>& pairs) {
    std::vector<std::pair<std::string, std::string>> list = pairs;
    if (list.empty()) {   // les liens où un membre de la famille est en jeu
        std::set<std::string> family;
        for (const auto& m : save_.value("sims", nlohmann::json::array())) family.insert(m.value("uid", std::string()));
        for (const auto& [a, b] : social_.pairs()) {
            if (family.contains(a) || family.contains(b)) list.emplace_back(a, b);
        }
    }
    sim::Relations relations(save_);
    const auto events = relations.noticeLevels(relationsTuning_, interactions_.social, social_, list, minute_ / (24 * 60) + 1);
    for (const sim::RelationEvent& e : events) {
        // Le souvenir est déjà noté : humeur et message seulement (remember l'ajouterait une seconde fois).
        if (const sim::MemoryKind* k = relationsTuning_.memory(e.memory); k && !k->moodlet.empty()) {
            for (const std::string& uid : {e.a, e.b}) {
                if (Sim* s = byUid(uid)) s->mood.add(emotionsTuning_, k->moodlet, minute_);
            }
        }
        const Sim* sa = byUidConst(e.a);
        const Sim* sb = byUidConst(e.b);
        if (sa && sb) notices_.push_back({sa->name, "live.toast.memory." + e.memory, sb->name});
    }
}

void LiveMode::remember(const std::string& a, const std::string& b, const std::string& kind) {
    sim::Relations(save_).remember(relationsTuning_, a, b, kind, minute_ / (24 * 60) + 1);
    if (const sim::MemoryKind* k = relationsTuning_.memory(kind); k && !k->moodlet.empty()) {
        for (const std::string& uid : {a, b}) {
            if (Sim* s = byUid(uid)) s->mood.add(emotionsTuning_, k->moodlet, minute_);
        }
    }
    const Sim* sa = byUidConst(a);
    const Sim* sb = byUidConst(b);
    if (sa && sb) notices_.push_back({sa->name, "live.toast.memory." + kind, sb->name});
}

std::string LiveMode::familyLink(const Sim& a, const Sim& b) const {
    std::vector<sim::Relation> relations;
    for (const auto& r : save_.value("relationships", nlohmann::json::array())) {
        relations.push_back({r.value("from", 0), r.value("to", 0), r.value("type", std::string())});
    }
    return sim::FamilyRules::current(static_cast<int>(a.member), static_cast<int>(b.member), relations);
}

void LiveMode::resolveSocial(Sim& sim) {
    const sim::SocialInteraction* si = interactions_.social.find(sim.action);
    if (!si) return;
    Sim* other = nullptr;
    for (auto& s : sims_) {
        if (s.get() != &sim && s->name == sim.choice) other = s.get();
    }
    if (!other) return;
    // Un membre de la famille et un habitant de la ville : sa réputation donne le ton d'une première rencontre, et ce
    // qui s'y passe la fait monter ou descendre.
    Sim* member = !sim.townie && other->townie ? &sim : sim.townie && !other->townie ? other : nullptr;
    Sim* townsman = member == &sim ? other : member ? &sim : nullptr;
    if (member && !social_.find(member->uid, townsman->uid)) {
        sim::Bond& first = social_.bond(member->uid, townsman->uid);
        first.friendship = std::clamp(sim::reputation(save_, member->uid) * reputation_.firstMeet, -30.0f, 30.0f);
    }
    const float roll = std::uniform_real_distribution<float>(0.0f, 1.0f)(random_);
    const sim::SocialOutcome out = social_.resolve(interactions_.social, *si, personOf(sim), personOf(*other), roll);
    // Il sent mauvais : l'autre se pince le nez (et la discussion s'en ressent, sim/Social).
    const bool smelly = sim.needs.value(needsTuning_, "hygiene") < interactions_.social.smelly;
    if (smelly) notices_.push_back({other->name, "live.toast.smells"});
    if (member) {
        sim::addReputation(save_, member->uid, out.success ? reputation_.chatGood : reputation_.chatBad);
        if (smelly && &sim == member) sim::addReputation(save_, member->uid, reputation_.filthy);
    }
    const std::string moodlet = out.success ? si->moodlet : si->failMoodlet;
    if (!moodlet.empty()) {
        sim.mood.add(emotionsTuning_, moodlet, minute_);
        other->mood.add(emotionsTuning_, moodlet, minute_);
    }
    // Message : réussi ou tombé à plat (trop tôt pour cette question), puis ce qu'il a appris.
    socialNotices_.push_back({sim.name, other->name, si->id, out.success, out.tooEarly, out.friendship, out.fact});
    // Relations vivantes : des excuses réussies finissent la brouille ; une dispute qui fait mouche en commence une.
    sim::Relations relations(save_);
    const long long day = minute_ / (24 * 60) + 1;
    if (si->id == "apologize") {
        if (out.success) {
            relations.forgive(other->uid, sim.uid);
            remember(sim.uid, other->uid, "made_up");
        } else {
            relations.holdGrudge(other->uid, sim.uid, std::max(day, relations.grudgeUntil(other->uid, sim.uid)) + 1);
            notices_.push_back({other->name, "live.toast.still_angry", sim.name});
        }
    } else if (out.success && si->trust >= 3.0f) {
        remember(sim.uid, other->uid, "helped");   // aide aux devoirs, réconfort : il s'en souviendra
    } else if (si->id == "insult" && out.success) {
        remember(sim.uid, other->uid, "insulted");
    }
    if (si->tone == "hostile" && out.success && si->id != "apologize" &&
               std::uniform_real_distribution<float>(0.0f, 1.0f)(random_) < relationsTuning_.grudgeChance) {
        relations.holdGrudge(other->uid, sim.uid, day + relationsTuning_.grudgeDays);
        remember(sim.uid, other->uid, "fight");
        notices_.push_back({other->name, "live.toast.grudge", sim.name});
    }
    // Jalousie : un flirt réussi sous les yeux d'un proche (à moins de 10 m, même niveau) qui a une romance avec l'un
    // des deux : il est jaloux, sa confiance baisse.
    if (si->romantic && out.success) {
        for (const auto& w : sims_) {
            Sim& watcher = *w;
            if (&watcher == &sim || &watcher == other || watcher.away || watcher.elsewhere || watcher.level != sim.level) continue;
            if (glm::length(watcher.pos - sim.pos) > 10.0f) continue;
            bool jealous = false;
            for (const Sim* flirt : {&sim, other}) jealous |= social_.witnessRomance(interactions_.social, watcher.uid, flirt->uid);
            if (!jealous) continue;
            watcher.mood.add(emotionsTuning_, "jealous", minute_);
            notices_.push_back({watcher.name, "live.toast.jealous", sim.name});
        }
    }
    noticeRelationLevels({{sim.uid, other->uid}});
}

void LiveMode::reward(Sim& sim) {
    if (!sim.townie) completed_.push_back({sim.uid, sim.action});
    // Série (lassitude) : refaite moins de weary_minutes après la précédente, elle compte une fois de plus.
    if (const auto last = sim.lastDone.find(sim.action); last != sim.lastDone.end() && minute_ - last->second < needsTuning_.wearyMinutes) {
        ++sim.streak[sim.action];
    } else {
        sim.streak[sim.action] = 1;
    }
    // Goûts du créateur : ce qu'il aime le rend heureux, ce qu'il déteste est une corvée.
    if (const Interaction* in = interactions_.find(sim.action); in && !in->activity.empty()) {
        if (const auto like = sim.profile.likes.find(in->activity); like != sim.profile.likes.end()) {
            sim.mood.add(emotionsTuning_, like->second > 0 ? "liked_activity" : "chore", minute_);
        }
    }
    if (sim.action == "greet") sim.greeted[sim.choice] = minute_ / (24 * 60);
    // Repas renversé (enfants surtout), éclaboussures de cuisine : une tache au sol, à ses pieds.
    if (!sim.townie) {
        std::uniform_real_distribution<float> roll(0.0f, 1.0f);
        const float spill = sim.action == "eat" ? (sim.age == "child" ? 0.3f : 0.07f) : sim.action == "cook" ? 0.12f : 0.0f;
        if (spill > 0.0f && roll(random_) < spill) {
            const float a = roll(random_) * glm::two_pi<float>();
            addStain(sim.action == "cook" ? "grease" : "food", sim.pos + glm::vec2(std::cos(a), std::sin(a)) * 0.35f, sim.level,
                     0.12f + 0.12f * roll(random_));
        }
    }
    if (sim.action == "clean_up") {
        if (const int n = cleanStains(sim); n > 0) notices_.push_back({sim.name, "live.toast.cleaned", std::to_string(n)});
    }
    // Discuter au canapé : l'amitié monte un peu avec celui qui était là.
    if (const Interaction* in = interactions_.find(sim.action); in && in->company) {
        for (const auto& other : sims_) {
            if (other.get() != &sim && other->furniture == sim.furniture && !other->action.empty()) befriend(sim.uid, other->uid, 1.5f);
        }
    }
    sim.lastDone[sim.action] = minute_;  // pour le délai avant de la refaire seul
    if (sim.autonomousNow) sim.lastAutonomous = sim.action;  // pénalité de répétition
    // Action finie : il rechoisit presque tout de suite, au lieu d'attendre la réflexion suivante.
    sim.idleMinutes = std::max(0.0f, needsTuning_.idleMinutes - static_cast<float>(needsTuning_.afterAction));
    if (sim.action == "sleep" && sim.wakeNotBefore > 0) sim.morningDue = true;  // levé le matin : routine
    if (const Interaction* in = interactions_.find(sim.action); in && in->withPerson && sim.initiator) resolveSocial(sim);
    // Sorti des toilettes : il se lave les mains (s'il y a un lavabo et de l'eau).
    if (sim.action == "use_toilet") {
        if (const int sink = nearestFor(sim, "wash_hands"); sink >= 0) sim.queue.push_front({"wash_hands", sink, {}, true, {}});
    }
    // Cuisine terminée : la recette donne ses parts (8), rangées au frigo. Cuisiner n'est pas manger : seul celui qui
    // a cuisiné parce qu'il avait faim (autonomie) va ensuite prendre une part.
    if (const Interaction* in = interactions_.find(sim.action); in && in->portions > 0 && in->menu == "dishes" && !sim.choice.empty()) {
        storePortions(sim.choice, in->portions);
        notices_.push_back({sim.name, "live.toast.stored"});
        if (sim.autonomousNow) {
            for (const Interaction& take : interactions_.list) {
                if (take.requirement != "stored") continue;
                if (const int fridge = fridgeFor(sim); fridge >= 0) sim.queue.push_front({take.id, fridge, {}, true, sim.choice});
                break;
            }
        }
    }
    // Se servir (buffet) : l'assiette choisie dans les mains, jusqu'à une table.
    if (const Interaction* in = interactions_.find(sim.action); in && in->requirement == "serve" && !sim.choice.empty()) {
        sim.carrying = sim.choice;
    }
    // Colis de livraison ramassé derrière le portail : le sac en main, puis le frigo (action enchaînée).
    if (sim.action == "collect_parcel" && sim.furniture >= 0) {
        const auto& f = blueprint_.furniture()[static_cast<size_t>(sim.furniture)];
        for (auto& p : save_["parcels"]) {
            if (p.value("x", -1) == f.x && p.value("z", -1) == f.z && !p.value("picked", false)) {
                p["picked"] = true;
                p["carrier"] = sim.uid;
                sim.carrying = "delivery_bag";
                break;
            }
        }
    }
    if (sim.action == "store_parcel") stowParcel(sim);
    // Repas pris au frigo : une part en moins, l'assiette dans ses mains jusqu'à la table.
    if (const Interaction* in = interactions_.find(sim.action); in && in->requirement == "stored") {
        if (takePortion(sim.choice)) sim.carrying = sim.choice;
        else notices_.push_back({sim.name, "live.toast.fridge_empty"});
    }
    // Action enchaînée (manger -> faire la vaisselle), en tête de sa file : au meuble le plus proche qui la propose.
    if (const Interaction* in = interactions_.find(sim.action); in && !in->then.empty()) {
        int best = -1;
        float nearest = std::numeric_limits<float>::max();
        const glm::vec3 me = world(sim.pos);
        for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
            const auto actions = actionsFor(sim, static_cast<int>(i));
            if (std::ranges::find(actions, in->then) == actions.end()) continue;
            const glm::vec3 c = furnitureFrame(static_cast<int>(i))[3];
            const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(me.x, me.z));
            if (d < nearest) {
                nearest = d;
                best = static_cast<int>(i);
            }
        }
        const Interaction* next = interactions_.find(in->then);
        if (next && next->requirement == "carried" && sim.carrying.empty()) best = -1;  // rien pris : rien à manger
        if (best >= 0) {
            const std::string keep = next && !in->menu.empty() && next->menu == in->menu ? sim.choice : std::string();
            sim.queue.push_front({in->then, best, {}, sim.autonomousNow, keep});
        } else if (!sim.carrying.empty()) {  // pas de table : la part retourne au frigo (au buffet, elle y reste)
            const std::string dish = std::exchange(sim.carrying, {});
            if (in->requirement != "serve") storePortions(dish, 1);
            notices_.push_back({sim.name, "live.toast.no_table"});
        }
    }
    if (const Interaction* in = interactions_.find(sim.action); in && !in->moodlet.empty()) {
        sim.mood.add(emotionsTuning_, in->moodlet, minute_);
    }
    // Appel, message : la personne contactée en profite aussi (social, humeur).
    if (const Interaction* in = interactions_.find(sim.action); in && in->anywhere && !sim.choice.empty()) {
        for (auto& other : sims_) {
            if (other.get() == &sim || other->name != sim.choice) continue;
            if (const auto it = in->needs.find("social"); it != in->needs.end()) {
                other->needs.set(needsTuning_, "social",
                                 other->needs.value(needsTuning_, "social") + it->second * static_cast<float>(in->minutes) / 60.0f * 0.6f);
            }
            if (!in->otherMoodlet.empty()) other->mood.add(emotionsTuning_, in->otherMoodlet, minute_);
        }
    }
}

const LiveMode::Sim* LiveMode::byUidConst(const std::string& uid) const {
    for (const auto& s : sims_) {
        if (s->uid == uid) return s.get();
    }
    return nullptr;
}

const LiveMode::Sim* LiveMode::companionFor(const Sim& sim, int furniture) const {
    for (const auto& other : sims_) {
        const Sim& o = *other;
        if (&o == &sim || o.age == "baby" || o.away || o.leaving || o.collapsedUntil > 0 || o.level != sim.level) continue;
        if (o.stage == "asleep" || o.action == "sleep" || o.action == "nap") continue;
        if (o.furniture == furniture && o.posture == "sit") return &o;           // déjà assis là (télé, discussion)
        if (o.pendingFurniture == furniture && o.pendingAction == "chat") return &o;  // il arrive pour discuter
        if (!busy(o) && o.queue.empty() && o.released > 0.6f) return &o;         // libre : il le rejoindra
    }
    return nullptr;
}

bool LiveMode::callSomeone(Sim& sim) {
    if (sim.age == "baby" || sim.age == "child") return false;
    if (const auto last = sim.lastDone.find("phone_call"); last != sim.lastDone.end() && minute_ - last->second < 180) return false;
    // Le proche le plus cher qui n'est pas là : un habitant rencontré, ou un membre de la famille parti ailleurs.
    std::string best;
    float bestFriendship = 10.0f;  // pas un inconnu
    for (const auto& t : save_.value("townies", nlohmann::json::array())) {
        const std::string uid = t.value("uid", std::string());
        if (std::ranges::any_of(sims_, [&](const auto& s) { return s->uid == uid; })) continue;  // ici : on lui parle
        if (const sim::Bond* b = social_.find(sim.uid, uid); b && b->friendship > bestFriendship) {
            bestFriendship = b->friendship;
            best = t.value("first_name", std::string());
        }
    }
    for (const auto& other : sims_) {
        if (other.get() == &sim || other->townie || !other->elsewhere) continue;
        const sim::Bond* b = social_.find(sim.uid, other->uid);
        if (const float f = b ? b->friendship : 20.0f; f > bestFriendship) {
            bestFriendship = f;
            best = other->name;
        }
    }
    if (best.empty() || sim.queue.size() >= kMaxQueue) return false;
    sim.queue.push_back({"phone_call", -1, {}, true, best});
    if (journalOn) AFL_INFO("[vie] {} {} : se sent seul, appelle {}", clockText(), sim.name, best);
    return true;
}

bool LiveMode::chatWithSomeone(Sim& sim, bool needy) {
    // Quelqu'un de libre (debout, sans rien faire, pas trop loin) : il va discuter avec lui, pour apprendre à le
    // connaître (une discussion « autonome » possible entre eux, au hasard). Pas plus d'une fois par social_rest
    // minutes : après une discussion, chacun vaque à ses occupations. Social bas (needy) : il va aussi voir quelqu'un
    // d'assis (devant la télé, à table), plus loin, sans attendre.
    if (sim.age == "baby") return false;
    if (!needy) {
        for (const auto& [action, when] : sim.lastDone) {
            if (interactions_.social.find(action) && minute_ - when < needsTuning_.socialRest) return false;
        }
    }
    std::vector<const Sim*> free;
    for (const auto& other : sims_) {
        const Sim& o = *other;
        if (other.get() == &sim || o.collapsedUntil > 0 || o.away || o.leaving) continue;
        const Interaction* doing = interactions_.find(o.action);
        const bool seated = needy && o.posture == "sit" && doing && !doing->censor && o.stage.empty();
        if (!seated && (busy(o) || !o.queue.empty())) continue;
        if (glm::distance(o.pos, sim.pos) > (needy ? 30.0f : 12.0f)) continue;
        free.push_back(other.get());
    }
    if (free.empty()) return false;
    const Sim* partner = free[std::uniform_int_distribution<size_t>(0, free.size() - 1)(random_)];
    const sim::SocialPerson a = personOf(sim);
    const sim::SocialPerson b = personOf(*partner);
    const std::string family = familyLink(sim, *partner);
    std::vector<const sim::SocialInteraction*> options;
    for (const sim::SocialInteraction& si : interactions_.social.interactions) {
        const auto av = social_.available(interactions_.social, si, a, b, family);
        if (!si.autonomous || !av.shown || !av.usable) continue;
        if (const auto done = sim.lastDone.find(si.id); si.cooldown > 0 && done != sim.lastDone.end() && minute_ - done->second < si.cooldown) {
            continue;  // déjà fait il y a peu (on ne se salue pas toutes les heures)
        }
        options.push_back(&si);
    }
    if (options.empty()) return false;
    const sim::SocialInteraction* pick = options[std::uniform_int_distribution<size_t>(0, options.size() - 1)(random_)];
    sim.queue.push_back({pick->id, -1, {}, true, partner->name});
    return true;
}

int LiveMode::personAt(glm::vec3 origin, glm::vec3 direction) const {
    // Chaque personne : un cylindre vertical (rayon 0,35 m, de ses pieds à sa tête) ; la plus proche de la caméra.
    int best = -1;
    float nearest = std::numeric_limits<float>::max();
    const glm::vec2 d{direction.x, direction.z};
    const float dd = glm::dot(d, d);
    if (dd < 1e-8f) return -1;
    for (size_t i = 0; i < sims_.size(); ++i) {
        const Sim& s = *sims_[i];
        if (s.away && !s.carSeat) continue;   // pas sur le terrain (au travail, personnel en pause) : ni dessiné ni cliquable
        const glm::vec3 feet = glm::vec3(transformOf(s)[3]);
        const glm::vec2 axis{feet.x, feet.z};
        const float t = glm::dot(axis - glm::vec2(origin.x, origin.z), d) / dd;
        if (t <= 0.0f || t >= nearest) continue;
        const glm::vec3 p = origin + direction * t;
        const float top = s.posture == "lie" || s.collapsedUntil > 0 ? 0.6f : s.posture == "sit" ? s.height * 0.75f : s.height;
        if (glm::distance(glm::vec2(p.x, p.z), axis) < 0.35f && p.y >= kFloor - 0.1f && p.y <= kFloor + top) {
            best = static_cast<int>(i);
            nearest = t;
        }
    }
    return best;
}

std::vector<LiveMode::SocialChoice> LiveMode::socialChoices(size_t person) const {
    std::vector<SocialChoice> out;
    if (sims_.empty() || person >= sims_.size() || person == selected_) return out;
    const Sim& me = *sims_[selected_];
    const Sim& other = *sims_[person];
    const sim::SocialPerson a = personOf(me);
    const sim::SocialPerson b = personOf(other);
    const std::string family = familyLink(me, other);
    for (const sim::SocialInteraction& si : interactions_.social.interactions) {
        const sim::SocialAvailability av = social_.available(interactions_.social, si, a, b, family);
        if (!av.shown) continue;
        std::string hint;
        if (!si.topic.empty()) {   // ce que l'on sait déjà de ses goûts
            if (const sim::Bond* bond = social_.find(me.uid, other.uid); bond && bond->known.contains(me.uid)) {
                const auto& known = bond->known.at(me.uid);
                if (std::ranges::find(known, "like:" + si.topic) != known.end()) hint = "like";
                if (std::ranges::find(known, "dislike:" + si.topic) != known.end()) hint = "dislike";
            }
        }
        out.push_back({si.id, si.category, si.tone, av.usable, av.reason, hint});
    }
    return out;
}

std::string LiveMode::conversationVibe(size_t person) const {
    if (sims_.empty() || person >= sims_.size() || person == selected_) return {};
    return social_.vibe(sims_[selected_]->uid, sims_[person]->uid);
}

std::vector<int> LiveMode::furnitureInUse() const {
    std::vector<int> out;
    for (const auto& s : sims_) {
        if (s->action.empty() || s->furniture < 0 || s->walking || !s->path.empty()) continue;
        // Placard : ouvert le temps de sortir ce qu'il faut, refermé ensuite.
        const auto& items = blueprint_.furniture();
        if (static_cast<size_t>(s->furniture) < items.size()) {
            if (const build::FurnitureType* t = catalog_.find(items[static_cast<size_t>(s->furniture)].id);
                t && t->openMinutes > 0 && minute_ - s->startMinute > t->openMinutes) {
                continue;
            }
        }
        out.push_back(s->furniture);
    }
    return out;
}

std::vector<LiveMode::BondView> LiveMode::bonds(size_t index) const {
    std::vector<BondView> out;
    if (index >= sims_.size()) return out;
    const Sim& me = *sims_[index];
    std::set<std::string> present;
    for (size_t i = 0; i < sims_.size(); ++i) {
        if (i == index) continue;
        const Sim& other = *sims_[i];
        present.insert(other.uid);
        if (other.townie && !social_.find(me.uid, other.uid)) continue;  // habitant jamais rencontré : pas encore une relation
        BondView v;
        v.person = i;
        v.uid = other.uid;
        v.family = familyLink(me, other);
        if (const sim::Bond* b = social_.find(me.uid, other.uid)) {
            v.friendship = b->friendship;
            v.romance = b->romance;
            v.trust = b->trust;
            v.respect = b->respect;
            v.familiarity = b->familiarity;
            v.jealousy = b->jealousy;
            if (const auto it = b->known.find(me.uid); it != b->known.end()) v.facts = it->second;
        }
        v.friendshipLevel = interactions_.social.friendshipLevel(v.friendship);
        v.romanceLevel = interactions_.social.romanceLevel(v.romance);
        v.unknown = static_cast<int>(sim::factsAbout(personOf(other)).size()) - static_cast<int>(v.facts.size());
        out.push_back(std::move(v));
    }
    // Les personnes rencontrées qui ne sont pas sur ce terrain : la relation reste (sauvegardée avec le graphe social),
    // elle doit se voir partout ; les plus proches d'abord.
    std::vector<BondView> absent;
    for (const auto& [a, b] : social_.pairs()) {
        const std::string other = a == me.uid ? b : b == me.uid ? a : std::string();
        if (other.empty() || other == me.uid || present.contains(other)) continue;
        const sim::Bond* bond = social_.find(me.uid, other);
        if (!bond) continue;
        BondView v;
        v.person = BondView::kAbsent;
        v.uid = other;
        v.friendship = bond->friendship;
        v.romance = bond->romance;
        v.trust = bond->trust;
        v.respect = bond->respect;
        v.familiarity = bond->familiarity;
        v.jealousy = bond->jealousy;
        if (const auto it = bond->known.find(me.uid); it != bond->known.end()) v.facts = it->second;
        v.friendshipLevel = interactions_.social.friendshipLevel(v.friendship);
        v.romanceLevel = interactions_.social.romanceLevel(v.romance);
        v.unknown = 0;   // sa fiche n'est pas chargée : on ne compte pas ce qui reste à découvrir
        absent.push_back(std::move(v));
    }
    std::ranges::sort(absent, [](const BondView& x, const BondView& y) {
        return x.friendship + x.romance > y.friendship + y.romance;
    });
    for (auto& v : absent) out.push_back(std::move(v));
    return out;
}

std::vector<LiveMode::Bubble> LiveMode::bubbles() const {
    std::vector<Bubble> out;
    for (const auto& s : sims_) {
        const Interaction* in = interactions_.find(s->action);
        if (!in || !in->withPerson) continue;
        const glm::mat4 model = transformOf(*s);
        const auto head = s->body->joint("head");
        const glm::vec3 top = head ? glm::vec3(model * glm::vec4(*head, 1.0f)) : glm::vec3(model[3]) + glm::vec3(0.0f, s->height, 0.0f);
        // À tour de rôle : celui qui a engagé parle d'abord, puis l'autre répond (toutes les 2,5 s de jeu).
        const bool first = std::fmod(time_ / 2.5f, 2.0f) < 1.0f;
        out.push_back({top + glm::vec3(0.0f, 0.42f, 0.0f), in->icon, s->initiator == first});
    }
    return out;
}

std::vector<std::string> LiveMode::actionsWith(size_t person) const {
    std::vector<std::string> out;
    if (sims_.empty() || person >= sims_.size() || person == selected_) return out;
    for (const Interaction& in : interactions_.list) {
        if (in.withPerson && allowed(*sims_[selected_], nullptr, in)) out.push_back(in.id);
    }
    return out;
}

bool LiveMode::startWithPerson(const std::string& action, size_t person) {
    const Interaction* in = interactions_.find(action);
    if (sims_.empty() || !in || !in->withPerson || person >= sims_.size() || person == selected_) return false;
    Sim& sim = *sims_[selected_];
    if (unavailable(sim)) return false;
    if (sims_[person]->away || sims_[person]->leaving) {  // l'autre est au travail (ou en classe)
        notices_.push_back({sims_[person]->name, sims_[person]->awayFor == "school" ? "live.toast.at_school" : "live.toast.at_work"});
        return false;
    }
    yieldToPlayer(sim);
    if (sim.queue.size() >= kMaxQueue) return false;
    sim.queue.push_back({action, -1, {}, false, sims_[person]->name});
    if (!busy(sim)) startNext(sim);
    return true;
}

bool LiveMode::startAnywhere(const std::string& action, const std::string& other) {
    const Interaction* in = interactions_.find(action);
    if (sims_.empty() || !in || !in->anywhere) return false;
    Sim& sim = *sims_[selected_];
    if (unavailable(sim)) return false;
    yieldToPlayer(sim);
    if (sim.queue.size() >= kMaxQueue) return false;
    sim.queue.push_back({action, -1, {}, false, other});
    if (!busy(sim)) startNext(sim);
    return true;
}

// ------------------------------------------------------------------ travail sur place (sim/Shift)
bool LiveMode::takePost(const std::string& uid, const std::string& slot, const std::string& anim) {
    Sim* worker = byUid(uid);
    if (!worker || worker->townie) return false;
    Sim* staff = nullptr;
    for (auto& s : sims_) {
        if (s->townie && s->staffSlot == slot) staff = s.get();
    }
    if (!staff) return false;
    if (worker->post) return true;
    // Il travaille AVEC le personnel du lieu (un collègue de plus) : il attend les commandes en salle, au passe du comptoir
    // (service à table) ; sans comptoir de service, à côté de la place du personnel.
    glm::vec2 spot = staff->workPos + glm::vec2(std::cos(staff->workFace), -std::sin(staff->workFace)) * 0.9f;
    float face = staff->workFace;
    int level = staff->workLevel;
    if (counter_ >= 0) {
        std::tie(spot, face) = counterSpot(*worker);
        level = blueprint_.furniture()[static_cast<size_t>(counter_)].level;
    }
    worker->post = Sim::Post{spot, face, level, anim, std::string(), 0};
    if (journalOn) AFL_INFO("[vie] {} {} : prend son poste {} (avec {})", clockText(), worker->name, slot, staff->name);
    return true;
}

void LiveMode::leavePost(const std::string& uid) {
    Sim* worker = byUid(uid);
    if (!worker || !worker->post) return;
    if (Sim* staff = byUid(worker->post->replaced)) staff->away = false;
    worker->post.reset();
}

bool LiveMode::hasPost(const std::string& uid) const {
    const Sim* sim = byUidConst(uid);
    return sim && sim->post;
}

std::string LiveMode::displayName(const std::string& uid) const {
    const Sim* sim = byUidConst(uid);
    return sim ? sim->name : std::string();
}

void LiveMode::goToPost(Sim& sim) {
    if (!sim.post || minute_ < sim.post->retry) return;
    const Sim::Post& post = *sim.post;
    if (glm::distance(sim.pos, post.pos) < 0.35f && sim.level == post.level) {
        sim.heading = post.face;
        return;
    }
    const auto near = nav_->nearestFree(cellAt(post.pos, post.level));
    const auto route = near ? nav_->pathAvoiding(onLot(sim.pos, sim.level), *near, occupiedCells(sim, false)) : std::nullopt;
    if (!route) {
        sim.post->retry = minute_ + 10;
        return;
    }
    follow(sim, *route);
    sim.path.push_back({post.pos, post.level});  // le dernier pas : sa place exacte au poste
    sim.next = 0;
    sim.walking = true;
    sim.autonomousNow = true;   // un ordre du joueur passe avant
}

void LiveMode::addMoodlet(const std::string& id, const std::string& who) {
    for (auto& sim : sims_) {
        if (who.empty() || sim->name == who) sim->mood.add(emotionsTuning_, id, minute_);
    }
}

LiveMode::MoodView LiveMode::mood(size_t index) const {
    MoodView view;
    if (index >= sims_.size()) return view;
    const Sim& sim = *sims_[index];
    view.emotion = sim.mood.dominant(emotionsTuning_);
    const sim::EmotionType* type = emotionsTuning_.emotion(view.emotion);
    view.color = type ? type->color : "#B8A9C9";
    std::vector<std::pair<float, std::string>> list;
    for (const auto& a : sim.mood.active()) {
        if (const sim::MoodletType* t = emotionsTuning_.moodlet(a.id)) list.emplace_back(t->weight, a.id);
    }
    std::ranges::sort(list, std::greater<>{});
    for (const auto& [weight, id] : list) view.moodlets.push_back(id);
    return view;
}

glm::mat4 LiveMode::floorLieTransform(const Sim& sim) const {
    // Allongé par terre là où il se tenait : la pose couchée du sommeil, le dessous du corps sur le sol.
    const float scale = sim.body->scale();
    glm::mat4 m = glm::translate(glm::mat4(1.0f), world(sim.pos, kFloor + groundY(sim.pos, sim.level)));
    m = glm::rotate(m, sim.heading, glm::vec3(0, 1, 0));
    const auto fit = lieFits_.find(sim.body->variantOf("Sleep"));
    const auto pelvis = sim.body->jointAt("Sleep", 0.0f, "pelvis");
    if (fit != lieFits_.end() && pelvis) {
        const glm::vec3 p = *pelvis * scale;
        m = glm::translate(m, glm::vec3(-p.x, fit->second.below * scale - p.y + 0.01f, -p.z));
        return glm::scale(m, glm::vec3(scale));
    }
    m = glm::translate(m, glm::vec3(0.0f, 0.12f, 0.0f));
    m = glm::rotate(m, glm::radians(-90.0f), glm::vec3(1, 0, 0));
    return glm::scale(m, glm::vec3(scale));
}

bool LiveMode::fills(const sim::NeedRates& rates, const std::string& need) const {
    // Comble vraiment ce besoin : il remonte d'au moins helps_min points par heure de plus que sa baisse naturelle.
    // (Dormir ralentit la faim et la vessie, il ne les comble pas : un dormeur à la vessie vide doit se réveiller.)
    return sim::fills(needsTuning_, rates, need);
}

bool LiveMode::helps(const Sim& sim, const std::string& need) const {
    // Ce qu'il fait, ou ce vers quoi il marche, ou la prochaine commande comble-t-il vraiment ce besoin ?
    const auto comforts = [&](const std::string& action, const std::string& choice) {
        const Interaction* in = interactions_.find(action);
        if (!in) return false;
        const FoodItem* item = food_.find(choice);  // le plat, l'en-cas, la boisson choisi(e)
        return fills(item ? item->needs : in->needs, need);
    };
    if (comforts(sim.action, sim.choice) || comforts(sim.pendingAction, sim.pendingChoice)) return true;
    return !sim.queue.empty() && comforts(sim.queue.front().action, sim.queue.front().choice);
}

std::string LiveMode::blockedReason(const Sim& sim, int furniture, const Interaction& in) const {
    // Mêmes vérifications que launch, sans rien réserver : la décision ne choisit que ce qui peut vraiment commencer.
    // Renvoie pourquoi c'est impossible (vide : possible), pour le panneau de débogage de l'autonomie.
    const auto& items = blueprint_.furniture();
    if (furniture < 0 || furniture >= static_cast<int>(items.size())) return "meuble absent";
    if (const auto& f = items[static_cast<size_t>(furniture)]; closedCell(f.x, f.z, f.level)) return "chez un voisin";
    if (const std::string cut = blockedBy(in); !cut.empty()) return cut == "live.toast.no_power" ? "pas de courant" : "pas d'eau";
    const build::FurnitureType* type = catalog_.find(items[static_cast<size_t>(furniture)].id);
    if (!allowed(sim, type, in)) return "pas pour son âge";
    if (!in.care.empty() && !caredFor(sim, furniture, in)) return "personne à installer";
    if (in.company && !companionFor(sim, furniture)) return "personne pour discuter";
    if (in.requirement == "stored" && stock_.empty()) return "frigo vide";
    if (in.requirement == "carried" && sim.carrying.empty()) return "rien en main";
    if (in.service == "table" && !serviceOpen()) return "pas de service à table ici";
    if (in.service == "table" && tableDirty(furniture)) return "table pas débarrassée";
    if (in.requirement == "parcel" && sim.carrying != "delivery_bag") return "pas de colis";
    if (in.requirement == "homework" && (sim.townie || sim.member >= save_["sims"].size() || !sim::homeworkPending(save_["sims"][sim.member]))) {
        return "pas de devoirs";
    }
    if (in.portions > 0 && fridgeFor(sim) < 0) return "pas de frigo";
    if (in.menu == "dishes") {  // les ingrédients se paient (le moins cher des plats, au moins)
        long long cheapest = -1;
        for (const FoodItem* item : food_.menu("dishes")) cheapest = cheapest < 0 ? item->price : std::min(cheapest, item->price);
        if (cheapest > 0 && sim::hasAccounts(save_) && sim::balance(save_, sim.uid) < cheapest) return "pas assez d'argent";
    }
    int seat = furniture;
    if (!in.seat.empty() && (!type || type->seatHeight <= 0.0f)) {
        if (const int found = seatFor(furniture, in.seat, onLot(sim.pos, sim.level)); found >= 0) seat = found;
    }
    const build::FurnitureType* seatType = catalog_.find(items[static_cast<size_t>(seat)].id);
    if (in.posture == "sit" && seatType && seatType->seatHeight > 0.0f && freePlace(sim, seat) < 0) return "places prises";
    if (in.posture == "lie" && seatType && seatType->bedHeight > 0.0f && freeBedSlot(sim, seat) < 0) return "lit pris";
    // Debout devant ou dans un meuble (douche, lavabo, cuisinière) : une personne à la fois.
    if (in.posture == "stand") {
        for (const auto& other : sims_) {
            if (other.get() == &sim) continue;
            if ((!other->action.empty() && other->furniture == seat) || other->pendingFurniture == seat) return "occupé par " + other->name;
        }
    }
    if (!nav_->approach(seat, onLot(sim.pos, sim.level))) return "inaccessible";
    return {};
}

bool LiveMode::feasible(const Sim& sim, int furniture, const Interaction& in) const {
    return blockedReason(sim, furniture, in).empty();
}

std::vector<sim::Offer> LiveMode::offersFor(const Sim& sim, const std::string& need, bool urgent) const {
    // Les actions des objets du terrain qui touchent ce besoin, chacune avec ses effets, sa durée, sa distance, le
    // bonus de personnalité du personnage, la répétition, et ce qui la bloque (débogage).
    std::vector<sim::Offer> out;
    const int hour = static_cast<int>((minute_ % (24 * 60)) / 60);
    const bool night = hour >= needsTuning_.nightStart || hour < needsTuning_.nightEnd;
    const float needValue = sim.needs.value(needsTuning_, need);
    const glm::vec3 me = world(sim.pos);
    for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
        const int f = static_cast<int>(i);
        const glm::vec3 center = furnitureFrame(f)[3];
        for (const std::string& a : actionsFor(sim, f)) {
            const Interaction* in = interactions_.find(a);
            if (!in || !in->autonomous) continue;
            sim::Offer o;
            o.action = a;
            o.target = f;
            o.choice = bestChoice(sim, a);
            const FoodItem* item = food_.find(o.choice);
            o.hours = static_cast<float>(plannedMinutes(sim, *in, o.choice)) / 60.0f;
            // Le repas : prendre une part au frigo vaut le repas qui suit à table ; cuisiner aussi, en bien plus long
            // (il mangera ensuite). Ailleurs : les effets de l'action, ou de la boisson choisie.
            const Interaction* meal = nullptr;
            for (const Interaction& x : interactions_.list) {
                if (x.requirement == "carried") meal = &x;
            }
            if ((in->requirement == "stored" || (in->menu == "dishes" && in->portions > 0)) && meal) {
                const float mealHours = static_cast<float>(meal->minutes) / 60.0f;
                const bool cooking = in->requirement != "stored";
                // Cuisiner : le même repas, mais seulement après la cuisson. Son gain est étalé sur tout le temps
                // (cuisson + repas) et un peu réduit (c'est un effort) : une part déjà prête au frigo passe toujours avant.
                const float share = cooking ? mealHours / (o.hours + mealHours) * 0.8f : 1.0f;
                o.effects = cooking ? in->needs : sim::NeedRates{};
                for (const auto& [n, rate] : meal->needs) o.effects[n] += rate * share;
                if (item) {
                    for (const auto& [n, rate] : item->needs) o.effects[n] += rate * share;
                }
                o.hours += mealHours;
            } else {
                o.effects = item && item->menu != "dishes" ? item->needs : in->needs;
            }
            if (o.effects.empty() || !sim::fills(needsTuning_, o.effects, need)) continue;  // hors sujet
            o.distance = glm::distance(glm::vec2(center.x, center.z), glm::vec2(me.x, me.z));
            o.personality = sim.profile.of(in->activity);
            o.repeated = sim.lastAutonomous == a;
            int left = 0;
            for (const Stored& s : stock_) left += s.portions;
            if (in->menu == "dishes" && in->portions > 0 && left >= 2) {
                o.blocked = "il reste " + std::to_string(left) + " parts au frigo";  // seul, il ne gaspille pas
            } else if (!night && in->dayBelow >= 0.0f && needValue >= in->dayBelow) {
                o.blocked = "le jour, seulement épuisé";
            } else if (const auto done = sim.lastDone.find(a);
                       !urgent && in->cooldown > 0 && done != sim.lastDone.end() && minute_ - done->second < in->cooldown) {
                o.blocked = "fait il y a " + std::to_string(minute_ - done->second) + " min";
            } else {
                o.blocked = blockedReason(sim, f, *in);
            }
            out.push_back(std::move(o));
        }
    }
    return out;
}

std::vector<LiveMode::Option> LiveMode::optionsFor(const Sim& sim, const std::string& need, bool urgent) const {
    // Les offres possibles qui comblent vraiment ce besoin, de la meilleure à la moins bonne (sim/Autonomy).
    const std::vector<sim::Offer> offers = offersFor(sim, need, urgent);
    std::vector<Option> out;
    for (const auto& r : sim::rankOffers(needsTuning_, sim.needs, offers, need, urgent)) {
        out.push_back({r.offer->target, r.offer->action, r.offer->choice, r.score});
    }
    return out;
}

void LiveMode::traceDecision(Sim& sim, const std::string& need, bool urgent, const std::string& picked) const {
    // Panneau de débogage : le besoin, chaque offre (score, ou ce qui la bloque), et le choix.
    sim.decision.clear();
    sim.decision.push_back(clockText() + "  " + (urgent ? "URGENCE " : "") + need + " = " +
                           std::to_string(static_cast<int>(sim.needs.value(needsTuning_, need))) + "  ->  " +
                           (picked.empty() ? "rien de possible" : picked));
    const std::vector<sim::Offer> offers = offersFor(sim, need, urgent);
    const auto ranked = sim::rankOffers(needsTuning_, sim.needs, offers, need, urgent);
    for (const auto& r : ranked) {
        char line[160];
        std::snprintf(line, sizeof(line), "  %-14s score %5.1f  (besoins %5.1f, perso %+4.1f, %4.1f m%s)", r.offer->action.c_str(),
                      r.score, r.utility, r.offer->personality * needsTuning_.personalityScale, r.offer->distance,
                      r.offer->repeated ? ", déjà fait" : "");
        sim.decision.push_back(line);
    }
    for (const auto& o : offers) {
        if (!o.blocked.empty()) sim.decision.push_back("  " + o.action + " : " + o.blocked);
    }
}

bool LiveMode::respondTo(Sim& sim, const std::string& need) {
    // La meilleure action réalisable pour ce besoin.
    const std::vector<Option> options = optionsFor(sim, need, true);
    if (options.empty()) {
        traceDecision(sim, need, true, {});
        return false;
    }
    const int bestFurniture = options.front().furniture;
    const std::string bestAction = options.front().action;
    makeRoom(sim);
    sim.queue.push_front({bestAction, bestFurniture, {}, true, options.front().choice});
    while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
    if (journalOn) AFL_INFO("[vie] {} {} : pour {} -> {}", clockText(), sim.name, need, bestAction);
    traceDecision(sim, need, true, bestAction);
    return true;
}

void LiveMode::makeRoom(Sim& sim) {
    // Ce qu'il faisait sur ordre du joueur reprendra après (remis en tête de file) ; ce qu'il avait choisi seul est
    // abandonné. Endormi ou couché : il se relève d'abord normalement.
    if (!sim.autonomousNow) {
        const Interaction* now = interactions_.find(sim.action);
        if (!sim.action.empty() && (sim.furniture >= 0 || (now && now->anywhere))) {
            sim.queue.push_front({sim.action, sim.target >= 0 ? sim.target : sim.furniture, {}, false, sim.choice});
        } else if (!sim.pendingAction.empty()) {
            sim.queue.push_front({sim.pendingAction, sim.pendingTarget >= 0 ? sim.pendingTarget : sim.pendingFurniture, {}, false,
                                  sim.pendingChoice});
        }
    }
    std::erase_if(sim.queue, [](const Order& o) { return o.autonomous; });
    if (sim.stage == "asleep") {
        sim.endMinute = minute_;
    } else if (busy(sim)) {
        sim.path.clear();
        sim.walking = false;
        sim.pendingFurniture = -1;
        sim.pendingAction.clear();
        sim.pendingSlot = -1;
        finish(sim);
    }
}

void LiveMode::zeroNeeds(Sim& sim, long long minute) {
    // Arrêt net : ce qu'il faisait (ou allait faire) s'arrête là ; les ordres du joueur restent dans la file.
    const auto stop = [&] {
        sim.path.clear();
        sim.walking = false;
        sim.pendingFurniture = -1;
        sim.pendingTarget = -1;
        sim.pendingAction.clear();
        sim.pendingSlot = -1;
        if (!sim.action.empty()) finish(sim);
        std::erase_if(sim.queue, [](const Order& o) { return o.autonomous; });
    };
    // Vessie à zéro (pas aux toilettes) : petit accident, sur place.
    if (sim.needs.value(needsTuning_, "bladder") <= 0.0f && !helps(sim, "bladder")) {
        stop();
        sim.needs.set(needsTuning_, "bladder", 100.0f);
        sim.needs.set(needsTuning_, "hygiene", std::max(0.0f, sim.needs.value(needsTuning_, "hygiene") - needsTuning_.accidentHygiene));
        sim.mood.add(emotionsTuning_, "accident", minute);  // noté par l'appli Santé
        // En public (pas chez lui), la honte est plus forte.
        const std::string home = save_.contains("home") && save_["home"].is_object() ? save_["home"].value("lot", std::string()) : std::string();
        if (lotId_ != home) {
            sim.mood.add(emotionsTuning_, "accident_public", minute);
            if (!sim.townie) sim::addReputation(save_, sim.uid, reputation_.accident);  // on en parlera en ville
        }
        notices_.push_back({sim.name, lotId_ != home ? "live.toast.accident_public" : "live.toast.accident"});
        addStain("water", sim.pos, sim.level, 0.34f);   // la tache reste jusqu'au ménage
        // Il va se laver et se changer : la douche (il en ressort rhabillé), sinon le lavabo.
        for (const char* wash : {"shower", "wash_hands"}) {
            if (const int where = nearestFor(sim, wash); where >= 0) {
                sim.queue.push_front({wash, where, {}, true, {}});
                break;
            }
        }
        if (journalOn) AFL_INFO("[vie] {} {} : accident (vessie à zéro)", clockText(), sim.name);
    }
    // Faim à zéro : malaise, par terre un moment ; il se relève un peu remis, mais il doit manger.
    if (sim.needs.value(needsTuning_, "hunger") <= 0.0f && !helps(sim, "hunger")) {
        stop();
        sim.collapse = "hunger";
        sim.collapsedUntil = minute + needsTuning_.faintMinutes;
        sim.needs.set(needsTuning_, "hunger", needsTuning_.faintHunger);
        sim.nextFeed = 0;  // relevé : il ira manger tout de suite s'il y a de quoi
        notices_.push_back({sim.name, "live.toast.fainted"});
        if (journalOn) AFL_INFO("[vie] {} {} : malaise (faim à zéro)", clockText(), sim.name);
        return;
    }
    // Énergie à zéro (pas en train de dormir) : il s'endort là où il est, par terre.
    if (sim.needs.value(needsTuning_, "energy") <= 0.0f && !helps(sim, "energy")) {
        stop();
        sim.collapse = "energy";
        sim.collapsedUntil = minute + needsTuning_.floorSleepMinutes;
        notices_.push_back({sim.name, "live.toast.passed_out"});
        if (journalOn) AFL_INFO("[vie] {} {} : endormi par terre (énergie à zéro)", clockText(), sim.name);
    }
}

bool LiveMode::feedSelf(Sim& sim) {
    const int fridge = fridgeFor(sim);
    if (fridge < 0) return false;
    // Une part de plat cuisiné (celui dont il reste le plus), sinon l'en-cas le moins cher.
    std::string action;
    std::string choice;
    int most = 0;
    for (const Stored& s : stock_) {
        if (s.portions > most) {
            most = s.portions;
            choice = s.dish;
        }
    }
    if (most > 0) {
        action = "take_meal";
    } else {
        const FoodItem* cheapest = nullptr;
        for (const FoodItem* f : food_.menu("snacks")) {
            if (!cheapest || f->price < cheapest->price) cheapest = f;
        }
        if (!cheapest) return false;
        action = "eat_snack";
        choice = cheapest->id;
    }
    const auto offered = actionsFor(sim, fridge);
    if (std::ranges::find(offered, action) == offered.end()) return false;
    makeRoom(sim);
    sim.queue.push_front({action, fridge, {}, true, choice});
    while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
    if (journalOn) AFL_INFO("[vie] {} {} : faim critique -> {} ({})", clockText(), sim.name, action, choice);
    return true;
}

int LiveMode::nearestFor(const Sim& sim, const std::string& action) const {
    const Interaction* in = interactions_.find(action);
    if (!in) return -1;
    int best = -1;
    float nearest = std::numeric_limits<float>::max();
    const glm::vec3 me = world(sim.pos);
    for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
        const int f = static_cast<int>(i);
        const auto actions = actionsFor(sim, f);
        if (std::ranges::find(actions, action) == actions.end() || !feasible(sim, f, *in)) continue;
        const glm::vec3 c = furnitureFrame(f)[3];
        if (const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(me.x, me.z)); d < nearest) {
            nearest = d;
            best = f;
        }
    }
    return best;
}

bool LiveMode::restSelf(Sim& sim, bool night) {
    // Le lit le plus proche ; le jour, à défaut de lit libre, somnoler sur un canapé ou un fauteuil.
    std::string action = "sleep";
    int where = nearestFor(sim, action);
    if (where < 0 && !night) {
        action = "doze";
        where = nearestFor(sim, action);
    }
    if (where < 0) return false;
    makeRoom(sim);
    sim.queue.push_front({action, where, {}, true, {}});
    while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
    if (journalOn) AFL_INFO("[vie] {} {} : fatigué -> {}", clockText(), sim.name, action);
    return true;
}

bool LiveMode::washSelf(Sim& sim) {
    for (const char* wash : {"shower", "bath", "wash_hands"}) {
        if (const int where = nearestFor(sim, wash); where >= 0) {
            makeRoom(sim);
            sim.queue.push_front({wash, where, {}, true, {}});
            while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
            if (journalOn) AFL_INFO("[vie] {} {} : hygiène critique -> {}", clockText(), sim.name, wash);
            return true;
        }
    }
    return false;
}

bool LiveMode::homeworkSelf(Sim& sim) {
    const int desk = nearestFor(sim, "do_homework");
    if (desk < 0) return false;
    sim.queue.push_back({"do_homework", desk, {}, true, {}});
    while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
    if (journalOn) AFL_INFO("[vie] {} {} : devoirs", clockText(), sim.name);
    return true;
}

bool LiveMode::relieveSelf(Sim& sim) {
    const int toilet = nearestFor(sim, "use_toilet");
    if (toilet < 0) return false;
    makeRoom(sim);
    sim.queue.push_front({"use_toilet", toilet, {}, true, {}});
    while (sim.queue.size() > kMaxQueue) sim.queue.pop_back();
    if (journalOn) AFL_INFO("[vie] {} {} : vessie critique -> toilettes", clockText(), sim.name);
    return true;
}

void LiveMode::careForBabies() {
    const auto& items = blueprint_.furniture();
    const int hour = static_cast<int>((minute_ % (24 * 60)) / 60);
    const auto planned = [](const Sim& s, const std::string& action) {
        return s.action == action || s.pendingAction == action ||
               std::ranges::any_of(s.queue, [&](const Order& o) { return o.action == action; });
    };
    for (auto& babyPtr : sims_) {
        Sim& baby = *babyPtr;
        if (baby.townie || baby.age != "baby" || baby.away || baby.collapsedUntil > 0 || baby.action == "be_fed") continue;
        // Ce dont il a besoin : le biberon d'abord ; sinon, le soir (ou fatigué), être couché.
        std::string care;
        const float energy = baby.needs.value(needsTuning_, "energy");
        if (baby.needs.value(needsTuning_, "hunger") < needsTuning_.feedBabyBelow && minute_ >= baby.nextFeed) {
            care = "feed_baby";
        } else if (baby.needs.value(needsTuning_, "bladder") < needsTuning_.changeBabyBelow && minute_ >= baby.nextChange) {
            care = "change_diaper";
        } else if (baby.needs.value(needsTuning_, "hygiene") < needsTuning_.batheBabyBelow && minute_ >= baby.nextWash) {
            care = "bathe_baby";
        } else if (baby.needs.value(needsTuning_, "fun") < needsTuning_.playBabyBelow && minute_ >= baby.nextPlay) {
            care = "play_with_baby";
        } else if (minute_ >= baby.nextRest && !planned(baby, "sleep") &&
                   ((hour >= needsTuning_.bedHourOf(baby.age) || hour < needsTuning_.wakeHour) || energy < needsTuning_.feedBabyBelow)) {
            care = "put_to_bed";
        }
        if (care.empty()) continue;
        if (std::ranges::any_of(sims_, [&](const auto& s) { return planned(*s, care); })) continue;  // quelqu'un y va déjà
        const Interaction* in = interactions_.find(care);
        if (!in) continue;
        // Le lit de bébé (un meuble qui propose ce soin).
        int crib = -1;
        for (size_t i = 0; i < items.size() && crib < 0; ++i) {
            const build::FurnitureType* type = catalog_.find(items[i].id);
            if (type && std::ranges::find(type->actions, care) != type->actions.end()) crib = static_cast<int>(i);
        }
        if (crib < 0) continue;
        const build::FurnitureType* cribType = catalog_.find(items[static_cast<size_t>(crib)].id);
        // Le plus proche des adultes et ados libres (sans ordre du joueur en attente).
        Sim* carer = nullptr;
        float nearest = std::numeric_limits<float>::max();
        for (auto& other : sims_) {
            Sim& s = *other;
            if (s.townie || s.away || s.leaving || s.collapsedUntil > 0 || busy(s) || s.released <= 0.6f) continue;
            if (std::ranges::any_of(s.queue, [](const Order& o) { return !o.autonomous; })) continue;
            if (!allowed(s, cribType, *in)) continue;
            if (const float d = glm::distance(s.pos, baby.pos); d < nearest) {
                nearest = d;
                carer = &s;
            }
        }
        (care == "feed_baby" ? baby.nextFeed : care == "change_diaper" ? baby.nextChange : care == "bathe_baby" ? baby.nextWash
         : care == "play_with_baby" ? baby.nextPlay : baby.nextRest) =
            minute_ + 60;  // pas de nouvel appel avant une heure
        if (!carer) {
            if (care == "feed_baby") {
                notices_.push_back({baby.name, "live.toast.baby_hungry"});
            } else if (care == "change_diaper") {
                notices_.push_back({baby.name, "live.toast.baby_wet"});
            } else if (care == "bathe_baby") {
                notices_.push_back({baby.name, "live.toast.baby_dirty"});
            } else if (care == "play_with_baby") {
                notices_.push_back({baby.name, "live.toast.baby_bored"});
            } else if (energy < needsTuning_.selfSleepBelow) {
                // Personne de libre et il tombe de sommeil : il va (à quatre pattes) s'endormir dans son lit.
                std::erase_if(baby.queue, [](const Order& o) { return o.autonomous; });
                baby.queue.push_front({"sleep", crib, {}, true, {}});
            } else {
                notices_.push_back({baby.name, "live.toast.baby_tired"});
            }
            continue;
        }
        std::erase_if(carer->queue, [](const Order& o) { return o.autonomous; });
        carer->queue.push_front({care, crib, {}, true, {}});
        notices_.push_back({carer->name, care == "feed_baby"       ? "live.toast.feeds_baby"
                                         : care == "change_diaper" ? "live.toast.changes_baby"
                                         : care == "bathe_baby"    ? "live.toast.bathes_baby"
                                         : care == "play_with_baby" ? "live.toast.plays_baby"
                                                                   : "live.toast.tucks_baby"});
        if (journalOn) AFL_INFO("[vie] {} {} : {} pour {}", clockText(), carer->name, care, baby.name);
        return;  // un soin à la fois
    }
}

std::string LiveMode::needsLine(const Sim& sim) const {
    std::string out;
    for (const sim::NeedType& t : needsTuning_.needs) {
        out += t.id + " " + std::to_string(static_cast<int>(sim.needs.value(needsTuning_, t.id))) + "  ";
    }
    return out;
}

std::string LiveMode::clockText() const {
    const long long day = minute_ / (24 * 60) + 1;
    const int h = static_cast<int>((minute_ % (24 * 60)) / 60);
    const int m = static_cast<int>(minute_ % 60);
    return "J" + std::to_string(day) + " " + (h < 10 ? "0" : "") + std::to_string(h) + ":" + (m < 10 ? "0" : "") + std::to_string(m);
}

sim::PersonalityProfile LiveMode::profileOf(const cas::Appearance& look) const {
    // Goûts du créateur (aime +, déteste -) et affinités des traits, par activité.
    sim::PersonalityProfile p;
    if (!personality_) return p;
    for (const auto& [id, value] : look.preferences) {
        const auto& prefs = personality_->preferences();
        const auto it = std::ranges::find(prefs, id, &sim::Preference::id);
        if (it != prefs.end() && !it->action.empty()) {
            p.bonus[it->action] += static_cast<float>(value) * needsTuning_.likeBonus;
            p.likes[it->action] = value > 0 ? std::max(p.likes[it->action], 1) : std::min(p.likes[it->action], -1);
        }
    }
    for (const std::string& t : look.traits) {
        if (const sim::CharacterTrait* trait = personality_->characterTrait(t)) {
            for (const auto& [action, bonus] : trait->affinities) p.bonus[action] += bonus;
            for (const auto& [need, rate] : trait->needs) p.rates[need] += rate;
        }
    }
    return p;
}

std::vector<std::string> LiveMode::debugLines(size_t index) const {
    std::vector<std::string> out;
    if (index >= sims_.size()) return out;
    const Sim& sim = *sims_[index];
    std::string needs;
    for (const sim::NeedType& t : needsTuning_.needs) {
        const float v = sim.needs.value(needsTuning_, t.id);
        needs += t.id + " " + std::to_string(static_cast<int>(v)) + " (" + sim::needBand(needsTuning_, v) + ")  ";
    }
    out.push_back(needs);
    out.push_back("action : " + (sim.action.empty() ? (sim.pendingAction.empty() ? std::string("aucune") : "en route vers " + sim.pendingAction)
                                                     : sim.action + (sim.autonomousNow ? " (seul)" : " (ordre)")));
    for (const std::string& l : sim.decision) out.push_back(l);
    return out;
}

void LiveMode::morningRoutine(Sim& sim) {
    // Au lever : les gestes du matin, dans l'ordre, chacun au meuble le plus proche qui le propose, seulement s'il
    // est utile (il comble un besoin sous 90 : vessie, hygiène, faim).
    sim.morningDue = false;
    for (const std::string& action : needsTuning_.morning) {
        const Interaction* in = interactions_.find(action);
        if (!in || sim.queue.size() >= kMaxQueue) continue;
        const bool useful = std::ranges::any_of(in->needs, [&](const auto& n) {
            return n.second > 0.0f && sim.needs.value(needsTuning_, n.first) < 90.0f;
        });
        if (!useful) continue;
        int best = -1;
        float nearest = std::numeric_limits<float>::max();
        const glm::vec3 me = world(sim.pos);
        for (size_t i = 0; i < blueprint_.furniture().size(); ++i) {
            const auto actions = actionsFor(sim, static_cast<int>(i));
            if (std::ranges::find(actions, action) == actions.end() || !feasible(sim, static_cast<int>(i), *in)) continue;
            const glm::vec3 c = furnitureFrame(static_cast<int>(i))[3];
            if (const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(me.x, me.z)); d < nearest) {
                nearest = d;
                best = static_cast<int>(i);
            }
        }
        if (best < 0) continue;
        sim.queue.push_back({action, best, {}, true, bestChoice(sim, action)});
        if (journalOn) AFL_INFO("[vie] {} {} : routine du matin -> {}", clockText(), sim.name, action);
    }
}

void LiveMode::chooseAutonomously(Sim& sim) {
    // Seul, il ne s'occupe que d'un besoin en souffrance (sous le seuil d'autonomie) : le plus pressant, avec les
    // actions qui le comblent vraiment. Tout va bien : il reste tranquille, ou va discuter avec quelqu'un de libre
    // (apprendre à se connaître).
    // La nuit, un personnage fatigué va se coucher (même si ce n'est pas encore son besoin le plus bas).
    const int hour = static_cast<int>((minute_ % (24 * 60)) / 60);
    const bool night = hour >= needsTuning_.nightStart || hour < needsTuning_.nightEnd;
    std::string need = sim.needs.mostUrgent(needsTuning_);
    const bool critical = !need.empty() && sim.needs.value(needsTuning_, need) < needsTuning_.critical;
    const int energy = needsTuning_.index("energy");
    const bool sleepsAlone = energy >= 0 && needsTuning_.needs[static_cast<size_t>(energy)].autonomous;
    const bool bedtime = sleepsAlone && night && !critical && sim.needs.value(needsTuning_, "energy") < needsTuning_.sleepAtNight;
    if (bedtime) need = "energy";
    // Social bas : parler à quelqu'un (même assis devant la télé), sinon appeler un proche ; jamais « discuter » seul.
    if (need == "social" && !bedtime && (chatWithSomeone(sim, true) || callSomeone(sim))) return;
    if (need.empty()) {
        // Sociable : il cherche plus souvent la compagnie ; Solitaire : moins.
        const float taste = std::clamp(1.0f + sim.profile.of("chat") / 50.0f, 0.25f, 2.0f);
        const bool chat = std::uniform_real_distribution<float>(0.0f, 1.0f)(random_) < needsTuning_.chatChance * taste;
        if (journalOn) AFL_INFO("[vie] {} {} : tout va bien, {}", clockText(), sim.name, chat ? "va discuter" : "reste tranquille");
        if (chat) chatWithSomeone(sim);
        return;
    }
    const float needValue = sim.needs.value(needsTuning_, need);
    const std::vector<sim::Offer> offers = offersFor(sim, need, false);
    std::vector<sim::ScoredOffer> ranked = sim::rankOffers(needsTuning_, sim.needs, offers, need, false);
    if (!bedtime) std::erase_if(ranked, [&](const sim::ScoredOffer& r) { return r.score < needsTuning_.threshold; });
    // Tirage pondéré parmi les meilleures : la plus utile a le plus de chances, sans gagner à chaque fois.
    const sim::Offer* picked = sim::pickOffer(ranked, static_cast<size_t>(needsTuning_.topN),
                                              std::uniform_real_distribution<float>(0.0f, 1.0f)(random_));
    traceDecision(sim, need, false, picked ? picked->action : std::string());
    if (!picked) {
        if (journalOn) AFL_INFO("[vie] {} {} : besoin {} = {:.0f}, aucune action possible", clockText(), sim.name, need, needValue);
        return;
    }
    std::vector<Option> candidates;
    for (const auto& r : ranked) candidates.push_back({r.offer->target, r.offer->action, r.offer->choice, r.score});
    const Option pick{picked->target, picked->action, picked->choice, 0.0f};
    if (journalOn) {
        std::string list;
        for (const auto& c : candidates) list += c.action + ":" + std::to_string(static_cast<int>(c.score)) + " ";
        AFL_INFO("[vie] {} {} : besoin {} = {:.0f} -> {} (candidats {})", clockText(), sim.name, need, needValue, pick.action, list);
    }
    sim.queue.push_back({pick.action, pick.furniture, {}, true, pick.choice});
}

std::vector<LiveMode::NeedView> LiveMode::needs(size_t index) const {
    std::vector<NeedView> out;
    if (index >= sims_.size()) return out;
    const Sim& sim = *sims_[index];
    const Interaction* in = interactions_.find(sim.action);
    const sim::NeedRates none;
    for (const sim::NeedType& t : needsTuning_.needs) {
        out.push_back({t.id, sim.needs.value(needsTuning_, t.id), sim.needs.trend(needsTuning_, t.id, in ? activityRates(sim) : none)});
    }
    return out;
}

std::string LiveMode::iconOf(const std::string& action) const {
    const Interaction* in = interactions_.find(action);
    return in ? in->icon : iconChar("e4c2");  // marcher : silhouette
}

std::vector<LiveMode::QueueEntry> LiveMode::queue(size_t index) const {
    std::vector<QueueEntry> out;
    if (index >= sims_.size()) return out;
    const Sim& sim = *sims_[index];
    if (!sim.action.empty()) {
        const long long total = std::max(1LL, sim.endMinute - sim.startMinute);
        const long long left = std::max(0LL, sim.endMinute - minute_);
        out.push_back({sim.action, true, std::clamp(1.0f - static_cast<float>(left) / static_cast<float>(total), 0.0f, 1.0f), left, sim.choice});
    } else if (!sim.pendingAction.empty()) {
        out.push_back({sim.pendingAction, true, -1.0f, 0, sim.pendingChoice});
    } else if (sim.walking) {
        out.push_back({"walk", true});
    }
    for (const Order& o : sim.queue) out.push_back({o.action.empty() ? "walk" : o.action, false, -1.0f, 0, o.choice});
    return out;
}

std::vector<LiveMode::Notice> LiveMode::takeNotices() {
    return std::exchange(notices_, {});
}

int LiveMode::freeBedSlot(const Sim& sim, int furniture) const {
    const auto& f = blueprint_.furniture()[static_cast<size_t>(furniture)];
    const int places = f.width > 1 ? 2 : 1;
    for (int slot = 0; slot < places; ++slot) {
        const bool taken = std::ranges::any_of(sims_, [&](const auto& other) {
            if (other.get() == &sim) return false;
            const bool lying = other->furniture == furniture && other->posture == "lie" && other->slot == slot;
            const bool heading = other->pendingFurniture == furniture && other->pendingSlot == slot;
            return lying || heading;
        });
        if (!taken) return slot;
    }
    return -1;
}

int LiveMode::furnitureAt(glm::vec2 local, int level) const {
    const glm::ivec2 c = cellOf(local);
    return blueprint_.furnitureAt(c.x, c.y, level);
}

bool LiveMode::allowed(const Sim& sim, const build::FurnitureType* type, const Interaction& in) const {
    if (!in.ages.empty() && std::ranges::find(in.ages, sim.age) == in.ages.end()) return false;
    if (!type || type->ages.empty()) return in.care.empty();
    // Meuble réservé (lit de bébé) : ceux à qui il est réservé s'en servent ; les autres n'y font que les actions
    // pour eux (coucher le bébé), jamais s'y coucher eux-mêmes.
    const bool owner = std::ranges::find(type->ages, sim.age) != type->ages.end();
    return owner == in.care.empty();
}

LiveMode::Sim* LiveMode::caredFor(const Sim& carer, int furniture, const Interaction& in) const {
    // Quelqu'un à qui le meuble est réservé (le bébé), qui n'y est pas déjà, et qui peut y aller.
    const auto& items = blueprint_.furniture();
    if (furniture < 0 || furniture >= static_cast<int>(items.size())) return nullptr;
    const build::FurnitureType* type = catalog_.find(items[static_cast<size_t>(furniture)].id);
    if (!type || type->ages.empty()) return nullptr;
    Sim* best = nullptr;
    for (auto& other : sims_) {
        if (other.get() == &carer || other->collapsedUntil > 0 || other->away) continue;
        if (std::ranges::find(type->ages, other->age) == type->ages.end()) continue;
        if (other->action == in.care || other->pendingAction == in.care) continue;  // déjà couché, ou en chemin
        // Le biberon : au plus affamé, et seulement s'il a faim.
        if (in.care == "be_fed" || in.care == "diapered" || in.care == "bathed" || in.care == "played") {
            const std::string need = in.care == "be_fed" ? "hunger" : in.care == "diapered" ? "bladder" : in.care == "bathed" ? "hygiene" : "fun";
            const float h = other->needs.value(needsTuning_, need);
            if (h >= 90.0f || (best && h >= best->needs.value(needsTuning_, need))) continue;
            best = other.get();
            continue;
        }
        return other.get();
    }
    return best;
}

std::vector<std::string> LiveMode::actionsFor(int furniture) const {
    if (sims_.empty()) return {};
    // Menu proposé au joueur : sans les étapes d'une séquence (manger à table : on prend son repas au frigo).
    std::vector<std::string> out = actionsFor(*sims_[selected_], furniture);
    std::erase_if(out, [&](const std::string& a) {
        const Interaction* in = interactions_.find(a);
        return in && in->hidden;
    });
    return out;
}

std::vector<std::string> LiveMode::actionsFor(const Sim& sim, int furniture) const {
    const auto& items = blueprint_.furniture();
    if (furniture < 0 || furniture >= static_cast<int>(items.size())) return {};
    const build::FurnitureType* type = catalog_.find(items[static_cast<size_t>(furniture)].id);
    if (!type) return {};
    std::vector<std::string> out;
    for (const auto& a : type->actions) {
        const Interaction* in = interactions_.find(a);
        if (!in || !allowed(sim, type, *in)) continue;
        // Coucher le bébé : seulement s'il y a un bébé à coucher dans le foyer.
        if (!in->care.empty() && !caredFor(sim, furniture, *in)) continue;
        out.push_back(a);
    }
    // Un siège propose aussi ce qu'on fait depuis lui en regardant un meuble : un canapé face à la télé « Regarder la
    // télé ». Pas « Manger » sur une chaise : on mange en cliquant la table (la chaise, elle, sert à s'asseoir).
    if (type->seatHeight > 0.0f) {
        for (const Interaction& in : interactions_.list) {
            if (in.seat != "facing" || std::ranges::find(out, in.id) != out.end() || !allowed(sim, type, in)) continue;
            if (targetFor(furniture, in.id) >= 0) out.insert(out.begin(), in.id);
        }
    }
    return out;
}

bool LiveMode::startAction(int furniture, const std::string& action, const std::string& choice) {
    if (sims_.empty() || !interactions_.find(action)) return false;
    Sim& sim = *sims_[selected_];
    if (unavailable(sim)) return false;
    yieldToPlayer(sim);
    if (sim.queue.size() >= kMaxQueue) return false;
    sim.queue.push_back({action, furniture, {}, false, choice});
    if (!busy(sim)) startNext(sim);
    return true;
}

void LiveMode::cancel(size_t position) {
    if (sims_.empty()) return;
    Sim& sim = *sims_[selected_];
    const bool hasCurrent = busy(sim);
    if (position > 0 || !hasCurrent) {  // action en attente : simplement retirée de la file
        const size_t i = hasCurrent ? position - 1 : position;
        if (i < sim.queue.size()) sim.queue.erase(sim.queue.begin() + static_cast<std::ptrdiff_t>(i));
        return;
    }
    // Action en cours. Endormi ou allongé : il se lève normalement (redressé au bord du lit, debout, rhabillé) ;
    // sinon il s'arrête là où il est.
    if (sim.stage == "asleep") {
        sim.endMinute = minute_;
        return;
    }
    sim.path.clear();
    sim.walking = false;
    sim.pendingFurniture = -1;
    sim.pendingAction.clear();
    sim.pendingSlot = -1;
    finish(sim);
}

void LiveMode::begin(Sim& sim, long long minute) {
    if (journalOn) AFL_INFO("[vie] {} {} : commence « {} »{}", clockText(), sim.name, sim.pendingAction, sim.autonomousNow ? " (seul)" : "");
    const Interaction* in = interactions_.find(sim.pendingAction);
    const auto& items = blueprint_.furniture();
    if (in && in->withPerson) {
        Sim* other = nullptr;
        for (auto& s : sims_) {
            if (s.get() != &sim && s->name == sim.pendingChoice) other = s.get();
        }
        sim.pendingAction.clear();
        sim.pendingSlot = -1;
        sim.pendingTarget = -1;
        // Couché, assis, par terre, sous la douche : pas disponible. Debout (même occupé) : il s'arrête pour lui.
        const bool free = other && other->collapsedUntil == 0 && other->stage.empty() && !other->away && !other->leaving &&
                          (other->action.empty() || other->posture == "stand") && !other->bare;
        if (!free) {
            notices_.push_back({sim.name, "live.toast.person_busy"});
            sim.pendingChoice.clear();
            return;
        }
        if (!other->action.empty() || !other->pendingAction.empty() || other->walking) {
            if (!other->autonomousNow && !other->action.empty()) {  // ordre du joueur : il le reprendra après
                other->queue.push_front({other->action, other->target >= 0 ? other->target : other->furniture, {}, false, other->choice});
            }
            other->path.clear();
            other->walking = false;
            other->pendingAction.clear();
            other->pendingFurniture = -1;
            other->pendingSlot = -1;
            finish(*other);
        }
        const auto together = [&](Sim& s, const Sim& partner) {
            s.action = in->id;
            s.furniture = -1;
            s.target = -1;
            s.posture = "stand";
            s.anim = in->anim;
            s.stage.clear();
            s.stageTime = 0.0f;
            s.introTime = 0.0f;
            s.standPos = s.pos;
            s.startMinute = minute;
            s.endMinute = minute + in->minutes;
            s.choice = partner.name;
            s.heading = headingTo(partner.pos - s.pos);
            s.autonomousNow = false;
        };
        together(sim, *other);
        together(*other, sim);
        sim.initiator = true;  // c'est lui qui a engagé la discussion : il la résout à la fin
        other->initiator = false;
        sim.pendingChoice.clear();
        return;
    }
    if (in && (in->anywhere || !in->floor.empty() || !in->spot.empty()) && sim.pendingFurniture < 0) {  // appel, message, piste : debout là où il est
        sim.action = in->id;
        sim.furniture = -1;
        sim.target = -1;
        sim.posture = "stand";
        if (const auto sp = spots_.find(in->spot); !in->spot.empty() && sp != spots_.end()) {
            sim.pos = glm::vec2(sp->second.x, sp->second.y);
            sim.heading = sp->second.w;
        }
        sim.penTime = 0.0f;
        sim.penShot = false;
        sim.penTold = false;
        sim.anim = in->anim;
        if (!in->anims.empty()) sim.anim = in->anims[std::uniform_int_distribution<size_t>(0, in->anims.size() - 1)(random_)];
        sim.stage.clear();
        sim.stageTime = 0.0f;
        sim.forNight = false;
        sim.standPos = sim.pos;
        sim.startMinute = minute;
        sim.choice = std::exchange(sim.pendingChoice, {});
        // Au service : tourné vers le client qu'il sert (son identifiant), ou vers le comptoir pour une tâche au poste.
        if (const Sim* customer = sim.choice.empty() ? nullptr : byUidConst(sim.choice); customer && customer != &sim) {
            sim.heading = headingTo(customer->pos - sim.pos);
        }
        sim.endMinute = minute + in->minutes;
        sim.slot = 0;
        sim.pendingSlot = -1;
        sim.pendingTarget = -1;
        sim.pendingAction.clear();
        return;
    }
    if (!in || sim.pendingFurniture < 0 || sim.pendingFurniture >= static_cast<int>(items.size())) return;
    const build::Furniture& f = items[static_cast<size_t>(sim.pendingFurniture)];
    const build::FurnitureType* type = catalog_.find(f.id);
    sim.action = in->id;
    sim.furniture = sim.pendingFurniture;
    sim.target = sim.pendingTarget;
    sim.posture = in->posture;
    // Pas d'assise ou de couchage sur ce meuble : l'action se fait debout.
    if (sim.posture == "sit" && (!type || type->seatHeight <= 0.0f)) sim.posture = "stand";
    if (sim.posture == "lie" && (!type || type->bedHeight <= 0.0f)) sim.posture = "stand";
    // Posture prévue impossible ici (assis sans siège, couché sans lit) : geste générique debout ; sinon le sien.
    sim.anim = sim.posture != in->posture ? "Use" : in->anim;
    // Plusieurs gestes possibles (danses) : un au hasard ; il en change en cours de route (voir update).
    if (sim.posture == in->posture && !in->anims.empty()) {
        sim.anim = in->anims[std::uniform_int_distribution<size_t>(0, in->anims.size() - 1)(random_)];
    }
    // Sur un lit : on ne s'y jette pas. Tenue de nuit et drap pour dormir ou faire la sieste, puis assis au bord,
    // et on s'allonge. Au réveil, l'inverse (voir advanceStage).
    sim.stage.clear();
    sim.stageTime = 0.0f;
    sim.forNight = false;
    if (sim.posture == "lie" && type && type->bedHeight > 0.0f && f.id.rfind("bed", 0) == 0) {
        sim.forNight = in->id == "sleep" || in->id == "nap";
        // Comme pour s'asseoir à table : il apparaît directement allongé (un court fondu de pose), sans grimper sur
        // le lit ; pour dormir, en tenue de nuit dès qu'il est couché.
        sim.stage = "asleep";
        if (sim.forNight && !sim.inNightwear) {
            sim.body->apply(sim.nightLook);
            sim.inNightwear = true;
        }
    }
    sim.stand = -1;
    if (const auto st = stands_.find(sim.furniture); st != stands_.end() && in->inside) {
        // Plusieurs cabines dans l'élément : la première libre (sinon la première).
        for (int k = 0; k < static_cast<int>(st->second.size()) && sim.stand < 0; ++k) {
            const bool taken = std::ranges::any_of(sims_, [&](const auto& o) {
                return o.get() != &sim && o->furniture == sim.furniture && o->stand == k && !o->action.empty();
            });
            if (!taken) sim.stand = k;
        }
        if (sim.stand < 0) sim.stand = 0;
    }
    if (sim.posture == "swim") {
        // Piscine : il plonge depuis le bord, puis fait des longueurs dans le sens le plus long du bassin.
        const glm::vec2 lo{static_cast<float>(f.x), static_cast<float>(f.z)};
        const glm::vec2 hi = lo + glm::vec2(static_cast<float>(f.spanX()), static_cast<float>(f.spanZ()));
        const glm::vec2 inset{std::min(0.6f, (hi.x - lo.x) * 0.5f - 0.05f), std::min(0.6f, (hi.y - lo.y) * 0.5f - 0.05f)};
        sim.swimPos = glm::clamp(sim.pos, lo + inset, hi - inset);
        // Couloirs : le bassin est partagé en couloirs d'environ 1,3 m ; il en prend un libre au hasard (sinon
        // n'importe lequel), pas forcément celui en face de l'endroit d'où il plonge.
        const bool alongX = hi.x - lo.x >= hi.y - lo.y;
        const float c0 = alongX ? lo.y : lo.x;
        const float c1 = alongX ? hi.y : hi.x;
        const int count = std::max(1, static_cast<int>((c1 - c0 - 0.4f) / 1.3f));
        std::vector<float> lanes;
        for (int k = 0; k < count; ++k) lanes.push_back(c0 + (c1 - c0) * (static_cast<float>(k) + 0.5f) / static_cast<float>(count));
        std::vector<float> freeLanes;
        for (const float lane : lanes) {
            const bool used = std::ranges::any_of(sims_, [&](const auto& o) {
                return o.get() != &sim && o->posture == "swim" && o->furniture == sim.furniture &&
                       std::abs((alongX ? o->swimA.y : o->swimA.x) - lane) < 0.3f;
            });
            if (!used) freeLanes.push_back(lane);
        }
        const auto& pick = freeLanes.empty() ? lanes : freeLanes;
        const float lane = pick[std::uniform_int_distribution<size_t>(0, pick.size() - 1)(random_)];
        if (alongX) {
            sim.swimA = {lo.x + 0.8f, lane};
            sim.swimB = {hi.x - 0.8f, lane};
        } else {
            sim.swimA = {lane, lo.y + 0.8f};
            sim.swimB = {lane, hi.y - 0.8f};
        }
        sim.swimToB = glm::distance(sim.swimPos, sim.swimB) >= glm::distance(sim.swimPos, sim.swimA);
        sim.stage = "dive";
        sim.body->apply(sim.swimLook);  // en maillot au bord du bassin
        sim.inSwimwear = true;
    }
    sim.standPos = sim.pos;
    sim.startMinute = minute;
    sim.introTime = 0.0f;
    sim.choice = std::exchange(sim.pendingChoice, {});
    sim.endMinute = minute + plannedMinutes(sim, *in, sim.choice);  // durée (plat choisi ; dormir : jusqu'à l'énergie pleine)
    sim.wakeNotBefore = 0;
    if (in->untilFull == "energy" && in->id == "sleep") {
        // Couché la nuit (ou tard le soir) : il dort jusqu'au matin, même reposé plus tôt.
        const long long day = minute / (24 * 60);
        const int hour = static_cast<int>((minute % (24 * 60)) / 60);
        // Couché le soir (dès 18 h) ou la nuit : c'est sa nuit, il dort jusqu'au matin.
        const bool night = hour >= needsTuning_.bedHourOf(sim.age) || hour < needsTuning_.wakeHour;
        if (night) {
            const long long morningDay = hour >= needsTuning_.bedHourOf(sim.age) ? day + 1 : day;
            const int spread = needsTuning_.wakeSpread > 0 ? std::uniform_int_distribution<int>(0, needsTuning_.wakeSpread)(random_) : 0;
            sim.wakeNotBefore = morningDay * 24 * 60 + needsTuning_.wakeHour * 60 + spread;
            sim.endMinute = std::max(sim.endMinute, sim.wakeNotBefore);
        }
    }
    // Cuisiner : les ingrédients de la recette (toutes ses parts) se paient une fois, sur le compte du cuisinier.
    if (!sim.townie && in->menu == "dishes" && in->portions > 0 && !sim.choice.empty()) {
        const FoodItem* item = food_.find(sim.choice);
        // Un panier de courses livré (appli Livraison) couvre les ingrédients d'une recette.
        if (item && item->price > 0 && save_.value("pantry", 0) > 0) {
            save_["pantry"] = save_.value("pantry", 0) - 1;
        } else if (item && item->price > 0) {
            const auto paid = sim::applyTransaction(save_, {sim::newTransactionId("courses"), "courses", "Ingrédients : " + sim.choice,
                                                            lotId_, -item->price, sim.uid});
            if (paid == sim::LedgerResult::InsufficientFunds) {
                notices_.push_back({sim.name, "live.toast.no_money_food"});
                finish(sim);
                return;
            }
        }
    }
    // Dans un lieu, on paie ce qu'on consomme (cocktail, plat du buffet), sur son propre compte. Un habitant de la ville
    // a payé sa sortie de sa poche (sim/WorldLife) : rien ici.
    if (!sim.townie && in->service.empty() && in->menu != "dishes" && in->menu != "fridge" && !in->menu.empty() && !sim.choice.empty()) {
        const FoodItem* item = food_.find(sim.choice);
        if (item && item->price > 0) {
            // En-cas du frigo : des courses ; ailleurs (cocktail, buffet) : une sortie.
            const bool snack = in->menu == "snacks";
            const auto paid = sim::applyTransaction(save_, {sim::newTransactionId(snack ? "courses" : "conso"), snack ? "courses" : "loisirs",
                                                            (snack ? "En-cas : " : "Consommation : ") + sim.choice,
                                                            lotId_, -item->price, sim.uid});
            if (paid == sim::LedgerResult::InsufficientFunds) {
                notices_.push_back({sim.name, "live.toast.no_money_food"});
                finish(sim);
                return;
            }
        }
    }
    // À table : il pose l'assiette apportée du frigo et mange cette part.
    if (in->requirement == "carried") {
        sim.dish = std::exchange(sim.carrying, {});
        sim.choice.clear();
        sim.endMinute = minute + plannedMinutes(sim, *in, sim.choice);
    }
    // Au restaurant : assis, il attend le serveur (sa commande est un ticket du service).
    if (in->service == "table") openTicket(sim);
    if (in->undress || in->undressBottom) undress(sim, !in->undress);
    if (in->toggles == "lamp") {  // allumer, éteindre : l'état reste (et consomme) après l'action
        if (const auto it = std::ranges::find(lampsOn_, sim.furniture); it != lampsOn_.end()) lampsOn_.erase(it);
        else lampsOn_.push_back(sim.furniture);
    }
    // Discuter au canapé : quelqu'un de libre vient s'asseoir avec lui.
    if (in->company) {
        if (const Sim* c = companionFor(sim, sim.furniture); c && !busy(*c) && c->furniture != sim.furniture) {
            Sim& mate = *byUid(c->uid);
            mate.queue.push_front({in->id, sim.furniture, {}, true, sim.name});
        }
    }
    // Coucher le bébé : arrivé au lit, il l'y dépose ; le bébé lâche ce qu'il faisait et s'endort.
    if (!in->care.empty()) {
        if (Sim* baby = caredFor(sim, sim.furniture, *in)) {
            baby->path.clear();
            baby->walking = false;
            baby->pendingAction.clear();
            baby->pendingFurniture = -1;
            baby->pendingSlot = -1;
            finish(*baby);
            std::erase_if(baby->queue, [](const Order& o) { return o.autonomous; });
            baby->pos = sim.pos;  // porté jusqu'au lit
            baby->standPos = sim.pos;
            if (const std::string failure = launch(*baby, {in->care, sim.furniture, {}, false, {}}); !failure.empty()) {
                notices_.push_back({baby->name, failure});
            }
        } else {
            notices_.push_back({sim.name, in->care == "be_fed"     ? "live.toast.baby_not_hungry"
                                          : in->care == "diapered" ? "live.toast.baby_dry"
                                          : in->care == "bathed"   ? "live.toast.baby_clean"
                                          : in->care == "played"   ? "live.toast.baby_played"
                                                                   : "live.toast.nobody_to_care"});
        }
    }
    if (waterCut_ && in->bucket) {
        // Sans eau : au seau, plus long, sans chasse d'eau (rien n'est compté au compteur).
        sim.endMinute += std::max(1LL, (sim.endMinute - minute) / 2);
        if (in->id == "use_toilet") sim.mood.add(emotionsTuning_, "no_flush", minute);
        else if (in->water == "shower" || in->undress) sim.mood.add(emotionsTuning_, "bucket_bath", minute);
    } else {
        waterUsed_ += in->liters;  // facture d'eau : la douche, la chasse d'eau, la vaisselle...
    }
    // Arrivé à l'armoire : la garde-robe s'ouvre (l'action se termine, il ne reste pas planté devant).
    if (!in->opens.empty()) {
        screenRequests_.push_back({in->opens, sim.member});
        sim.endMinute = minute;
    }
    // Place réservée au départ (siège, côté du lit), sinon la première libre.
    sim.slot = 0;
    if (sim.posture == "lie") sim.slot = sim.pendingSlot >= 0 ? sim.pendingSlot : std::max(0, freeBedSlot(sim, sim.furniture));
    if (sim.posture == "sit") sim.slot = sim.pendingSlot >= 0 ? sim.pendingSlot : std::max(0, freePlace(sim, sim.furniture));
    sim.pendingSlot = -1;
    const glm::vec2 center{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f,
                           static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
    sim.heading = headingTo(center - sim.pos);
    sim.pendingFurniture = -1;
    sim.pendingTarget = -1;
    sim.pendingAction.clear();
}

void LiveMode::finish(Sim& sim) {
    if (sim.inNightwear) {  // interrompu (ou réveillé) : on remet ses habits
        sim.body->apply(sim.dayLook);
        sim.inNightwear = false;
    }
    if (sim.bare) {  // sortie de la douche ou du bain : rhabillé
        sim.body->apply(sim.dayLook);
        sim.bare = false;
    }
    if (sim.inSwimwear) {  // sorti de la piscine : rhabillé
        sim.body->apply(sim.dayLook);
        sim.inSwimwear = false;
    }
    if (!sim.action.empty() && minute_ < sim.endMinute) serviceInterrupted(sim);   // service à table : arrêté avant la fin
    sim.stage.clear();
    sim.forNight = false;
    sim.autonomousNow = false;
    if (sim.action.empty()) return;
    if (sim.action != "walk") sim::logActivity(save_, sim.uid, sim.action, minute_ / (24 * 60) + 1);
    sim.action.clear();
    sim.choice.clear();
    sim.posture.clear();
    sim.furniture = -1;
    sim.target = -1;
    sim.pos = sim.standPos;
}

void LiveMode::update(float realSeconds, float speed, long long minute) {
    townBuiltThisFrame_ = 0;
    minute_ = minute;
    const float dt = realSeconds * speed;
    time_ += dt;
    // Minutes de jeu écoulées depuis la dernière mise à jour (besoins, autonomie) ; aucune en pause.
    const long long elapsed = lastMinute_ < 0 ? 0 : std::clamp(minute - lastMinute_, 0LL, 24LL * 60LL);
    lastMinute_ = minute;
    social_.setDay(minute / (24 * 60));
    social_.setNow(minute);   // ambiances de conversation
    serviceTick();   // service à table : assiettes prêtes en cuisine, clients partis
    if (const long long day = minute / (24 * 60); day != fadeDay_) {
        // Liens négligés : une fois par jour, l'amitié sans contact depuis une semaine s'use un peu.
        if (fadeDay_ >= 0) {
            social_.fade(interactions_.social, day, [&](const std::string& key) {
                const auto bar = key.find('|');
                const Sim* a = byUidConst(key.substr(0, bar));
                const Sim* b = byUidConst(key.substr(bar + 1));
                return a && b && !a->townie && !b->townie && !familyLink(*a, *b).empty();
            });
        }
        fadeDay_ = day;
        noticeRelationLevels();   // devenus meilleurs amis, ennemis, amoureux : un souvenir
    }
    // Habitants de la ville repartis : arrivés à l'entrée, ils s'en vont (ils continuent leur journée ailleurs).
    std::erase_if(sims_, [](const std::unique_ptr<Sim>& s) {
        return s->townie && s->role == "resident" && s->behavior == "leaving" && s->path.empty() && !s->walking;
    });
    for (auto& simPtr : sims_) {
        Sim& sim = *simPtr;
        // Besoins : baisse naturelle et effets de l'action en cours (pas pour les habitants de la ville).
        // Resté sur un autre terrain : il vit sa vie là-bas (sim/WorldLife fait avancer ses besoins dans la sauvegarde) ;
        // on affiche ceux qu'il a là-bas.
        if (elapsed > 0 && sim.elsewhere && !sim.townie && sim.member < save_["sims"].size()) {
            sim.needs = sim::Needs::fromJson(needsTuning_, save_["sims"][sim.member].value("needs", nlohmann::json::object()));
        }
        if (elapsed > 0 && !sim.townie && !sim.elsewhere) {
            const Interaction* in = interactions_.find(sim.action);
            sim::NeedRates rates = sim.away ? sim.workRates : in ? activityRates(sim) : sim::NeedRates{};
            if (sim.collapse == "energy") rates["energy"] += 14.0f;  // endormi par terre : il récupère un peu
            for (const auto& [need, rate] : ambientNeeds_) rates[need] += rate;  // météo (chaleur...)
            for (const auto& [need, rate] : sim.profile.rates) rates[need] += rate;  // traits (Sociable, Solitaire)
            // Selon l'âge (needs.xml Age) : les petits se fatiguent plus vite.
            if (const auto age = needsTuning_.ageRates.find(sim.age); age != needsTuning_.ageRates.end()) {
                for (const auto& [need, rate] : age->second) rates[need] += rate;
            }
            // Au travail : les besoins vitaux ne descendent pas sous work_floor (il tient jusqu'au retour, sans
            // s'écrouler sur le pas de la porte) ; s'il est parti plus bas, ils ne baissent plus.
            std::vector<std::pair<std::string, float>> floors;
            if (sim.away) {
                for (const sim::NeedType& t : needsTuning_.needs) {
                    if (t.interrupts) floors.emplace_back(t.id, std::min(sim.needs.value(needsTuning_, t.id), needsTuning_.workFloor));
                }
            }
            sim.needs.advance(needsTuning_, static_cast<double>(elapsed) / 60.0, rates);
            for (const auto& [need, low] : floors) {
                if (sim.needs.value(needsTuning_, need) < low) sim.needs.set(needsTuning_, need, low);
            }
            // Humeur : modificateurs expirés retirés, conditions (besoins, temps qu'il fait) recalculées.
            sim.mood.update(emotionsTuning_, minute, needsTuning_, sim.needs, weatherNow_);
        }
        if (sim.carSeat) {  // en voiture : assis, rien d'autre (l'écran déplace la voiture)
            sim.animTime += dt * interactions_.tempo;
            sim.body->setLife(true, false, glm::vec3(0.0f), 0.0f);
            sim.body->update(sim.animTime);
            continue;
        }
        if (sim.away) continue;  // au travail : rien d'autre ne se passe pour lui ici
        if (sim.leaving && !sim.atCurb && sim.path.empty()) {  // trajet vers la rue interrompu : il repart
            sim.leaving = false;
            leaveHome(sim.uid, sim.curb);
        }
        // Par terre (épuisé, malaise) : il se relève à la fin, gêné ; rien d'autre ne se passe d'ici là.
        if (sim.collapsedUntil > 0 && minute >= sim.collapsedUntil) {
            const bool tired = sim.collapse == "energy";
            sim.mood.add(emotionsTuning_, tired ? "passed_out" : "fainted", minute);
            sim.collapsedUntil = 0;
            sim.collapse.clear();
            if (tired && sim.age != "baby") restSelf(sim, true);  // relevé : il va finir sa nuit au lit
        }
        // Un besoin vital à zéro : malaise, endormi par terre, accident (pas pour les habitants de la ville ; un bébé ne
        // s'évanouit pas : il pleure, et un adulte vient le nourrir).
        if (elapsed > 0 && !sim.townie && sim.age != "baby" && sim.collapsedUntil == 0 && !sim.leaving) zeroNeeds(sim, minute);
        const bool collapsed = sim.collapsedUntil > 0;
        if (sim.townie) {  // PNJ : ni urgences ni autonomie de la famille ; son métier quand il est libre
            if (!sim.action.empty() && sim.stage.empty() && minute >= sim.endMinute) finish(sim);
            if (sim.action.empty() && sim.pendingAction.empty() && sim.queue.empty() && sim.path.empty()) townieStep(sim);
        }
        if (const Interaction* in = interactions_.find(sim.action); in && !in->untilFull.empty() && sim.endMinute > minute &&
                                                                     minute >= sim.startMinute + in->minMinutes &&
                                                                     minute >= sim.wakeNotBefore &&
                                                                     sim.needs.value(needsTuning_, in->untilFull) >= 99.5f) {
            sim.endMinute = minute;  // reposé : il se réveille (couché, il se relève normalement)
        }
        if (journalOn && elapsed > 0 && (minute / 60) != ((minute - elapsed) / 60)) {
            AFL_INFO("[vie] {} {} | {}| {}", clockText(), sim.name, needsLine(sim), sim.action.empty() ? "(rien)" : sim.action);
        }
        const Interaction* gameIn = interactions_.find(sim.action);
        const bool penalty = gameIn && gameIn->game == "penalty";
        if (!sim.action.empty() && sim.stage.empty() && minute >= sim.endMinute && !penalty) {
            if (journalOn) AFL_INFO("[vie] {} {} : termine « {} »", clockText(), sim.name, sim.action);
            serviceCompleted(sim);   // service à table : étape faite, repas fini, client lassé d'attendre
            reward(sim);  // action menée à son terme : son modificateur d'humeur (bon repas, douche...)
            finish(sim);
        }
        // Coupure pendant l'action (la télé s'éteint, plus d'eau sous la douche) : elle s'arrête.
        if (const Interaction* in = interactions_.find(sim.action); in && sim.stage.empty()) {
            if (std::string cut = blockedBy(*in); !cut.empty()) {
                finish(sim);
                notices_.push_back({sim.name, cut});
            }
        }
        // Besoins : une seule décision, quand il est libre (rien en cours, aucun ordre du joueur en attente). Plusieurs
        // besoins bas : le premier dans l'ordre de priorité (needs.xml Priority : vessie, faim, énergie, hygiène,
        // social, divertissement). Une action choisie va toujours jusqu'au bout : aucun besoin ne l'interrompt, pas même
        // le sommeil (le dormeur ira aux toilettes au lever).
        sim.retryWait = std::max(0.0f, sim.retryWait - static_cast<float>(elapsed));
        if (!sim.townie && !collapsed && !sim.leaving && sim.released > 0.6f && !busy(sim) &&
            std::ranges::none_of(sim.queue, [](const Order& o) { return !o.autonomous; })) {
            const int hour = static_cast<int>((minute % (24 * 60)) / 60);
            const bool night = hour >= needsTuning_.bedHourOf(sim.age) || hour < needsTuning_.wakeHour;
            for (const std::string& need : sim::pressingNeeds(needsTuning_, sim.needs, night)) {
                const int index = needsTuning_.index(need);
                const bool selfCare = index >= 0 && !needsTuning_.needs[static_cast<size_t>(index)].autonomous;
                if (selfCare && sim.age == "baby") continue;  // un bébé : un adulte s'en occupe (careForBabies)
                bool done = false;
                if (need == "bladder") {
                    if (minute < sim.nextRelief) continue;
                    sim.nextRelief = minute + static_cast<long long>(needsTuning_.retryMinutes);
                    done = relieveSelf(sim);
                } else if (need == "hunger") {
                    if (minute < sim.nextFeed || !sim.carrying.empty()) continue;
                    sim.nextFeed = minute + static_cast<long long>(needsTuning_.retryMinutes);
                    done = feedSelf(sim);
                } else if (need == "energy") {
                    if (minute < sim.nextRest) continue;
                    sim.nextRest = minute + static_cast<long long>(needsTuning_.retryMinutes);
                    done = restSelf(sim, night);
                } else if (need == "hygiene") {
                    if (minute < sim.nextWash) continue;
                    sim.nextWash = minute + static_cast<long long>(needsTuning_.retryMinutes);
                    done = washSelf(sim);
                } else {
                    if (sim.retryWait > 0.0f) continue;
                    done = respondTo(sim, need);
                    if (!done) sim.retryWait = needsTuning_.retryMinutes;  // pas de solution ici : il ne réessaie pas en boucle
                }
                if (!done) {
                    // Besoin vital sans solution hors de chez lui (parc sans toilettes ni restaurant...) : il rentre
                    // de lui-même à la maison (LotScreen : Cab, voiture ou à pied) ; sans maison, le joueur est prévenu.
                    // Une demande toutes les 3 h par besoin au plus.
                    const std::string home = save_.contains("home") && save_["home"].is_object() ? save_["home"].value("lot", std::string()) : std::string();
                    if ((need == "hunger" || need == "bladder" || need == "energy") && lotId_ != home && !sim.away && !sim.leaving &&
                        sim.needs.value(needsTuning_, need) < 15.0f && minute >= warnUntil_[sim.uid + ":" + need]) {
                        warnUntil_[sim.uid + ":" + need] = minute + 180;
                        homeRequests_.push_back({sim.uid, need});
                    }
                    continue;  // pas de meuble pour ça ici : le besoin suivant
                }
                if (journalOn) AFL_INFO("[vie] {} {} : priorité {} = {:.0f}", clockText(), sim.name, need, sim.needs.value(needsTuning_, need));
                // Pas d'annonce (demandé par le joueur) : l'autonomie s'occupe du besoin, on le voit faire.
                break;
            }
        }
        // Ménage : des taches chez lui (3 au moins), libre et sans besoin pressant : il nettoie seul, d'autant plus volontiers
        // qu'il est maniaque (un désordonné presque jamais). Une décision toutes les deux heures au plus.
        if (!sim.townie && stains_.size() >= 3 && sim.age != "baby" && !collapsed && !sim.leaving && !sim.away &&
            sim.released > 0.6f && !busy(sim) && sim.queue.empty() && !(cityWalk_ && outsideLot(sim.pos)) && minute >= nextTidy_[sim.uid]) {
            nextTidy_[sim.uid] = minute + 120;
            const auto traits = personOf(sim).traits;
            const bool neat = std::ranges::find(traits, "neat") != traits.end();
            const bool messy = std::ranges::find(traits, "messy") != traits.end();
            const float wish = neat ? 0.85f : messy ? 0.05f : 0.3f;
            if (std::uniform_real_distribution<float>(0.0f, 1.0f)(random_) < wish) {
                if (const int where = nearestFor(sim, "clean_up"); where >= 0) sim.queue.push_back({"clean_up", where, {}, true, {}});
            }
        }
        // Devoirs : rentré de l'école, libre, entre la fin de la classe et le coucher, il s'y met seul (une fois par
        // demi-heure au plus ; ordre du joueur ou besoin pressant d'abord).
        if (!sim.townie && (sim.age == "child" || sim.age == "teen") && !collapsed && !sim.leaving && !sim.away && sim.released > 0.6f &&
            !(cityWalk_ && outsideLot(sim.pos)) &&
            minute >= sim.nextHomework && !busy(sim) && sim.queue.empty() && sim.member < save_["sims"].size() &&
            sim::homeworkPending(save_["sims"][sim.member])) {
            const int hour = static_cast<int>((minute % (24 * 60)) / 60);
            sim.nextHomework = minute + 30;
            if (hour >= 12 && hour < needsTuning_.bedHourOf(sim.age) && homeworkSelf(sim)) notices_.push_back({sim.name, "live.toast.homework_start"});
        }
        // Levé le matin, libre (relevé, rhabillé) : la routine du matin passe avant le reste.
        if (!sim.townie && sim.morningDue && !collapsed && !(cityWalk_ && outsideLot(sim.pos)) && !busy(sim) && sim.queue.empty() && sim.released > 0.6f) morningRoutine(sim);
        // Autonomie : libre et sans ordre depuis un moment (et pas piloté au clavier), il choisit seul quoi faire. En
        // promenade dans la rue, il flâne : seul un besoin pressant (plus haut) le fait rentrer.
        const bool strolling = cityWalk_ && !sim.townie && outsideLot(sim.pos);
        // Au travail sur place : pas de loisirs ; libre, il retourne à son poste (une tâche du service s'y fait aussi).
        if (journalOn && sim.post && elapsed > 0 && (minute / 5) != ((minute - elapsed) / 5)) {
            AFL_INFO("[service] {} {} en ({:.2f}, {:.2f}) niv {} : action « {} » attente « {} » marche {} chemin {}/{} file {} relâché {:.1f}",
                     clockText(), sim.name, sim.pos.x, sim.pos.y, sim.level, sim.action, sim.pendingAction, sim.walking, sim.next, sim.path.size(),
                     sim.queue.size(), sim.released);
        }
        if (sim.post && !collapsed && !sim.leaving && !busy(sim) && sim.released > 0.6f && sim.queue.empty()) {
            if (!serviceWork(sim)) goToPost(sim);   // le service d'abord (clients, assiettes, tables), sinon à son poste
        }
        if (!sim.townie && !collapsed && !strolling && !sim.post && !busy(sim) && sim.queue.empty() && sim.released > 0.6f) {
            sim.idleMinutes += static_cast<float>(elapsed);
            if (sim.idleMinutes >= needsTuning_.idleMinutes) {
                sim.idleMinutes = 0.0f;
                chooseAutonomously(sim);
            }
        } else {
            sim.idleMinutes = 0.0f;
        }
        std::string anim = "Idle";
        // Contrôle direct (vue à l'épaule) du personnage choisi : en temps réel (la vitesse du jeu n'accélère pas le
        // pas du joueur), arrêté en pause.
        const bool selected = simPtr.get() == sims_[selected_].get();
        const float realStep = speed > 0.0f ? realSeconds : 0.0f;
        const bool driven = !collapsed && !sim.leaving && selected && speed > 0.0f && drive(sim, realStep, anim);
        if (!selected) sim.released = 10.0f;
        // File d'actions : la suivante dès qu'il est libre (et qu'on ne le pilote plus depuis un instant).
        if (!collapsed && !driven && !busy(sim) && sim.released > 0.6f) startNext(sim);
        if (collapsed) {
            anim = "Sleep";  // allongé par terre
        } else if (driven) {
            // déjà déplacé par drive()
        } else if (!sim.action.empty() && !sim.stage.empty()) {
            advanceStage(sim, dt, minute, anim);
        } else if (penalty) {
            updatePenalty(sim, dt, anim);
        } else if (!sim.action.empty()) {
            // Danses au choix : une autre toutes les 4 minutes de jeu environ.
            if (const Interaction* cur = interactions_.find(sim.action); cur && cur->anims.size() > 1 && elapsed > 0 &&
                                                                       std::uniform_int_distribution<int>(0, 3)(random_) == 0) {
                sim.anim = cur->anims[std::uniform_int_distribution<size_t>(0, cur->anims.size() - 1)(random_)];
            }
            anim = sim.anim;
            // Geste d'ouverture (prendre l'en-cas, la boisson) : joué une fois au début de l'action.
            if (const Interaction* in = interactions_.find(sim.action); in && !in->intro.empty() && sim.body->has(in->intro)) {
                sim.introTime += dt;
                if (sim.introTime * interactions_.tempo < sim.body->duration(in->intro)) anim = in->intro;
            }
        } else if (sim.next < sim.path.size()) {
            anim = "Walk";
            // Vitesse des pas de la marche jouée (variante comprise, à l'échelle du personnage) : les pieds ne
            // glissent pas. Sans mesure (animation de base), vitesse normale.
            const float pace = gait(sim, anim);
            float step = pace * dt;
            // Quelqu'un debout sur le chemin : arrêté, on le contourne ; en marche, on lui laisse un instant le passage
            // (priorité au premier de la famille, pour ne jamais s'attendre l'un l'autre), puis on le contourne.
            // Collé à lui, on ne le traverse pas : on attend (au-delà de 4 s, on passe, pour ne jamais rester bloqué).
            sim.rerouted += dt;
            if (const glm::vec2 toward = sim.path[sim.next].at - sim.pos; glm::length(toward) > 1e-4f) {
                if (const Sim* other = blocker(sim, glm::normalize(toward))) {
                    const auto rank = [&](const Sim* s) {
                        return std::ranges::find_if(sims_, [s](const auto& p) { return p.get() == s; }) - sims_.begin();
                    };
                    const bool moving = !other->path.empty();
                    const bool yield = moving && rank(&sim) > rank(other) && sim.waited < 1.2f;
                    if (!yield && sim.rerouted > 0.5f) reroute(sim, moving);
                    const bool touching = glm::distance(other->pos, sim.pos) < 0.6f;
                    if (yield || touching) {
                        sim.waited += dt;
                        step = 0.0f;
                        anim = "Idle";
                        // Planté là sans rien faire : il s'écarte (jamais on ne se traverse).
                        if (touching && sim.waited > 0.8f && !moving && !busy(*other) && other->queue.empty() && !other->townie) {
                            stepAside(*byUid(other->uid), sim);
                        } else if (touching && sim.waited > 2.5f) {
                            // Face à face (chacun attend l'autre, ou un habitant qui ne s'écarte pas) : c'est lui qui
                            // s'écarte d'un pas, puis il reprend un chemin qui contourne l'autre.
                            if (journalOn) AFL_INFO("[collision] {} et {} se bloquent : {} s'écarte", sim.name, other->name, sim.name);
                            const glm::vec2 dir = glm::normalize(toward);
                            for (const float side : {1.0f, -1.0f}) {   // un pas de côté (droite d'abord), puis son chemin
                                const glm::vec2 spot = sim.pos + glm::vec2(-dir.y, dir.x) * (0.65f * side) - dir * 0.15f;
                                if (!canStandAt(spot, sim.level) || collision_.overlaps(spot, kBodyRadius, sim.level, -1, &leaves_)) continue;
                                if (glm::distance(spot, other->pos) < 0.6f) continue;
                                sim.path.insert(sim.path.begin() + static_cast<long>(sim.next), {spot, sim.level});
                                break;
                            }
                            sim.waited = 0.0f;
                            sim.rerouted = 0.0f;
                        }
                    }
                } else {
                    sim.waited = 0.0f;
                }
            }
            // Porte à franchir : le battant doit être ouvert (il s'ouvre devant lui) ; sinon il s'arrête un instant.
            if (step > 0.0f && sim.next < sim.path.size()) {
                if (const auto door = doorBetween(sim.pos, sim.path[sim.next].at, sim.path[sim.next].level);
                    door && doorOpenness(*door) < 0.8f && sim.waited < 3.0f) {
                    const glm::vec2 mid = door->horizontal ? glm::vec2(door->x + 0.5f, door->z) : glm::vec2(door->x, door->z + 0.5f);
                    if (glm::distance(sim.pos, mid) < 0.95f) {
                        sim.waited += dt;
                        step = 0.0f;
                        anim = "Idle";
                    }
                }
            }
            const glm::vec2 before = sim.pos;
            const float wanted = step;
            while (step > 0.0f && sim.next < sim.path.size()) {
                const glm::vec2 to = sim.path[sim.next].at;
                const glm::vec2 d = to - sim.pos;
                const float len = glm::length(d);
                if (len > 1e-4f) sim.heading = headingTo(d);
                if (len <= step) {
                    sim.pos = to;
                    sim.level = sim.path[sim.next].level;  // arrivé en haut (ou en bas) de l'escalier
                    step -= len;
                    ++sim.next;
                } else {
                    sim.pos += d / len * step;
                    step = 0.0f;
                }
            }
            // Collisions : le corps ne traverse ni mur ni meuble (sauf celui où il va s'installer), ni les autres personnes
            // debout ; il glisse le long. Bloqué plus de 2 s : détour ; plus de 6 s : il rejoint le point suivant.
            if (wanted > 0.0f && nav_->stairOf(cellAt(sim.pos, sim.level)) < 0) {
                constexpr float kBody = kBodyRadius;  // le corps entier, épaules comprises : rien ne le traverse
                glm::vec2 p = collision_.resolve(sim.pos, kBody, sim.level, sim.pendingFurniture, &leaves_);
                {
                    for (const auto& other : sims_) {
                        const Sim& o = *other;
                        if (&o == &sim || o.away || o.level != sim.level || !standing(o.posture) || o.collapsedUntil > 0) continue;
                        const glm::vec2 d = p - o.pos;
                        const float dist = glm::length(d);
                        if (dist < 2.0f * kBody && dist > 1e-4f) p += d / dist * (2.0f * kBody - dist);
                    }
                    p = collision_.resolve(p, kBody, sim.level, sim.pendingFurniture, &leaves_);
                }
                sim.pos = p;
                if (journalOn) {  // vérification : chaque porte franchie, et tout chevauchement qui resterait
                    if (const auto door = doorBetween(before, sim.pos, sim.level)) {
                        float gap = 9.0f;  // espace libre entre le corps et le battant le plus proche (m)
                        for (const build::CollisionBox& leaf : leaves_) {
                            glm::vec2 dir;
                            if (leaf.level == sim.level) gap = std::min(gap, build::CollisionWorld::separation(leaf, sim.pos, kBody, dir));
                        }
                        AFL_INFO("[collision] {} franchit la porte ({},{}) ouverte à {:.0f} %, battant à {:.0f} cm du corps", sim.name,
                                 door->x, door->z, doorOpenness(*door) * 100.0f, gap * 100.0f);
                    }
                    if (collision_.overlaps(sim.pos, kBody - 0.02f, sim.level, sim.pendingFurniture, &leaves_)) {
                        AFL_INFO("[collision] {} touche encore un obstacle en ({:.2f}, {:.2f})", sim.name, sim.pos.x, sim.pos.y);
                    }
                }
                const float progress = glm::distance(before, sim.pos);
                sim.stuck = progress < wanted * 0.2f ? sim.stuck + dt : 0.0f;
                if (sim.stuck > 2.0f && sim.rerouted > 2.0f) reroute(sim, false);
                // Point de passage frôlé par un obstacle (le corps ne peut s'y poser exactement) : atteint d'assez près.
                if (sim.stuck > 0.6f && sim.next < sim.path.size() && glm::distance(sim.pos, sim.path[sim.next].at) < 0.35f) {
                    ++sim.next;
                    sim.stuck = 0.0f;
                }
                if (sim.stuck > 6.0f) {
                    // Vraiment bloqué (rien ne s'est écarté, aucun détour) : il ne passe jamais à travers ; il renonce,
                    // comme dans les jeux de simulation de vie (« chemin bloqué »).
                    if (journalOn) AFL_INFO("[collision] {} bloqué en ({:.2f}, {:.2f}) : renonce", sim.name, sim.pos.x, sim.pos.y);
                    sim.path.clear();
                    sim.walking = false;
                    sim.pendingAction.clear();
                    sim.pendingFurniture = -1;
                    sim.pendingTarget = -1;
                    sim.pendingSlot = -1;
                    sim.stuck = 0.0f;
                    sim.waited = 0.0f;
                    notices_.push_back({sim.name, "live.toast.unreachable"});
                }
            }
            if (sim.next >= sim.path.size()) {
                sim.path.clear();
                sim.walking = false;
                if (sim.leaving) sim.atCurb = true;  // au bord de la rue : il attend son taxi
                if (!sim.pendingAction.empty()) begin(sim, minute);
            }
        }
        if (!sim.townie && sim.carrying == "delivery_bag" && sim.action != "store_parcel" && sim.pendingAction != "store_parcel" &&
            sim.action != "collect_parcel" && (sim.queue.empty() || sim.queue.front().action != "store_parcel")) {
            dropParcel(sim);   // le colis n'ira pas au frigo : reposé
        }
        if (!sim.townie && !sim.carrying.empty() && sim.carrying != "delivery_bag" && sim.action != "eat" && sim.pendingAction != "eat" &&
            (sim.queue.empty() || sim.queue.front().action != "eat")) {
            storePortions(std::exchange(sim.carrying, {}), 1);  // repas annulé : la part retourne au frigo
        }
        updateGrip(sim, dt);
        constexpr float kFade = 0.45f;  // fondu entre deux animations (marcher -> s'arrêter, s'asseoir -> s'allonger...)
        // Se coucher / se relever : le fondu entre debout et couché dure tout le mouvement (fluide).
        // Gestes capturés joués une fois (s'il en est demandé) : depuis leur début, puis figés sur leur fin.
        const Interaction* current = interactions_.find(sim.action);
        const bool once = anim == "LieDown" || anim == "GetUp" || anim == "Dress" || anim == "Kick" || anim == "KeeperDive" ||
                          (current && anim == current->intro) ||
                          (current && current->withPerson && anim == current->anim);
        const float fade = std::exchange(sim.snapPose, false) ? 0.0f : kFade;
        if (sim.townie && sim.behavior == "seat" && sim.seated && sim.action.empty() && sim.path.empty()) {
            anim = sim.spotAnims.empty() || sim.anim.empty() ? "SitRelax" : sim.anim;  // détendu, ou ses gestes assis
        }
        // À son poste, libre : tourné vers les clients, le geste du métier (careers.xml OnSite anim).
        if (sim.post && !collapsed && !driven && sim.action.empty() && sim.path.empty() && glm::distance(sim.pos, sim.post->pos) < 0.35f) {
            sim.heading = sim.post->face;
            if (!sim.post->anim.empty() && sim.body->has(sim.post->anim)) anim = sim.post->anim;
        }
        if (sim.townie && sim.behavior == "spot" && sim.action.empty() && sim.path.empty() && !sim.anim.empty()) anim = sim.anim;
        if (time_ < sim.forcedUntil) anim = sim.forcedAnim;  // gardien qui plonge
        // Il vient de grandir : une petite danse de joie, le temps des étincelles.
        if (sim.ageFx > 0.0f) {
            sim.ageFx = std::max(0.0f, sim.ageFx - dt);
            if (sim.action.empty() && sim.path.empty() && sim.posture.empty() && sim.body->has("Dance")) anim = "Dance";
        }
        if (!sim.body->play(anim, fade, !once)) {
            const std::string fallback = anim == "Run"            ? "Walk"
                                       : sim.posture == "sit"     ? "Sit"
                                       : sim.posture == "lie"     ? "Sleep"
                                       : sim.action.empty()       ? "Idle"
                                                                  : "Use";
            if (!sim.body->play(fallback, fade)) sim.body->play("Idle", fade);
        }
        // Piloté : ses pas suivent son déplacement en temps réel. En marche : cadence adaptée à l'allure.
        const bool striding = anim == "Walk" || anim == "Run";
        sim.animTime += (driven ? realStep : dt) * (striding ? sim.stride : interactions_.tempo);
        {   // Visage : l'émotion dominante (emotions.xml face), la parole pendant une discussion, les yeux fermés
            // pendant le sommeil.
            cas::CharacterAssembly::Expression face;
            if (const sim::EmotionType* type = emotionsTuning_.emotion(sim.mood.dominant(emotionsTuning_))) {
                face.smile = type->face.smile;
                face.sad = type->face.sad;
                face.angry = type->face.angry;
                face.surprise = type->face.surprise;
                face.droop = type->face.droop;
            }
            face.talking = current && current->withPerson && sim.posture != "lie";
            face.asleep = anim == "Sleep" || (sim.posture == "lie" && sim.action == "sleep");
            sim.body->setExpression(face);
            // Corps vivant : il respire, change d'appui au repos debout, et regarde la personne la plus proche dans
            // l'entourage (son interlocuteur pendant une discussion, quelqu'un qui passe).
            const glm::mat4 self = transformOf(sim);
            const glm::vec3 feet(self[3]);
            float best = 3.5f;
            glm::vec3 look(0.0f);
            for (const auto& entry : sims_) {
                const Sim& other = *entry;
                if (&other == &sim || !other.body || other.away || other.elsewhere) continue;
                const glm::vec3 head = glm::vec3(transformOf(other)[3]) + glm::vec3(0.0f, 1.45f * other.body->scale(), 0.0f);
                const glm::vec3 to = head - feet;
                const float d = glm::length(glm::vec2(to.x, to.z));
                if (d < best && d > 0.2f) {
                    best = d;
                    look = head;
                }
            }
            const bool asleep = anim == "Sleep" || (sim.posture == "lie" && sim.action == "sleep");
            const bool idleStanding = (anim == "Idle" || anim.empty()) && sim.posture.empty() && sim.path.empty();
            float lookWeight = best < 3.5f && !asleep ? (sim.path.empty() ? 0.9f : 0.5f) : 0.0f;
            glm::vec3 lookLocal = glm::vec3(glm::inverse(self) * glm::vec4(look, 1.0f));
            // Assis sans personne à regarder : la tête relevée, le regard droit devant à hauteur des yeux (les animations
            // assises penchent la tête vers les mains), sauf quand il fait quelque chose qu'on regarde (lire, manger…).
            static const std::array<std::string_view, 9> kLookDown{"read", "eat", "eat_snack", "do_homework", "draw",
                                                                   "program", "play_cards", "phone_game", "use_phone"};
            if (lookWeight == 0.0f && !asleep && sim.posture == "sit" &&
                std::ranges::find(kLookDown, std::string_view(sim.action)) == kLookDown.end()) {
                if (const auto head = sim.body->joint("head")) {
                    lookLocal = *head + glm::vec3(0.0f, 0.02f, 2.5f);
                    lookWeight = 0.85f;
                }
            }
            sim.body->setLife(!sim.away, idleStanding, lookLocal, lookWeight);
            // Pieds au sol : debout ou en marche près d'un escalier, chaque pied se pose sur sa marche.
            bool nearStair = false;
            if (sim.posture.empty() && !sim.carSeat && sim.collapsedUntil <= 0 && !outsideLot(sim.pos)) {
                const glm::ivec2 c = cellOf(sim.pos);
                for (const build::Stair& st : blueprint_.stairs()) {
                    if (sim.level != st.level && sim.level != st.level + 1) continue;
                    for (int k = -1; k <= st.length; ++k) {
                        nearStair |= std::abs(c.x - (st.x + st.dx() * k)) <= 1 && std::abs(c.y - (st.z + st.dz() * k)) <= 1;
                    }
                }
            }
            if (nearStair) {
                const int level = sim.level;
                sim.body->setFootGround([this, level](const glm::vec3& w) { return kFloor + treadY({w.x - origin_.x, w.z - origin_.y}, level); }, self);
            } else {
                sim.body->setFootGround({}, self);
            }
        }
        sim.body->update(sim.animTime);
    }
    if (elapsed > 0) careForBabies();  // bébés : biberon, coucher le soir
    // Ballon de penalty : en vol (parabole) vers le but ou les gants du gardien, puis il retombe et revient au point.
    if (hasBall_) {
        if (ball_.t >= 0.0f) {
            ball_.t += dt;
            const float u = std::min(1.0f, ball_.t / ball_.flight);
            ball_.pos = glm::mix(ball_.from, ball_.to, u) + glm::vec3(0.0f, 0.5f * std::sin(u * 3.14159f), 0.0f);
            if (u >= 1.0f) {
                const float fall = std::min(1.0f, (ball_.t - ball_.flight) / 0.4f);
                ball_.pos = glm::mix(ball_.to, glm::vec3(ball_.to.x, kFloor + 0.11f, ball_.to.z), fall);
            }
            if (time_ >= ball_.restAt) {
                ball_.t = -1.0f;
                ball_.pos = ball_.home;
            }
        }
    }
}

void LiveMode::updatePenalty(Sim& sim, float dt, std::string& anim) {
    // Tir au but : l'élan et la frappe (geste capturé, joué une fois) ; le ballon part à l'instant du contact, le
    // gardien plonge (du côté où son geste l'emmène) ou reste au centre ; but ou arrêt, puis il repart.
    anim = "Kick";
    sim.penTime += dt * interactions_.tempo;
    const float length = sim.body->has("Kick") ? sim.body->duration("Kick") : 1.3f;
    const float contact = length * 0.62f;
    Sim* keeper = nullptr;
    for (auto& s : sims_) {
        if (s->townie && s->role == "goalkeeper") keeper = s.get();
    }
    if (!sim.penShot && sim.penTime >= contact && hasBall_) {
        sim.penShot = true;
        std::uniform_int_distribution<int> pick(0, 2);
        const int shot = pick(random_) - 1;                                       // -1, 0, +1 : gauche, centre, droite du gardien
        const int guess = 1;                                                       // le gardien plonge toujours
        glm::vec3 target = ball_.home + glm::vec3(0.0f, 0.4f, 0.0f);
        bool saved = false;
        if (keeper) {
            const glm::vec2 kp = keeper->pos;
            // Côté où le plongeon capturé emmène le gardien (mocap.json : décalage final, gauche / devant).
            glm::vec2 dive{0.0f, 0.0f};
            if (const auto it = clipOffsets_.find(keeper->body->variantOf("KeeperDive")); it != clipOffsets_.end()) dive = it->second;
            const glm::vec2 left{std::cos(keeper->heading), -std::sin(keeper->heading)};
            const float diveSign = dive.x >= 0.0f ? 1.0f : -1.0f;                 // +1 : vers sa gauche
            const glm::vec2 lateral = left * (static_cast<float>(shot) * diveSign * 0.75f);
            const glm::vec2 back{-std::sin(keeper->heading), -std::cos(keeper->heading)};
            target = world(kp + lateral + back * 0.35f, kFloor + 0.35f + 0.45f * std::uniform_real_distribution<float>(0.0f, 1.0f)(random_));
            saved = shot == 1 || (shot == 0 && std::uniform_int_distribution<int>(0, 1)(random_) == 0);  // son côté, ou du pied au centre
            if (guess == 1) {
                keeper->forcedAnim = "KeeperDive";
                keeper->forcedUntil = time_ + (keeper->body->has("KeeperDive") ? keeper->body->duration("KeeperDive") / interactions_.tempo : 2.5f);
                keeper->snapPose = true;
            }
            if (saved) target = world(kp + lateral * (guess == 1 ? 1.6f : 0.0f), kFloor + 0.6f);
        }
        ball_.from = ball_.home;
        ball_.to = target;
        ball_.t = 0.0f;
        ball_.flight = 0.55f;
        ball_.saved = saved;
        ball_.restAt = time_ + 3.0f;
    }
    if (sim.penShot && !sim.penTold && sim.penTime >= contact + 0.6f) {
        sim.penTold = true;
        notices_.push_back({sim.name, ball_.saved ? "live.toast.penalty_saved" : "live.toast.penalty_goal"});
        sim.mood.add(emotionsTuning_, ball_.saved ? "penalty_saved" : "penalty_goal", minute_);
    }
    if (sim.penTime >= std::max(length, contact + 1.4f)) {
        // L'élan l'a porté en avant (mocap.json : décalage du geste) : il reste là où il a frappé.
        glm::vec2 run{0.0f, 2.4f};
        if (const auto it = clipOffsets_.find(sim.body->variantOf("Kick")); it != clipOffsets_.end()) run = it->second;
        const glm::vec2 ahead{std::sin(sim.heading), std::cos(sim.heading)};
        const glm::vec2 left{std::cos(sim.heading), -std::sin(sim.heading)};
        const glm::vec2 landed = sim.pos + (ahead * run.y + left * run.x) * sim.body->scale();
        if (nav_->walkable(cellAt(landed, sim.level))) sim.pos = landed;
        sim.snapPose = true;
        reward(sim);
        finish(sim);
    }
}

void LiveMode::advanceSwim(Sim& sim, float dt, long long minute, std::string& anim) {
    if (sim.stage == "dive") {
        // Plongeon depuis le bord : le geste capturé, puis il est dans l'eau (éclaboussure).
        anim = "DiveIn";
        sim.stageTime += dt * interactions_.tempo;
        const float length = sim.body->has("DiveIn") ? sim.body->duration("DiveIn") : 1.0f;
        if (sim.stageTime >= length * 0.85f) {
            // Il reprend dans l'eau là où le plongeon l'a mené (le geste capturé l'emporte en avant), pas au bord.
            // Décalage du bassin à la fin du plongeon capturé (mocap.json offset : gauche, devant), à l'échelle du
            // personnage ; on passe à la nage à 85 % du geste.
            glm::vec2 offset{0.0f, 2.5f};
            if (const auto it = clipOffsets_.find(sim.body->variantOf("DiveIn")); it != clipOffsets_.end()) offset = it->second;
            offset *= 0.85f * sim.body->scale();
            const glm::vec2 ahead{std::sin(sim.heading), std::cos(sim.heading)};
            const glm::vec2 left{std::cos(sim.heading), -std::sin(sim.heading)};
            glm::vec2 landed = sim.pos + ahead * offset.y + left * offset.x;
            const auto& items = blueprint_.furniture();
            if (sim.furniture >= 0 && sim.furniture < static_cast<int>(items.size())) {
                const build::Furniture& f = items[static_cast<size_t>(sim.furniture)];
                const glm::vec2 lo{static_cast<float>(f.x) + 0.4f, static_cast<float>(f.z) + 0.4f};
                const glm::vec2 hi{static_cast<float>(f.x + f.spanX()) - 0.4f, static_cast<float>(f.z + f.spanZ()) - 0.4f};
                landed = glm::clamp(landed, lo, glm::max(lo, hi));
            }
            sim.swimPos = landed;
            sim.stage = "swim";
            sim.snapPose = true;
            sim.splashAt = time_;
            sim.splashPos = sim.swimPos;
        }
        return;
    }
    anim = "Swim";
    if (minute >= sim.endMinute) {  // fini : il ressort, debout sur la margelle (sans le voir se hisser)
        sim.splashAt = time_;
        sim.splashPos = sim.swimPos;
        sim.snapPose = true;
        reward(sim);
        finish(sim);
        return;
    }
    // Longueurs : d'un bout à l'autre du couloir, demi-tour au bord.
    const glm::vec2 target = sim.swimToB ? sim.swimB : sim.swimA;
    const glm::vec2 d = target - sim.swimPos;
    const float len = glm::length(d);
    const float pace = std::max(0.35f, gait(sim, "Swim"));
    const float step = pace * dt;
    if (len > 1e-3f) sim.heading = headingTo(d);
    if (len <= step) {
        sim.swimPos = target;
        sim.swimToB = !sim.swimToB;
    } else {
        sim.swimPos += d / len * step;
    }
}

void LiveMode::advanceStage(Sim& sim, float dt, long long minute, std::string& anim) {
    if (sim.stage == "dive" || sim.stage == "swim") {
        advanceSwim(sim, dt, minute, anim);
        return;
    }
    // Allongé sur le lit (dormir, sieste, se détendre) jusqu'à la fin ; au réveil, il réapparaît debout à côté du lit,
    // habillé pour la journée (même fondu de pose qu'en se levant de table).
    anim = sim.anim.empty() ? "Sleep" : sim.anim;
    if (minute < sim.endMinute) return;
    if (sim.inNightwear) {
        sim.body->apply(sim.dayLook);
        sim.inNightwear = false;
    }
    sim.snapPose = true;  // comme pour se coucher : directement debout, sans voir le corps se redresser
    reward(sim);
    finish(sim);
}

glm::mat4 LiveMode::standTransform(const Sim& sim, float spin) const {
    const glm::vec2 feet = sim.action.empty() ? sim.pos : sim.standPos;
    glm::mat4 m = glm::translate(glm::mat4(1.0f), world(feet, kFloor + groundY(feet, sim.level)));
    m = glm::rotate(m, sim.heading + spin, glm::vec3(0, 1, 0));
    return glm::scale(m, glm::vec3(sim.body->scale()));
}

float LiveMode::clipTime(const Sim& sim, const std::string& clip, bool atEnd) const {
    return atEnd ? sim.body->duration(clip) : 0.0f;
}

glm::mat4 LiveMode::edgeTransform(const Sim& sim, const std::string& clip, bool atEnd) const {
    // Assis au bord du lit, côté où il est arrivé, tourné vers la chambre.
    const build::Furniture& f = blueprint_.furniture()[static_cast<size_t>(sim.furniture)];
    const build::FurnitureType* type = catalog_.find(f.id);
    const glm::vec2 center{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f,
                           static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
    glm::vec2 out = sim.standPos - center;
    out = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 seat = sim.standPos - out * 0.62f;  // où se pose le bassin
    const float scale = sim.body->scale();
    const float bed = type ? type->bedHeight : 0.5f;
    const float heading = headingTo(out);
    // Capture : le bassin de CE personnage (à cet instant du geste) au-dessus du bord du lit, fesses sur le matelas.
    const auto fit = seatFits_.find(sim.body->variantOf(clip));
    const auto pelvis = sim.body->jointAt(clip, clipTime(sim, clip, atEnd), "pelvis");
    if (fit != seatFits_.end() && pelvis) {
        const glm::vec3 p = *pelvis * scale;
        const glm::vec2 turned{p.x * std::cos(heading) + p.z * std::sin(heading), -p.x * std::sin(heading) + p.z * std::cos(heading)};
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(seat - turned, kFloor + levelY(sim.level) + bed + fit->second.below * scale - p.y));
        m = glm::rotate(m, heading, glm::vec3(0, 1, 0));
        return glm::scale(m, glm::vec3(scale));
    }
    // Animation de base : bassin supposé à mi-hauteur du corps.
    glm::mat4 m = glm::translate(glm::mat4(1.0f), world(seat, kFloor + levelY(sim.level) + bed + 0.03f - 0.5f * sim.height));
    m = glm::rotate(m, heading, glm::vec3(0, 1, 0));
    return glm::scale(m, glm::vec3(scale));
}

glm::mat4 LiveMode::lieTransform(const Sim& sim, const std::string& clip, bool atEnd) const {
    const build::Furniture& f = blueprint_.furniture()[static_cast<size_t>(sim.furniture)];
    const build::FurnitureType* type = catalog_.find(f.id);
    glm::mat4 m = furnitureFrame(sim.furniture);
    const float length = static_cast<float>(f.depth);
    const float slotX = f.width > 1 ? (sim.slot == 0 ? -0.45f : 0.45f) : 0.0f;
    const float bed = type ? type->bedHeight : 0.5f;
    const float scale = sim.body->scale();
    std::string played = clip;
    auto fit = lieFits_.find(sim.body->variantOf(played));
    if (fit == lieFits_.end()) {  // ex. LieAwake absent : c'est Sleep qui est joué
        played = "Sleep";
        fit = lieFits_.find(sim.body->variantOf(played));
    }
    const float time = clipTime(sim, played, atEnd);
    const auto pelvis = sim.body->jointAt(played, time, "pelvis");
    const auto head = sim.body->jointAt(played, time, "head");
    if (fit != lieFits_.end() && pelvis && head) {
        // Animation déjà couchée (capture) : le modèle n'est pas basculé. Le bassin et la tête de CE personnage
        // donnent la place : dessous du corps sur le matelas (enfoncé de 2 cm), sommet du crâne à l'oreiller
        // (côté -Z du meuble), bassin au milieu de sa place.
        constexpr float kPillow = 0.1f;  // de la tête de lit au sommet du crâne (m)
        const LieFit& lie = fit->second;
        const glm::vec3 p = *pelvis * scale;
        const glm::vec3 h = *head * scale;
        if (lie.toward < 0) m = glm::rotate(m, glm::pi<float>(), glm::vec3(0, 1, 0));  // tête vers +Z du modèle
        const float side = lie.toward < 0 ? -slotX : slotX;
        const float headboard = lie.toward < 0 ? length * 0.5f - kPillow : -length * 0.5f + kPillow;
        const float tip = lie.toward < 0 ? h.z + lie.crown * scale : h.z - lie.crown * scale;
        m = glm::translate(m, glm::vec3(side - p.x, bed - 0.02f + lie.below * scale - p.y, headboard - tip));
        return glm::scale(m, glm::vec3(scale));
    }
    // Animation de base (pose debout) : basculée sur le dos.
    m = glm::translate(m, glm::vec3(slotX, bed + 0.12f, -length * 0.5f + 0.22f + sim.height));
    m = glm::rotate(m, glm::radians(-90.0f), glm::vec3(1, 0, 0));
    return glm::scale(m, glm::vec3(scale));
}

glm::mat4 LiveMode::transformOf(const Sim& sim) const {
    if (sim.carSeat) return *sim.carSeat;  // assis dans une voiture qui roule
    if (sim.collapsedUntil > 0) return floorLieTransform(sim);
    // Habitant debout à sa place (le DJ derrière sa cabine, sur l'estrade).
    if (sim.townie && sim.behavior == "spot" && sim.action.empty() && sim.path.empty()) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(sim.pos, kFloor + levelY(sim.level) + sim.seatY));
        m = glm::rotate(m, sim.heading, glm::vec3(0, 1, 0));
        return glm::scale(m, glm::vec3(sim.body->scale()));
    }
    // Habitant assis à sa place (banquette d'un lieu) : bassin posé sur l'assise, tourné vers la salle.
    if (sim.townie && sim.behavior == "seat" && sim.seated && sim.action.empty() && sim.path.empty()) {
        const float scale = sim.body->scale();
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(sim.pos, kFloor + levelY(sim.level) + sim.seatY + 0.08f));
        m = glm::rotate(m, sim.heading, glm::vec3(0, 1, 0));
        const std::string played = sim.body->animation();
        if (const auto pelvis = sim.body->jointAt(played.empty() ? std::string("Sit") : played, 0.0f, "pelvis")) {
            m = glm::translate(m, glm::vec3(-pelvis->x * scale, -pelvis->y * scale, -pelvis->z * scale));
        }
        return glm::scale(m, glm::vec3(scale));
    }  // évanoui, endormi d'épuisement
    if (sim.posture == "swim" && sim.stage == "swim") {
        // Dans l'eau : le bassin du nageur juste sous la surface (mesuré sur la nage jouée, à son échelle).
        const float scale = sim.body->scale();
        const std::string played = sim.body->animation();
        const auto pelvis = sim.body->jointAt(played.empty() ? std::string("Swim") : played, 0.0f, "pelvis");
        const float below = pelvis ? pelvis->y * scale : 0.9f * scale;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(sim.swimPos, kFloor + kPoolSurface - 0.12f - below));
        m = glm::rotate(m, sim.heading, glm::vec3(0, 1, 0));
        return glm::scale(m, glm::vec3(scale));
    }
    if (sim.stage == "asleep" && sim.furniture >= 0 && sim.furniture < static_cast<int>(blueprint_.furniture().size())) {
        return lieTransform(sim, sim.anim.empty() ? "Sleep" : sim.anim);  // allongé à sa place sur le lit
    }
    const float scale = sim.body->scale();
    const auto& items = blueprint_.furniture();
    const build::Furniture* f = sim.furniture >= 0 && sim.furniture < static_cast<int>(items.size())
                                    ? &items[static_cast<size_t>(sim.furniture)]
                                    : nullptr;
    const build::FurnitureType* type = f ? catalog_.find(f->id) : nullptr;
    if (f && type && (sim.posture == "sit" || sim.posture == "lie")) {
        const glm::vec2 center{static_cast<float>(f->x) + static_cast<float>(f->spanX()) * 0.5f,
                               static_cast<float>(f->z) + static_cast<float>(f->spanZ()) * 0.5f};
        const float yaw = glm::radians(-90.0f * static_cast<float>(f->rotation % 4));  // repère du meuble
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), world(center, kFloor + levelY(f->level))), yaw, glm::vec3(0, 1, 0));
        // Balançoire : le siège oscille autour de la traverse (2,2 m), d'avant en arrière.
        if (sim.action == "swing" && sim.posture == "sit") {
            const float swingAngle = this->swingAngle(sim);
            m = glm::translate(m, glm::vec3(0.0f, 2.2f, 0.0f));
            m = glm::rotate(m, swingAngle, glm::vec3(1, 0, 0));
            m = glm::translate(m, glm::vec3(0.0f, -2.2f, 0.0f));
        }
        if (sim.posture == "sit") {
            const float placeX = type->places[static_cast<size_t>(std::clamp(sim.slot, 0, static_cast<int>(type->places.size()) - 1))];
            // Mesures de l'animation assise jouée (variante comprise) : fesses sur l'assise, dos contre le dossier,
            // à l'échelle du personnage. Le personnage regarde +Z, le dossier est vers -Z.
            // Le bassin de CE personnage dans cette pose donne la place exacte (squelettes de tailles différentes).
            const std::string played = sim.body->animation();  // celle réellement jouée
            const auto fit = seatFits_.find(sim.body->variantOf(played));
            const auto pelvis = sim.body->jointAt(played, 0.0f, "pelvis");
            if (fit != seatFits_.end() && pelvis && type->hasBack) {
                const glm::vec3 p = *pelvis * scale;
                const float back = p.z - fit->second.back * scale;  // surface du dos (repère du modèle, -Z : arrière)
                m = glm::translate(m, glm::vec3(placeX - p.x, type->seatHeight + fit->second.below * scale - p.y,
                                                type->seatBack - back));
                return glm::scale(m, glm::vec3(scale));
            }
            // Repli (animation sans mesures ou siège sans dossier) : bassin supposé à mi-hauteur du personnage
            // debout, recul réglé par meuble (seat_z).
            const float hip = 0.5f * sim.height;
            m = glm::translate(m, glm::vec3(placeX, type->seatHeight + 0.03f - hip, type->seatForward));
            return glm::scale(m, glm::vec3(scale));
        }
        return lieTransform(sim, sim.body->animation());  // couché, la tête vers la tête de lit (côté -Z du meuble)
    }
    // Debout DANS le meuble (douche) : au milieu de la cabine, tourné vers l'ouverture.
    if (const Interaction* in = interactions_.find(sim.action); f && in && in->inside && sim.posture == "stand" && sim.stand >= 0) {
        // Dans sa cabine (douches de la piscine) : au milieu, tourné vers le pommeau.
        const glm::vec3 s = standOf(sim);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(glm::vec2(s.x, s.y), kFloor + levelY(f->level) + 0.02f));
        m = glm::rotate(m, s.z, glm::vec3(0, 1, 0));
        return glm::scale(m, glm::vec3(scale));
    }
    if (const Interaction* in = interactions_.find(sim.action); f && in && in->inside && sim.posture == "stand") {
        // Sur le bac de la douche, sur la bande du tapis de course (build_catalog.xml inside_y, inside_back).
        const build::FurnitureType* type = catalog_.find(f->id);
        const float y = type ? type->insideHeight : 0.09f;
        const float back = type ? type->insideBack : 0.0f;
        const glm::mat4 m = glm::translate(furnitureFrame(sim.furniture), glm::vec3(0.0f, y, -back));
        return glm::scale(m, glm::vec3(scale));
    }
    glm::mat4 m = glm::translate(glm::mat4(1.0f), world(sim.pos, kFloor + groundY(sim.pos, sim.level)));
    m = glm::rotate(m, sim.heading, glm::vec3(0, 1, 0));
    return glm::scale(m, glm::vec3(scale));
}

std::vector<LiveMode::Actor> LiveMode::actors() const {
    std::vector<Actor> out;
    for (size_t i = 0; i < sims_.size(); ++i) {  // au travail : pas sur le terrain
        const Interaction* in = interactions_.find(sims_[i]->action);
        if (in && in->held) continue;  // dans les bras de l'adulte (le bébé tenu est l'accessoire « baby »)
        if (!sims_[i]->away || sims_[i]->carSeat) out.push_back({sims_[i]->body.get(), transformOf(*sims_[i]), sims_[i]->level, static_cast<int>(i)});
    }
    return out;
}

glm::vec3 LiveMode::selectedFeet() const {
    if (sims_.empty()) return {};
    const Sim& sim = *sims_[selected_];
    if (sim.action.empty()) return world(sim.pos, kFloor + groundY(sim.pos, sim.level) + 0.01f);
    // En action (assis, couché, en train de se coucher) : sous le bassin du corps tel qu'il est affiché.
    const glm::mat4 model = transformOf(sim);
    const glm::vec3 pelvis = model * glm::vec4(0.0f, 0.5f * sim.height / sim.body->scale(), 0.0f, 1.0f);
    return {pelvis.x, world(sim.standPos, kFloor + groundY(sim.standPos, sim.level) + 0.01f).y, pelvis.z};
}

glm::vec3 LiveMode::selectedFocus() const {
    if (sims_.empty()) return {};
    const Sim& sim = *sims_[selected_];
    const glm::vec3 feet = selectedFeet();
    // Au-dessus du bassin affiché : debout, la tête ; assis, plus bas ; couché, juste au-dessus du matelas.
    const glm::mat4 model = transformOf(sim);
    const glm::vec3 pelvis = model * glm::vec4(0.0f, 0.5f * sim.height / sim.body->scale(), 0.0f, 1.0f);
    const float above = sim.posture == "lie" ? 0.35f : sim.posture == "sit" ? 0.45f * sim.height : 0.42f * sim.height;
    const float base = sim.action.empty() ? feet.y + 0.5f * sim.height : pelvis.y;
    return {feet.x, base + above, feet.z};
}

std::optional<glm::vec3> LiveMode::focusOf(const std::string& uid) const {
    for (const auto& sim : sims_) {
        if (sim->uid == uid && sim->body) return glm::vec3(transformOf(*sim) * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    }
    return std::nullopt;
}

void LiveMode::select(size_t index) {
    if (index < familyCount_) selected_ = index;  // on ne joue que la famille (pas les habitants de la ville)
}

bool LiveMode::everyoneAsleep() const {
    if (sims_.empty()) return false;
    return std::ranges::all_of(sims_, [](const auto& s) { return s->townie || s->stage == "asleep" || s->collapsedUntil > 0 || s->away; });
}

bool LiveMode::everyoneAway() const {
    return familyCount_ > 0 && std::ranges::all_of(sims_, [](const auto& s) { return s->townie || (s->away && !s->elsewhere); });
}

std::string LiveMode::name(size_t index) const {
    return index < sims_.size() ? sims_[index]->name : std::string();
}

std::string LiveMode::activity(size_t index) const {
    if (index >= sims_.size()) return {};
    const Sim& sim = *sims_[index];
    if (sim.elsewhere) return "elsewhere";  // sur un autre terrain
    if (sim.away) return sim.awayFor == "school" ? "at_school" : "at_work";  // parti travailler / en classe
    if (sim.leaving) return "leave_work";  // en route vers la rue, ou attend son taxi
    if (!sim.action.empty()) return sim.action;
    if (!sim.path.empty()) return sim.pendingAction.empty() ? "walk" : "go_" + sim.pendingAction;
    return {};
}

std::string LiveMode::uid(size_t index) const {
    return index < sims_.size() ? sims_[index]->uid : std::string();
}

void LiveMode::befriend(const std::string& a, const std::string& b, float friendship) {
    if (a.empty() || b.empty() || a == b) return;
    sim::Bond& bond = social_.bond(a, b);
    bond.friendship = std::clamp(bond.friendship + friendship, -100.0f, 100.0f);
}

bool LiveMode::isTownie(size_t index) const {
    return index < sims_.size() && sims_[index]->townie;
}

cas::CharacterAssembly* LiveMode::bodyOf(size_t index) const {
    return index < sims_.size() ? sims_[index]->body.get() : nullptr;
}

std::optional<glm::vec3> LiveMode::headOf(size_t index) const {
    if (index >= sims_.size() || !sims_[index]->body) return std::nullopt;
    const auto& body = *sims_[index]->body;
    if (const auto head = body.joint("head")) return *head * body.scale();
    return std::nullopt;
}

nlohmann::json LiveMode::healthState() const {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& s : sims_) {
        if (s->townie) continue;
        nlohmann::json needs = nlohmann::json::object();
        for (const sim::NeedType& need : needsTuning_.needs) needs[need.id] = s->needs.value(needsTuning_, need.id);
        out.push_back({{"uid", s->uid}, {"name", s->name}, {"x", s->pos.x}, {"z", s->pos.y}, {"level", s->level}, {"action", s->action},
                       {"start", s->startMinute}, {"end", s->endMinute}, {"walking", !s->path.empty()}, {"queue", s->queue.size()},
                       {"away", s->away || s->elsewhere}, {"down", s->collapsedUntil > minute_}, {"age", s->age}, {"needs", needs}});
    }
    return out;
}

void LiveMode::setupLooks(Sim& sim, const cas::Appearance& look) {
    // Tenue de nuit : la première proposée pour son sexe et disponible à son âge ; pieds nus, sans chapeau.
    sim.dayLook = look;
    sim.profile = profileOf(look);
    sim.nightLook = look;
    sim.nightLook.shoes.clear();
    sim.nightLook.hat.clear();
    std::erase_if(sim.nightLook.accessories,   // lunettes et bijoux posés pour la nuit (la barbe reste)
                  [](const auto& entry) { return entry.first != "beard"; });
    for (const auto& n : sleepLooks_) {
        if (n.sex != look.sex) continue;
        const bool ok = (n.outfit.empty() || cas_->available("outfit", n.outfit, look.sex, look.age)) &&
                        (n.top.empty() || cas_->available("top", n.top, look.sex, look.age)) &&
                        (n.bottom.empty() || cas_->available("bottom", n.bottom, look.sex, look.age));
        if (!ok) continue;
        if (!n.outfit.empty()) {
            sim.nightLook.outfit = n.outfit;
            sim.nightLook.top.clear();
            sim.nightLook.bottom.clear();
        } else {
            sim.nightLook.outfit.clear();
            if (!n.top.empty()) sim.nightLook.top = n.top;
            if (!n.bottom.empty()) sim.nightLook.bottom = n.bottom;
        }
        break;
    }

    // Uniforme de l'école : le premier proposé pour son sexe et disponible à son âge (sinon, il garde ses habits).
    sim.schoolLook = cas::Appearance{};
    for (const auto& n : schoolLooks_) {
        if (n.sex != look.sex) continue;
        const bool ok = (n.outfit.empty() || cas_->available("outfit", n.outfit, look.sex, look.age)) &&
                        (n.top.empty() || cas_->available("top", n.top, look.sex, look.age)) &&
                        (n.bottom.empty() || cas_->available("bottom", n.bottom, look.sex, look.age)) &&
                        (n.outfit.size() + n.top.size() > 0);
        if (!ok) continue;
        sim.schoolLook = look;
        sim.schoolLook.outfit = n.outfit;
        sim.schoolLook.top = n.top;
        sim.schoolLook.bottom = n.bottom;
        if (!n.shoes.empty() && cas_->available("shoes", n.shoes, look.sex, look.age)) sim.schoolLook.shoes = n.shoes;
        sim.schoolLook.hat.clear();
        break;
    }
    dressForPlace(sim, look);  // maillot de bain prêt, tenue du lieu (sport au gym)
}

void LiveMode::ageUp(const std::string& uid) {
    // Il vient de changer d'âge (anniversaire, minuit) : son corps est refait tout de suite, sous les yeux du joueur.
    // Les vêtements qui n'existent pas à son nouvel âge sont remplacés par une tenue de son âge (enregistrée).
    Sim* sim = byUid(uid);
    if (!sim || sim->townie || sim->member >= save_["sims"].size()) return;
    nlohmann::json& member = save_["sims"][sim->member];
    cas::Appearance look = cas::Appearance::fromJson(member);
    if (look.age == sim->age) return;
    const nlohmann::json fresh = randomLook(look.sex, look.age, static_cast<unsigned>(std::hash<std::string>{}(uid)));
    // Pièce d'un emplacement ; vide s'il n'y en a pas (les sauvegardes peuvent y garder null).
    const auto piece = [](const nlohmann::json& j, const char* slot) {
        return j.contains(slot) && j[slot].is_string() ? j[slot].get<std::string>() : std::string();
    };
    for (const char* slot : {"top", "bottom", "outfit", "shoes", "hat", "hair"}) {
        const std::string id = piece(member, slot);
        if (!id.empty() && !cas_->available(slot, id, look.sex, look.age)) member[slot] = piece(fresh, slot);
    }
    if (piece(member, "outfit").empty() && piece(member, "top").empty()) {
        for (const char* slot : {"top", "bottom", "outfit", "shoes"}) member[slot] = piece(fresh, slot);
    }
    look = cas::Appearance::fromJson(member);
    sim->age = look.age;
    const auto slider = look.sliders.find("height");
    sim->height = cas_->heightCm(look.sex, look.age, slider != look.sliders.end() ? slider->second : 0.0f).value_or(160.0f) / 100.0f;
    setupLooks(*sim, look);
    sim->bare = false;
    sim->body->apply(look);
    sim->ageFx = 3.5f;          // étincelles et petite danse de joie
    sim->mood.add(emotionsTuning_, "birthday", minute_);
}

void LiveMode::addStain(const std::string& kind, glm::vec2 pos, int level, float size) {
    if (outsideLot(pos)) return;
    std::uniform_real_distribution<float> roll(0.0f, 1.0f);
    stains_.push_back({kind, pos, level, size, roll(random_) * glm::two_pi<float>(), minute_});
    if (stains_.size() > 30) stains_.erase(stains_.begin());   // les plus anciennes finissent par partir d'elles-mêmes
}

int LiveMode::cleanStains(const Sim& sim) {
    // Le tour de la pièce : les taches du même niveau à moins de 8 m (5 au plus par séance de ménage).
    int n = 0;
    std::erase_if(stains_, [&](const Stain& s) {
        if (n >= 5 || s.level != sim.level || glm::length(s.pos - sim.pos) > 8.0f) return false;
        ++n;
        return true;
    });
    return n;
}

nlohmann::json LiveMode::runtimeState() const {
    nlohmann::json out = nlohmann::json::array();
    const auto cm = [](float v) { return std::round(v * 100.0f) / 100.0f; };
    for (const auto& s : sims_) {
        if (s->townie) continue;
        nlohmann::json q = nlohmann::json::array();
        for (const Order& o : s->queue) q.push_back(o.action.empty() ? std::string("walk") : o.action);
        out.push_back({{"uid", s->uid}, {"x", cm(s->pos.x)}, {"z", cm(s->pos.y)}, {"level", s->level}, {"action", s->action},
                       {"pending", s->pendingAction}, {"queue", q}, {"posture", s->posture}, {"carrying", s->carrying},
                       {"stage", s->stage}, {"walking", s->walking}, {"away", s->away}, {"away_for", s->away ? s->awayFor : std::string()},
                       {"leaving", s->leaving}, {"elsewhere", s->elsewhere}, {"bare", s->bare}, {"in_car", s->carSeat.has_value()},
                       {"nightwear", s->inNightwear}});
    }
    return out;
}

bool LiveMode::refillNeeds(const std::string& uid) {
    Sim* sim = byUid(uid);
    if (!sim || sim->townie) return false;
    for (const sim::NeedType& need : needsTuning_.needs) sim->needs.set(needsTuning_, need.id, 100.0f);
    return true;
}

size_t LiveMode::member(size_t index) const {
    return index < sims_.size() ? sims_[index]->member : 0;
}

void LiveMode::store() {
    if (selected_ < sims_.size()) save_["active_sim"] = sims_[selected_]->uid;
    save_["lamps"][lotId_] = lampsOn_;
    save_["social"] = social_.toJson();
    nlohmann::json fridge = nlohmann::json::array();
    for (const Stored& s : stock_) fridge.push_back({{"dish", s.dish}, {"portions", s.portions}});
    save_["fridge"][lotId_] = fridge;
    nlohmann::json stains = nlohmann::json::array();
    for (const Stain& s : stains_) {
        stains.push_back({{"kind", s.kind}, {"x", s.pos.x}, {"z", s.pos.y}, {"level", s.level}, {"size", s.size}, {"rot", s.rot}, {"born", s.born}});
    }
    save_["stains"][lotId_] = stains;
    // Service à table : clients assis, commandes en cuisine, assiettes sales sur les tables.
    if (counter_ >= 0 || !tickets_.empty()) {
        nlohmann::json list = nlohmann::json::array();
        for (const ServiceTicket& t : tickets_) {
            list.push_back({{"id", t.id}, {"customer", t.customer}, {"served_by", t.servedBy}, {"dish", t.dish}, {"state", t.state},
                            {"table", t.table}, {"created", t.created}, {"ready_at", t.readyAt}, {"plate", {t.plate.x, t.plate.y, t.plate.z}},
                            {"plate_yaw", t.plateYaw}, {"seat", {t.seat.x, t.seat.y}}});
        }
        save_["service"][lotId_] = {{"next", nextTicket_}, {"tickets", list}};
    }
    nlohmann::json list = nlohmann::json::array();
    for (const auto& sim : sims_) {
        if (sim->townie) continue;  // les habitants de la ville ne sont pas sauvegardés ici (save["townies"])
        // File d'actions : la commande en route (reprise depuis la position atteinte), puis celles en attente.
        nlohmann::json queue = nlohmann::json::array();
        const auto order = [](const Order& o) {
            return o.action.empty() ? nlohmann::json{{"walk", {o.walk.x, o.walk.y}}, {"level", o.level}}
                                    : nlohmann::json{{"action", o.action}, {"furniture", o.furniture}, {"choice", o.choice}};
        };
        if (sim->action.empty() && !sim->pendingAction.empty()) {
            const int furniture = sim->pendingTarget >= 0 ? sim->pendingTarget : sim->pendingFurniture;
            queue.push_back(order({sim->pendingAction, furniture, {}, false, sim->pendingChoice}));
        } else if (sim->walking && !sim->path.empty()) {
            queue.push_back(order({std::string(), -1, sim->path.back().at, false, {}, sim->path.back().level}));
        }
        for (const Order& o : sim->queue) queue.push_back(order(o));
        list.push_back({{"uid", sim->uid},
                        {"queue", queue},
                        {"x", sim->pos.x},
                        {"z", sim->pos.y},
                        {"level", sim->level},
                        {"heading", sim->heading},
                        {"stand_x", sim->standPos.x},
                        {"stand_z", sim->standPos.y},
                        {"action", sim->action},
                        {"choice", sim->choice},
                        {"dish", sim->dish},
                        {"carrying", sim->carrying},
                        {"posture", sim->posture},
                        {"furniture", sim->furniture},
                        {"target", sim->target},
                        {"stage", sim->stage},
                        {"night", sim->forNight},
                        {"nightwear", sim->inNightwear},
                        {"slot", sim->slot},
                        {"start", sim->startMinute},
                        {"end", sim->endMinute},
                        {"wake", sim->wakeNotBefore},
                        {"collapsed_until", sim->collapsedUntil},
                        {"collapse", sim->collapse}});
    }
    save_["live"][lotId_] = list;
    // Les besoins appartiennent au personnage (pas au terrain) : enregistrés avec lui.
    for (const auto& sim : sims_) {
        // Resté ailleurs : ses besoins sont tenus par la vie de la ville (sim/WorldLife), pas réécrits d'ici.
        if (sim->member < save_["sims"].size() && !sim->elsewhere) {
            save_["sims"][sim->member]["needs"] = sim->needs.toJson(needsTuning_);
            save_["sims"][sim->member]["moodlets"] = sim->mood.toJson();
        }
    }
}

// ---------------------------------------------------------------- sièges et accessoires
float LiveMode::swingAngle(const Sim& sim) const {
    return 0.5f * std::sin(time_ * 2.3f + static_cast<float>(sim.slot) * 1.3f);  // aller-retour d'environ 2,7 s
}

glm::mat4 LiveMode::furnitureFrame(int index) const {
    const build::Furniture& f = blueprint_.furniture()[static_cast<size_t>(index)];
    const glm::vec2 center{static_cast<float>(f.x) + static_cast<float>(f.spanX()) * 0.5f,
                           static_cast<float>(f.z) + static_cast<float>(f.spanZ()) * 0.5f};
    return glm::rotate(glm::translate(glm::mat4(1.0f), world(center, kFloor + levelY(f.level))), glm::radians(-90.0f * static_cast<float>(f.rotation % 4)),
                       glm::vec3(0, 1, 0));
}

bool LiveMode::serves(int seat, int target, const std::string& mode) const {
    // Le siège sert-il ce meuble ? « adjacent » : collé contre lui et tourné vers lui (chaise à table) ;
    // « facing » : tourné vers lui à moins de 5 m (canapé face à la télé).
    const auto& items = blueprint_.furniture();
    const build::Furniture& s = items[static_cast<size_t>(seat)];
    const build::Furniture& t = items[static_cast<size_t>(target)];
    // Seulement les sièges faits pour ça (pas de télé depuis les toilettes, pas de repas sur la chaise de bureau).
    const build::FurnitureType* seatType = catalog_.find(s.id);
    if (!seatType || std::ranges::find(seatType->serves, mode) == seatType->serves.end()) return false;
    const glm::mat4 seatFrame = furnitureFrame(seat);
    const glm::mat4 targetFrame = furnitureFrame(target);
    const glm::vec2 toTarget = glm::vec2(targetFrame[3].x, targetFrame[3].z) - glm::vec2(seatFrame[3].x, seatFrame[3].z);
    const float distance = glm::length(toTarget);
    if (distance < 1e-3f) return false;
    const float alignment = glm::dot(glm::normalize(glm::vec2(seatFrame[2].x, seatFrame[2].z)), toTarget / distance);
    if (mode == "facing") return distance <= 5.0f && alignment >= 0.6f;
    const bool touches = s.x <= t.x + t.spanX() && t.x <= s.x + s.spanX() && s.z <= t.z + t.spanZ() && t.z <= s.z + s.spanZ();
    return touches && alignment >= 0.3f;
}

int LiveMode::targetFor(int seat, const std::string& action) const {
    // Depuis un siège : le meuble qui propose cette action et que ce siège sert (la table la plus proche).
    const Interaction* in = interactions_.find(action);
    if (!in || in->seat.empty()) return -1;
    const auto& items = blueprint_.furniture();
    int best = -1;
    float nearest = 1e9f;
    for (size_t i = 0; i < items.size(); ++i) {
        if (static_cast<int>(i) == seat) continue;
        const auto* type = catalog_.find(items[i].id);
        if (!type || std::ranges::find(type->actions, action) == type->actions.end()) continue;
        if (!serves(seat, static_cast<int>(i), in->seat)) continue;
        const glm::vec3 a = furnitureFrame(seat)[3];
        const glm::vec3 b = furnitureFrame(static_cast<int>(i))[3];
        if (const float d = glm::distance(a, b); d < nearest) {
            nearest = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

int LiveMode::seatFor(int target, const std::string& mode, const build::Cell& from) const {
    const auto& items = blueprint_.furniture();
    const glm::mat4 targetFrame = furnitureFrame(target);
    const glm::vec2 targetCenter{targetFrame[3].x, targetFrame[3].z};
    const build::Furniture& t = items[static_cast<size_t>(target)];
    int best = -1;
    float bestScore = 1e9f;
    for (size_t i = 0; i < items.size(); ++i) {
        const auto* type = catalog_.find(items[i].id);
        if (static_cast<int>(i) == target || !type || type->seatHeight <= 0.0f) continue;
        bool taken = false;  // siège déjà occupé
        for (const auto& sim : sims_) taken |= sim->furniture == static_cast<int>(i) || sim->pendingFurniture == static_cast<int>(i);
        if (taken) continue;
        const glm::mat4 frame = furnitureFrame(static_cast<int>(i));
        const glm::vec2 center{frame[3].x, frame[3].z};
        const glm::vec2 facing = glm::normalize(glm::vec2(frame[2].x, frame[2].z));  // l'avant du siège (+Z local)
        const glm::vec2 toTarget = targetCenter - center;
        const float distance = glm::length(toTarget);
        if (distance < 1e-3f) continue;
        const float alignment = glm::dot(facing, toTarget / distance);
        if (mode == "facing") {
            if (distance > 5.0f || alignment < 0.6f) continue;
        } else {
            // contre le meuble : emprises qui se touchent, siège tourné vers lui
            const build::Furniture& f = items[i];
            const bool touches = f.x <= t.x + t.spanX() && t.x <= f.x + f.spanX() && f.z <= t.z + t.spanZ() && t.z <= f.z + f.spanZ();
            if (!touches || alignment < 0.3f) continue;
        }
        const auto spot = nav_->approach(static_cast<int>(i), from);
        if (!spot) continue;
        const float score = distance + 0.3f * glm::length(glm::vec2(spot->x - from.x, spot->z - from.z)) + (spot->level != from.level ? 6.0f : 0.0f);
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void LiveMode::buildPropMeshes() {
    {
        ColorMeshBuilder b;  // ballon de foot : blanc, quelques pièces sombres
        b.sphere({0.0f, 0.0f, 0.0f}, 0.11f, {0.97f, 0.97f, 0.97f, 1.0f}, 8, 12);
        for (int k = 0; k < 6; ++k) {
            const float a = static_cast<float>(k) * 1.0472f;
            b.sphere({0.085f * std::cos(a), 0.05f * ((k % 2) ? 1.0f : -1.0f), 0.085f * std::sin(a)}, 0.035f, {0.15f, 0.15f, 0.18f, 1.0f}, 4, 6);
        }
        ballMesh_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {
        // Balançoire : siège rouge et ses deux cordes, pendus à la traverse (2,2 m) ; repère : milieu du siège au sol.
        ColorMeshBuilder b;
        b.box({-0.25f, 0.40f, -0.1f}, {0.25f, 0.44f, 0.1f}, {0.85f, 0.34f, 0.29f, 1.0f});
        for (const float x : {-0.2f, 0.2f}) b.box({x - 0.01f, 0.44f, -0.01f}, {x + 0.01f, 2.2f, 0.01f}, {0.86f, 0.78f, 0.62f, 1.0f});
        swingSeat_ = std::make_unique<ColorMesh>(scene_, b);
    }
    // Image de l'écran de télé (un paysage pastel) : couleurs pleines, non éclairées, comme un écran allumé.
    {
        ColorMeshBuilder b;
        const glm::vec4 skyTop{0.55f, 0.72f, 0.95f, 1.0f};
        const glm::vec4 skyLow{0.98f, 0.80f, 0.85f, 1.0f};
        const glm::vec4 grass{0.55f, 0.82f, 0.55f, 1.0f};
        const float w = 0.57f;
        b.quad({-w, 0.69f, 0.0f}, {w, 0.69f, 0.0f}, {w, 0.92f, 0.0f}, {-w, 0.92f, 0.0f}, grass);
        b.quad({-w, 0.92f, 0.0f}, {w, 0.92f, 0.0f}, {w, 1.30f, 0.0f}, {-w, 1.30f, 0.0f}, skyLow);
        b.quad({-w, 1.12f, 0.0f}, {w, 1.12f, 0.0f}, {w, 1.30f, 0.0f}, {-w, 1.30f, 0.0f}, skyTop);
        b.verticalRing({0.25f, 1.12f, 0.001f}, 0.0f, 0.08f, {1.0f, 0.93f, 0.55f, 1.0f}, 20);  // soleil
        b.quad({-0.35f, 0.80f, 0.001f}, {-0.05f, 0.80f, 0.001f}, {-0.12f, 1.02f, 0.001f}, {-0.28f, 1.02f, 0.001f},
               {0.78f, 0.62f, 0.90f, 1.0f});  // une maison au loin
        tvImage_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // assiette garnie
        ColorMeshBuilder b;
        b.cylinder({0.0f, 0.0f, 0.0f}, 0.13f, 0.015f, {0.99f, 0.98f, 0.96f, 1.0f}, 16);
        b.sphere({-0.04f, 0.035f, 0.02f}, 0.045f, {0.95f, 0.78f, 0.42f, 1.0f}, 4, 8);   // riz
        b.sphere({0.04f, 0.035f, -0.01f}, 0.04f, {0.85f, 0.45f, 0.35f, 1.0f}, 4, 8);    // poisson grillé
        b.sphere({0.01f, 0.03f, 0.06f}, 0.03f, {0.45f, 0.72f, 0.40f, 1.0f}, 4, 8);      // légumes
        b.box({0.15f, 0.0f, -0.08f}, {0.17f, 0.012f, 0.08f}, {0.80f, 0.79f, 0.82f, 1.0f}); // fourchette
        plate_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // poêle sur le feu, avec de quoi cuisiner
        ColorMeshBuilder b;
        b.cylinder({0.0f, 0.0f, 0.0f}, 0.12f, 0.04f, {0.29f, 0.25f, 0.32f, 1.0f}, 16);
        b.box({0.11f, 0.02f, -0.015f}, {0.30f, 0.04f, 0.015f}, {0.29f, 0.25f, 0.32f, 1.0f});
        b.sphere({-0.03f, 0.05f, 0.02f}, 0.035f, {0.96f, 0.70f, 0.40f, 1.0f}, 4, 8);
        b.sphere({0.04f, 0.05f, -0.02f}, 0.03f, {0.85f, 0.40f, 0.35f, 1.0f}, 4, 8);
        pan_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // ride à la surface de l'eau : anneau mince de rayon 1 (mis à l'échelle)
        ColorMeshBuilder b;
        constexpr int kSegments = 40;
        for (int k = 0; k < kSegments; ++k) {
            const float a0 = glm::two_pi<float>() * static_cast<float>(k) / kSegments;
            const float a1 = glm::two_pi<float>() * static_cast<float>(k + 1) / kSegments;
            const auto at = [](float a, float r) { return glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r); };
            b.quad(at(a0, 0.9f), at(a1, 0.9f), at(a1, 1.0f), at(a0, 1.0f), glm::vec4(1.0f));
        }
        ripple_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // bouffée de vapeur
        ColorMeshBuilder b;
        b.sphere({0.0f, 0.0f, 0.0f}, 0.06f, {1.0f, 1.0f, 1.0f, 1.0f}, 5, 10);
        steam_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // trait d'eau : fin et allongé (la vitesse de chute l'étire)
        ColorMeshBuilder b;
        b.box({-0.004f, 0.0f, -0.004f}, {0.004f, 0.16f, 0.004f}, glm::vec4(1.0f));
        drop_ = std::make_unique<ColorMesh>(scene_, b);
    }
    {   // flaque (accident) : disque très plat aux bords irréguliers
        ColorMeshBuilder b;
        constexpr int kSegments = 18;
        for (int i = 0; i < kSegments; ++i) {
            const float a0 = static_cast<float>(i) / kSegments * glm::two_pi<float>();
            const float a1 = static_cast<float>(i + 1) / kSegments * glm::two_pi<float>();
            const float r0 = 0.32f + 0.06f * std::sin(a0 * 3.0f);
            const float r1 = 0.32f + 0.06f * std::sin(a1 * 3.0f);
            b.quad({0.0f, 0.0f, 0.0f}, {std::cos(a1) * r1, 0.0f, std::sin(a1) * r1}, {std::cos(a0) * r0, 0.0f, std::sin(a0) * r0},
                   {0.0f, 0.0f, 0.0f}, glm::vec4(1.0f));
        }
        puddle_ = std::make_unique<ColorMesh>(scene_, b);
    }
}

std::vector<LiveMode::Prop> LiveMode::props() const {
    std::vector<Prop> out;
    for (const auto& p : save_.value("parcels", nlohmann::json::array())) {
        if (p.value("picked", false) || p.value("stored", false)) continue;
        if (const SkinnedModel* bag = foodModel("delivery_bag")) {
            out.push_back({nullptr, glm::translate(glm::mat4(1.0f), world(glm::vec2(p.value("x", 0), p.value("z", 0)) + 0.5f, kFloor)), glm::vec4(1.0f), bag});
        }
    }
    if (!tvImage_) return out;
    if (hasBall_ && ballMesh_) out.push_back({ballMesh_.get(), glm::translate(glm::mat4(1.0f), ball_.pos), glm::vec4(1.0f)});
    const auto& items = blueprint_.furniture();
    // Balançoires : chaque siège pend à la traverse ; il se balance avec l'enfant assis (même mouvement), sinon il
    // remue à peine.
    for (size_t i = 0; i < items.size() && swingSeat_; ++i) {
        if (items[i].id != "swing_set") continue;
        const build::FurnitureType* type = catalog_.find(items[i].id);
        if (!type) continue;
        const glm::mat4 frame = furnitureFrame(static_cast<int>(i));
        for (size_t slot = 0; slot < type->places.size(); ++slot) {
            float angle = 0.04f * std::sin(time_ * 1.1f + static_cast<float>(slot) * 2.0f);
            for (const auto& s : sims_) {
                if (s->furniture == static_cast<int>(i) && s->slot == static_cast<int>(slot) && s->action == "swing" &&
                    s->posture == "sit") {
                    angle = swingAngle(*s);
                }
            }
            glm::mat4 m = glm::translate(frame, glm::vec3(type->places[slot], 2.2f, 0.0f));
            m = glm::translate(glm::rotate(m, angle, glm::vec3(1, 0, 0)), glm::vec3(0.0f, -2.2f, 0.0f));
            out.push_back({swingSeat_.get(), m, glm::vec4(1.0f)});
        }
    }
    // Taches au sol : disques irréguliers très plats, juste au-dessus du sol, teinte de la matière renversée.
    for (size_t i = 0; i < stains_.size() && puddle_; ++i) {
        const Stain& s = stains_[i];
        const glm::vec4 color = s.kind == "grease" ? glm::vec4(0.26f, 0.2f, 0.12f, 0.42f)
                                : s.kind == "water" ? glm::vec4(0.72f, 0.66f, 0.36f, 0.32f)
                                                    : glm::vec4(0.5f, 0.28f, 0.1f, 0.5f);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), world(s.pos, kFloor + levelY(s.level) + 0.003f + 0.0002f * static_cast<float>(i % 8)));
        m = glm::rotate(m, s.rot, glm::vec3(0, 1, 0));
        out.push_back({puddle_.get(), glm::scale(m, glm::vec3(s.size / 0.32f, 1.0f, s.size / 0.32f * 0.8f)), color});
    }
    // Flaques des accidents (s'effacent avec le temps).
    for (const Puddle& p : puddles_) {
        if (p.until <= minute_ || !puddle_) continue;
        out.push_back({puddle_.get(), glm::translate(glm::mat4(1.0f), world(p.pos, kFloor + levelY(p.level) + 0.004f)), glm::vec4(0.82f, 0.9f, 0.86f, 0.45f)});
    }
    for (const auto& simPtr : sims_) {
        const Sim& sim = *simPtr;
        if (sim.away) continue;
        // Hygiène au plus bas : un petit nuage verdâtre flotte au-dessus de lui.
        if (sim.needs.value(needsTuning_, "hygiene") < interactions_.social.smelly && steam_) {
            const glm::mat4 model = transformOf(sim);
            const glm::vec3 head = glm::vec3(model[3]) + glm::vec3(0.0f, sim.collapsedUntil > 0 ? 0.45f : sim.height + 0.15f, 0.0f);
            for (int k = 0; k < 3; ++k) {
                const float phase = std::fmod(time_ * 0.5f + static_cast<float>(k) / 3.0f, 1.0f);
                const glm::vec3 p = head + glm::vec3(0.12f * std::sin(phase * 6.0f + static_cast<float>(k) * 2.0f), phase * 0.4f,
                                                     0.12f * std::cos(phase * 5.0f + static_cast<float>(k)));
                out.push_back({steam_.get(), glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(0.7f + phase)),
                               glm::vec4(0.62f, 0.74f, 0.36f, 0.5f * (1.0f - phase))});
            }
        }
        // Il vient de grandir : une spirale d'étincelles dorées monte autour de lui.
        if (sim.ageFx > 0.0f && steam_) {
            const glm::vec3 feet = glm::vec3(transformOf(sim)[3]);
            const float fade = std::min(1.0f, sim.ageFx / 1.5f);
            for (int k = 0; k < 14; ++k) {
                const float t = std::fmod(time_ * 0.8f + static_cast<float>(k) / 14.0f, 1.0f);
                const float a = t * 12.0f + static_cast<float>(k) * 0.45f;
                const glm::vec3 p = feet + glm::vec3(0.42f * std::cos(a), t * (sim.height + 0.3f), 0.42f * std::sin(a));
                out.push_back({steam_.get(), glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(0.25f)),
                               glm::vec4(1.0f, 0.86f, 0.45f, 0.85f * fade * (1.0f - t * 0.6f))});
            }
        }
        // Objet tenu (outil, fourchette, téléphone, verre, assiette, bébé...) : exactement là où updateGrip l'a placé,
        // dans la paume ou entre les mains, là où les doigts se sont refermés dessus.
        if (const auto held = heldTransform(sim)) {
            out.push_back({nullptr, *held, glm::vec4(1.0f), sim.heldModel});
        }
        // Piscine : éclaboussure au plongeon et à la sortie, rides et sillage autour du nageur.
        if (ripple_ && steam_) {
            const float surface = kFloor + kPoolSurface + 0.008f;
            if (const float t = time_ - sim.splashAt; t >= 0.0f && t < 1.3f) {
                const float fade = 1.0f - t / 1.3f;
                for (int k = 0; k < 16; ++k) {
                    const float a = glm::two_pi<float>() * static_cast<float>(k) / 16.0f + static_cast<float>(k % 3) * 0.4f;
                    const float speed = 0.6f + 0.35f * static_cast<float>((k * 7) % 5) / 4.0f;
                    const float rise = 2.6f + 0.8f * static_cast<float>((k * 3) % 4) / 3.0f;
                    const glm::vec2 p = sim.splashPos + glm::vec2(std::cos(a), std::sin(a)) * speed * t;
                    const float y = surface + std::max(0.0f, rise * t - 4.9f * t * t);
                    out.push_back({steam_.get(), glm::scale(glm::translate(glm::mat4(1.0f), world(p, y)), glm::vec3(0.55f)),
                                   glm::vec4(0.94f, 0.98f, 1.0f, 0.85f * fade)});
                }
                const float r = 0.3f + 2.2f * t;
                out.push_back({ripple_.get(), glm::scale(glm::translate(glm::mat4(1.0f), world(sim.splashPos, surface)), glm::vec3(r, 1.0f, r)),
                               glm::vec4(1.0f, 1.0f, 1.0f, 0.7f * fade)});
            }
            if (sim.posture == "swim" && sim.stage == "swim") {
                for (int k = 0; k < 3; ++k) {  // rides qui s'élargissent autour de lui
                    const float phase = std::fmod(time_ * 0.8f + static_cast<float>(k) / 3.0f, 1.0f);
                    const float r = 0.35f + phase * 1.2f;
                    out.push_back({ripple_.get(), glm::scale(glm::translate(glm::mat4(1.0f), world(sim.swimPos, surface)), glm::vec3(r, 1.0f, r)),
                                   glm::vec4(1.0f, 1.0f, 1.0f, 0.5f * (1.0f - phase))});
                }
                const glm::vec2 back{-std::sin(sim.heading), -std::cos(sim.heading)};  // derrière lui : le sillage
                for (int k = 0; k < 6; ++k) {
                    const float phase = std::fmod(time_ * 1.6f + static_cast<float>(k) / 6.0f, 1.0f);
                    const glm::vec2 p = sim.swimPos + back * (0.35f + phase * 1.1f) +
                                        glm::vec2(back.y, -back.x) * 0.18f * std::sin(static_cast<float>(k) * 2.1f + time_ * 3.0f);
                    out.push_back({steam_.get(), glm::scale(glm::translate(glm::mat4(1.0f), world(p, surface)), glm::vec3(1.2f + phase, 0.25f, 1.2f + phase)),
                                   glm::vec4(1.0f, 1.0f, 1.0f, 0.6f * (1.0f - phase))});
                }
            }
        }
        if (sim.action.empty()) continue;
        // Douche : l'eau tombe du pommeau sur lui (traits qui tombent en boucle), un peu de vapeur au-dessus.
        if (const Interaction* in = interactions_.find(sim.action); in && in->water == "tap" && !waterCut_ && drop_ && sim.furniture >= 0 && sim.stage.empty()) {
            // Robinet : un mince filet d'eau au-dessus de la cuve (fond du meuble), qui tombe en continu.
            const glm::mat4 frame = furnitureFrame(sim.furniture);
            const glm::vec3 tap = glm::vec3(frame * glm::vec4(0.0f, 1.08f, -0.14f, 1.0f));
            for (int k = 0; k < 10; ++k) {
                const float fall = std::fmod(time_ * 3.2f + static_cast<float>(k) * 0.1f, 1.0f);
                const glm::vec3 p = tap + glm::vec3(0.006f * std::sin(static_cast<float>(k) * 2.4f), -fall * 0.26f, 0.0f);
                out.push_back({drop_.get(), glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(1.4f, 0.5f, 1.4f)),
                               glm::vec4(0.78f, 0.9f, 1.0f, 0.7f)});
            }
        }
        if (const Interaction* in = interactions_.find(sim.action); in && in->water == "shower" && !waterCut_ && drop_ && steam_ && sim.furniture >= 0) {
            glm::vec3 head = glm::vec3(furnitureFrame(sim.furniture)[3]) + glm::vec3(0.0f, 2.0f, 0.0f);  // pommeau
            if (sim.stand >= 0) {  // cabine : le pommeau au-dessus de lui, un peu devant (contre le mur)
                const glm::vec3 s = standOf(sim);
                head = world(glm::vec2(s.x, s.y) + glm::vec2(std::sin(s.z), std::cos(s.z)) * 0.25f, kFloor + 2.0f);
            }
            constexpr int kDrops = 46;
            for (int k = 0; k < kDrops; ++k) {
                const float a = static_cast<float>(k) * 2.39996f;              // angle d'or : répartis dans le jet
                const float r = 0.05f + 0.2f * std::sqrt(static_cast<float>(k) / kDrops);
                const float fall = std::fmod(time_ * 2.6f + static_cast<float>(k) * 0.137f, 1.0f);
                const glm::vec3 p = head + glm::vec3(std::cos(a) * r * (0.6f + fall), -fall * 2.0f, std::sin(a) * r * (0.6f + fall));
                out.push_back({drop_.get(), glm::translate(glm::mat4(1.0f), p), glm::vec4(0.78f, 0.9f, 1.0f, 0.55f * (1.0f - fall * 0.6f))});
            }
            for (int k = 0; k < 3; ++k) {  // vapeur chaude
                const float phase = std::fmod(time_ * 0.25f + static_cast<float>(k) / 3.0f, 1.0f);
                const glm::vec3 p = head + glm::vec3(0.15f * std::sin(static_cast<float>(k) * 2.1f + phase * 3.0f), -0.4f + phase * 0.5f,
                                                     0.15f * std::cos(static_cast<float>(k) * 1.7f));
                out.push_back({steam_.get(), glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(2.2f + phase * 2.0f)),
                               glm::vec4(1.0f, 1.0f, 1.0f, 0.22f * (1.0f - phase))});
            }
        }
        // Arrosoir : un filet d'eau sort de la pomme quand il verse et retombe sur la plante.
        if (const Interaction* in = interactions_.find(sim.action); in && in->prop == "watering_can" && drop_ && sim.heldModel) {
            const float pour = wateringPour(time_ + static_cast<float>(sim.uid.size()) * 0.37f);
            if (const auto can = heldTransform(sim); can && pour > 0.6f) {
                const glm::mat4 model = transformOf(sim);
                const glm::vec3 ahead = glm::normalize(glm::vec3(model[2].x, 0.0f, model[2].z));
                const float flow = (pour - 0.6f) / 0.4f;
                const glm::vec3 rose = glm::vec3(*can * glm::vec4(0.0f, -0.06f, -0.36f, 1.0f));  // bout de la pomme
                const glm::vec3 side{ahead.z, 0.0f, -ahead.x};
                const float ground = model[3].y + 0.02f;
                for (int k = 0; k < 18; ++k) {
                    const float u = std::fmod(time_ * 2.2f + static_cast<float>(k) * 0.0557f, 1.0f);
                    const float spread = 0.035f * std::sin(static_cast<float>(k) * 2.4f) * (0.4f + u);  // la pomme disperse
                    const glm::vec3 q = rose + ahead * (0.16f * u) + side * spread + glm::vec3(0.0f, -0.12f * u - 0.6f * u * u, 0.0f);
                    if (q.y < ground) continue;
                    out.push_back({drop_.get(), glm::scale(glm::translate(glm::mat4(1.0f), q), glm::vec3(0.9f, 0.55f, 0.9f)),
                                   glm::vec4(0.78f, 0.9f, 1.0f, 0.65f * flow)});
                }
            }
        }
        const int used = sim.target >= 0 ? sim.target : sim.furniture;
        if (used < 0 || used >= static_cast<int>(items.size())) continue;
        const std::string& id = items[static_cast<size_t>(used)].id;
        const glm::mat4 frame = furnitureFrame(used);
        const build::FurnitureType* usedType = catalog_.find(id);
        if (sim.action == "watch_tv" && usedType && usedType->screen.z > 0.0f) {
            // Écran allumé, légère variation de luminosité (l'image bouge). L'image (dessinée pour une dalle de
            // 1,14 × 0,61 m, de 0,69 à 1,30 m) est mise à la taille de l'écran de cette télé (catalogue : screen).
            const glm::vec4 s = usedType->screen;
            const float flicker = 0.92f + 0.08f * std::sin(time_ * 0.35f) * std::sin(time_ * 0.11f);
            glm::mat4 m = glm::translate(frame, glm::vec3(0.0f, s.x, -s.w));
            m = glm::scale(m, glm::vec3(s.z / 0.57f, (s.y - s.x) / 0.61f, 1.0f));
            m = glm::translate(m, glm::vec3(0.0f, -0.69f, 0.0f));
            out.push_back({tvImage_.get(), m, glm::vec4(flicker, flicker, flicker, 1.0f)});
        } else if (const auto plate = mealPlace(sim); plate) {
            const glm::mat4 place = glm::translate(glm::mat4(1.0f), plate->first);
            // Le plat qu'il a cuisiné (modèle 3D), sinon une assiette garnie simple.
            if (const SkinnedModel* meal = foodModel(sim.dish)) {
                out.push_back({nullptr, glm::rotate(place, plate->second, glm::vec3(0, 1, 0)), glm::vec4(1.0f), meal});
            } else {
                out.push_back({plate_.get(), place, glm::vec4(1.0f)});
            }
        } else if ((sim.action == "cook" || sim.action == "prepare_food") && usedType &&
                   std::ranges::find(usedType->actions, "cook") != usedType->actions.end()) {
            // Toute cuisinière (gamme comprise) : feux de devant à x = ±0,17 m, grilles à 0,92 m.
            // La marmite sur le feu ; vers la fin de la cuisson, le plat fini apparaît à côté.
            out.push_back({pan_.get(), glm::translate(frame, kPot), glm::vec4(1.0f)});
            const long long total = std::max(1LL, sim.endMinute - sim.startMinute);
            if (const SkinnedModel* meal = foodModel(sim.choice); meal && minute_ - sim.startMinute > total * 7 / 10) {
                out.push_back({nullptr, glm::translate(frame, glm::vec3(0.17f, 0.92f, 0.08f)), glm::vec4(1.0f), meal});
            }
            for (int k = 0; k < 3; ++k) {  // vapeur qui monte de la marmite et se dissipe
                const float phase = std::fmod(time_ * 0.6f + static_cast<float>(k) / 3.0f, 1.0f);
                const glm::mat4 puff = glm::scale(glm::translate(frame, glm::vec3(0.17f + 0.04f * std::sin(phase * 6.0f + static_cast<float>(k)),
                                                                                  1.12f + phase * 0.55f, -0.02f)),
                                                  glm::vec3(0.6f + phase * 1.4f));
                out.push_back({steam_.get(), puff, glm::vec4(1.0f, 1.0f, 1.0f, 0.55f * (1.0f - phase))});
            }
        }
    }
    serviceProps(out);   // assiettes prêtes sur le comptoir, assiettes sales sur les tables
    return out;
}

void LiveMode::loadSeatFits(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) return;  // pas de capture de mouvement : placement assis de repli (seat_z du meuble)
    const auto doc = nlohmann::json::parse(in, nullptr, false);
    if (!doc.is_object()) {
        AFL_WARN("Mesures des animations illisibles : {}", file.string());
        return;
    }
    for (const auto& [name, clip] : doc.items()) {
        if (const float speed = clip.value("speed", 0.0f); speed > 0.0f) clipSpeeds_[name] = speed;
        if (const auto o = clip.find("offset"); o != clip.end() && o->is_array() && o->size() == 2) {
            clipOffsets_[name] = glm::vec2((*o)[0].get<float>(), (*o)[1].get<float>());
        }
        if (clip.contains("lie")) {
            const auto& l = clip["lie"];
            lieFits_[name] = {l.value("below", 0.0f), l.value("crown", 0.0f), l.value("toward", 1)};
        }
        if (!clip.contains("seat")) continue;
        seatFits_[name] = {clip["seat"].value("below", 0.0f), clip["seat"].value("back", 0.0f)};
    }
}

const LiveMode::SleepLook* LiveMode::fittingLook(const std::vector<SleepLook>& looks, const cas::Appearance& look,
                                                 size_t seed) const {
    // La première tenue proposée pour son sexe dont toutes les pièces existent à son âge (top="-" : torse nu) ; avec un
    // seed, une des tenues qui vont (chacun son maillot, toujours le même).
    std::vector<const SleepLook*> fitting;
    for (const auto& n : looks) {
        if (n.sex != look.sex) continue;
        const bool ok = (n.outfit.empty() || cas_->available("outfit", n.outfit, look.sex, look.age)) &&
                        (n.top.empty() || n.top == "-" || cas_->available("top", n.top, look.sex, look.age)) &&
                        (n.bottom.empty() || cas_->available("bottom", n.bottom, look.sex, look.age));
        if (ok && seed == 0) return &n;
        if (ok) fitting.push_back(&n);
    }
    return fitting.empty() ? nullptr : fitting[seed % fitting.size()];
}

void LiveMode::dressForPlace(Sim& sim, const cas::Appearance& look) {
    // Maillot de bain : pieds nus, sans chapeau ni lunettes.
    sim.swimLook = look;
    sim.swimLook.shoes.clear();
    sim.swimLook.hat.clear();
    sim.swimLook.accessories.erase("glasses");
    const size_t seed = std::hash<std::string>{}(look.firstName + "|" + look.skin) | 1;  // jamais 0
    if (const SleepLook* n = fittingLook(swimLooks_, look, seed)) {
        sim.swimLook.outfit = n->outfit;
        sim.swimLook.top = n->top == "-" ? std::string() : n->top;
        sim.swimLook.bottom = n->bottom;
    }
    // Tenue du lieu (tenue de sport au gym...) : portée pendant toute la visite, à la place des habits du jour ; les
    // vêtements du personnage ne changent pas (il les retrouve en partant).
    if (const auto place = placeLooks_.find(lotId_); place != placeLooks_.end()) {
        if (const SleepLook* n = fittingLook(place->second, look)) {
            cas::Appearance dressed = look;
            dressed.outfit = n->outfit;
            dressed.top = n->top == "-" ? std::string() : n->top;
            dressed.bottom = n->bottom;
            if (!n->shoes.empty() && cas_->available("shoes", n->shoes, look.sex, look.age)) dressed.shoes = n->shoes;
            dressed.hat.clear();
            sim.dayLook = dressed;
            sim.body->apply(dressed);
        }
    }
}

void LiveMode::undress(Sim& sim, bool bottomOnly) {
    cas::Appearance bare = sim.dayLook;
    bare.outfit.clear();  // tenue d'une pièce (robe, combinaison) : retirée dans les deux cas
    bare.bottom.clear();
    if (!bottomOnly) {
        bare.top.clear();
        bare.shoes.clear();
        bare.hat.clear();
    }
    sim.body->apply(bare);
    sim.bare = true;
}

std::vector<std::vector<glm::vec3>> LiveMode::censorZones() const {
    std::vector<std::vector<glm::vec3>> zones;
    for (const auto& simPtr : sims_) {
        const Sim& sim = *simPtr;
        const Interaction* in = interactions_.find(sim.action);
        if (!in || !in->censor) continue;
        // Du buste à mi-cuisses, d'après les os de la pose affichée : la zone suit le corps (debout, assis, couché).
        const glm::mat4 model = transformOf(sim);
        const auto at = [&](const char* name) { return sim.body->joint(name); };
        const auto pelvis = at("pelvis");
        const auto chest = at("spine_03");
        if (!pelvis || !chest) continue;
        std::vector<glm::vec3> points{glm::vec3(model * glm::vec4(*pelvis, 1.0f)), glm::vec3(model * glm::vec4(*chest, 1.0f))};
        for (const char* knee : {"calf_l", "calf_r"}) {
            if (const auto k = at(knee)) points.emplace_back(model * glm::vec4((*pelvis + *k) * 0.5f, 1.0f));
        }
        zones.push_back(std::move(points));
    }
    return zones;
}

bool LiveMode::lyingCaptured(const Sim& sim) const {
    return lieFits_.contains(sim.body->variantOf("Sleep"));
}

std::optional<std::pair<glm::vec3, float>> LiveMode::mealPlace(const Sim& sim) const {
    // Assiette sur le plateau, devant le siège : le point de la table le plus proche du mangeur, à 32 cm des bords de
    // l'emprise (le plateau est un peu plus petit que ses cases ; l'assiette fait 13 cm de rayon).
    const auto& items = blueprint_.furniture();
    const int used = sim.target >= 0 ? sim.target : sim.furniture;
    if (sim.action != "eat" || used < 0 || used >= static_cast<int>(items.size()) || sim.furniture == used) return std::nullopt;
    const build::Furniture& table = items[static_cast<size_t>(used)];
    // Toute table où l'on mange (gamme comprise) : plateau à 0,76 m.
    const build::FurnitureType* tableType = catalog_.find(table.id);
    if (!tableType || std::ranges::find(tableType->actions, "eat") == tableType->actions.end()) return std::nullopt;
    const glm::mat4 seat = furnitureFrame(sim.furniture);
    const glm::mat4 frame = furnitureFrame(used);
    const glm::vec2 s{seat[3].x, seat[3].z};
    const glm::vec2 t{frame[3].x, frame[3].z};
    const glm::vec2 half{static_cast<float>(table.spanX()) * 0.5f - 0.32f, static_cast<float>(table.spanZ()) * 0.5f - 0.32f};
    const glm::vec2 p = t + glm::clamp(s - t, -glm::max(half, glm::vec2(0.0f)), glm::max(half, glm::vec2(0.0f)));
    const glm::vec2 dir = glm::length(t - s) > 1e-3f ? glm::normalize(t - s) : glm::vec2(0.0f, 1.0f);
    // Hauteur du plateau au-dessus du sol de SON niveau (table à l étage : terrasse du bar).
    return std::pair{glm::vec3(p.x, frame[3].y + 0.775f, p.y), std::atan2(dir.x, dir.y)};
}


std::optional<glm::vec3> LiveMode::handTarget(const Sim& sim) const {
    if (!sim.stage.empty() || sim.furniture < 0) return std::nullopt;
    const glm::mat4 toModel = glm::inverse(transformOf(sim));
    const auto local = [&](const glm::vec3& w) { return glm::vec3(toModel * glm::vec4(w, 1.0f)); };
    const float t = time_ + static_cast<float>(sim.uid.size()) * 0.37f;  // chacun à son rythme
    if (sim.action == "cook") {
        // Il remue : la main décrit un petit cercle au-dessus de la marmite, la cuillère plonge dedans.
        const int stove = sim.target >= 0 ? sim.target : sim.furniture;
        const build::FurnitureType* stoveType = catalog_.find(blueprint_.furniture()[static_cast<size_t>(stove)].id);
        if (!stoveType || std::ranges::find(stoveType->actions, "cook") == stoveType->actions.end()) return std::nullopt;
        const float a = t * glm::two_pi<float>() / 1.6f;
        const glm::vec3 pot = glm::vec3(furnitureFrame(stove) * glm::vec4(kStir + glm::vec3(0.0f, kStirAbove, 0.0f), 1.0f));
        return local(pot + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * kStirRadius);
    }
    if (sim.action == "water") {
        // Il tend l'arrosoir devant lui, un peu à sa droite (+X : sa gauche), et le lève un peu en versant.
        const auto chest = sim.body->joint("spine_03");
        if (!chest) return std::nullopt;
        const float pour = wateringPour(t);
        return *chest + glm::vec3(-0.16f, -0.14f + 0.08f * pour, 0.34f + 0.06f * pour);
    }
    if (sim.action == "eat") {
        // Une bouchée toutes les 4,5 s : la fourchette pique dans l'assiette, monte à la bouche, redescend.
        const auto plate = mealPlace(sim);
        const auto head = sim.body->joint("head");
        if (!plate || !head) return std::nullopt;
        const glm::vec3 dish = local(plate->first + glm::vec3(0.0f, kForkAbove, 0.0f));
        const glm::vec3 mouth = *head + glm::vec3(-0.03f, -0.06f, 0.16f);  // devant le menton (+Z : devant lui)
        const float u = std::fmod(t / 4.5f, 1.0f);
        const auto ease = [](float x) {
            x = std::clamp(x, 0.0f, 1.0f);
            return x * x * (3.0f - 2.0f * x);
        };
        float k = 0.0f;  // 0 : assiette ; 1 : bouche
        if (u < 0.35f) k = 0.0f;
        else if (u < 0.55f) k = ease((u - 0.35f) / 0.2f);
        else if (u < 0.7f) k = 1.0f;
        else if (u < 0.9f) k = 1.0f - ease((u - 0.7f) / 0.2f);
        const float scoop = u < 0.35f ? std::sin(u / 0.35f * glm::pi<float>()) * 0.03f : 0.0f;  // il pique
        return glm::mix(dish + glm::vec3(0.0f, -scoop, 0.0f), mouth, k);
    }
    return std::nullopt;
}

void LiveMode::updateGrip(Sim& sim, float dt) {
    // L'objet tenu est placé ici, avant l'animation du corps, d'après la pose de l'image précédente (placeHeld,
    // live/HeldProps) : ses formes de contact vont aux mains (les doigts s'arrêtent à sa surface) et props() le dessine
    // exactement là. Tout est calculé dans le repère du personnage en mètres (sans son échelle : un objet garde sa taille
    // dans la main d'un enfant).
    sim.heldModel = nullptr;
    const float units = 1.0f / std::max(sim.body->scale(), 0.05f);  // mètres -> unités du squelette
    std::array<std::vector<HandContact>, 2> contacts;  // main gauche, main droite
    std::array<float, 4> target{};
    std::array<std::optional<glm::vec3>, 2> wrists;    // poignets amenés sur l'objet (mètres), main gauche, main droite
    std::array<std::optional<glm::mat3>, 2> palms;     // orientation voulue des paumes
    const auto choice = heldChoice(sim);
    const auto tuning = choice ? grips_.find(choice->grip) : grips_.end();
    if (choice && tuning != grips_.end()) {
        const GripTuning& g = tuning->second;
        const float pour = choice->grip == "watering_can" ? wateringPour(time_ + static_cast<float>(sim.uid.size()) * 0.37f) : 0.0f;
        const Placement place = placeHeld(g, rigOf(*choice->model), choice->hand, bodyPoseOf(*sim.body, sim.height), pour);
        if (place.placed) {
            sim.heldModel = choice->model;
            sim.heldHand = place.hand;
            sim.heldInPalm = place.inPalm;
            sim.heldLocal = place.local;
            contacts = place.contacts;
            wrists = place.wrists;
            palms = place.palms;
            if (place.hand != 'r') target[0] = g.fingers, target[1] = g.thumb;
            if (place.hand != 'l') target[2] = g.fingers, target[3] = g.thumb;
        }
    }
    // Bras amenés sur l'objet (IK) : fondu de 0,3 s ; à la sortie, ils quittent la dernière cible.
    const float rate = std::min(1.0f, std::max(dt, 0.0f) / 0.3f);
    const bool reaching = wrists[0] || wrists[1];
    sim.reach += std::clamp((reaching ? 1.0f : 0.0f) - sim.reach, -rate, rate);
    for (size_t k = 0; k < 2; ++k) {
        if (wrists[k]) sim.reachAt[k] = *wrists[k] * units;
        if (wrists[k]) sim.reachPalm[k] = palms[k];
        if (reaching) sim.reachSide[k] = wrists[k].has_value();
    }
    // Coudes vers l'extérieur et vers le bas (+X : sa gauche) : jamais de bras qui se croisent devant lui.
    const glm::vec3 poleL{0.7f, -1.0f, -0.25f};
    const glm::vec3 poleR{-0.7f, -1.0f, -0.25f};
    const auto guided = handTarget(sim);
    sim.handReach += std::clamp((guided ? 1.0f : 0.0f) - sim.handReach, -rate, rate);
    sim.body->setReach('l', sim.reachAt[0], sim.reach > 0.0f && sim.reachSide[0] ? sim.reach : 0.0f, poleL, sim.reachPalm[0]);
    if (sim.reach > 0.0f && sim.reachSide[1]) {
        sim.body->setReach('r', sim.reachAt[1], sim.reach, poleR, sim.reachPalm[1]);
    } else {
        if (guided) sim.lastHand = *guided;
        sim.body->setReach('r', sim.lastHand, sim.handReach, poleR);  // main droite guidée : remuer, la fourchette...
    }
    sim.body->setGripContacts('l', std::move(contacts[0]));
    sim.body->setGripContacts('r', std::move(contacts[1]));
    // Les doigts se referment (ou s'ouvrent) en 0,25 s : pas de main qui claque sur l'objet.
    const float step = std::min(1.0f, std::max(dt, 0.0f) / 0.25f);
    for (size_t i = 0; i < 4; ++i) {
        const float d = target[i] - sim.grip[i];
        sim.grip[i] += std::clamp(d, -step, step);
    }
    sim.body->setGrip('l', sim.grip[0], sim.grip[1]);
    sim.body->setGrip('r', sim.grip[2], sim.grip[3]);
}

bool LiveMode::transitionCaptured(const Sim& sim, const std::string& clip) const {
    const std::string actual = sim.body->variantOf(clip);
    return sim.body->has(actual) && seatFits_.contains(actual) && lieFits_.contains(actual);
}

float LiveMode::stageDuration(const Sim& sim, const std::string& clip, float fallback) const {
    if (!transitionCaptured(sim, clip)) return fallback;
    const float d = sim.body->duration(clip);
    return d > 0.0f ? d / interactions_.tempo : fallback;  // le geste est joué au tempo du mode vie
}

int LiveMode::freePlace(const Sim& sim, int furniture) const {
    const auto& f = blueprint_.furniture()[static_cast<size_t>(furniture)];
    const build::FurnitureType* type = catalog_.find(f.id);
    if (!type) return 0;
    const glm::mat4 frame = furnitureFrame(furniture);
    const glm::vec3 me = world(sim.pos);
    int best = -1;
    float bestDistance = 0.0f;
    for (size_t i = 0; i < type->places.size(); ++i) {
        const bool taken = std::ranges::any_of(sims_, [&](const auto& other) {
            if (other.get() == &sim) return false;
            const bool seated = other->furniture == furniture && other->posture == "sit" && other->slot == static_cast<int>(i);
            const bool heading = other->pendingFurniture == furniture && other->pendingSlot == static_cast<int>(i);
            return seated || heading;
        });
        if (taken) continue;
        const glm::vec3 place = frame * glm::vec4(type->places[i], 0.0f, 0.0f, 1.0f);
        const float distance = glm::distance(glm::vec2(place.x, place.z), glm::vec2(me.x, me.z));
        if (best < 0 || distance < bestDistance) {
            best = static_cast<int>(i);
            bestDistance = distance;
        }
    }
    return best;  // -1 : toutes prises
}

void LiveMode::loadOutfits(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return;  // facultatif : sans tenues, on dort dans ses habits, pieds nus
    for (auto occasion : doc.child("Outfits").children("Occasion")) {
        const std::string id = occasion.attribute("id").as_string();
        std::vector<SleepLook> looks;
        for (auto look : occasion.children("Look")) {
            looks.push_back({look.attribute("sex").as_string("F"), look.attribute("outfit").as_string(),
                             look.attribute("top").as_string(), look.attribute("bottom").as_string(),
                             look.attribute("shoes").as_string()});
        }
        if (id == "sleep") sleepLooks_ = looks;
        else if (id == "swim") swimLooks_ = looks;
        else if (id == "school") schoolLooks_ = looks;
        if (const char* lots = occasion.attribute("lots").as_string(nullptr)) {  // tenue portée dans ces lieux
            std::istringstream in(lots);
            for (std::string lot; in >> lot;) placeLooks_[lot] = looks;
        }
    }
}

} // namespace afl::game::live
