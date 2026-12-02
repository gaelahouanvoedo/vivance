// AfriLife : point d'entrée du jeu (moteur C++ maison).
#include <filesystem>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <exception>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <format>

#include "afl/audio/AudioSystem.hpp"
#include "afl/core/Log.hpp"
#include "LoadingPulse.hpp"
#include "CrashReport.hpp"
#include <pugixml.hpp>
#include "cas/Appearance.hpp"
#include "cas/CharacterAssembly.hpp"
#include "cas/Catalog.hpp"
#include "cas/NameBank.hpp"
#include "afl/core/Paths.hpp"
#include "afl/data/Theme.hpp"
#include "afl/platform/Window.hpp"
#include "afl/renderer/BackdropPass.hpp"
#include "afl/renderer/DynamicResolution.hpp"
#include "afl/renderer/PostPass.hpp"
#include "afl/renderer/SkyPass.hpp"
#include "afl/renderer/MosaicPass.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/renderer/SceneRenderer.hpp"
#include "afl/ui/UiSystem.hpp"

#include "Game.hpp"
#include "build/BuildCatalog.hpp"
#include "sim/Careers.hpp"
#include "live/HeldPose.hpp"
#include "live/HeldProps.hpp"
#include "live/LiveMode.hpp"
#include "afl/scene/SkinnedModel.hpp"
#include <algorithm>
#include <map>
#include <memory>
#include <random>
#include <vector>
#include "Screens.hpp"
#include "SaveSystem.hpp"
#include "Stage3D.hpp"

namespace {

#ifdef AFL_DEBUG
constexpr bool kValidation = true;
#else
constexpr bool kValidation = false;
#endif

// Dossier du joueur, comme les jeux de gestion (Football Manager...) : Documents/Vivance.
// Tout est local, en clair, et peut être sauvegardé ou supprimé librement ; aucun cloud. Au premier lancement sous le
// nom Vivance, le dossier de l'ancien nom (AfriLife : parties, réglages) est recopié ; l'original reste en place.
std::filesystem::path userGameDirectory() {
    const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    const std::filesystem::path base = documents ? std::filesystem::path(reinterpret_cast<const char8_t*>(documents))
                                                 : afl::paths::executableDir();  // poste sans dossier Documents
    const auto dir = base / "Vivance";
    const auto old = base / "AfriLife";
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) && std::filesystem::exists(old, ec)) {
        std::filesystem::copy(old, dir, std::filesystem::copy_options::recursive, ec);
        if (ec) AFL_WARN("Dossier {} non recopié vers {} : {}", old.string(), dir.string(), ec.message());
    }
    return dir;
}

// Ancien emplacement (%APPDATA%) : parties à reprendre au premier lancement.
std::filesystem::path legacyPrefDirectory() {
    char* pref = SDL_GetPrefPath("AfriLife", "AfriLife");
    if (!pref) return {};
    std::filesystem::path dir = std::filesystem::path(reinterpret_cast<const char8_t*>(pref)) / "saves";
    SDL_free(pref);
    return dir;
}

// Option --affiches : photographie les personnages des affiches publicitaires (data/tuning/posters.xml), posés, dans
// le rendu du jeu -> assets/ui/posters/_<id>_perso.png ; tools/posters/compose_posters.py compose ensuite les affiches.
// Personnage décrit par un nœud XML (sex, age, skin, eyes, hair, brows, outfit / top / bottom, shoes, hat : identifiants
// du créateur), assemblé puis figé dans un geste (anim à l'instant at, 0..1). Partagé par --affiches et --essayage.
struct PosedCharacter {
    afl::game::cas::Appearance look;
    std::unique_ptr<afl::game::cas::CharacterAssembly> body;
    float heightM = 1.65f;
};

PosedCharacter poseFromXml(pugi::xml_node p, const std::filesystem::path& root, afl::SceneRenderer& scene,
                           const afl::game::cas::Catalog& catalog) {
    PosedCharacter posed;
    auto& look = posed.look;
    look.sex = p.attribute("sex").as_string("F");
    look.age = p.attribute("age").as_string("young_adult");
    look.skin = catalog.skinForAge(p.attribute("skin").as_string(), look.sex, look.age);
    look.eyes = p.attribute("eyes").as_string("brown");
    look.hair = p.attribute("hair").as_string();
    look.brows = p.attribute("brows").as_string();
    look.outfit = p.attribute("outfit").as_string();
    look.top = p.attribute("top").as_string();
    look.bottom = p.attribute("bottom").as_string();
    look.shoes = p.attribute("shoes").as_string();
    look.hat = p.attribute("hat").as_string();
    if (const std::string hairColor = p.attribute("hair_color").as_string(); !hairColor.empty()) look.colors["hair"] = hairColor;
    // Curseurs du créateur : sliders="eye_size:1 head_width:-0.5" (contrôle d'un visage précis).
    std::istringstream sliders(p.attribute("sliders").as_string());
    for (std::string pair; sliders >> pair;) {
        if (const auto colon = pair.find(':'); colon != std::string::npos) {
            look.sliders[pair.substr(0, colon)] = std::stof(pair.substr(colon + 1));
        }
    }
    for (const char* zone : afl::game::cas::kAccessoryZones) {   // accessoires : glasses="…" earrings="…"
        if (const std::string id = p.attribute(zone).as_string(); !id.empty()) look.accessories[zone] = id;
    }
    posed.body = std::make_unique<afl::game::cas::CharacterAssembly>(scene, catalog);
    auto& body = *posed.body;
    body.setVariantKey(p.attribute("id").as_string());
    body.apply(look);
    body.addAnimationLibrary(root / "assets" / "anims" / "life.glb");
    body.addAnimationLibrary(root / "assets" / "anims" / "mocap.glb");
    const std::string anim = p.attribute("anim").as_string("Idle");
    body.update(0.0f);
    body.play(anim, 0.0f, false);  // le geste démarre à l'instant 0...
    body.update(0.0f);
    body.update(body.duration(anim) * p.attribute("at").as_float(0.5f));  // ... et on le fige à l'instant voulu
    posed.heightM = catalog.heightCm(look.sex, look.age, 0.0f).value_or(165.0f) / 100.0f;
    return posed;
}

void renderPosters(const std::filesystem::path& root, afl::SceneRenderer& scene, afl::game::Stage3D& stage) {
    pugi::xml_document doc;
    if (!doc.load_file((root / "data" / "tuning" / "posters.xml").c_str())) return;
    const afl::game::cas::Catalog catalog(root);
    const auto out = root / "assets" / "ui" / "posters";
    std::filesystem::create_directories(out);
    for (pugi::xml_node p : doc.child("Posters").children("Poster")) {
        auto posed = poseFromXml(p, root, scene, catalog);
        const auto file = out / ("_" + std::string(p.attribute("id").as_string()) + "_perso.png");
        stage.renderPoster(*posed.body, file, 640, 900, posed.heightM, p.attribute("elevation").as_float(0.0f));
        AFL_INFO("Affiche : personnage {} photographié", p.attribute("id").as_string());
    }
}

// Option --portraits-familles (développement) : chaque habitant de data/tuning/families.xml est photographié en pied,
// avec l'apparence qu'il a dans le jeu (même tirage que sim::ensureFamilies : graine FNV-1a de son uid, puis
// cas::Appearance::random) -> build/familles/<uid>.png ; tools/families/compose_families.py en fait une image par famille.
void renderFamilyPortraits(const std::filesystem::path& root, afl::SceneRenderer& scene, afl::game::Stage3D& stage) {
    pugi::xml_document doc;
    if (!doc.load_file((root / "data" / "tuning" / "families.xml").c_str())) return;
    const afl::game::cas::Catalog catalog(root);
    const afl::game::cas::NameBank names(root);
    const auto out = root / "build" / "familles";
    std::filesystem::create_directories(out);
    for (pugi::xml_node fam : doc.child("Families").children("Family")) {
        for (pugi::xml_node n : fam.children("Person")) {
            const std::string uid = n.attribute("uid").as_string();
            uint32_t seed = 2166136261u;   // comme sim::seedOf (Families.cpp)
            for (const unsigned char c : uid) seed = (seed ^ c) * 16777619u;
            std::mt19937 rng(seed);
            auto look = afl::game::cas::Appearance::random(catalog, names, rng, n.attribute("sex").as_string("F"),
                                                           n.attribute("age").as_string("adult"));
            look.skin = catalog.skinForAge(look.skin, look.sex, look.age);
            afl::game::cas::CharacterAssembly body(scene, catalog);
            body.setVariantKey(uid);
            body.apply(look);
            body.addAnimationLibrary(root / "assets" / "anims" / "life.glb");
            body.addAnimationLibrary(root / "assets" / "anims" / "mocap.glb");
            body.update(0.0f);
            body.play("Idle", 0.0f, false);
            body.update(0.0f);
            body.update(0.5f);
            const float heightM = catalog.heightCm(look.sex, look.age, 0.0f).value_or(165.0f) / 100.0f;
            stage.renderPoster(body, out / (uid + ".png"), 640, 900, heightM, 0.0f);
            AFL_INFO("Famille : {} photographié", uid);
        }
    }
}

// Option --essayage <fichier.xml> (développement) : chaque <Essai> (même description qu'un personnage d'affiche) est
// photographié avec le rendu du jeu, en pied (<id>.png, fond transparent) et en buste sous trois angles
// (<id>_buste_<angle>.png) -> build/essayage/. Sert à contrôler un nouveau vêtement sur un vrai personnage. Attribut
// vues="pied visage" : seulement la photo en pied (toujours prise) et, si demandé, le gros plan du visage.
void renderFittings(const std::filesystem::path& root, const std::filesystem::path& xml, afl::SceneRenderer& scene,
                    afl::game::Stage3D& stage) {
    pugi::xml_document doc;
    if (!doc.load_file(xml.c_str())) {
        AFL_WARN("Essayage : fichier illisible {}", xml.string());
        return;
    }
    const afl::game::cas::Catalog catalog(root);
    const auto out = root / "build" / "essayage";
    std::filesystem::create_directories(out);
    for (pugi::xml_node p : doc.child("Essayage").children("Essai")) {
        auto posed = poseFromXml(p, root, scene, catalog);
        const std::string id = p.attribute("id").as_string("essai");
        stage.renderPoster(*posed.body, out / (id + ".png"), 900, 1260, posed.heightM, p.attribute("elevation").as_float(0.0f));
        // vues="pied visage" : seulement ces photos (planches du catalogue) ; par défaut, toutes.
        if (const std::string views = p.attribute("vues").as_string(); !views.empty()) {
            if (views.find("visage") != std::string::npos) {
                stage.renderCloseup(*posed.body, {}, out / (id + "_visage.png"),
                                    glm::vec3{0.0f, posed.heightM * 0.915f, 0.035f}, 0.30f, 25.0f, 3.0f, 1000);
            }
            if (views.find("assis") != std::string::npos) {  // pose assise : bassin et cuisses de trois quarts, en plongée
                const auto pelvis = posed.body->joint("pelvis");
                const glm::vec3 lap = pelvis ? *pelvis * posed.body->scale() + glm::vec3(0.0f, 0.0f, 0.15f)
                                             : glm::vec3{0.0f, posed.heightM * 0.3f, 0.15f};
                for (const int yaw : {60, -60}) {
                    stage.renderCloseup(*posed.body, {}, out / (id + "_assis_" + std::to_string(yaw) + ".png"), lap,
                                        posed.heightM * 0.45f, static_cast<float>(yaw), 35.0f, 1000);
                }
            }
            if (views.find("face") != std::string::npos) {  // visage de face (symétrie : yeux, paupières)
                stage.renderCloseup(*posed.body, {}, out / (id + "_face.png"),
                                    glm::vec3{0.0f, posed.heightM * 0.93f, 0.035f}, 0.18f, 0.0f, 3.0f, 1000);
            }
            AFL_INFO("Essayage : {} photographié", id);
            continue;
        }
        const glm::vec3 chest{0.0f, posed.heightM * 0.70f, 0.0f};
        for (const int yaw : {0, 35, -35}) {
            stage.renderCloseup(*posed.body, {}, out / (id + "_buste_" + std::to_string(yaw) + ".png"), chest,
                                posed.heightM * 0.62f, static_cast<float>(yaw), 4.0f, 1000);
        }
        // Gros plan du visage (peau, yeux, cheveux), de trois quarts.
        stage.renderCloseup(*posed.body, {}, out / (id + "_visage.png"), glm::vec3{0.0f, posed.heightM * 0.915f, 0.035f},
                            0.30f, 25.0f, 3.0f, 1000);
        AFL_INFO("Essayage : {} photographié", id);
    }
}

// Option --prises : photos de contrôle des objets tenus (même calcul que le mode vie : live/HeldProps placeHeld, doigts
// refermés jusqu'aux formes de contact). Chaque accessoire de data/tuning/interactions.xml est pris par un adulte
// et un enfant, posés dans le geste de l'action, puis photographiés en gros plan sous deux angles et en plan moyen
// -> build/prises/<objet>_<personnage>_<vue>.png.
void renderGrips(const std::filesystem::path& root, afl::SceneRenderer& scene, afl::game::Stage3D& stage) {
    using namespace afl::game;
    const cas::Catalog catalog(root);
    const auto grips = live::loadGripTuning(root / "data" / "tuning" / "props.xml");
    const auto out = root / "build" / "prises";
    std::filesystem::create_directories(out);
    struct Shot {
        std::string grip, model, anim;
        char hand = 'r';
    };
    std::vector<Shot> shots;
    pugi::xml_document doc;
    if (doc.load_file((root / "data" / "tuning" / "interactions.xml").c_str())) {
        for (pugi::xml_node n : doc.first_child().children("Interaction")) {
            const std::string prop = n.attribute("prop").as_string();
            if (prop.empty() || std::ranges::any_of(shots, [&](const Shot& s) { return s.grip == prop; })) continue;
            const std::string hand = n.attribute("hand").as_string("both");
            shots.push_back({prop, (root / "assets" / "props" / (prop + ".glb")).string(), n.attribute("anim").as_string("Idle"),
                             hand == "both" ? 'b' : hand == "l" ? 'l' : 'r'});
        }
    }
    shots.push_back({"glass", (root / "assets" / "food" / "jus_orange.glb").string(), "Drink", 'r'});
    shots.push_back({"snack", (root / "assets" / "food" / "croissant.glb").string(), "Drink", 'l'});
    shots.push_back({"plate", (root / "assets" / "food" / "spaghetti_bolognaise.glb").string(), "Walk", 'b'});
    struct Person {
        const char* id;
        const char* sex;
        const char* age;
        const char* skin;
        const char* hair;
        const char* top;
        const char* bottom;
    };
    const Person people[] = {
        {"adulte", "M", "young_adult", "young_african_male", "short02", "namuhekam_male_polo_shirt", "elvs_jeans_straight_leg"},
        {"enfant", "M", "child", "young_african_male", "short02", "", ""},
    };
    std::map<std::string, std::unique_ptr<afl::SkinnedModel>> models;
    for (const Person& who : people) {
        cas::Appearance look;
        look.sex = who.sex;
        look.age = who.age;
        look.skin = catalog.skinForAge(who.skin, look.sex, look.age);
        look.eyes = "brown";
        look.hair = who.hair;
        look.top = who.top;
        look.bottom = who.bottom;
        cas::CharacterAssembly body(scene, catalog);
        body.setVariantKey(who.id);
        body.apply(look);
        body.addAnimationLibrary(root / "assets" / "anims" / "life.glb");
        body.addAnimationLibrary(root / "assets" / "anims" / "mocap.glb");
        const float height = catalog.heightCm(look.sex, look.age, 0.0f).value_or(165.0f) / 100.0f;
        for (const Shot& shot : shots) {
            const auto tuning = grips.find(shot.grip);
            if (tuning == grips.end() || !std::filesystem::exists(shot.model)) {
                AFL_WARN("Prise {} : réglage ou modèle absent", shot.grip);
                continue;
            }
            auto& model = models[shot.model];
            if (!model) model = std::make_unique<afl::SkinnedModel>(scene, shot.model);
            auto nodes = model->nodeMatrices("grip");
            auto shapes = model->nodeMatrices("contact");
            nodes.insert(nodes.end(), shapes.begin(), shapes.end());
            const live::PropRig rig = live::makeRig(nodes, model->boundsMin(), model->boundsMax());
            const live::GripTuning& g = tuning->second;
            body.update(0.0f);
            body.play(shot.anim, 0.0f, true);
            const float t = std::max(body.duration(shot.anim), 0.1f) * 0.4f;
            live::Placement place;
            for (int pass = 0; pass < 3; ++pass) {  // comme trois images du jeu : placé, mains amenées, doigts refermés
                body.update(t);
                place = live::placeHeld(g, rig, shot.hand, live::bodyPoseOf(body, height), shot.grip == "watering_can" ? 0.5f : 0.0f);
                const float units = 1.0f / std::max(body.scale(), 0.05f);
                body.setGrip('l', place.hand != 'r' ? g.fingers : 0.0f, place.hand != 'r' ? g.thumb : 0.0f);
                body.setGrip('r', place.hand != 'l' ? g.fingers : 0.0f, place.hand != 'l' ? g.thumb : 0.0f);
                body.setGripContacts('l', place.contacts[0]);
                body.setGripContacts('r', place.contacts[1]);
                body.setReach('l', place.wrists[0].value_or(glm::vec3(0.0f)) * units, place.wrists[0] ? 1.0f : 0.0f, {0.7f, -1.0f, -0.25f}, place.palms[0]);
                body.setReach('r', place.wrists[1].value_or(glm::vec3(0.0f)) * units, place.wrists[1] ? 1.0f : 0.0f, {-0.7f, -1.0f, -0.25f}, place.palms[1]);
            }
            body.update(t);
            const live::BodyPose pose = live::bodyPoseOf(body, height);
            const auto& palm = place.hand == 'l' ? pose.palmLeft : pose.palmRight;
            if (!place.placed || (place.inPalm && !palm)) continue;
            const glm::mat4 transform = place.inPalm ? *palm * place.local : place.local;
            glm::vec3 focus = palm ? glm::vec3((*palm)[3]) : glm::vec3(transform[3]);
            if (place.hand == 'b' && pose.palmLeft && pose.palmRight) focus = 0.5f * (glm::vec3((*pose.palmLeft)[3]) + glm::vec3((*pose.palmRight)[3]));
            const std::vector<std::pair<const afl::SkinnedModel*, glm::mat4>> objects{{model.get(), transform}};
            const std::string base = shot.grip + "_" + who.id;
            const float close = place.hand == 'b' ? 0.55f : 0.3f;
            stage.renderCloseup(body, objects, out / (base + "_face.png"), focus, close, 25.0f, 12.0f, 512);
            stage.renderCloseup(body, objects, out / (base + "_cote.png"), focus, close, place.hand == 'r' ? -100.0f : 100.0f, 20.0f, 512);  // du côté de la main
            stage.renderCloseup(body, objects, out / (base + "_plan.png"), glm::vec3(focus.x, height * 0.55f, focus.z), height * 1.1f, 20.0f, 5.0f, 512);
            AFL_INFO("Prise {} ({}) photographiée", shot.grip, who.id);
        }
    }
}

// Mesure des images (toujours active, coût négligeable) : durée de chaque étape de la boucle côté processeur, attente
// de la carte graphique, durée GPU ; bilan dans le journal toutes les 10 secondes et à-coups notés à part (ce qui les a
// causés). --mesure <secondes> : le jeu s'arrête de lui-même après ce temps (contrôle de performance).
double perfQuitAfter = 0.0;

class FrameStats {
public:
    enum Phase { Game, Ui, Wait, Scene, Present, Count };

    void add(const double (&ms)[Count], double gpuMs, double totalMs) {
        ++frames_;
        total_ += totalMs;
        maxTotal_ = std::max(maxTotal_, totalMs);
        if (gpuMs >= 0.0) {
            gpu_ += gpuMs;
            ++gpuFrames_;
        }
        for (int i = 0; i < Count; ++i) {
            sum_[i] += ms[i];
            max_[i] = std::max(max_[i], ms[i]);
        }
        if (totalMs > 100.0) {
            ++spikes_;
            AFL_WARN("À-coup de {:.0f} ms (jeu {:.0f}, interface {:.0f}, attente GPU {:.0f}, scène {:.0f}, image {:.0f})", totalMs,
                     ms[Game], ms[Ui], ms[Wait], ms[Scene], ms[Present]);
        }
    }

    void addGpu(const std::vector<std::pair<const char*, double>>& sections) {
        if (sections.empty()) return;
        ++gpuSampled_;
        for (const auto& [name, ms] : sections) gpuSections_[name] += ms;
    }

    // Bilan des dernières secondes dans le journal, puis remise à zéro.
    void report(double seconds) {
        if (frames_ == 0) return;
        if (gpuSampled_ > 0) {
            std::string parts;
            for (const auto& [name, ms] : gpuSections_) parts += std::format("{} {:.1f} · ", name, ms / static_cast<double>(gpuSampled_));
            AFL_INFO("Perf GPU par passe (ms) : {}", parts);
        }
        const double n = static_cast<double>(frames_);
        AFL_INFO("Perf {:.0f} s : {:.1f} images/s, image {:.1f} ms (max {:.0f}) · jeu {:.1f} (max {:.0f}) · interface {:.1f} · "
                 "attente GPU {:.1f} · scène {:.1f} · image {:.1f} · GPU {} · à-coups > 100 ms : {} · mémoire {} Mo",
                 seconds, n / seconds, total_ / n, maxTotal_, sum_[Game] / n, max_[Game], sum_[Ui] / n, sum_[Wait] / n,
                 sum_[Scene] / n, sum_[Present] / n, gpuFrames_ ? std::format("{:.1f} ms", gpu_ / static_cast<double>(gpuFrames_)) : "?",
                 spikes_, afl_game::processMemoryMb());
        *this = FrameStats{};
    }

private:
    long long frames_ = 0, gpuFrames_ = 0, spikes_ = 0, gpuSampled_ = 0;
    std::map<std::string, double> gpuSections_;
    double total_ = 0.0, maxTotal_ = 0.0, gpu_ = 0.0;
    double sum_[Count]{}, max_[Count]{};
};

bool gripShots = false;      // --prises
std::string furnitureShots;   // --vignettes-meubles [préfixe] : vignettes du catalogue (chaque coloris)
std::filesystem::path fittingFile;   // --essayage <fichier.xml>
bool familyPortraits = false;       // --portraits-familles
bool testDelivery = false;   // --livraison
bool testLeave = false;      // --sortie
std::string testRide;        // --tukki <lieu>
std::string testApp;         // --appli <id>
std::string testWalk;        // --promenade <lieu>
bool auditWalk = false;      // --audit-deplacements [premier terrain]
std::string auditFrom;
long long saveCheckMinutes = 0;   // --controle-sauvegarde [minutes de jeu] : sauvegarder puis recharger = identique
bool lowNeeds = false;            // --besoins-bas (avec --controle-sauvegarde) : besoins de la famille à 18
bool copyOnly = false;
bool birthdayTest = false;         // --anniversaire (avec --copie) : le premier membre grandit au prochain minuit            // --copie : les lancements de développement travaillent sur une copie de la partie
bool photoTest = false;           // --photo (avec --copie) : le terrain passe en mode photo, photographie, puis en sort
int devMinuteOfDay = -1;          // --heure HH:MM (avec --copie) : la copie commence à cette heure du jour, en pause (photos)
bool lifeCheck = false;           // --controle-vie [heures] : la famille vit, problèmes relevés (controle-vie.txt)
// Partie du joueur ouverte par une option de développement : avec --copie, elle est lue puis réécrite ailleurs (dossier
// temporaire) : le fichier du joueur n'est jamais modifié.
nlohmann::json devLoad(afl::game::SaveSystem& saves, const std::filesystem::path& path) {
    auto save = saves.load(path);
    if (copyOnly) {
        std::filesystem::create_directories(std::filesystem::temp_directory_path() / "vivance-copie");
        save["_path"] = (std::filesystem::temp_directory_path() / "vivance-copie" / path.filename()).string();
        if (birthdayTest && save.contains("sims") && !save["sims"].empty()) save["sims"][0]["age_since_day"] = -1000;
        if (photoTest) save["test_photo"] = true;
        if (devMinuteOfDay >= 0 && save.contains("time")) {
            const int64_t total = save["time"].value("minutes", int64_t{0});
            save["time"]["minutes"] = total - total % 1440 + devMinuteOfDay;
            save["time"]["speed"] = 0;
        }
    }
    return save;
}
bool testDriveOwn = false;        // --conduite <lieu> : le personnage choisi y va avec la voiture du foyer
bool settleTrips = false;         // --attendre-trajets (avec --controle-sauvegarde) : sauvegarde après la fin des trajets
std::string testShift;            // --service <métier> : une journée de travail sur place (copie de la partie)

void run(bool openCreator, bool openNeighborhood, bool openLot, bool openOptions, const std::string& visitLot, bool posters = false) {
    const auto root = afl::paths::gameRoot();
    // Tous les chemins relatifs (images et documents de l'interface) partent du dossier du jeu,
    // quel que soit le dossier depuis lequel il est lancé (raccourci, explorateur, terminal).
    std::filesystem::current_path(root);
    const auto shaders = afl::paths::executableDir() / "shaders";
    const auto theme = afl::Theme::load(root / "data" / "tuning" / "theme.xml");

    afl::Window window({.title = "Vivance", .width = 1280, .height = 720});
    afl::Renderer renderer(window, kValidation);
    // Fond et ciel se dessinent dans la scène HDR (post-traitement ensuite) ; mosaïque et interface à l'écran.
    afl::BackdropPass backdrop(renderer.device(), afl::Renderer::sceneFormat(), shaders, theme);
    afl::SkyPass skyPass(renderer.device(), afl::Renderer::sceneFormat(), shaders);
    afl::PostPass post(renderer, shaders);
    afl::MosaicPass mosaic(renderer.device(), renderer.colorFormat(), shaders, afl::Renderer::kFramesInFlight);
    afl::SceneRenderer scene(renderer, shaders, root / "assets" / "surfaces");
    // Pièces de personnages et objets utilisés récemment gardés en mémoire (384 Mo au plus) : un passant qui revient,
    // un chauffeur, une photo d'habitant ne relisent plus leurs fichiers du disque (à-coups de 1 à 2 s mesurés).
    {
        size_t mb = 384;   // VIVANCE_RESERVE_MO : autre budget (0 : rien de gardé ; comparaison des mesures)
        if (const char* env = std::getenv("VIVANCE_RESERVE_MO")) mb = static_cast<size_t>(std::atoll(env));
        afl::SkinnedModel::setRecentBudget(mb << 20);
    }
    struct RecentGuard {   // à toute sortie, avant la destruction du rendu : GPU au repos, réserve vidée
        afl::Renderer& renderer;
        ~RecentGuard() {
            renderer.device().waitIdle();
            afl::SkinnedModel::clearRecent();
            afl::game::cas::CharacterAssembly::clearSharedTextures();
        }
    } recentGuard{renderer};
    afl::game::Stage3D stage(scene, theme, root / "assets" / "models" / "ama.glb");
    afl::UiSystem ui(window, renderer, shaders);
    ui.loadFonts(root / "assets" / "fonts" / "nunito", "Nunito");  // police ronde, assortie au logo
    ui.loadFont(root / "assets" / "fonts" / "icons" / "phosphor-fill.ttf", "icons");  // icônes Phosphor Fill (MIT)
    if (posters) {  // --affiches : photos des personnages d'affiches, puis on quitte
        stage.update(0.0f, renderer.extent());
        renderPosters(root, scene, stage);
        return;
    }
    if (familyPortraits) {  // --portraits-familles : photos des habitants des familles, puis on quitte
        stage.update(0.0f, renderer.extent());
        renderFamilyPortraits(root, scene, stage);
        return;
    }
    if (!fittingFile.empty()) {  // --essayage : photos d'un vêtement porté, puis on quitte
        stage.update(0.0f, renderer.extent());
        renderFittings(root, fittingFile.is_absolute() ? fittingFile : root / fittingFile, scene, stage);
        return;
    }
    if (!furnitureShots.empty()) {  // --vignettes-meubles : vignette de chaque meuble et de chaque coloris, puis on quitte
        stage.update(0.0f, renderer.extent());
        const auto catalog = afl::game::build::BuildCatalog::load(root / "data" / "tuning" / "build_catalog.xml");
        const auto out = root / "build" / "vignettes_meubles";
        std::filesystem::create_directories(out);
        int count = 0;
        for (const auto& f : catalog.furniture) {
            if (furnitureShots != "*" && f.id.rfind(furnitureShots, 0) != 0) continue;
            std::vector<std::string> variants{""};
            for (const auto& v : f.variants) variants.push_back(v.id);
            if (!f.variants.empty()) variants.erase(variants.begin());
            for (const std::string& v : variants) {
                const auto file = root / f.modelOf(v);
                if (!std::filesystem::exists(file)) continue;
                afl::SkinnedModel object(scene, file);
                std::vector<std::unique_ptr<afl::SkinnedModel>> parts;   // portes fermées
                std::vector<afl::SkinnedModel*> extras;
                for (const auto& part : f.partModels(root, v)) {
                    parts.push_back(std::make_unique<afl::SkinnedModel>(scene, part));
                    extras.push_back(parts.back().get());
                }
                if (stage.renderObject(object, out / ((v.empty() ? f.id : f.id + "__" + v) + ".png"), extras)) ++count;
            }
        }
        AFL_INFO("Vignettes des meubles : {} -> {}", count, out.string());
        return;
    }
    if (gripShots) {  // --prises : photos de contrôle des objets tenus, puis on quitte
        stage.update(0.0f, renderer.extent());
        renderGrips(root, scene, stage);
        return;
    }
    ui.loadCursors(root / "data" / "ui" / "cursors.xml", root / "assets" / "ui" / "cursors");  // curseurs du jeu

    afl::game::SaveSystem saves(userGameDirectory() / "Sauvegardes");
    saves.importLegacy(legacyPrefDirectory());  // version précédente du jeu (%APPDATA%)
    saves.importLegacy(root / "saves");         // parties créées avec le prototype
    afl::AudioSystem audio;
    afl::game::Game game(ui, saves, stage, scene, audio, root, AFL_VERSION);
    game.setUserDirectory(userGameDirectory());
    game.setEconomy(afl::game::sim::Economy::load(root / "data" / "tuning" / "economy.xml"));
    // Options du joueur : au premier lancement, préréglage graphique conseillé pour la carte graphique.
    const auto settingsFile = userGameDirectory() / std::filesystem::path(u8"Réglages.json");
    const bool firstLaunch = !std::filesystem::exists(settingsFile);
    auto settings = afl::game::GameSettings::load(settingsFile);
    const auto resolutions = window.resolutions();
    if (firstLaunch) {
        settings.applyQuality(afl::game::GameSettings::recommendedQuality(renderer.device().gpuName()));
        settings.resolutionWidth = resolutions.front().first;
        settings.resolutionHeight = resolutions.front().second;
        settings.save(settingsFile);
    }
    game.setHardware(renderer.device().gpuName(), resolutions);
    bool wasFullscreen = false;
    std::pair<int, int> appliedSize{0, 0};
    afl::DynamicResolution dynamicResolution;
    game.setSettings(settings, settingsFile, [&](const afl::game::GameSettings& s) {
        const std::pair<int, int> size{s.resolutionWidth, s.resolutionHeight};
        // Plein écran : à la résolution choisie (mode vidéo) ; fenêtre : à sa taille (la plus grande résolution =
        // fenêtre agrandie au lancement).
        if (s.fullscreen != wasFullscreen || (s.fullscreen && size != appliedSize)) {
            window.setFullscreen(s.fullscreen, size.first, size.second);
            wasFullscreen = s.fullscreen;
        }
        if (!s.fullscreen && appliedSize.first != 0 && size != appliedSize) window.setSize(size.first, size.second);
        appliedSize = size;
        renderer.setVsync(s.vsync);
        // Échelle de rendu de la scène 3D (l'interface reste à pleine résolution) ; la résolution dynamique part de
        // l'échelle choisie et ne la dépasse jamais.
        const float scale = static_cast<float>(s.renderScale) / 100.0f;
        dynamicResolution.configure(s.dynamicResolution, scale, 1000.0 / static_cast<double>(s.maxFps > 0 ? s.maxFps : 60));
        renderer.setRenderScale(dynamicResolution.scale());
        const auto [cascade, lamp] = s.shadowMapSizes();
        scene.setShadowQuality(cascade, lamp);
        stage.setGraphics({.taa = s.antialiasing == "taa", .shadows = s.shadowsEnabled, .ambientOcclusion = s.ambientOcclusion,
                           .depthOfField = s.depthOfField, .motionBlur = s.motionBlur});
        stage.setFieldOfView(s.fieldOfView);
        stage.setBrightness(s.brightness);
    });
    if (openLot && saveCheckMinutes == 0) {   // avec --controle-sauvegarde, c'est le contrôle qui ouvre le terrain
        // option --terrain : mode construction du logement de la dernière partie (visite de la Maison Pivoine sinon)
        if (const auto existing = saves.list(); !existing.empty()) {
            auto save = devLoad(saves, existing.front().path);
            std::string lot = "pivoine";
            if (const auto home = save.find("home"); home != save.end() && home->is_object()) lot = home->value("lot", lot);
            if (testLeave) save["test_leave"] = true;
            if (!testApp.empty()) save["test_app"] = testApp;
            if (!testRide.empty()) {   // la course part de là où se trouve la famille
                save["test_ride"] = testRide;
                if (testDriveOwn) save["pending_ride_class"] = "own";   // --conduite : avec la voiture du foyer garée là
                if (const auto at = save.find("location"); at != save.end() && at->is_object()) lot = at->value("lot", lot);
            }
            if (!testWalk.empty()) {   // la promenade part de là où se trouve la famille
                save["test_walk"] = testWalk;
                if (const auto at = save.find("location"); at != save.end() && at->is_object()) lot = at->value("lot", lot);
            }
            if (testDelivery) {   // commande de test (non payée) qui arrive à la minute de jeu en cours
                const long long now = save.value("time", nlohmann::json::object()).value("minutes", 0LL);
                save["orders"].push_back({{"id", "test"}, {"item", "mafe"}, {"dish", "mafe"}, {"kind", "meal"}, {"portions", 2},
                                          {"ordered", now - 40}, {"arrives", now}, {"payer", ""}, {"done", false}});
                save["test_collect"] = true;   // le personnage choisi va récupérer le colis tout seul (vérification)
            }
            game.showLoading<afl::game::LotScreen>("loading.lot", save, lot);
        }
    }
    if (!visitLot.empty()) {
        // option --lieu <id> : la famille de la dernière partie arrive dans ce lieu (comme après un trajet en taxi)
        if (const auto existing = saves.list(); !existing.empty()) {
            auto save = devLoad(saves, existing.front().path);
            auto location = save.value("location", nlohmann::json::object());
            location["lot"] = visitLot;
            save["location"] = location;
            if (auto sims = save.find("sims"); sims != save.end() && sims->is_array()) {
                for (auto& member : *sims) member["place"] = visitLot;
            }
            game.showLoading<afl::game::LotScreen>("loading.lot", save, visitLot);
        }
    }
    if (!testShift.empty()) {
        // option --service <métier> : sur une copie de la dernière partie, le personnage choisi (sinon le premier adulte)
        // exerce ce métier depuis hier ; il est sur son lieu de travail cinq minutes avant l'embauche d'un jour travaillé.
        const auto careers = afl::game::sim::Careers::load(root / "data" / "tuning" / "careers.xml");
        const afl::game::sim::Career* job = careers.find(testShift);
        if (const auto existing = saves.list(); job && !existing.empty()) {
            auto save = devLoad(saves, existing.front().path);
            save["_path"] = (std::filesystem::temp_directory_path() / "vivance-service.json").string();
            long long minutes = save.value("time", nlohmann::json::object()).value("minutes", 0LL);
            long long day = minutes / (24 * 60) + 1;
            do {
                ++day;
            } while ((job->workdays & (1u << static_cast<unsigned>((day - 1) % 7))) == 0);
            minutes = (day - 1) * 24 * 60 + job->startHour * 60 + job->startMinute - 5;
            save["time"]["minutes"] = minutes;
            save["day"] = day;
            std::string who = save.value("active_sim", std::string());
            auto& sims = save["sims"];
            if (std::ranges::none_of(sims, [&](const nlohmann::json& m) { return m.value("uid", std::string()) == who && job->admits(m.value("age", std::string())); })) {
                for (const auto& m : sims) {
                    if (job->admits(m.value("age", std::string()))) {
                        who = m.value("uid", std::string());
                        break;
                    }
                }
            }
            for (auto& m : sims) {
                m["place"] = job->place;
                m["at_work"] = false;
                if (m.value("uid", std::string()) != who) continue;
                afl::game::sim::hire(m, *job, careers.work, day - 1);
                m["career"]["follow"] = true;
            }
            save["active_sim"] = who;
            if (job->place.empty()) {   // lieu de travail hors écran : rien à visiter
                AFL_WARN("--service {} : ce métier se fait hors écran", testShift);
            } else {
                save["location"]["lot"] = job->place;
                if (save.contains("live") && save["live"].is_object()) save["live"].erase(job->place);   // arrivés de dehors
                game.showLoading<afl::game::LotScreen>("loading.lot", save, job->place);
            }
        }
    }
    if (auditWalk) {
        // option --audit-deplacements : la dernière partie visite tous les terrains un par un ; rapport dans
        // audit-deplacements.txt (dossier de l'exécutable). La partie est copiée : le fichier du joueur n'est jamais réécrit.
        if (const auto existing = saves.list(); !existing.empty()) {
            auto save = devLoad(saves, existing.front().path);
            const std::filesystem::path copy = std::filesystem::temp_directory_path() / "afrilife-audit-deplacements.json";
            save["_path"] = copy.string();
            if (auditFrom.empty()) std::filesystem::remove("audit-deplacements.txt");   // reprise : le rapport continue
            save["audit_walk"] = {{"report", std::filesystem::absolute("audit-deplacements.txt").string()}, {"from", auditFrom}};
            std::string lot = save.value("location", nlohmann::json::object()).value("lot", std::string("parc"));
            game.showLoading<afl::game::LotScreen>("loading.lot", save, lot);
        }
    }
    if (saveCheckMinutes > 0) {
        // option --controle-sauvegarde : la dernière partie vit un moment là où se trouve la famille, est sauvegardée,
        // rechargée, puis comparée ; rapport controle-sauvegarde.txt (dossier du jeu). Sur une copie : le fichier du
        // joueur n'est jamais réécrit.
        if (const auto existing = saves.list(); !existing.empty()) {
            auto save = devLoad(saves, existing.front().path);
            save["_path"] = (std::filesystem::temp_directory_path() / "vivance-controle-sauvegarde.json").string();
            save["save_check"] = {{"minutes", saveCheckMinutes}, {"report", std::filesystem::absolute("controle-sauvegarde.txt").string()},
                                  {"settle", settleTrips}, {"life", lifeCheck},
                                  {"life_report", std::filesystem::absolute("controle-vie.txt").string()}};
            std::string lot = save.value("location", nlohmann::json::object()).value("lot", std::string());
            if (lot.empty()) lot = save.value("home", nlohmann::json::object()).value("lot", std::string("parc"));
            // Un trajet en cours au moment de la sauvegarde (avec peu de minutes de jeu) : départ au travail, course Cab,
            // promenade, livraison.
            if (testLeave) save["test_leave"] = true;
            if (!testRide.empty()) save["test_ride"] = testRide;
            if (!testWalk.empty()) save["test_walk"] = testWalk;
            if (testDriveOwn) {   // la voiture du foyer : une voiture d'essai garée là, si la famille n'en a pas (copie seulement)
                save["pending_ride_class"] = "own";
                if (!save.contains("cars") || !save["cars"].is_array() || save["cars"].empty()) {
                    save["cars"] = nlohmann::json::array({{{"model", "lilas"}, {"color", "#E87BB0"}, {"month", 1}, {"paid", 4500000},
                                                           {"active", true}, {"insured_month", 9999}, {"at", lot}}});
                }
            }
            if (lowNeeds) {   // la famille a faim, sommeil, besoin d'aller aux toilettes... : l'autonomie agit tout de suite
                for (auto& member : save["sims"]) {
                    for (auto& [need, value] : member["needs"].items()) value = 18.0;
                }
            }
            if (testDelivery) {
                const long long now = save.value("time", nlohmann::json::object()).value("minutes", 0LL);
                save["orders"].push_back({{"id", "test"}, {"item", "mafe"}, {"dish", "mafe"}, {"kind", "meal"}, {"portions", 2},
                                          {"ordered", now - 40}, {"arrives", now}, {"payer", ""}, {"done", false}});
            }
            game.showLoading<afl::game::LotScreen>("loading.lot", save, lot);
        }
    }
    if (openNeighborhood) {
        // option --quartier : dernière partie, directement au choix de la maison (développement)
        if (const auto existing = saves.list(); !existing.empty()) {
            game.show<afl::game::NeighborhoodScreen>(saves.load(existing.front().path));
        }
    }
    if (openCreator) {
        game.show<afl::game::CreateCharacterScreen>();  // option --creator : accès direct (développement)
    }

    if (openOptions) game.openSettings();  // option --options : fenêtre des options au démarrage (développement)
    const auto start = std::chrono::steady_clock::now();
    // Pendant la préparation d'un lieu : une image de l'interface seule (écran de chargement, anneau qui tourne).
    // Les événements sont lus pour que la fenêtre reste réactive, mais ignorés.
    afl::game::setLoadingPulse([&] {
        window.pollEvents([](SDL_Event&) {});
        if (window.minimized()) return;
        ui.update();
        if (!renderer.beginFrame()) return;
        const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        renderer.beginScenePass(theme.color4("backdrop_top"));
        backdrop.setCozy(true);
        backdrop.record(renderer.commandBuffer(), renderer.sceneExtent(), time);
        renderer.endScenePass();
        post.prepare(renderer.commandBuffer(), {});  // fond seul : ni occlusion, ni halo
        renderer.beginMainPass(theme.color4("backdrop_top"));
        post.present(renderer.commandBuffer());
        ui.render();
        renderer.endMainPass();
        renderer.endFrame();
    });
    auto onEvent = [&](SDL_Event& event) {
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && !event.key.repeat) {
            game.onEscape();
            return;
        }
        if (!game.onEvent(event)) {
            ui.processEvent(event);
        }
    };
    auto lastFrame = std::chrono::steady_clock::now();
    FrameStats frameStats;
    auto lastReport = lastFrame;
    const auto loopStart = lastFrame;
    using Clock = std::chrono::steady_clock;
    const auto msSince = [](Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); };
    while (window.pollEvents(onEvent) && game.running()) {
        const auto frameStart = Clock::now();
        double phase[FrameStats::Count]{};
        game.update();
        phase[FrameStats::Game] = msSince(frameStart);
        if (window.minimized()) {
            SDL_Delay(16);
            continue;
        }
        auto mark = Clock::now();
        ui.update();
        phase[FrameStats::Ui] = msSince(mark);
        mark = Clock::now();
        if (!renderer.beginFrame()) {
            continue;
        }
        phase[FrameStats::Wait] = msSince(mark);
        mark = Clock::now();
        const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        stage.setRenderExtent(renderer.sceneExtent());
        stage.update(time, renderer.extent());
        stage.renderPendingPortrait();  // photo d'un personnage demandée par le créateur (hors écran)
        renderer.gpuMark("photos");
        stage.drawShadows(renderer.commandBuffer());  // cartes d'ombre (vues de la lumière), avant la scène
        renderer.gpuMark("ombres");
        renderer.beginScenePass(theme.color4("backdrop_top"));  // scène 3D en HDR
        if (const auto sky = stage.sky()) {
            skyPass.record(renderer.commandBuffer(), *sky);  // ville : vrai ciel (heure, météo, astres, nuages)
        } else {
            backdrop.setCozy(true);  // fond pastel du thème (menus, créateur)
            backdrop.record(renderer.commandBuffer(), renderer.sceneExtent(), time);
        }
        renderer.gpuMark("ciel");
        stage.draw(renderer.commandBuffer());
        renderer.endScenePass();
        renderer.gpuMark("scène");
        phase[FrameStats::Scene] = msSince(mark);
        mark = Clock::now();
        post.prepare(renderer.commandBuffer(), stage.postSettings());  // occlusion, halo, exposition
        renderer.gpuMark("post");
        renderer.beginMainPass(theme.color4("backdrop_top"));
        post.present(renderer.commandBuffer());  // image finale lissée (anti-crénelage)
        // Mosaïque de pudeur (douche, bain, toilettes) : relit la scène dessinée, avant l'interface.
        if (const auto rects = stage.censorRects(); !rects.empty()) {
            const VkExtent2D extent = renderer.extent();
            const float block = std::max(8.0f, static_cast<float>(extent.height) / 72.0f);
            mosaic.record(renderer.commandBuffer(), renderer.frameIndex(), renderer.snapshotColor(), extent, rects, block);
        }
        ui.render();
        renderer.endMainPass();
        renderer.endFrame();
        phase[FrameStats::Present] = msSince(mark);
        frameStats.add(phase, renderer.gpuFrameMs(), msSince(frameStart));
        frameStats.addGpu(renderer.gpuSections());
        if (const double s = std::chrono::duration<double>(Clock::now() - lastReport).count(); s >= 10.0) {
            frameStats.report(s);
            lastReport = Clock::now();
        }
        if (perfQuitAfter > 0.0 && std::chrono::duration<double>(Clock::now() - loopStart).count() >= perfQuitAfter) {
            AFL_INFO("Mesure terminée ({:.0f} s) : le jeu s'arrête", perfQuitAfter);
            game.requestQuit();
        }
        // Résolution dynamique : d'après la durée GPU de la dernière frame terminée (sinon, le travail de cette frame
        // côté CPU, attente du limiteur exclue) ; la nouvelle échelle s'applique au début de la frame suivante.
        {
            const auto worked = std::chrono::steady_clock::now();
            const double cpuMs = std::chrono::duration<double, std::milli>(worked - frameStart).count();
            const double frameMs = renderer.gpuFrameMs() >= 0.0 ? renderer.gpuFrameMs() : cpuMs;
            const double dt = std::chrono::duration<double>(worked - lastFrame).count();
            lastFrame = worked;
            const float before = renderer.renderScale();
            renderer.setRenderScale(dynamicResolution.update(frameMs, dt));
            if (renderer.renderScale() != before) {
                AFL_INFO("Résolution dynamique : {} % (GPU {:.1f} ms en moyenne)", std::lround(renderer.renderScale() * 100.0f),
                         dynamicResolution.averageMs());
            }
        }
        // Limiteur d'images par seconde (options) : on attend le reste du créneau de la frame.
        if (const int fps = game.settings().maxFps; fps > 0) {
            const auto frameEnd = frameStart + std::chrono::nanoseconds(1'000'000'000 / fps);
            const auto now = std::chrono::steady_clock::now();
            if (now < frameEnd) SDL_DelayPrecise(static_cast<Uint64>((frameEnd - now).count()));
        }
    }
    renderer.device().waitIdle();
}

} // namespace

int main(int argc, char** argv) {
    afl::log::init();
    afl_game::installCrashReport();
    AFL_INFO("Vivance {} démarre", AFL_VERSION);
    try {
        bool openCreator = false;
        bool openNeighborhood = false;
        bool openLot = false;
        bool openOptions = false;
        std::string visitLot;
        bool posters = false;
        for (int i = 1; i < argc; ++i) {
            posters = posters || std::string_view(argv[i]) == "--affiches";
            gripShots = gripShots || std::string_view(argv[i]) == "--prises";   // développement : photos des prises
            if (std::string_view(argv[i]) == "--vignettes-meubles") {
                furnitureShots = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : "*";
            }
            if (std::string_view(argv[i]) == "--essayage" && i + 1 < argc) fittingFile = argv[++i];  // développement
            if (std::string_view(argv[i]) == "--portraits-familles") familyPortraits = true;
            if (std::string_view(argv[i]) == "--lieu" && i + 1 < argc) visitLot = argv[++i];
            openCreator = openCreator || std::string_view(argv[i]) == "--creator";
            openNeighborhood = openNeighborhood || std::string_view(argv[i]) == "--quartier";
            openLot = openLot || std::string_view(argv[i]) == "--terrain";
            if (std::string_view(argv[i]) == "--promenade" && i + 1 < argc) {   // développement : il part à pied vers ce lieu
                openLot = true;
                testWalk = argv[++i];
            }
            if (std::string_view(argv[i]) == "--appli" && i + 1 < argc) {   // développement : téléphone ouvert sur cette appli
                openLot = true;
                testApp = argv[++i];
            }
            if (std::string_view(argv[i]) == "--tukki" && i + 1 < argc) {   // développement : un Tukki commandé vers ce lieu
                openLot = true;
                testRide = argv[++i];
            }
            if (std::string_view(argv[i]) == "--conduite" && i + 1 < argc) {   // développement : il y va avec la voiture du foyer
                openLot = true;
                testRide = argv[++i];
                testDriveOwn = true;
            }
            if (std::string_view(argv[i]) == "--sortie") {   // développement : le personnage choisi part au travail tout de suite
                openLot = true;
                testLeave = true;
            }
            if (std::string_view(argv[i]) == "--service" && i + 1 < argc) testShift = argv[++i];   // développement : travail sur place
            if (std::string_view(argv[i]) == "--livraison") {   // développement : une livraison arrive tout de suite à la maison
                openLot = true;
                testDelivery = true;
            }
            openOptions = openOptions || std::string_view(argv[i]) == "--options";
            if (std::string_view(argv[i]) == "--journal-vie") afl::game::live::LiveMode::setJournal(true);
            if (std::string_view(argv[i]) == "--audit-deplacements") {   // développement : tous les terrains (à partir de l'un d'eux)
                auditWalk = true;
                if (i + 1 < argc && argv[i + 1][0] != '-') auditFrom = argv[++i];
            }
            if (std::string_view(argv[i]) == "--controle-sauvegarde") {   // développement : sauvegarder puis recharger = identique
                saveCheckMinutes = 240;
                if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) saveCheckMinutes = std::max(1LL, std::atoll(argv[++i]));
            }
            copyOnly = copyOnly || std::string_view(argv[i]) == "--copie";
            if (std::string_view(argv[i]) == "--mesure" && i + 1 < argc) perfQuitAfter = std::atof(argv[++i]);   // développement : s'arrête après N s
            photoTest = photoTest || std::string_view(argv[i]) == "--photo";
            if (std::string_view(argv[i]) == "--heure" && i + 1 < argc) {  // développement : --heure 12:30
                const std::string hhmm = argv[++i];
                const auto colon = hhmm.find(':');
                devMinuteOfDay = std::stoi(hhmm.substr(0, colon)) * 60 + (colon == std::string::npos ? 0 : std::stoi(hhmm.substr(colon + 1)));
            }
            birthdayTest = birthdayTest || std::string_view(argv[i]) == "--anniversaire";
            if (std::string_view(argv[i]) == "--controle-vie") {   // développement : la famille vit, problèmes relevés
                lifeCheck = true;
                saveCheckMinutes = 12 * 60;
                if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) saveCheckMinutes = std::max(1LL, std::atoll(argv[++i]) * 60);
            }
            lowNeeds = lowNeeds || std::string_view(argv[i]) == "--besoins-bas";
            settleTrips = settleTrips || std::string_view(argv[i]) == "--attendre-trajets";
            if (std::string_view(argv[i]) == "--murs-hauts") afl::game::LotScreen::defaultWallMode() = "up";  // développement
        }
        run(openCreator, openNeighborhood, openLot, openOptions, visitLot, posters);
    } catch (const std::exception& e) {
        AFL_ERROR("Erreur fatale : {}", e.what());
        spdlog::default_logger()->flush();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vivance", e.what(), nullptr);
        return 1;
    }
    AFL_INFO("Vivance s'arrête proprement");
    return 0;
}
