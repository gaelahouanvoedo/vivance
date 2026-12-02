// Mode construction : la famille bâtit et meuble son terrain.
#include "Game.hpp"
#include "IconText.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "Screens.hpp"
#include "Stage3D.hpp"
#include "build/BuildCatalog.hpp"
#include "build/LotView.hpp"
#include "cas/CharacterAssembly.hpp"
#include "build/StarterHouse.hpp"
#include "live/LiveMode.hpp"
#include "sim/Ledger.hpp"
#include "sim/LifeApps.hpp"
#include "sim/Personality.hpp"
#include "sim/Relationships.hpp"
#include "SaveDiff.hpp"
#include "SaveSystem.hpp"
#include "world/LotFurniture.hpp"
#include "world/NeighborhoodView.hpp"
#include "world/CityWalk.hpp"
#include "afl/ui/UiSystem.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <format>
#include <fstream>
#include <cmath>
#include <map>
#include <tuple>
#include <random>

#include <glm/gtc/matrix_transform.hpp>
#include <RmlUi/Core.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include "afl/core/Log.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/scene/ColorMesh.hpp"
#include "afl/scene/SkinnedModel.hpp"

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {
namespace {
constexpr float kCurbFromAxis = 3.4f;  // trottoir : distance à l'axe de la route (le taxi s'arrête à 1,6 m)
} // namespace

using build::Blueprint;
using build::Edge;
using build::Furniture;
using build::Opening;

namespace {

// Arête de la grille la plus proche d'un point local (en mètres).
Edge nearestEdge(glm::vec2 p) {
    const Edge horizontal{static_cast<int>(std::floor(p.x)), static_cast<int>(std::lround(p.y)), true};
    const Edge vertical{static_cast<int>(std::lround(p.x)), static_cast<int>(std::floor(p.y)), false};
    const float dh = std::abs(p.y - static_cast<float>(horizontal.z));
    const float dv = std::abs(p.x - static_cast<float>(vertical.x));
    return dh <= dv ? horizontal : vertical;
}

glm::ivec2 nearestPoint(glm::vec2 p) {
    return {static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y))};
}

// Arêtes d'un mur droit (axe dominant) ou d'une pièce rectangulaire, entre deux points de la grille.
std::vector<Edge> lineEdges(glm::ivec2 a, glm::ivec2 b) {
    std::vector<Edge> edges;
    if (std::abs(b.x - a.x) >= std::abs(b.y - a.y)) {
        for (int x = std::min(a.x, b.x); x < std::max(a.x, b.x); ++x) edges.push_back({x, a.y, true});
    } else {
        for (int z = std::min(a.y, b.y); z < std::max(a.y, b.y); ++z) edges.push_back({a.x, z, false});
    }
    return edges;
}

std::vector<Edge> roomEdges(glm::ivec2 a, glm::ivec2 b) {
    std::vector<Edge> edges;
    const int lx = std::min(a.x, b.x), hx = std::max(a.x, b.x), lz = std::min(a.y, b.y), hz = std::max(a.y, b.y);
    if (hx - lx < 1 || hz - lz < 1) return edges;
    for (int x = lx; x < hx; ++x) {
        edges.push_back({x, lz, true});
        edges.push_back({x, hz, true});
    }
    for (int z = lz; z < hz; ++z) {
        edges.push_back({lx, z, false});
        edges.push_back({hx, z, false});
    }
    return edges;
}

// Nom d'un meuble dans la langue du jeu (furniture.<id>.name ; français : build_catalog.xml).
std::string furnitureName(const build::FurnitureType& type) {
    return i18n::trData("furniture." + type.id + ".name", type.name);
}

} // namespace

namespace {
constexpr float kTaxiSpeed = 9.0f;      // m/s à l'écran, dans la rue devant la maison
constexpr float kTaxiLane = 1.6f;       // on roule à droite
constexpr float kTaxiReach = 45.0f;     // il arrive de cette distance
constexpr float kDroneCruise = 6.0f;    // drone de livraison : il vole bas, au-dessus de la rue (les repas ne montent pas haut)
constexpr float kDroneLow = 1.1f;       // au-dessus du point de dépose : le colis pend à 45 cm sous lui
constexpr float kDroneSpeed = 8.0f;     // m/s
constexpr float kDroneClimb = 1.6f;     // m/s en montée et en descente
constexpr float kTaxiLeave = 160.0f;    // il repart jusque-là, hors de vue, avant de disparaître (jamais au milieu de la rue)
constexpr float kBoardSeconds = 1.2f;   // portière : monter ou descendre
constexpr float kTaxiGap = 6.5f;        // deux taxis à la fois : l'un derrière l'autre

// Position et direction à « travelled » mètres le long d'une route.
std::pair<glm::vec2, glm::vec2> alongRoute(const world::RoadNetwork::Route& path, float travelled) {
    if (path.points.size() < 2) return {path.points.empty() ? glm::vec2(0.0f) : path.points.front(), glm::vec2(0.0f, 1.0f)};
    glm::vec2 direction = glm::normalize(path.points.back() - path.points[path.points.size() - 2]);
    glm::vec2 position = path.points.back();
    float remaining = travelled;
    for (size_t i = 0; i + 1 < path.points.size(); ++i) {
        const glm::vec2 a = path.points[i];
        const glm::vec2 b = path.points[i + 1];
        const float length = glm::distance(a, b);
        if (length < 1e-4f) continue;
        if (remaining <= length) {
            direction = (b - a) / length;
            position = a + direction * remaining;
            break;
        }
        remaining -= length;
    }
    return {position, direction};
}
} // namespace

LotScreen::LotScreen(Game& game, nlohmann::json save, std::string lotId)
    : Screen(game, "build"), save_(std::move(save)), lotId_(std::move(lotId)) {
    neighborhoods_ = world::Neighborhood::loadAll(game_.root() / "data" / "tuning" / "neighborhoods.xml");
    const world::Neighborhood& city = neighborhoods_.front();
    const auto it = std::ranges::find(city.lots, lotId_, &world::Lot::id);
    const int lotIndex = it != city.lots.end() ? static_cast<int>(it - city.lots.begin()) : 0;
    lot_ = city.lots[static_cast<size_t>(lotIndex)];
    catalog_ = std::make_unique<build::BuildCatalog>(build::BuildCatalog::load(game_.root() / "data" / "tuning" / "build_catalog.xml"));
    skyTuning_ = world::SkyTuning::load(game_.root() / "data" / "tuning" / "sky.xml");

    // Droits : propriétaire = tout ; locataire = meubler seulement ; sinon simple visite.
    if (const auto home = save_.find("home"); home != save_.end() && home->is_object() && home->value("lot", std::string()) == lotId_) {
        tenure_ = home->value("tenure", std::string("owner"));
    }

    // Plan : celui de la sauvegarde, sinon les murs extérieurs de la maison existante, sinon un terrain nu.
    const int width = static_cast<int>(std::lround(lot_.size.x));
    const int depth = static_cast<int>(std::lround(lot_.size.y));
    // Visite d'un lieu de la ville où la famille se trouve (arrivée en taxi) : mode vie, sans construction.
    if (tenure_.empty() && !lot_.residential()) {
        const auto location = save_.find("location");
        visiting_ = location != save_.end() && location->is_object() && location->value("lot", std::string()) == lotId_;
    }
    // Chez une famille d'habitants (maison habitée) où la famille vient d'arriver : mode vie dans leur maison.
    if (tenure_.empty() && lot_.residential() && !sim::householdName(save_, lotId_).empty()) {
        const auto location = save_.find("location");
        houseVisit_ = location != save_.end() && location->is_object() && location->value("lot", std::string()) == lotId_;
    }
    std::map<std::string, std::filesystem::path> fixtureModels;  // éléments fixes du lieu à part (contour au survol)
    if (visiting_) {
        // Les bâtiments du lieu bloquent le passage : un enclos de murs invisibles autour de chacun.
        blueprint_ = Blueprint(width, depth);
        std::vector<world::HouseShape> buildings;
        if (lot_.house) buildings.push_back(*lot_.house);
        for (const auto& annex : lot_.annexes) buildings.push_back(annex);
        for (const auto& shape : buildings) {
            const int bx = static_cast<int>(std::floor((static_cast<float>(width) - shape.width) * 0.5f + shape.offset.x));
            const int bz = static_cast<int>(std::floor((static_cast<float>(depth) - shape.depth) * 0.5f + shape.offset.y));
            blueprint_.addRoom(std::max(0, bx), std::max(0, bz), std::min(width, bx + static_cast<int>(std::ceil(shape.width))),
                               std::min(depth, bz + static_cast<int>(std::ceil(shape.depth))));
        }
        // Ambiances du lieu : la musique qui joue (cabine du DJ) se voit en notes animées au-dessus.
        if (!lot_.model.empty()) {
            auto ambientFile = lot_.model;
            ambientFile.replace_extension(".ambient.json");
            if (std::ifstream ain(ambientFile); ain) {
                try {
                    const auto json = nlohmann::json::parse(ain);
                    const glm::vec2 c = lot_.center;
                    for (const auto& src : json.value("sources", nlohmann::json::array())) {
                        if (src.value("kind", std::string()) != "music") continue;
                        music_.push_back({glm::vec3(c.x + src.value("x", 0.0f), src.value("y", 1.5f), c.y + src.value("z", 0.0f)),
                                          src.value("level", 0)});
                    }
                } catch (const std::exception& e) {
                    AFL_WARN("Ambiance du lieu {} illisible : {}", lotId_, e.what());
                }
            }
        }
        // Étage praticable du lieu (terrasse du bar...) : niveau 1 à la hauteur donnée, ses planchers, ses escaliers
        // et les emprises de l'étage (<lieu>.levels.json, repère local centré, m) ; avant le décor du rez-de-chaussée,
        // pour que les cases de l'escalier soient libres.
        if (!lot_.model.empty()) {
            auto levelsFile = lot_.model;
            levelsFile.replace_extension(".levels.json");
            if (std::ifstream lin(levelsFile); lin) {
                try {
                    const auto json = nlohmann::json::parse(lin);
                    const float hw = static_cast<float>(width) * 0.5f, hd = static_cast<float>(depth) * 0.5f;
                    // Cases dont le centre est dans le rectangle (repère local centré -> cases du terrain).
                    auto cells = [&](const nlohmann::json& r) {
                        const float x0 = r[0].get<float>() + hw, z0 = r[1].get<float>() + hd;
                        const float x1 = r[2].get<float>() + hw, z1 = r[3].get<float>() + hd;
                        int cx0 = static_cast<int>(std::ceil(x0 - 0.5f)), cx1 = static_cast<int>(std::floor(x1 - 0.5f)) + 1;
                        int cz0 = static_cast<int>(std::ceil(z0 - 0.5f)), cz1 = static_cast<int>(std::floor(z1 - 0.5f)) + 1;
                        if (cx1 <= cx0) cx0 = static_cast<int>(std::floor((x0 + x1) * 0.5f)), cx1 = cx0 + 1;
                        if (cz1 <= cz0) cz0 = static_cast<int>(std::floor((z0 + z1) * 0.5f)), cz1 = cz0 + 1;
                        return glm::ivec4(cx0, cz0, cx1, cz1);
                    };
                    blueprint_.setLevels(2);
                    blueprint_.setLevelHeight(json.value("height", 3.0f));
                    for (const auto& r : json.value("floors", nlohmann::json::array())) {
                        const glm::ivec4 c = cells(r);
                        for (int x = c.x; x < c.z; ++x) {
                            for (int z = c.y; z < c.w; ++z) blueprint_.setFloor(x, z, "lieu", 1);
                        }
                    }
                    for (const auto& st : json.value("stairs", nlohmann::json::array())) {
                        const glm::ivec4 c = cells(nlohmann::json::array({st.value("x0", 0.0f), st.value("z0", 0.0f),
                                                                          st.value("x1", 0.0f), st.value("z1", 0.0f)}));
                        const auto dir = st.value("dir", std::vector<int>{1, 0});
                        build::Stair stair;
                        stair.level = 0;
                        if (dir.size() == 2 && dir[0] != 0) {      // montée le long de x
                            stair.rotation = dir[0] > 0 ? 1 : 3;
                            stair.length = c.z - c.x;
                            stair.x = dir[0] > 0 ? c.x : c.z - 1;
                            stair.z = c.y;
                        } else {                                   // montée le long de z
                            stair.rotation = dir.size() == 2 && dir[1] > 0 ? 2 : 0;
                            stair.length = c.w - c.y;
                            stair.x = c.x;
                            stair.z = stair.rotation == 2 ? c.y : c.w - 1;
                        }
                        if (!blueprint_.addStair(stair)) AFL_WARN("Escalier du lieu {} non posé", lotId_);
                    }
                    for (const auto& r : json.value("obstacles", nlohmann::json::array())) {
                        const glm::ivec4 c = cells(r);
                        blueprint_.addObstacle(c.x, c.y, c.z - c.x, c.w - c.y, 1);
                    }
                } catch (const std::exception& e) {
                    AFL_WARN("Étage du lieu {} illisible : {}", lotId_, e.what());
                }
            }
        }
        // Décor modélisé du lieu (arbres, kiosque, bassin, tables...) : ses emprises, exportées par Blender.
        if (!lot_.model.empty()) {
            auto file = lot_.model;
            file.replace_extension(".obstacles.json");
            std::ifstream in(file);
            if (in) {
                try {
                    const auto data = nlohmann::json::parse(in);
                    for (const auto& r : data.value("rects", nlohmann::json::array())) {
                        // repère local centré sur la parcelle -> cases de la grille (on couvre toute case touchée)
                        const float x0 = r[0].get<float>() + static_cast<float>(width) * 0.5f;
                        const float z0 = r[1].get<float>() + static_cast<float>(depth) * 0.5f;
                        const float x1 = r[2].get<float>() + static_cast<float>(width) * 0.5f;
                        const float z1 = r[3].get<float>() + static_cast<float>(depth) * 0.5f;
                        // Forme exacte pour les collisions (le corps ne la traverse pas).
                        decorBoxes_.push_back({{(x0 + x1) * 0.5f, (z0 + z1) * 0.5f}, {std::abs(x1 - x0) * 0.5f, std::abs(z1 - z0) * 0.5f}, 0.0f, 0, -1});
                        // Cases dont le centre est dans l'emprise (les allées entre deux meubles restent libres) ;
                        // emprise plus fine qu'une case : la case de son milieu (un mur fin reste continu).
                        int cx0 = static_cast<int>(std::ceil(x0 - 0.5f));
                        int cz0 = static_cast<int>(std::ceil(z0 - 0.5f));
                        int cx1 = static_cast<int>(std::floor(x1 - 0.5f)) + 1;
                        int cz1 = static_cast<int>(std::floor(z1 - 0.5f)) + 1;
                        if (cx1 <= cx0) cx0 = static_cast<int>(std::floor((x0 + x1) * 0.5f)), cx1 = cx0 + 1;
                        if (cz1 <= cz0) cz0 = static_cast<int>(std::floor((z0 + z1) * 0.5f)), cz1 = cz0 + 1;
                        blueprint_.addObstacle(cx0, cz0, cx1 - cx0, cz1 - cz0);
                    }
                } catch (const std::exception& e) {
                    AFL_WARN("Obstacles du lieu {} illisibles : {}", lotId_, e.what());
                }
            }
            // Éléments fixes du lieu (bassins de la piscine publique...) : ils proposent leurs actions (Nager) ; leur
            // emprise (repère local centré, m) devient des cases entières, à l'intérieur de l'élément.
            auto fixtures = lot_.model;
            fixtures.replace_extension(".fixtures.json");
            if (std::ifstream fin(fixtures); fin) {
                try {
                    for (const auto& fx : nlohmann::json::parse(fin).value("fixtures", nlohmann::json::array())) {
                        const float hw = static_cast<float>(width) * 0.5f, hd = static_cast<float>(depth) * 0.5f;
                        int cx0 = static_cast<int>(std::ceil(fx.value("x0", 0.0f) + hw - 0.1f));
                        int cz0 = static_cast<int>(std::ceil(fx.value("z0", 0.0f) + hd - 0.1f));
                        int cx1 = static_cast<int>(std::floor(fx.value("x1", 0.0f) + hw + 0.1f));
                        int cz1 = static_cast<int>(std::floor(fx.value("z1", 0.0f) + hd + 0.1f));
                        // Élément plus fin qu'une case (comptoir, guichet de 80 cm) : la case qui contient son milieu.
                        if (cx1 <= cx0) {
                            cx0 = static_cast<int>(std::floor((fx.value("x0", 0.0f) + fx.value("x1", 0.0f)) * 0.5f + hw));
                            cx1 = cx0 + 1;
                        }
                        if (cz1 <= cz0) {
                            cz0 = static_cast<int>(std::floor((fx.value("z0", 0.0f) + fx.value("z1", 0.0f)) * 0.5f + hd));
                            cz1 = cz0 + 1;
                        }
                        if (cx1 <= cx0 || cz1 <= cz0) continue;
                        // rotation : côté d'où on l'utilise (0 : +Z, 1 : -X, 2 : -Z, 3 : +X), l'emprise reste la même.
                        const int rot = std::clamp(fx.value("rotation", 0), 0, 3);
                        const int sx = cx1 - cx0, sz = cz1 - cz0;
                        build::Furniture f{fx.value("id", std::string()), cx0, cz0, rot, rot % 2 ? sz : sx, rot % 2 ? sx : sz,
                                           std::clamp(fx.value("level", 0), 0, blueprint_.levels() - 1)};
                        // Les emprises du décor qui le chevauchent (plots de départ, barreaux d'une cage) s'effacent le
                        // temps de le poser, puis reviennent : elles bloquent toujours le passage.
                        std::vector<build::Furniture> lifted;
                        for (int i = static_cast<int>(blueprint_.furniture().size()) - 1; i >= 0; --i) {
                            const build::Furniture o = blueprint_.furniture()[static_cast<size_t>(i)];
                            if (o.id != "_obstacle" || o.level != f.level) continue;
                            if (f.x < o.x + o.spanX() && o.x < f.x + f.spanX() && f.z < o.z + o.spanZ() && o.z < f.z + f.spanZ()) {
                                lifted.push_back(o);
                                blueprint_.removeFurniture(i);
                            }
                        }
                        if (!blueprint_.place(f)) AFL_WARN("Élément fixe {} du lieu {} non posé", f.id, lotId_);
                        else if (const std::string m = fx.value("model", std::string()); !m.empty()) {
                            fixtureModels[build::LotView::fixtureKey(f.id, f.x, f.z)] = fixtures.parent_path() / m;
                        }
                        for (const build::Furniture& o : lifted) blueprint_.addObstacle(o.x, o.z, o.spanX(), o.spanZ(), o.level);
                    }
                } catch (const std::exception& e) {
                    AFL_WARN("Éléments fixes du lieu {} illisibles : {}", lotId_, e.what());
                }
            }
        }
    } else if (!lot_.plan.empty() && std::filesystem::exists(game_.root() / lot_.plan)) {
        // Maison modélisée d'après photos : sa structure vient toujours de son plan (niveaux, escalier, pièces,
        // portes, fenêtres, sols : le joueur ne la modifie jamais) ; seuls les meubles viennent de la sauvegarde.
        try {
            std::ifstream in(game_.root() / lot_.plan);
            const auto plan = nlohmann::json::parse(in);
            blueprint_ = Blueprint::fromJson(plan);
            houseModel_ = plan.value("model", std::string());
            if (save_.contains("lots") && save_["lots"].contains(lotId_)) {
                // Meubles gardés par la sauvegarde. Le plan peut avoir changé de style d'ameublement depuis
                // (tools/houses/ameublement.py : « role » = meuble de base remplacé) : un meuble d'origine resté à sa
                // place d'origine, jamais recoloré, prend le modèle et le coloris du style ; ce que le joueur a acheté
                // ou déplacé ne change pas.
                std::map<std::tuple<int, int, int, int>, std::pair<std::string, const nlohmann::json*>> styled;
                const nlohmann::json planFurniture = plan.value("furniture", nlohmann::json::array());   // gardée : on y pointe
                for (const auto& f : planFurniture) {
                    if (f.contains("role")) {
                        styled[{f.value("x", 0), f.value("z", 0), f.value("rot", 0), f.value("l", 0)}] = {f["role"].get<std::string>(), &f};
                    }
                }
                std::vector<build::Furniture> kept = Blueprint::fromJson(save_["lots"][lotId_]).furniture();
                for (build::Furniture& f : kept) {
                    const auto it = styled.find({f.x, f.z, f.rotation, f.level});
                    if (it == styled.end() || it->second.first != f.id || !f.variant.empty()) continue;
                    f.id = it->second.second->value("id", f.id);
                    f.variant = it->second.second->value("v", std::string());
                }
                blueprint_.setFurniture(std::move(kept));
            }
        } catch (const std::exception& e) {
            AFL_WARN("Plan de la maison {} illisible : {}", lotId_, e.what());
        }
    } else if (save_.contains("lots") && save_["lots"].contains(lotId_)) {
        blueprint_ = Blueprint::fromJson(save_["lots"][lotId_]);
    } else if (lot_.house && lot_.kind == "home") {
        // Maison livrée aménagée : cloisons, portes, meubles, peintures et sols selon ses chambres et salles de bain.
        build::StarterHouseSpec spec{width, depth, static_cast<int>(std::lround(lot_.house->width)),
                                     static_cast<int>(std::lround(lot_.house->depth)),
                                     static_cast<int>(std::lround(lot_.house->offset.x)),
                                     static_cast<int>(std::lround(lot_.house->offset.y)), lot_.bedrooms, lot_.bathrooms};
        blueprint_ = build::furnishedHouse(spec, [&](const std::string& id) {
            const auto* type = catalog_->find(id);
            return type ? glm::ivec2(type->width, type->depth) : glm::ivec2(0);
        });
    } else if (lot_.house && lot_.residential()) {
        blueprint_ = Blueprint::fromHouse(width, depth, static_cast<int>(std::lround(lot_.house->width)),
                                          static_cast<int>(std::lround(lot_.house->depth)),
                                          static_cast<int>(std::lround(lot_.house->offset.x)),
                                          static_cast<int>(std::lround(lot_.house->offset.y)));
    } else {
        blueprint_ = Blueprint(width, depth);
    }

    // En visite, le lieu reste dessiné par la ville (plage, parc, terrains...) ; chez soi, le plan le remplace.
    // En visite, le lieu est dessiné par la ville, sauf ses battants de portail (animés par la vue du terrain).
    city_ = game_.cityView(city, visiting_ ? -1 : lotIndex, visiting_ ? lotIndex : -1);
    view_ = std::make_unique<build::LotView>(game_.scene(), *catalog_, lot_.center - lot_.size * 0.5f, width, depth);
    view_->setFixtureModels(std::move(fixtureModels));
    // Meubles du lieu (<lieu>.furniture.json, écrit par build_city) : comme chez soi, ce sont des meubles du catalogue,
    // à part du bâtiment (repère : centre de la parcelle ; échelle par axe en hauteur et en profondeur).
    if (visiting_ && !lot_.model.empty()) {
        try {
            std::vector<build::LotView::DecorProp> props;
            for (auto& [file, m] : world::readLotFurniture(lot_.model)) props.push_back({file, m});
            view_->setDecorProps(props);
            if (!props.empty()) AFL_INFO("Lieu {} : {} meubles posés", lotId_, props.size());
        } catch (const std::exception& e) {
            AFL_WARN("Meubles du lieu {} illisibles : {}", lotId_, e.what());
        }
    }
    view_->setStructureVisible(!visiting_);
    // Maison modélisée dans Blender : ses morceaux (façades, cloisons, toit, porche, jardin) remplacent les murs dessinés.
    // Morceaux animés : ceux de la maison modélisée (parts.json), ou les battants du portail d'un lieu visité
    // (<lieu>.parts.json à côté de son modèle).
    std::filesystem::path partsFile;
    if (!houseModel_.empty()) partsFile = game_.root() / houseModel_ / "parts.json";
    else if (visiting_ && !lot_.model.empty()) partsFile = (game_.root() / lot_.model).replace_extension(".parts.json");
    if (!partsFile.empty() && std::filesystem::exists(partsFile)) {
        try {
            const auto folder = partsFile.parent_path();
            std::ifstream in(partsFile);
            std::vector<build::LotView::HousePart> parts;
            for (const auto& p : nlohmann::json::parse(in).value("parts", nlohmann::json::array())) {
                build::LotView::HousePart part{p.value("file", std::string()), p.value("side", std::string()), p.value("level", 0), std::nullopt};
                if (p.contains("edge")) {
                    const auto& e = p["edge"];
                    part.edge = build::Edge{e.value("x", 0), e.value("z", 0), e.value("h", true), e.value("level", 0)};
                }
                if (const auto s = p.find("slide"); s != p.end() && s->is_array() && s->size() == 3) {
                    part.slide = {(*s)[0].get<float>(), (*s)[1].get<float>(), (*s)[2].get<float>()};
                }
                if (const auto n = p.find("near"); n != p.end() && n->is_array() && n->size() == 2) {
                    part.near = glm::vec2((*n)[0].get<float>(), (*n)[1].get<float>());
                    part.radius = p.value("radius", 2.0f);
                }
                if (const auto h = p.find("hinge"); h != p.end() && h->is_array() && h->size() == 2) {
                    part.hinge = glm::vec2((*h)[0].get<float>(), (*h)[1].get<float>());
                    part.swing = p.value("swing", 0.0f);
                }
                if (const auto fc = p.find("facing"); fc != p.end() && fc->is_array() && fc->size() == 2) {
                    part.facing = glm::vec2((*fc)[0].get<float>(), (*fc)[1].get<float>());
                }
                if (const auto r = p.find("roam"); r != p.end() && r->is_array() && r->size() == 4) {
                    part.roam = glm::vec4((*r)[0].get<float>(), (*r)[1].get<float>(), (*r)[2].get<float>(), (*r)[3].get<float>());
                    if (const auto h = p.find("home"); h != p.end() && h->is_array() && h->size() == 2) {
                        part.home = glm::vec2((*h)[0].get<float>(), (*h)[1].get<float>());
                    }
                    part.yaw = p.value("yaw", 0.0f);
                    part.speed = p.value("speed", 0.5f);
                }
                if (const auto u = p.find("pulse"); u != p.end() && u->is_array() && u->size() == 3) {
                    part.pulse = glm::vec3((*u)[0].get<float>(), (*u)[1].get<float>(), (*u)[2].get<float>());
                    if (const auto a = p.find("amp"); a != p.end() && a->is_array() && a->size() == 3) {
                        part.pulseAmp = glm::vec3((*a)[0].get<float>(), (*a)[1].get<float>(), (*a)[2].get<float>());
                    }
                    part.period = p.value("period", 1.2f);
                    part.phase = p.value("phase", 0.0f);
                }
                parts.push_back(std::move(part));
            }
            view_->setHouse(parts, folder);
            if (city_) {   // places de stationnement de la parcelle : dalle pavée (vue de la ville), sans gazon dessous
                const auto& spots = lotSpots(lot_);
                view_->hideLawnWhere([&](glm::vec2 p) {
                    return std::ranges::any_of(spots, [&](const glm::vec3& s) { return world::NeighborhoodView::underParkingPad(s, p); });
                });
            }
        } catch (const std::exception& e) {
            AFL_WARN("Modèle de la maison {} illisible : {}", lotId_, e.what());
        }
    }
    Stage3D& stage = game_.stage();
    stage.showNeighborhood(city_.get());
    stage.showLot(view_.get());
    if (game_.takeKeepLotView()) {
        stage.moveLotCamera(lot_.center, std::max(lot_.size.x, lot_.size.y));   // d'un terrain à l'autre : pas de coupure
    } else {
        stage.setLotCamera(lot_.center, std::max(lot_.size.x, lot_.size.y));
    }
    stage.setFraming(Stage3D::Framing::Lot);

    for (const auto& f : catalog_->furniture) {
        if (f.fixture) continue;  // élément de la maison (piscine) : pas au catalogue
        const auto cat = std::ranges::find(catalog_->categories, f.category, &build::FurnitureCategory::id);
        furnitureChoices_.push_back({f.id, furnitureName(f), game_.economy().format(f.price), f.category,
                                     iconChar(cat != catalog_->categories.end() ? cat->icon : "e0cc"), f.id == furnitureId_});
    }
    for (const auto& c : catalog_->categories) {
        furnitureTabs_.push_back({c.id, i18n::tr("build.category." + c.id), iconChar(c.icon)});
    }
    if (!furnitureTabs_.empty()) furnitureCategory_ = furnitureTabs_.front().id;
    refreshFurnitureLabels();
    if (const auto* chosen = catalog_->find(furnitureId_); chosen && !chosen->variants.empty()) furnitureVariant_ = chosen->variants.front().id;
    if (const auto* d = catalog_->defaultOpening("door")) doorStyle_ = d->id;
    if (const auto* w = catalog_->defaultOpening("window")) windowStyle_ = w->id;
    if (!catalog_->paints.empty()) paintId_ = catalog_->paints.front().id;
    if (!catalog_->floors.empty()) floorId_ = catalog_->floors.front().id;
    refreshFinishes();
    lotName_ = i18n::placeText(lot_, "name");

    auto model = beginModel();
    if (auto choice = model.RegisterStruct<FurnitureChoice>()) {
        choice.RegisterMember("id", &FurnitureChoice::id);
        choice.RegisterMember("name", &FurnitureChoice::name);
        choice.RegisterMember("price", &FurnitureChoice::price);
        choice.RegisterMember("selected", &FurnitureChoice::selected);
        choice.RegisterMember("category", &FurnitureChoice::category);
        choice.RegisterMember("icon", &FurnitureChoice::icon);
        choice.RegisterMember("photo", &FurnitureChoice::photo);
    }
    model.RegisterArray<std::vector<FurnitureChoice>>();
    if (auto v = model.RegisterStruct<VariantChoice>()) {
        v.RegisterMember("id", &VariantChoice::id);
        v.RegisterMember("color", &VariantChoice::color);
        v.RegisterMember("label", &VariantChoice::label);
        v.RegisterMember("selected", &VariantChoice::selected);
    }
    model.RegisterArray<std::vector<VariantChoice>>();
    model.Bind("furniture_variants", &variantChoices_);
    model.BindEventCallback("set_variant", AFL_EVENT {
        if (!args.empty()) furnitureVariant_ = args[0].Get<std::string>();
        refreshVariants();
        setTool("furniture");
    });
    if (auto tab = model.RegisterStruct<FurnitureTab>()) {
        tab.RegisterMember("id", &FurnitureTab::id);
        tab.RegisterMember("label", &FurnitureTab::label);
        tab.RegisterMember("icon", &FurnitureTab::icon);
    }
    model.RegisterArray<std::vector<FurnitureTab>>();
    if (auto finish = model.RegisterStruct<FinishChoice>()) {
        finish.RegisterMember("id", &FinishChoice::id);
        finish.RegisterMember("kind", &FinishChoice::kind);
        finish.RegisterMember("name", &FinishChoice::name);
        finish.RegisterMember("price", &FinishChoice::price);
        finish.RegisterMember("color", &FinishChoice::color);
        finish.RegisterMember("selected", &FinishChoice::selected);
    }
    model.RegisterArray<std::vector<FinishChoice>>();
    model.Bind("finishes", &finishChoices_);
    model.BindEventCallback("set_finish", AFL_EVENT {
        if (args.size() < 2) return;
        const std::string kind = args[0].Get<std::string>();
        const std::string id = args[1].Get<std::string>();
        if (kind == "door") doorStyle_ = id;
        else if (kind == "window") windowStyle_ = id;
        else if (kind == "paint") paintId_ = id;
        else if (kind == "floor") floorId_ = id;
        refreshFinishes();
        setTool(kind);
    });
    model.Bind("furniture_tabs", &furnitureTabs_);
    model.Bind("furniture_category", &furnitureCategory_);
    model.BindEventCallback("set_category", AFL_EVENT {
        if (!args.empty()) furnitureCategory_ = args[0].Get<std::string>();
        model_.DirtyVariable("furniture_category");
        refreshVariants();   // vignettes du rayon ouvert
    });
    model.Bind("tool", &tool_);
    model.Bind("wall_mode", &wallMode_);
    model.Bind("can_undo", &canUndo_);
    model.Bind("can_redo", &canRedo_);
    model.Bind("lot_name", &lotName_);
    model.Bind("funds", &fundsLabel_);
    model.Bind("hint", &hint_);
    model.Bind("cost", &costLabel_);
    model.Bind("toast", &toast_);
    model.Bind("furniture", &furnitureChoices_);
    model.BindEventCallback("set_tool", AFL_EVENT { setTool(args.empty() ? "room" : args[0].Get<std::string>()); });
    model.BindEventCallback("set_furniture", AFL_EVENT {
        furnitureId_ = args.empty() ? furnitureId_ : args[0].Get<std::string>();
        for (auto& c : furnitureChoices_) c.selected = c.id == furnitureId_;
        const auto* type = catalog_->find(furnitureId_);
        furnitureVariant_ = type && !type->variants.empty() ? type->variants.front().id : std::string();
        refreshVariants();
        setTool("furniture");
    });
    // Étages : monter ou descendre d'un niveau (boutons, Page précédente / Page suivante).
    model.BindEventCallback("cycle_level", AFL_EVENT { setViewLevel(viewLevel_ + 1 < displayLevels() ? viewLevel_ + 1 : 0); });
    // Un seul bouton : murs hauts -> découpés -> bas -> hauts.
    model.BindEventCallback("cycle_walls", AFL_EVENT {
        wallMode_ = wallMode_ == "up" ? "cutaway" : wallMode_ == "cutaway" ? "down" : "up";
        redrawWalls();
        refresh();
    });
    model.BindEventCallback("set_walls", AFL_EVENT {
        if (!args.empty()) wallMode_ = args[0].Get<std::string>();
        redrawWalls();
        refresh();
    });
    // --- mode vie
    if (auto member = model.RegisterStruct<LiveMember>()) {
        member.RegisterMember("index", &LiveMember::index);
        member.RegisterMember("name", &LiveMember::name);
        member.RegisterMember("photo", &LiveMember::photo);
        member.RegisterMember("activity", &LiveMember::activity);
        member.RegisterMember("selected", &LiveMember::selected);
        member.RegisterMember("mood", &LiveMember::mood);
        member.RegisterMember("mood_color", &LiveMember::moodColor);
    }
    model.RegisterArray<std::vector<LiveMember>>();
    if (auto choice = model.RegisterStruct<ActionChoice>()) {
        choice.RegisterMember("id", &ActionChoice::id);
        choice.RegisterMember("label", &ActionChoice::label);
    }
    model.RegisterArray<std::vector<ActionChoice>>();
    if (auto chip = model.RegisterStruct<QueueChip>()) {
        chip.RegisterMember("position", &QueueChip::position);
        chip.RegisterMember("label", &QueueChip::label);
        chip.RegisterMember("icon", &QueueChip::icon);
        chip.RegisterMember("current", &QueueChip::current);
        chip.RegisterMember("progress", &QueueChip::progress);
    }
    model.RegisterArray<std::vector<QueueChip>>();
    model.Bind("action_queue", &queueChips_);
    if (auto bar = model.RegisterStruct<NeedBar>()) {
        bar.RegisterMember("label", &NeedBar::label);
        bar.RegisterMember("width", &NeedBar::width);
        bar.RegisterMember("level", &NeedBar::level);
        bar.RegisterMember("trend", &NeedBar::trend);
    }
    model.RegisterArray<std::vector<NeedBar>>();
    model.Bind("need_bars", &needBars_);
    if (auto chip = model.RegisterStruct<MoodletChip>()) chip.RegisterMember("label", &MoodletChip::label);
    model.RegisterArray<std::vector<MoodletChip>>();
    model.Bind("moodlets", &moodletChips_);
    model.Bind("mood_title", &moodTitle_);
    model.Bind("mood_color", &moodColor_);
    if (auto choice = model.RegisterStruct<MenuChoice>()) {
        choice.RegisterMember("id", &MenuChoice::id);
        choice.RegisterMember("label", &MenuChoice::label);
        choice.RegisterMember("detail", &MenuChoice::detail);
        choice.RegisterMember("color", &MenuChoice::color);
        choice.RegisterMember("image", &MenuChoice::image);
        choice.RegisterMember("minutes", &MenuChoice::minutes);
    }
    model.RegisterArray<std::vector<MenuChoice>>();
    model.Bind("menu_choices", &menuChoices_);
    model.Bind("menu_title", &menuTitle_);
    model.BindEventCallback("choose_menu", AFL_EVENT {
        if (live_ && !args.empty() && menuFurniture_ >= 0) {
            if (!live_->startAction(menuFurniture_, menuAction_, args[0].Get<std::string>())) say(i18n::tr("live.toast.queue_full"));
        }
        closeMenu();
        refreshLive();
    });
    model.BindEventCallback("close_menu", AFL_EVENT { closeMenu(); });
    // Téléphone : applications (services, météo, messages, famille) et leurs actions.
    if (auto line = model.RegisterStruct<PhoneLine>()) {
        line.RegisterMember("id", &PhoneLine::id);
        line.RegisterMember("title", &PhoneLine::title);
        line.RegisterMember("detail", &PhoneLine::detail);
    }
    model.RegisterArray<std::vector<PhoneLine>>();
    if (auto row = model.RegisterStruct<ChatRow>()) {
        row.RegisterMember("contact", &ChatRow::contact);
        row.RegisterMember("name", &ChatRow::name);
        row.RegisterMember("role", &ChatRow::role);
        row.RegisterMember("last", &ChatRow::last);
        row.RegisterMember("time", &ChatRow::time);
        row.RegisterMember("photo", &ChatRow::photo);
        row.RegisterMember("initial", &ChatRow::initial);
        row.RegisterMember("unread", &ChatRow::unread);
        row.RegisterMember("online", &ChatRow::online);
    }
    model.RegisterArray<std::vector<ChatRow>>();
    if (auto bubble = model.RegisterStruct<ChatBubble>()) {
        bubble.RegisterMember("mine", &ChatBubble::mine);
        bubble.RegisterMember("text", &ChatBubble::text);
        bubble.RegisterMember("time", &ChatBubble::time);
    }
    model.RegisterArray<std::vector<ChatBubble>>();
    if (auto choice = model.RegisterStruct<ChatChoice>()) {
        choice.RegisterMember("id", &ChatChoice::id);
        choice.RegisterMember("text", &ChatChoice::text);
    }
    model.RegisterArray<std::vector<ChatChoice>>();
    model.RegisterArray<std::vector<int>>();
    if (auto cell = model.RegisterStruct<FourCell>()) {
        cell.RegisterMember("who", &FourCell::who);
        cell.RegisterMember("legal", &FourCell::legal);
        cell.RegisterMember("win", &FourCell::win);
    }
    model.RegisterArray<std::vector<FourCell>>();
    if (auto qa = model.RegisterStruct<QuizAnswerRow>()) {
        qa.RegisterMember("text", &QuizAnswerRow::text);
        qa.RegisterMember("state", &QuizAnswerRow::state);
    }
    model.RegisterArray<std::vector<QuizAnswerRow>>();
    model.Bind("four_cells", &fourCells_);
    model.Bind("four_over", &fourOver_);
    model.Bind("four_status", &fourStatus_);
    model.Bind("quiz_question", &quizQuestion_);
    model.Bind("quiz_progress", &quizProgress_);
    model.Bind("quiz_score", &quizScore_);
    model.Bind("quiz_feedback", &quizFeedback_);
    model.Bind("quiz_answers", &quizAnswers_);
    model.Bind("quiz_answered", &quizAnswered_);
    model.Bind("quiz_done", &quizDone_);
    model.Bind("games_four_record", &gamesFourRecord_);
    model.Bind("games_quiz_record", &gamesQuizRecord_);
    model.BindEventCallback("games_open", AFL_EVENT {
        const std::string game = args.empty() ? std::string() : args[0].Get<std::string>();
        if (game == "four") {
            four_ = sim::FourInRow();
            fourWait_ = 0.0f;
        } else if (game == "quiz") {
            quiz_.start(quizTuning_, msgRng_);
            quizCounted_ = false;
        } else if (game == "ludo" || game == "pool" || game == "run" || game == "words" || game == "leaders") {
            gameAction("open", game);
            return;
        } else {
            return;
        }
        phoneApp_ = game;
        startPhoneGame();
        refreshPhone();
    });
    model.BindEventCallback("four_play", AFL_EVENT {
        // Une case touchée (index dans la grille) : le jeton tombe dans sa colonne ; l'ordinateur répond (tickGames).
        if (args.empty() || four_.over() || four_.turn() != 0) return;
        if (four_.play(args[0].Get<int>() % sim::FourInRow::kColumns) < 0) return;
        fourWait_ = 0.0f;
        if (four_.over()) finishGame("four", four_.winner() == 0, four_.winner() == 0 ? 1 : 0);
        refreshFour();
    });
    model.BindEventCallback("quiz_answer", AFL_EVENT {
        if (args.empty()) return;
        quiz_.answer(args[0].Get<int>());
        refreshQuiz();
    });
    model.BindEventCallback("quiz_next", AFL_EVENT {
        quiz_.next(msgRng_);
        refreshQuiz();
    });
    bindPhoneApps(model);
    bindShift(model);
    bindMoreApps(model);
    model.Bind("chat_tab", &chatTab_);
    model.Bind("chat_filter", &chatFilter_);
    model.Bind("chat_rows", &chatRows_);
    model.Bind("chat_bubbles", &chatBubbles_);
    model.Bind("chat_choices", &chatChoices_);
    model.Bind("chat_name", &chatName_);
    model.Bind("chat_status", &chatStatus_);
    model.Bind("chat_photo", &chatPhoto_);
    model.Bind("chat_initial", &chatInitial_);
    model.Bind("chat_typing", &chatTyping_);
    model.BindEventCallback("chat_tab_set", AFL_EVENT {
        chatTab_ = args.empty() ? std::string("chats") : args[0].Get<std::string>();
        refreshPhone();
    });
    model.BindEventCallback("chat_filter_set", AFL_EVENT {
        chatFilter_ = args.empty() ? std::string("all") : args[0].Get<std::string>();
        refreshPhone();
    });
    model.BindEventCallback("chat_open", AFL_EVENT {
        chatContact_ = args.empty() ? std::string() : args[0].Get<std::string>();
        phoneApp_ = "chat";
        refreshPhone();
    });
    model.BindEventCallback("phone_back", AFL_EVENT {
        const bool inGame = phoneApp_ == "four" || phoneApp_ == "quiz" || phoneApp_ == "ludo" || phoneApp_ == "pool" || phoneApp_ == "run" ||
                            phoneApp_ == "words" || phoneApp_ == "leaders";
        // Dans une appli à plusieurs écrans (fiche d'une entreprise, chapitre du guide...), on revient d'abord à sa liste.
        if (!appSel_.empty() && (phoneApp_ == "stocks" || phoneApp_ == "cars" || phoneApp_ == "dating" || phoneApp_ == "realty" || phoneApp_ == "taxi")) {
            appSel_.clear();
            refreshPhone();
            return;
        }
        if (phoneApp_ == "guide" && appTab_ != "topics" && !appTab_.empty()) {
            appTab_ = appTab_ == "chapter" && !guideTopic_.empty() ? "topic" : "topics";
            appSel_.clear();
            if (appTab_ == "topics") guideTopic_.clear();
            refreshPhone();
            return;
        }
        if (phoneApp_ == "courses" && !coursePhase_.empty()) {
            coursePhase_.clear();
            refreshPhone();
            return;
        }
        phoneApp_ = phoneApp_ == "chat" ? "messages" : inGame ? "games" : "";
        refreshPhone();
    });
    model.BindEventCallback("chat_choose", AFL_EVENT {
        // Répondre (ou écrire le premier) : le personnage choisi sort son téléphone ; la relation bouge selon le choix.
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        if (!live_ || !time_ || id.empty() || chatContact_.empty()) return;
        const std::string owner = actorUid();
        const auto contacts = contactsOf(owner, time_->clock().hour());
        const auto c = std::ranges::find_if(contacts, [&](const sim::Contact& x) { return x.uid == chatContact_; });
        if (c == contacts.end()) return;
        const float roll = std::uniform_real_distribution<float>(0.0f, 1.0f)(msgRng_);
        const long long minute = time_->clock().totalMinutes();
        const sim::Thread* t = messenger_.find(owner, c->uid);
        const bool invitation = t && t->pending == "outing_invite";   // invitation à sortir : accepter = rendez-vous
        const bool ok = t && !t->pending.empty() ? messenger_.reply(messagingTuning_, owner, c->uid, id, minute, live_->social(), roll, msgRng_)
                                                 : messenger_.write(messagingTuning_, owner, *c, id, minute, live_->social(), roll, msgRng_);
        if (!ok) return;
        if (invitation) answerInvitation(owner, c->uid, id == "accept");
        live_->startAnywhere("phone_text", c->name);
        save_["messages"] = messenger_.toJson();
        refreshPhone();
    });
    model.Bind("phone_open", &phoneOpen_);
    model.Bind("phone_app", &phoneApp_);
    model.Bind("phone_lines", &phoneLines_);
    model.Bind("phone_status", &phoneStatus_);
    model.Bind("phone_unread", &phoneUnread_);
    model.Bind("home_page", &homePage_);
    model.BindEventCallback("home_page_set", AFL_EVENT {
        homePage_ = args.empty() ? 0 : std::clamp(args[0].Get<int>(), 0, 1);
        model_.DirtyVariable("home_page");
    });
    model.Bind("phone_weather", &phoneWeather_);
    model.Bind("phone_money", &phoneMoney_);
    model.Bind("phone_tip_title", &phoneTipTitle_);
    model.Bind("phone_tip_text", &phoneTipText_);
    model.Bind("phone_tip_button", &phoneTipButton_);
    model.Bind("phone_tip_app", &phoneTipApp_);
    model.BindEventCallback("toggle_phone", AFL_EVENT {
        phoneOpen_ = !phoneOpen_;
        phoneApp_.clear();
        refreshPhone();
    });
    model.BindEventCallback("open_app", AFL_EVENT {
        phoneApp_ = args.empty() ? std::string() : args[0].Get<std::string>();
        appTab_.clear();
        appSel_.clear();
        refreshPhone();
    });
    // Cloche de l'écran d'accueil : Messages, sur l'onglet qui a du nouveau (les avis du jeu d'abord, sinon les
    // conversations) ; ouvrir l'onglet des avis les marque lus (refreshPhone), la pastille s'efface.
    model.BindEventCallback("open_bell", AFL_EVENT {
        phoneApp_ = "messages";
        chatTab_ = noticeUnread_ > 0 ? "notices" : "chats";
        appTab_.clear();
        appSel_.clear();
        refreshPhone();
        if (model_) model_.DirtyVariable("chat_tab");
    });
    model.BindEventCallback("phone_do", AFL_EVENT {
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        if (id.empty()) return;
        if (bankDo(id)) return;
        // Appeler, écrire : une action de la file (téléphone en main, là où il est).
        if (live_ && (id.rfind("call:", 0) == 0 || id.rfind("text:", 0) == 0)) {
            const size_t other = static_cast<size_t>(std::stoul(id.substr(5)));
            const bool call = id[0] == 'c';
            if (other < live_->count()) {
                if (live_->startAnywhere(call ? "phone_call" : "phone_text", live_->name(other))) {
                    phoneOpen_ = false;  // on range le téléphone de l'écran : il est dans sa main
                    phoneApp_.clear();
                } else {
                    say(i18n::tr("live.toast.queue_full"));
                }
            }
            refreshPhone();
            refreshLive();
            return;
        }
        // Taxi Tukki : la carte du quartier s'ouvre sur la commande (prix, attente), destination choisie.
        if (live_ && live_->away(static_cast<int>(live_->selected())) &&
            (id.rfind("ride:", 0) == 0 || id.rfind("job:", 0) == 0 || id == "quit_job")) {
            const bool there = live_->activity(live_->selected()) == "elsewhere";
            say(i18n::tr(there ? "live.toast.elsewhere" : "live.toast.at_work", about(live_->name(live_->selected()))));
            return;
        }
        if (id.rfind("ride:", 0) == 0) {
            // Seul le personnage choisi part ; si d'autres de la famille sont là, on lui demande qui vient avec lui.
            openCompanions(id.substr(5));
            return;
        }
        // Emplois : le personnage choisi prend ce métier (ou démissionne) ; le salaire suit l'horloge.
        if (live_ && (id.rfind("job:", 0) == 0 || id == "quit_job")) {
            applyForJob(id == "quit_job" ? std::string("quit") : id.substr(4));
            return;
        }
        if (!time_) return;
        for (const auto& n : time_->takeNotices()) {
            say(i18n::tr("time.notice." + n.kind, {{"name", n.who}, {"amount", game_.economy().format(n.amount)}, {"age", std::string()}}));
        }
        fundsLabel_ = game_.economy().format(funds());
        refreshPhone();
        refresh();
    });
    model.Bind("mode", &mode_);
    model.Bind("can_live", &canLive_);
    model.Bind("can_build", &canBuild_);
    model.Bind("live_members", &liveMembers_);
    model.Bind("action_choices", &actionChoices_);
    model.Bind("action_title", &actionTitle_);
    model.Bind("action_left", &actionLeft_);
    model.Bind("action_top", &actionTop_);
    model.Bind("clock_time", &clockTime_);
    model.Bind("weather_label", &weatherLabel_);
    model.Bind("clock_date", &clockDate_);
    model.Bind("clock_speed", &clockSpeed_);
    model.Bind("clock_boost", &clockBoost_);
    model.Bind("clock_boost_label", &clockBoostLabel_);
    model.Bind("multi_level", &multiLevel_);
    if (auto companion = model.RegisterStruct<Companion>()) {
        companion.RegisterMember("index", &Companion::index);
        companion.RegisterMember("name", &Companion::name);
        companion.RegisterMember("photo", &Companion::photo);
        companion.RegisterMember("going", &Companion::going);
    }
    model.RegisterArray<std::vector<Companion>>();
    model.Bind("companions", &companions_);
    model.Bind("companions_title", &companionsTitle_);
    model.BindEventCallback("toggle_companion", AFL_EVENT {
        if (args.empty()) return;
        const int i = args[0].Get<int>();
        for (Companion& c : companions_) {
            if (c.index == i) c.going = !c.going;
        }
        if (model_) model_.DirtyVariable("companions");
    });
    model.BindEventCallback("depart_ride", AFL_EVENT { departRide(); });
    model.BindEventCallback("cancel_ride", AFL_EVENT {
        companions_.clear();
        if (model_) model_.DirtyVariable("companions");
    });
    model.Bind("view_level", &viewLevel_);
    model.Bind("level_label", &levelLabel_);
    model.BindEventCallback("set_mode", AFL_EVENT {
        if (!args.empty()) setMode(args[0].Get<std::string>());
    });
    model.BindEventCallback("center_member", AFL_EVENT {  // double-clic sur un portrait : la caméra se verrouille sur lui
        if (!live_ || args.empty()) return;
        live_->select(static_cast<size_t>(args[0].Get<int>()));
        followSelected();
        refreshLive();
    });
    model.BindEventCallback("select_member", AFL_EVENT {
        if (live_ && !args.empty()) live_->select(static_cast<size_t>(args[0].Get<int>()));
        fundsLabel_ = game_.economy().format(funds());  // l'argent affiché est le sien
        if (phoneOpen_ && phoneApp_ == "bank") {
            bankView_.clear();
            refreshPhone();
        }
        refreshLive();
    });
    model.BindEventCallback("do_action", AFL_EVENT {
        if (live_ && !args.empty() && actionPerson_ >= 0) {
            if (!live_->startWithPerson(args[0].Get<std::string>(), static_cast<size_t>(actionPerson_))) say(i18n::tr("live.toast.queue_full"));
        } else if (live_ && !args.empty() && actionFurniture_ >= 0) {
            const std::string action = args[0].Get<std::string>();
            const live::Interaction* in = live_->interaction(action);
            if (in && in->requirement == "stored" && live_->stock().empty()) {
                say(i18n::tr("live.toast.fridge_empty", {{"name", live_->name(live_->selected())}}));  // rien de cuisiné
            } else if (in && !in->menu.empty()) {
                openMenu(actionFurniture_, action);  // d'abord choisir le plat, l'en-cas, la boisson
            } else if (!live_->startAction(actionFurniture_, action)) {
                say(i18n::tr("live.toast.queue_full"));
            }
        }
        closeActions();
        refreshLive();
    });
    model.BindEventCallback("close_actions", AFL_EVENT { closeActions(); });
    model.BindEventCallback("cancel_action", AFL_EVENT {  // position dans la file (0 : en cours)
        if (live_) live_->cancel(args.empty() ? 0 : static_cast<size_t>(std::max(0, args[0].Get<int>())));
        refreshLive();
    });
    // Discussions (clic sur une personne), relations, travail, bulles.
    if (auto tab = model.RegisterStruct<SocialTab>()) {
        tab.RegisterMember("id", &SocialTab::id);
        tab.RegisterMember("icon", &SocialTab::icon);
        tab.RegisterMember("label", &SocialTab::label);
    }
    model.RegisterArray<std::vector<SocialTab>>();
    if (auto item = model.RegisterStruct<SocialItem>()) {
        item.RegisterMember("id", &SocialItem::id);
        item.RegisterMember("category", &SocialItem::category);
        item.RegisterMember("label", &SocialItem::label);
        item.RegisterMember("tone", &SocialItem::tone);
        item.RegisterMember("usable", &SocialItem::usable);
        item.RegisterMember("reason", &SocialItem::reason);
    }
    model.RegisterArray<std::vector<SocialItem>>();
    if (auto b = model.RegisterStruct<BubbleView>()) {
        b.RegisterMember("left", &BubbleView::left);
        b.RegisterMember("top", &BubbleView::top);
        b.RegisterMember("icon", &BubbleView::icon);
        b.RegisterMember("speaking", &BubbleView::speaking);
    }
    model.RegisterArray<std::vector<BubbleView>>();
    if (auto c = model.RegisterStruct<RelationCard>()) {
        c.RegisterMember("name", &RelationCard::name);
        c.RegisterMember("photo", &RelationCard::photo);
        c.RegisterMember("family", &RelationCard::family);
        c.RegisterMember("level", &RelationCard::level);
        c.RegisterMember("friendship", &RelationCard::friendship);
        c.RegisterMember("negative", &RelationCard::negative);
        c.RegisterMember("romance", &RelationCard::romance);
        c.RegisterMember("romance_width", &RelationCard::romanceWidth);
        c.RegisterMember("trust_width", &RelationCard::trustWidth);
        c.RegisterMember("respect_width", &RelationCard::respectWidth);
        c.RegisterMember("familiarity_width", &RelationCard::familiarityWidth);
        c.RegisterMember("jealousy_width", &RelationCard::jealousyWidth);
        c.RegisterMember("distrust", &RelationCard::distrust);
        c.RegisterMember("contempt", &RelationCard::contempt);
        c.RegisterMember("jealous", &RelationCard::jealous);
        c.RegisterMember("facts", &RelationCard::facts);
        c.RegisterMember("unknown", &RelationCard::unknown);
        c.RegisterMember("memories", &RelationCard::memories);
        c.RegisterMember("grudge", &RelationCard::grudge);
        c.RegisterMember("date", &RelationCard::date);
        c.RegisterMember("age", &RelationCard::age);
        c.RegisterMember("job", &RelationCard::job);
        c.RegisterMember("home", &RelationCard::home);
        c.RegisterMember("couple", &RelationCard::couple);
    }
    model.RegisterArray<std::vector<RelationCard>>();
    if (auto j = model.RegisterStruct<JobCard>()) {
        j.RegisterMember("id", &JobCard::id);
        j.RegisterMember("name", &JobCard::name);
        j.RegisterMember("hours", &JobCard::hours);
        j.RegisterMember("days", &JobCard::days);
        j.RegisterMember("pay", &JobCard::pay);
        j.RegisterMember("current", &JobCard::current);
    }
    model.RegisterArray<std::vector<JobCard>>();
    model.RegisterArray<std::vector<std::string>>();
    model.Bind("social_tabs", &socialTabs_);
    model.Bind("social_items", &socialItems_);
    model.Bind("social_category", &socialCategory_);
    model.Bind("social_title", &socialTitle_);
    model.Bind("social_sub", &socialSub_);
    model.Bind("bubbles", &bubbles_);
    if (auto note = model.RegisterStruct<NoteView>()) {
        note.RegisterMember("left", &NoteView::left);
        note.RegisterMember("top", &NoteView::top);
        note.RegisterMember("icon", &NoteView::icon);
        note.RegisterMember("opacity", &NoteView::opacity);
        note.RegisterMember("size", &NoteView::size);
    }
    model.RegisterArray<std::vector<NoteView>>();
    model.Bind("notes", &notes_);
    model.Bind("relations_open", &relationsOpen_);
    model.Bind("relation_cards", &relationCards_);
    model.Bind("relations_title", &relationsTitle_);
    model.Bind("relation", &relation_);
    model.Bind("relation_shown", &relationShown_);
    // Vignette cliquée : la fiche de la personne ; retour : la grille.
    model.BindEventCallback("relation_show", AFL_EVENT {
        relationUid_ = args.empty() ? std::string() : args[0].Get<std::string>();
        refreshRelations();
    });
    model.BindEventCallback("relation_back", AFL_EVENT {
        relationUid_.clear();
        refreshRelations();
    });
    model.Bind("jobs_open", &jobsOpen_);
    model.Bind("job_cards", &jobCards_);
    model.Bind("jobs_status", &jobsStatus_);
    model.BindEventCallback("social_tab", AFL_EVENT {
        if (!args.empty()) socialCategory_ = args[0].Get<std::string>();
        model_.DirtyVariable("social_category");
    });
    model.BindEventCallback("social_do", AFL_EVENT {
        if (live_ && !args.empty() && actionPerson_ >= 0) {
            const std::string id = args[0].Get<std::string>();
            const auto it = std::ranges::find(socialItems_, id, &SocialItem::id);
            if (it != socialItems_.end() && it->usable &&
                !live_->startWithPerson(id, static_cast<size_t>(actionPerson_))) {
                say(i18n::tr("live.toast.queue_full"));
            }
        }
        closeActions();
        refreshLive();
    });
    model.BindEventCallback("close_relations", AFL_EVENT {
        relationsOpen_ = false;
        jobsOpen_ = false;
        model_.DirtyVariable("relations_open");
        model_.DirtyVariable("jobs_open");
    });
    model.BindEventCallback("close_jobs", AFL_EVENT {
        jobsOpen_ = false;
        model_.DirtyVariable("jobs_open");
    });
    model.BindEventCallback("job_take", AFL_EVENT {
        if (!args.empty()) takeJob(args[0].Get<std::string>());
    });
    model.Bind("debug_open", &debugOpen_);
    model.Bind("debug_lines", &debugLines_);
    model.Bind("camera_mode", &cameraMode_);
    cameraLabel_ = i18n::tr("camera." + cameraMode_);
    model.Bind("camera_label", &cameraLabel_);
    model.Bind("needs_open", &needsOpen_);
    model.BindEventCallback("toggle_needs", AFL_EVENT {
        needsOpen_ = !needsOpen_;
        model_.DirtyVariable("needs_open");
    });
    // Caméra : libre -> isométrique -> à l'épaule (mode vie) -> libre.
    model.BindEventCallback("cycle_camera", AFL_EVENT {
        const std::string next = cameraMode_ == "free" ? "iso" : cameraMode_ == "iso" && mode_ == "live" ? "follow" : "free";
        setCamera(next);
    });
    // Avance rapide : rapide, puis ultra-rapide au clic suivant.
    model.BindEventCallback("speed_fast", AFL_EVENT {
        setSpeed(clockSpeed_ == 2 ? sim::GameSpeed(3) : sim::GameSpeed(2));
    });
    // Raccourcis de la carte du personnage.
    model.BindEventCallback("hud", AFL_EVENT {
        const std::string what = args.empty() ? std::string() : args[0].Get<std::string>();
        if (what == "phone") {
            phoneOpen_ = !phoneOpen_;
            phoneApp_.clear();
            refreshPhone();
            return;
        }
        if (what == "relations") {
            relationsOpen_ = !relationsOpen_;
            relationUid_.clear();
            jobsOpen_ = false;
            refreshRelations();
            refresh();
            return;
        }
        if (what == "work") {
            jobsOpen_ = !jobsOpen_;
            relationsOpen_ = false;
            refreshJobs();
            refresh();
            return;
        }
        if (what == "eat" && live_) {
            // Manger : ce qu'il reste au frigo (plats cuisinés) ; la fenêtre de choix s'ouvre directement.
            const auto& items = blueprint_.furniture();
            for (size_t i = 0; i < items.size(); ++i) {
                for (const std::string& a : live_->actionsFor(static_cast<int>(i))) {
                    const live::Interaction* in = live_->interaction(a);
                    if (!in || in->requirement != "stored") continue;
                    if (live_->stock().empty()) say(i18n::tr("live.toast.fridge_empty", {{"name", live_->name(live_->selected())}}));
                    else openMenu(static_cast<int>(i), a);
                    return;
                }
            }
            say(i18n::tr("hud.no_fridge"));
        } else if (what == "shop") {
            if (canBuild_) setMode("build");
            else say(i18n::tr("hud.no_build"));
        } else {
            phoneOpen_ = true;
            phoneApp_ = what == "social" ? "contacts" : what == "career" ? "jobs" : std::string();
            refreshPhone();
        }
    });
    model.BindEventCallback("set_camera", AFL_EVENT {
        if (!args.empty()) setCamera(args[0].Get<std::string>());
    });
    model.BindEventCallback("set_speed", AFL_EVENT {
        if (!args.empty()) setSpeed(static_cast<sim::GameSpeed>(std::clamp(args[0].Get<int>(), 0, 3)));
    });
    model.BindEventCallback("undo", AFL_EVENT { undoStep(); });
    model.BindEventCallback("redo", AFL_EVENT { redoStep(); });
    model.BindEventCallback("back", AFL_EVENT { onEscape(); });
    model.BindEventCallback("options", AFL_EVENT { game_.openSettings(); });

    rebuild();
    if (tenure_.empty()) {
        refreshHint();
    } else {
        setTool("furniture");
    }
    // Sa propre maison : on y entre en mode vie (la famille, le temps qui passe) ; construction au bouton.
    canBuild_ = !tenure_.empty();
    canLive_ = canBuild_ || visiting_ || houseVisit_;
    if (canLive_) {
        interactions_ = std::make_unique<live::Interactions>(live::Interactions::load(game_.root() / "data" / "tuning" / "interactions.xml"));
        timeTuning_ = sim::TimeTuning::load(game_.root() / "data" / "tuning" / "time.xml");
        careers_ = sim::Careers::load(game_.root() / "data" / "tuning" / "careers.xml");
        personality_ = std::make_unique<sim::Personality>(game_.root());
        aging_ = sim::AgingTuning::load(game_.root() / "data" / "tuning" / "aging.xml");
        time_ = std::make_unique<sim::TimeSession>(save_, timeTuning_, careers_, aging_);
        utilitiesTuning_ = sim::UtilitiesTuning::load(game_.root() / "data" / "tuning" / "utilities.xml");
        bankTuning_ = sim::BankTuning::load(game_.root() / "data" / "tuning" / "bank.xml");
        time_->attachUtilities(utilitiesTuning_);  // factures du foyer (électricité, eau, taxe)
        time_->attachBank(bankTuning_);            // épargne et micro-crédits
        schoolTuning_ = sim::SchoolTuning::load(game_.root());
        time_->attachSchool(schoolTuning_);        // école, collège, université (docs/plan-ecole.md)
        time_->setNormalRate(timeTuning_.normalMinutesPerSecond);
        time_->setLifespan(game_.settings().lifespan);
        // Météo : graine propre à la partie (tirée une fois, enregistrée) : même ciel après rechargement.
        weatherTuning_ = sim::WeatherTuning::load(game_.root() / "data" / "tuning" / "weather.xml");
        if (!save_.contains("weather_seed")) save_["weather_seed"] = static_cast<uint64_t>(std::random_device{}()) << 20 ^ SDL_GetTicks();
        weather_ = std::make_unique<sim::Weather>(weatherTuning_, save_["weather_seed"].get<uint64_t>());
        messagingTuning_ = sim::MessagingTuning::load(game_.root() / "data" / "tuning" / "messages.xml");
        quizTuning_ = sim::QuizTuning::load(game_.root() / "data" / "tuning" / "quiz.xml");
        wordTuning_ = sim::WordTuning::load(game_.root() / "data" / "tuning" / "words.xml");
        challengeTuning_ = sim::ChallengeTuning::load(game_.root() / "data" / "tuning" / "challenges.xml");
        stockTuning_ = sim::StockTuning::load(game_.root() / "data" / "tuning" / "stocks.xml");
        blinkTuning_ = sim::BlinkTuning::load(game_.root() / "data" / "tuning" / "blink.xml");
        egovTuning_ = sim::EGovTuning::load(game_.root() / "data" / "tuning" / "egov.xml");
        newsTuning_ = sim::NewsTuning::load(game_.root() / "data" / "tuning" / "news.xml");
        sim::importBankDocuments(save_, egovTuning_);
        retireOldFeatures();
        blinkInstalled_ = sim::installed(save_, "blink");
        householdTuning_ = sim::HouseholdTuning::load(game_.root() / "data" / "tuning" / "household.xml");
        businessTuning_ = sim::BusinessTuning::load(game_.root() / "data" / "tuning" / "business.xml");
        courseTuning_ = sim::CourseTuning::load(game_.root() / "data" / "tuning" / "courses.xml");
        healthTuning_ = sim::HealthTuning::load(game_.root() / "data" / "tuning" / "health.xml");
        datingTuning_ = sim::DatingTuning::load(game_.root() / "data" / "tuning" / "dating.xml");
        coupleTuning_ = sim::CoupleLifeTuning::load(game_.root() / "data" / "tuning" / "dating.xml");
        realtyTuning_ = sim::RealtyTuning::load(game_.root() / "data" / "tuning" / "realty.xml");
        messenger_ = sim::Messenger::fromJson(save_.value("messages", nlohmann::json::array()));
        feedTuning_ = sim::FeedTuning::load(game_.root() / "data" / "tuning" / "posts.xml");
        feed_ = sim::SocialFeed::fromJson(save_.value("palabre", nlohmann::json::object()).value("feed", nlohmann::json::object()));
        // Arrivée dans un lieu : du côté de la route la plus proche (là où le taxi dépose la famille).
        std::optional<glm::ivec2> arrival;
        if (visiting_ || houseVisit_) {
            const world::RoadNetwork roads(city.roads);
            // Lieu : devant son entrée principale (façade, grand portail, côté rue), jamais par l'arrière.
            const glm::vec2 door = lot_.residential() ? lot_.center : world::frontEntrance(lot_, city.roads);
            const glm::vec2 curb = (lot_.residential() ? roads.nearestRoadPoint(lot_.center) : door) - (lot_.center - lot_.size * 0.5f);
            arrival = glm::ivec2(std::clamp(static_cast<int>(curb.x), 0, width - 1), std::clamp(static_cast<int>(curb.y), 0, depth - 1));
        }
        live_ = std::make_unique<live::LiveMode>(game_.scene(), game_.root(), save_, lotId_, *catalog_, *interactions_,
                                                 blueprint_, lot_.center - lot_.size * 0.5f, arrival);
        // Tout ce qui est modélisé a sa collision : géométrie de la maison ou du lieu, rectangles du décor des lieux.
        live_->setDecor(view_->decorOccupancy(blueprint_), decorBoxes_);
        // Vie de la ville (data/tuning/world_life.xml) : réputation des rencontres sur ce terrain.
        worldLife_ = sim::WorldLifeTuning::load(game_.root() / "data" / "tuning" / "world_life.xml");
        cityEconomy_ = sim::CityEconomyTuning::load(game_.root() / "data" / "tuning" / "world_life.xml");
        worldNeeds_ = sim::NeedsTuning::load(game_.root() / "data" / "tuning" / "needs.xml");
        live_->setReputationTuning({worldLife_.repChatGood, worldLife_.repChatBad, worldLife_.repAccident, worldLife_.repFilthy,
                                    worldLife_.firstMeet});
        // Cour commune : les studios des voisins sont fermés ; le nôtre et les parties communes sont ouverts.
        if (!lot_.units.empty()) {
            shared_ = true;
            const std::string myUnit = !tenure_.empty() && save_.contains("home") ? save_["home"].value("unit", std::string()) : std::string();
            std::vector<build::Zone> closed;
            for (const world::RentalUnit& u : lot_.units) {
                if (!myUnit.empty() && u.id == myUnit) {
                    ownUnit_ = u;
                } else {
                    for (const glm::ivec4& r : u.rects) closed.push_back({r, u.level});
                }
            }
            view_->setClosedAreas(closed);
            live_->setClosedAreas(std::move(closed));
            redrawWalls();  // plafonds et murs des studios voisins
            AFL_INFO("Cour commune {} : studio {} ({} studios de voisins fermés)", lot_.id, myUnit.empty() ? "aucun" : myUnit,
                     lot_.units.size() - (ownUnit_ ? 1 : 0));
        }
        // Trajets du travail : la route devant le terrain, le taxi, les tarifs.
        lotRoads_ = std::make_unique<world::RoadNetwork>(city.roads);
        // Promenade : la ville à pied autour du terrain (trottoirs, rues, allées), et la caméra qui peut l'y suivre.
        if (city_) {
            cityWalk_ = std::make_unique<world::CityWalk>(city_->neighborhood());
            live_->setCityWalk(cityWalk_.get());
            game_.stage().setLotRoam(std::max(city_->neighborhood().size.x, city_->neighborhood().size.y) * 0.5f + 10.0f);
        }
        transport_ =sim::Transport::load(game_.root() / "data" / "tuning" / "transport.xml");
        // Arrêt du taxi : devant l'entrée principale d'un lieu (côté rue de sa façade), sinon la route la plus proche.
        curbRoad_ = lot_.residential() ? lotRoads_->nearestRoadPoint(lot_.center)
                                       : lotRoads_->nearestRoadPoint(world::frontEntrance(lot_, city.roads) +
                                                                     world::streetSide(lot_, city.roads) * 2.0f);
        AFL_INFO("Arrêt du taxi : route ({:.1f}, {:.1f}), terrain centré en ({:.1f}, {:.1f}) de {:.0f} x {:.0f} m", curbRoad_.x, curbRoad_.y,
                 lot_.center.x, lot_.center.y, lot_.size.x, lot_.size.y);
        {
            // Il attend sur le trottoir, du côté de la maison, là où le taxi s'arrête (voie de droite, côté terrain).
            const glm::vec2 toLot = !lot_.residential() ? -world::streetSide(lot_, city.roads)
                                    : glm::length(lot_.center - curbRoad_) > 1e-3f ? glm::normalize(lot_.center - curbRoad_) : glm::vec2(0.0f, -1.0f);
            curbLot_ = curbRoad_ + toLot * (kCurbFromAxis) - (lot_.center - lot_.size * 0.5f);
        }
        // Maison clôturée : on sort et on rentre par le grand portail. S'il ne donne pas sur la route, le chemin à pied
        // passe par les trottoirs et les allées entre les maisons (jamais à travers une maison) ; le taxi attend là où
        // ce chemin rejoint la chaussée.
        if (lot_.residential() && blueprint_.fenced() && live_ && city_) {
            const auto& gates = blueprint_.gates();
            const auto widest = std::ranges::max_element(gates, {}, [](const build::Blueprint::Gate& g) { return g.x1 - g.x0; });
            const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
            const glm::vec2 gateOut = origin + glm::vec2(static_cast<float>(widest->x0 + widest->x1) * 0.5f, static_cast<float>(blueprint_.depth()) + 0.6f);
            if (const auto foot = footPathToRoad(gateOut); foot.size() >= 2) {
                curbRoad_ = lotRoads_->nearestRoadPoint(foot.front());
                curbLot_ = foot.front() - origin;
                std::vector<glm::vec2> walk;   // du portail jusqu'au trottoir où le taxi s'arrête
                for (auto it = foot.rbegin(); it != foot.rend(); ++it) walk.push_back(*it - origin);
                live_->setStreetWalk(std::move(walk));
                AFL_INFO("Sortie par le grand portail : {} m à pied jusqu'à la route", static_cast<int>(glm::distance(foot.front(), gateOut)));
            }
        }
        if (!transport_.classes.empty()) {
            const auto file = game_.root() / "assets" / "city" / "vehicules" / (transport_.classes.front().vehicle + ".glb");
            try {
                if (std::filesystem::exists(file)) taxiModel_ = std::make_unique<SkinnedModel>(game_.scene(), file);
                const auto bus = game_.root() / "assets" / "city" / "vehicules" / "car_scolaire.glb";
                if (std::filesystem::exists(bus)) busModel_ = std::make_unique<SkinnedModel>(game_.scene(), bus);
                const auto scooter = game_.root() / "assets" / "city" / "vehicules" / "scooter.glb";
                if (std::filesystem::exists(scooter)) scooterModel_ = std::make_unique<SkinnedModel>(game_.scene(), scooter);
                const auto drone = game_.root() / "assets" / "city" / "vehicules" / "drone_livraison.glb";
                const auto rotor = game_.root() / "assets" / "city" / "vehicules" / "drone_helice.glb";
                if (std::filesystem::exists(drone) && std::filesystem::exists(rotor)) {
                    droneModel_ = std::make_unique<SkinnedModel>(game_.scene(), drone);
                    droneRotorModel_ = std::make_unique<SkinnedModel>(game_.scene(), rotor);
                }
                const auto bag = game_.root() / "assets" / "props" / "delivery_bag.glb";
                if (std::filesystem::exists(bag)) bagModel_ = std::make_unique<SkinnedModel>(game_.scene(), bag);
            } catch (const std::exception& e) {
                AFL_WARN("Taxi non chargé : {}", e.what());
            }
        }
        for (const auto& member : save_["sims"]) {  // au travail (ou en classe) au moment de la sauvegarde
            if (member.value("at_work", false)) live_->setAway(member.value("uid", std::string()), workNeeds(member));
            else if (member.value("at_school", false)) live_->setAway(member.value("uid", std::string()), schoolNeeds(member));
        }
        restoreTrips();   // trajets en cours au moment de la sauvegarde : travail, école, course Cab, promenade, livraisons
        if (const auto cab = save_.find("arrival_cab"); cab != save_.end() && cab->is_object() && lotRoads_) {
            // Arrivée en Cab : la voiture est là, arrêtée sur la voie la plus proche de l'entrée ; elle repartira.
            const glm::vec2 step{cab->value("x", 0.0f), cab->value("z", 0.0f)};
            const glm::vec2 stop = lotRoads_->nearestRoadPoint(step);
            glm::vec2 dir = glm::length(step - stop) > 1e-3f ? glm::normalize(step - stop) : glm::vec2(0.0f, 1.0f);
            dir = {dir.y, -dir.x};   // le long de la route
            const glm::vec2 to = lotRoads_->nearestRoadPoint(stop + dir * kTaxiReach);
            auto path = lotRoads_->route(stop, to);
            if (!path.found || path.points.size() < 2) path = {true, {stop, stop + dir * kTaxiReach}, kTaxiReach};
            dropOff_ = DropOff{rideVehicle(cab->value("class", std::string())), std::move(path)};
            save_.erase("arrival_cab");
        }
        setMode("live");
    }
    // Maison à étages : boutons d'étage ; on commence au niveau du personnage choisi.
    multiLevel_ = true;  // le bouton d'étage est toujours là (le joueur le veut en permanence)
    followedLevel_ = live_ ? live_->levelOf(live_->selected()) : 0;
    viewLevel_ = -1;
    open("build.rml");
    setViewLevel(followedLevel_);
    if (tenure_ == "tenant" && mode_ == "build") say(i18n::tr("build.toast.tenant"));
}

void LotScreen::retranslate() {
    lotName_ = i18n::placeText(lot_, "name");
    for (auto& tab : furnitureTabs_) tab.label = i18n::tr("build.category." + tab.id);
    for (auto& choice : furnitureChoices_) {
        if (const auto* type = catalog_->find(choice.id)) {
            choice.name = furnitureName(*type);
            choice.price = game_.economy().format(type->price);
        }
    }
    toast_.clear();
    costLabel_.clear();
    refreshHint();
    refreshLabels();
}

LotScreen::~LotScreen() {
    game_.stage().setFocus(glm::vec4(0.0f));   // plus de personnage suivi hors du terrain
    game_.ui().setWorldCursor("");
    Stage3D& stage = game_.stage();
    stage.setPointLights({});
    stage.setAtmosphere({});
    stage.setSky(std::nullopt);
    stage.followOnLot(false);
    stage.showActors({});
    stage.showProps({});
    stage.showMarker(std::nullopt);
    stage.showLot(nullptr);
    stage.showNeighborhood(nullptr);
    stage.setFraming(Stage3D::Framing::Menu);
}

void LotScreen::onEscape() {
    if (phoneOpen_) {  // Échap range d'abord le téléphone (ou revient à son accueil)
        if (!phoneApp_.empty()) phoneApp_.clear();
        else phoneOpen_ = false;
        refreshPhone();
        return;
    }
    if (relationsOpen_ || jobsOpen_) {  // fenêtres Relations, Travail
        relationsOpen_ = false;
        jobsOpen_ = false;
        refresh();
        return;
    }
    if (!menuChoices_.empty()) {  // Échap ferme d'abord la fenêtre de choix (plats, boissons)
        closeMenu();
        return;
    }
    if (actionFurniture_ >= 0 || actionPerson_ >= 0) {  // puis le menu d'actions
        closeActions();
        return;
    }
    if (live_) storeLive();
    game_.saves().write(save_);
    game_.show<NeighborhoodScreen>(save_);
}

// Mode photo : l'interface disparaît (l'image est celle du jeu, sans boutons), l'arrière-plan se floute davantage ;
// la caméra reste libre (glisser, tourner, zoomer). En sortant : combien de photos ont été prises, et où.
void LotScreen::togglePhotoMode() {
    photoMode_ = !photoMode_;
    if (Rml::ElementDocument* doc = document()) {
        if (photoMode_) {
            doc->Hide();
        } else {
            doc->Show();
        }
    }
    game_.stage().setPhotoMode(photoMode_);
    if (photoMode_) {
        photosTaken_ = 0;
    } else if (photosTaken_ > 0) {
        say(i18n::tr("live.toast.photos_saved", {{"count", std::to_string(photosTaken_)}}));
    }
}

void LotScreen::takePhoto() {
    // Documents/Vivance/Photos (à côté du dossier des sauvegardes), un fichier par photo, daté.
    const auto folder = SaveSystem::pathOf(save_).parent_path().parent_path() / "Photos";
    const auto now = std::chrono::system_clock::now();
    const auto stamp = std::format("{:%Y%m%d-%H%M%S}", std::chrono::floor<std::chrono::seconds>(now));
    game_.scene().renderer().captureNextFrame(folder / ("vivance-" + stamp + "-" + std::to_string(photosTaken_ + 1) + ".png"));
    ++photosTaken_;
}

// Celui qui agit (le personnage choisi) : c'est lui qui paie ses achats, ses courses, ses recharges.
void LotScreen::followSelected() {
    if (!live_) return;
    followUid_.clear();
    const glm::vec3 focus = live_->selectedFocus();
    game_.stage().setLotFollowPoint({focus.x, focus.z});
    game_.stage().followOnLot(true);
}

std::string LotScreen::actorUid() const {
    if (live_ && live_->count() > 0) return live_->uid(live_->selected());
    const std::string active = save_.value("active_sim", std::string());
    return save_.contains("accounts") && save_["accounts"].contains(active) ? active : sim::billPayer(save_);
}

std::string LotScreen::actorName() const {
    const std::string uid = actorUid();
    for (const auto& sim : save_.value("sims", nlohmann::json::array())) {
        if (sim.value("uid", std::string()) == uid) return sim.value("first_name", std::string());
    }
    return {};
}

long long LotScreen::funds() const {
    return sim::hasAccounts(save_) ? sim::balance(save_, actorUid()) : save_.value("money", 0LL);
}

bool LotScreen::structureAllowed() const {
    return tenure_ == "owner";
}

void LotScreen::say(const std::string& message) {
    toast_ = message;
    toastAt_ = SDL_GetTicks();
    // Gardé dans les messages du téléphone (avec l'heure du jeu).
    if (time_) {
        const auto& clock = time_->clock();
        const auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
        messages_.push_front(two(clock.hour()) + ":" + two(clock.minute()) + "  " + message);
        while (messages_.size() > 30) messages_.pop_back();
        if (phoneOpen_ && phoneApp_ == "messages") {
            refreshPhone();
        } else {
            noticeUnread_ = std::min(noticeUnread_ + 1, 99);                        // cloche de l'écran d'accueil
            updateBell();
        }
    }
    refresh();
}

// Appli Banque : chaque habitant a son compte (ou son argent de poche). On regarde le compte de l'un ou de l'autre,
// on règle qui paie les factures automatiques, on fait des virements depuis le compte affiché.
std::string LotScreen::bankViewed() const {
    if (!bankView_.empty() && save_.contains("accounts") && save_["accounts"].contains(bankView_)) return bankView_;
    return actorUid();
}

void LotScreen::refreshBank() {
    const sim::Economy& eco = game_.economy();
    if (!sim::hasAccounts(save_)) {  // famille sans compte (pas encore de membre) : l'argent est encore commun
        phoneStatus_ = i18n::tr("phone.bank_balance", {{"amount", eco.format(save_.value("money", 0LL))}});
        return;
    }
    const std::string viewed = bankViewed();
    const auto holders = sim::accountHolders(save_);
    const auto me = std::ranges::find(holders, viewed, &sim::AccountHolder::uid);
    if (me == holders.end()) return;
    const bool pocket = me->kind == sim::AccountKind::Pocket;
    phoneStatus_ = i18n::tr(pocket ? "phone.bank_pocket_of" : "phone.bank_account_of", {{"name", me->name}, {"amount", eco.format(me->balance)}});
    // Les comptes du foyer : toucher pour afficher celui de quelqu'un d'autre.
    for (const auto& h : holders) {
        phoneLines_.push_back({h.uid == viewed ? std::string() : "bank_view:" + h.uid, h.name + "  ·  " + eco.format(h.balance),
                               i18n::tr(h.kind == sim::AccountKind::Pocket ? "phone.bank_kind_pocket" : "phone.bank_kind_account") +
                                   (h.uid == viewed ? "  ·  " + i18n::tr("phone.bank_shown") : std::string())});
    }
    // Payeur des factures automatiques (loyer, taxe foncière).
    const std::string payer = sim::billPayer(save_);
    const auto payerIt = std::ranges::find(holders, payer, &sim::AccountHolder::uid);
    phoneLines_.push_back({"bill_payer", i18n::tr("phone.bank_payer", {{"name", payerIt != holders.end() ? payerIt->name : std::string("?")}}),
                           i18n::tr("phone.bank_payer.detail")});
    // Virements depuis le compte affiché (un enfant n'envoie rien ; l'argent de poche vient d'un adulte).
    if (!pocket && !eco.transferAmounts.empty()) {
        const long long amount = eco.transferAmounts[bankAmount_ % eco.transferAmounts.size()];
        phoneLines_.push_back({"bank_amount", i18n::tr("phone.bank_amount", {{"amount", eco.format(amount)}}), i18n::tr("phone.bank_amount.detail")});
        bool adult = false;
        for (const auto& s : save_.value("sims", nlohmann::json::array())) {
            if (s.value("uid", std::string()) != viewed) continue;
            const std::string age = s.value("age", std::string("young_adult"));
            adult = age == "young_adult" || age == "adult" || age == "elder";
        }
        for (const auto& h : holders) {
            if (h.uid == viewed || (h.kind == sim::AccountKind::Pocket && !adult)) continue;
            const bool toPocket = h.kind == sim::AccountKind::Pocket;
            phoneLines_.push_back({"send:" + h.uid,
                                   i18n::tr(toPocket ? "phone.bank_give_pocket" : "phone.bank_send", {{"name", h.name}, {"amount", eco.format(amount)}}),
                                   i18n::tr("phone.bank_send.detail", {{"name", me->name}})});
        }
    }
    // Dernières opérations de ce compte.
    phoneLines_.push_back({"", i18n::tr("phone.bank_history"), ""});
    const auto history = save_.value("transactions", nlohmann::json::array());
    int shown = 0;
    for (auto it = history.rbegin(); it != history.rend() && shown < 15; ++it) {
        // Anciennes opérations (argent commun, sans compte) : affichées sur le compte du payeur des factures.
        const std::string account = it->value("account", std::string());
        if (account.empty() ? viewed != payer : account != viewed) continue;
        ++shown;
        const long long amount = it->value("amount", 0LL);
        const int day = it->value("day", 1);
        phoneLines_.push_back({"", it->value("label", std::string()),
                               (amount >= 0 ? "+ " : "- ") + eco.format(amount >= 0 ? amount : -amount) + "  ·  " +
                                   i18n::tr("weekday." + std::to_string((std::max(day, 1) - 1) % 7))});
    }
    if (shown == 0) phoneLines_.push_back({"", i18n::tr("phone.bank_empty"), ""});
}

bool LotScreen::bankDo(const std::string& id) {
    const sim::Economy& eco = game_.economy();
    if (id.rfind("bank_view:", 0) == 0) {
        bankView_ = id.substr(10);
    } else if (id == "bill_payer") {
        // Au suivant parmi ceux qui ont un compte bancaire (ados et adultes).
        std::vector<sim::AccountHolder> banks;
        for (const auto& h : sim::accountHolders(save_)) {
            if (h.kind == sim::AccountKind::Bank) banks.push_back(h);
        }
        if (banks.empty()) return true;
        auto it = std::ranges::find(banks, sim::billPayer(save_), &sim::AccountHolder::uid);
        it = it == banks.end() || std::next(it) == banks.end() ? banks.begin() : std::next(it);
        sim::setBillPayer(save_, it->uid);
        say(i18n::tr("phone.bank_payer_set", {{"name", it->name}}));
    } else if (id == "bank_amount") {
        bankAmount_ = (bankAmount_ + 1) % std::max<size_t>(1, eco.transferAmounts.size());
    } else if (id.rfind("send:", 0) == 0 && !eco.transferAmounts.empty()) {
        const std::string from = bankViewed();
        const std::string to = id.substr(5);
        const long long amount = eco.transferAmounts[bankAmount_ % eco.transferAmounts.size()];
        std::string fromName, toName;
        for (const auto& h : sim::accountHolders(save_)) {
            if (h.uid == from) fromName = h.name;
            if (h.uid == to) toName = h.name;
        }
        const auto result = sim::transfer(save_, from, to, amount, sim::newTransactionId("virement"));
        if (result == sim::TransferResult::Done) {
            if (live_) live_->befriend(from, to, eco.transferFriendship);  // un geste qui rapproche
            say(i18n::tr("phone.bank_sent", {{"from", fromName}, {"name", toName}, {"amount", eco.format(amount)}}));
            if (live_) storeLive();
            game_.saves().write(save_);
        } else if (result == sim::TransferResult::InsufficientFunds) {
            say(i18n::tr("phone.not_enough", {{"name", fromName}}));
        } else {
            say(i18n::tr("phone.bank_not_allowed"));
        }
        fundsLabel_ = eco.format(funds());
    } else {
        return false;
    }
    refreshPhone();
    refresh();
    return true;
}

// ---------------------------------------------------------------- messages entre personnages
// Contacts d'un membre de la famille : les autres membres (sauf les bébés), et les habitants de la ville déjà
// rencontrés (un lien existe) et encore en vie. En ligne : éveillé et pas au travail (famille), de 7 h à 23 h (ville).
std::vector<sim::Contact> LotScreen::contactsOf(const std::string& owner, int hour) const {
    std::vector<sim::Contact> out;
    if (!live_) return out;
    const sim::SocialGraph& graph = live_->social();
    for (const auto& member : save_["sims"]) {
        const std::string uid = member.value("uid", std::string());
        if (uid.empty() || uid == owner || member.value("age", std::string()) == "baby") continue;
        sim::Contact c{uid, member.value("first_name", std::string()), "", sim::relationOf(graph.find(owner, uid), true), true};
        if (member.value("at_work", false) || member.value("at_school", false)) c.online = false;
        for (size_t i = 0; i < live_->count(); ++i) {
            if (live_->uid(i) == uid && live_->activity(i) == "sleep") c.online = false;
        }
        out.push_back(std::move(c));
    }
    for (const auto& t : save_.value("townies", nlohmann::json::array())) {
        const std::string uid = t.value("uid", std::string());
        if (uid.empty() || !t.value("alive", true) || !graph.find(owner, uid)) continue;
        out.push_back({uid, t.value("first_name", std::string()), t.value("role", std::string()),
                       sim::relationOf(graph.find(owner, uid), false), hour >= 7 && hour <= 23});
    }
    // Les habitants de la ville déjà rencontrés (un lien existe) : leur métier en guise de rôle.
    for (const auto& p : save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array())) {
        const std::string uid = p.value("uid", std::string());
        if (uid.empty() || !graph.find(owner, uid)) continue;
        out.push_back({uid, p.value("first_name", std::string()), "resident:" + p.value("profession", std::string()),
                       sim::relationOf(graph.find(owner, uid), false), hour >= 7 && hour <= 23});
    }
    return out;
}

std::string LotScreen::contactPhoto(const std::string& uid) const {
    const auto& sims = save_["sims"];
    for (size_t i = 0; i < sims.size(); ++i) {
        if (sims[i].value("uid", std::string()) == uid) {
            const auto p = SaveSystem::portrait(save_, i);
            return std::filesystem::exists(p) ? p.generic_string() : std::string();
        }
    }
    const auto file = SaveSystem::pathOf(save_);
    const auto p = file.parent_path() / (file.stem().string() + "-habitant-" + uid + ".png");
    return std::filesystem::exists(p) ? p.generic_string() : std::string();
}

std::filesystem::path LotScreen::catalogPhoto(const std::string& id, const std::string& variant) const {
    // Vignettes du catalogue : rendues par le jeu (même lumière que la scène), gardées à côté des sauvegardes.
    return SaveSystem::pathOf(save_).parent_path() / "vignettes" / ("meuble-" + (variant.empty() ? id : id + "__" + variant) + ".png");
}

void LotScreen::refreshVariants() {
    // Pastilles du meuble choisi et vignettes du rayon ouvert (celle du coloris choisi pour le meuble choisi) ; les
    // vignettes manquantes sont rendues une par image (takeCatalogPhoto).
    if (!catalog_) return;
    variantChoices_.clear();
    const auto* chosen = catalog_->find(furnitureId_);
    if (chosen) {
        for (const auto& v : chosen->variants) {
            variantChoices_.push_back({v.id, v.swatch, i18n::tr("finish." + v.id), v.id == furnitureVariant_});
        }
    }
    const auto want = [&](const std::string& key) {
        if (catalogPhotoTried_.insert(key).second) catalogPhotos_.push_back(key);
    };
    std::error_code ec;
    for (auto& c : furnitureChoices_) {
        if (c.category != furnitureCategory_) continue;
        const auto* type = catalog_->find(c.id);
        const std::string variant = c.id == furnitureId_ && type && type->hasVariant(furnitureVariant_) ? furnitureVariant_ : std::string();
        const auto file = catalogPhoto(c.id, variant);
        if (std::filesystem::exists(file, ec)) {
            c.photo = file.generic_string();
        } else {
            if (!variant.empty() && std::filesystem::exists(catalogPhoto(c.id, ""), ec)) c.photo = catalogPhoto(c.id, "").generic_string();
            want(variant.empty() ? c.id : c.id + "__" + variant);
        }
    }
    if (model_) {
        model_.DirtyVariable("furniture");
        model_.DirtyVariable("furniture_variants");
    }
}

void LotScreen::takeCatalogPhoto() {
    if (catalogPhotos_.empty() || mode_ != "build" || !catalog_) return;
    const std::string key = catalogPhotos_.front();
    catalogPhotos_.erase(catalogPhotos_.begin());
    const auto sep = key.find("__");
    const std::string id = key.substr(0, sep);
    const std::string variant = sep == std::string::npos ? std::string() : key.substr(sep + 2);
    const auto* type = catalog_->find(id);
    if (!type) return;
    auto file = game_.root() / type->modelOf(variant);
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return;
    const auto out = catalogPhoto(id, variant);
    std::filesystem::create_directories(out.parent_path(), ec);
    try {
        SkinnedModel object(game_.scene(), file);
        std::vector<std::unique_ptr<SkinnedModel>> parts;   // portes fermées (réfrigérateur…)
        std::vector<SkinnedModel*> extras;
        for (const auto& part : type->partModels(game_.root(), variant)) {
            parts.push_back(std::make_unique<SkinnedModel>(game_.scene(), part));
            extras.push_back(parts.back().get());
        }
        game_.stage().renderObject(object, out, extras);
    } catch (const std::exception& e) {
        AFL_WARN("Meuble {} non chargé pour sa vignette : {}", key, e.what());
        return;
    }
    refreshVariants();
}

void LotScreen::wantPhoto(const std::string& uid) {
    if (uid.empty() || !photoTried_.insert(uid).second) return;
    photoQueue_.push_back(uid);
}

void LotScreen::takeQueuedPhoto() {
    if (photoQueue_.empty() || !live_) return;
    // Plus personne ne la regarde (téléphone fermé, autre appli) : la file est vidée, on redemandera à la réouverture.
    if (!phoneOpen_ || (phoneApp_ != "fortunes" && phoneApp_ != "palabre" && phoneApp_ != "taxi" && phoneApp_ != "dating")) {
        for (const std::string& uid : photoQueue_) photoTried_.erase(uid);
        photoQueue_.clear();
        return;
    }
    const std::string uid = photoQueue_.front();
    photoQueue_.erase(photoQueue_.begin());
    // Voiture du foyer (appli Cab) : son modèle rendu de trois quarts, gardé avec les sauvegardes.
    if (uid.rfind("voiture:", 0) == 0) {
        const int index = std::atoi(uid.c_str() + 8);
        const auto cars = save_.value("cars", nlohmann::json::array());
        if (index >= 0 && static_cast<size_t>(index) < cars.size()) {
            if (SkinnedModel* model = familyCarModel(index)) {
                const auto dir = SaveSystem::pathOf(save_).parent_path() / "vignettes";
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                game_.stage().renderObject(*model, dir / ("voiture-" + cars[static_cast<size_t>(index)].value("model", std::string()) + ".png"));
            }
        }
        if (photoQueue_.empty()) refreshLifeApp();
        return;
    }
    // Meuble (marché d'occasion de Palabre) : son modèle rendu de trois quarts, gardé avec les sauvegardes.
    if (uid.rfind("meuble:", 0) == 0) {
        const std::string id = uid.substr(7);
        const auto* type = catalog_ ? catalog_->find(id) : nullptr;
        const auto model = type ? game_.root() / type->model : std::filesystem::path();
        if (type && std::filesystem::exists(model)) {
            const auto dir = SaveSystem::pathOf(save_).parent_path() / "vignettes";
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            try {
                SkinnedModel object(game_.scene(), model);
                game_.stage().renderObject(object, dir / ("meuble-" + id + ".png"));
            } catch (const std::exception& e) {
                AFL_WARN("Meuble {} non chargé pour sa vignette : {}", id, e.what());
            }
        }
        if (photoQueue_.empty() && phoneApp_ == "palabre") refreshPalabre();
        return;
    }
    // L'apparence est la fiche elle-même : habitants de la ville (vie de la ville) et personnel des lieux.
    nlohmann::json look;
    const auto search = [&](const nlohmann::json& list) {
        if (!list.is_array()) return;
        for (const auto& p : list) {
            if (p.value("uid", std::string()) == uid) look = p;
        }
    };
    search(save_.value("townies", nlohmann::json::array()));
    if (look.is_null()) search(save_.value("world", nlohmann::json::object()).value("people", nlohmann::json::array()));
    if (look.is_null()) return;
    // Fichiers pas encore prêts (préparés en arrière-plan) : il repasse en fin de file, le jeu ne gèle pas.
    if (!live_->lookReady(look)) {
        photoQueue_.push_back(uid);
        return;
    }
    const auto file = SaveSystem::pathOf(save_);
    const auto photo = file.parent_path() / (file.stem().string() + "-habitant-" + uid + ".png");
    if (auto body = live_->portraitBody(uid, look)) {
        if (const auto head = body->joint("head")) game_.stage().renderHeadshot(*body, photo, *head * body->scale());
    }
    // La vue se rafraîchit dès que la file est vide, ou toutes les quatre photos (elles apparaissent au fil de l'eau) :
    // l'appli ouverte (Crushy : vues de la vie ; Capital et les autres : vues génériques).
    if (photoQueue_.empty() || photoQueue_.size() % 4 == 0) {
        if (phoneApp_ == "dating") refreshLifeApp();
        else refreshMoreApp();
    }
}

void LotScreen::updateBell() {
    phoneUnread_ = std::min(99, noticeUnread_ + messenger_.unread(actorUid()));
    if (model_) model_.DirtyVariable("phone_unread");
}

void LotScreen::tickMessages() {
    // Une fois par minute de jeu (au plus 240 minutes rattrapées d'un coup, si le temps a filé).
    if (!time_ || !live_ || !weather_) return;
    const long long now = time_->clock().totalMinutes();
    if (messagesMinute_ < 0) messagesMinute_ = now - 1;
    if (now <= messagesMinute_) return;
    const long long from = std::max(messagesMinute_ + 1, now - 240);
    messagesMinute_ = now;
    // Orage : une fois par jour, la famille s'inquiète.
    const long long day = time_->clock().day();
    if (day != lastStormDay_ && weather_->at(now).sky == sim::Sky::Storm) {
        lastStormDay_ = day;
        for (const auto& member : save_["sims"]) messageEvents_[member.value("uid", std::string())].push_back("storm");
        {
            const auto people = feedPeople();
            std::vector<const sim::FeedPerson*> townies;
            for (const auto& p : people) {
                if (!p.family) townies.push_back(&p);
            }
            if (!townies.empty()) feed_.autoPost(feedTuning_, "storm", *townies[msgRng_() % townies.size()], now, nlohmann::json::object(), msgRng_);
        }
    }
    const std::string actor = actorUid();
    bool changed = false;
    for (long long minute = from; minute <= now; ++minute) {
        const int hour = static_cast<int>((minute / 60) % 24);
        for (const auto& member : save_["sims"]) {
            const std::string owner = member.value("uid", std::string());
            const std::string age = member.value("age", std::string());
            if (owner.empty() || age == "baby" || age == "child") continue;           // pas de téléphone
            std::vector<std::string> events;
            if (minute == now) events = std::exchange(messageEvents_[owner], {});
            const auto incoming = messenger_.tick(messagingTuning_, minute, hour, owner, contactsOf(owner, hour), events,
                                                  live_->social(), msgRng_);
            for (const auto& in : incoming) {
                changed = true;
                if (in.owner == actor && !(phoneOpen_ && phoneApp_ == "chat" && chatContact_ == in.contact)) {
                    toast_ = i18n::tr("chat.new_from", {{"name", in.name}});
                    toastAt_ = SDL_GetTicks();
                }
            }
        }
    }
    if (!changed) return;
    save_["messages"] = messenger_.toJson();
    updateBell();
    if (phoneOpen_ && (phoneApp_ == "messages" || phoneApp_ == "chat")) refreshPhone();
    refresh();
}

void LotScreen::refreshChats() {
    chatRows_.clear();
    if (!live_ || !time_) return;
    const std::string owner = actorUid();
    const int hour = time_->clock().hour();
    const long long today = time_->clock().day();
    auto timeOf = [&](long long minute) {
        const long long d = minute / (24 * 60) + 1;
        if (d != today) return i18n::tr("weekday." + std::to_string((d - 1) % 7));
        const auto two = [](long long v) { return (v < 10 ? "0" : "") + std::to_string(v); };
        return two((minute / 60) % 24) + ":" + two(minute % 60);
    };
    std::vector<std::pair<long long, ChatRow>> rows;
    for (const sim::Contact& c : contactsOf(owner, hour)) {
        ChatRow r;
        r.contact = c.uid;
        r.name = c.name;
        r.role = c.role.empty() ? i18n::tr("chat.family") : roleText(c.role);
        if (!r.role.empty() && r.role[0] >= 'a' && r.role[0] <= 'z') r.role[0] = static_cast<char>(r.role[0] - 32);
        r.online = c.online;
        r.photo = contactPhoto(c.uid);
        r.initial = c.name.empty() ? std::string("?") : c.name.substr(0, 1);
        long long last = -1;
        if (const sim::Thread* t = messenger_.find(owner, c.uid); t && !t->messages.empty()) {
            const auto& m = t->messages.back();
            r.last = (m.mine ? i18n::tr("chat.you") + " " : std::string()) + i18n::tr(m.key, i18n::Params(m.params.begin(), m.params.end()));
            r.time = timeOf(m.minute);
            r.unread = t->unread;
            last = m.minute;
        }
        if (chatFilter_ == "unread" && r.unread == 0) continue;
        if (chatFilter_ == "online" && !r.online) continue;
        rows.push_back({last, std::move(r)});
    }
    std::ranges::stable_sort(rows, [](const auto& a, const auto& b) { return a.first > b.first; });
    for (auto& [k, r] : rows) chatRows_.push_back(std::move(r));
    if (model_) model_.DirtyVariable("chat_rows");
}

void LotScreen::refreshChat() {
    chatBubbles_.clear();
    chatChoices_.clear();
    chatTyping_.clear();
    if (!live_ || !time_) return;
    const std::string owner = actorUid();
    const auto contacts = contactsOf(owner, time_->clock().hour());
    const auto c = std::ranges::find_if(contacts, [&](const sim::Contact& x) { return x.uid == chatContact_; });
    if (c == contacts.end()) return;
    chatName_ = c->name;
    chatStatus_ = c->online ? i18n::tr("chat.online") : i18n::tr("chat.offline");
    chatPhoto_ = contactPhoto(c->uid);
    chatInitial_ = c->name.empty() ? std::string("?") : c->name.substr(0, 1);
    messenger_.markRead(owner, c->uid);
    const auto two = [](long long v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    if (const sim::Thread* t = messenger_.find(owner, c->uid)) {
        for (const auto& m : t->messages) {
            chatBubbles_.push_back({m.mine, i18n::tr(m.key, i18n::Params(m.params.begin(), m.params.end())),
                                    two((m.minute / 60) % 24) + ":" + two(m.minute % 60)});
        }
        if (!t->reactionKey.empty() && c->online) chatTyping_ = i18n::tr("chat.waiting", {{"name", c->name}});
    }
    const sim::Thread* t = messenger_.find(owner, c->uid);
    const bool pending = t && !t->pending.empty();
    const sim::MessageTemplate* tpl = pending ? messagingTuning_.find(t->pending) : nullptr;
    for (const auto& choice : messenger_.choices(messagingTuning_, owner, *c)) {
        chatChoices_.push_back({choice.id, i18n::tr(pending && tpl ? "reply." + tpl->kind + "." + choice.id : "opener." + choice.id)});
    }
    save_["messages"] = messenger_.toJson();
    updateBell();
    if (model_) {
        for (const char* v : {"chat_bubbles", "chat_choices", "chat_name", "chat_status", "chat_photo", "chat_initial", "chat_typing"}) {
            model_.DirtyVariable(v);
        }
    }
}

// ---------------------------------------------------------------- appli Jeux
void LotScreen::startPhoneGame() {
    // Jouer prend du temps : le personnage choisi sort son téléphone (amusement, un peu de fatigue).
    if (live_) live_->startAnywhere("phone_game", "");
}

void LotScreen::refreshGames() {
    const auto& g = save_.value("games", nlohmann::json::object());
    const auto aw = g.value("four", nlohmann::json::object());
    gamesFourRecord_ = i18n::tr("games.record.four", {{"wins", std::to_string(aw.value("wins", 0))},
                                                         {"played", std::to_string(aw.value("played", 0))}});
    gamesQuizRecord_ = i18n::tr("games.record.quiz", {{"best", std::to_string(g.value("quiz", nlohmann::json::object()).value("best", 0))},
                                                       {"total", std::to_string(quizTuning_.roundSize)}});
    refreshChallenges();
    refreshGameStore();
    if (model_) {
        model_.DirtyVariable("games_four_record");
        model_.DirtyVariable("games_quiz_record");
    }
}

void LotScreen::refreshFour() {
    fourCells_.clear();
    const auto& line = four_.winningCells();
    for (int r = 0; r < sim::FourInRow::kRows; ++r) {
        for (int col = 0; col < sim::FourInRow::kColumns; ++col) {
            fourCells_.push_back({four_.at(r, col), four_.turn() == 0 && four_.legal(col),
                                  std::ranges::find(line, r * sim::FourInRow::kColumns + col) != line.end()});
        }
    }
    fourOver_ = four_.over();
    fourStatus_ = !fourOver_ ? i18n::tr(four_.turn() == 0 ? "four.your_turn" : "four.cpu_turn")
                : four_.winner() == 0 ? i18n::tr("four.won")
                : four_.winner() == 1 ? i18n::tr("four.lost")
                                      : i18n::tr("four.draw");
    if (model_) {
        for (const char* v : {"four_cells", "four_over", "four_status"}) model_.DirtyVariable(v);
    }
}

void LotScreen::refreshQuiz() {
    quizDone_ = quiz_.done();
    quizScore_ = i18n::tr("quiz.score", {{"score", std::to_string(quiz_.score())}});
    quizAnswers_.clear();
    quizFeedback_.clear();
    if (quizDone_) {
        quizQuestion_ = i18n::tr("quiz.done", {{"score", std::to_string(quiz_.score())}, {"total", std::to_string(quiz_.total())}});
        quizProgress_.clear();
    } else if (const sim::QuizQuestion* q = quiz_.current()) {
        quizQuestion_ = i18n::tr("quiz." + q->id + ".q");
        quizProgress_ = i18n::tr("quiz.progress", {{"n", std::to_string(quiz_.index() + 1)}, {"total", std::to_string(quiz_.total())}});
        quizAnswered_ = quiz_.answered();
        for (int pos = 0; pos < 4; ++pos) {
            const int a = quiz_.order()[static_cast<size_t>(pos)];
            std::string state;
            if (quizAnswered_ && a == 1) state = "right";
            else if (quizAnswered_ && pos == quiz_.answered_choice()) state = "wrong";
            quizAnswers_.push_back({i18n::tr("quiz." + q->id + ".a" + std::to_string(a)), state});
        }
        if (quizAnswered_) {
            const bool right = quiz_.order()[static_cast<size_t>(quiz_.answered_choice())] == 1;
            quizFeedback_ = right ? i18n::tr("quiz.right") : i18n::tr("quiz.wrong", {{"answer", i18n::tr("quiz." + q->id + ".a1")}});
        }
    }
    if (quizDone_ && !quizCounted_) {
        // Fin de partie (comptée une fois) : meilleur score, et une humeur de victoire pour un sans-faute (ou presque).
        quizCounted_ = true;
        finishGame("quiz", quiz_.score() >= quiz_.total() - 1, quiz_.score());
    }
    if (model_) {
        for (const char* v : {"quiz_question", "quiz_progress", "quiz_score", "quiz_feedback", "quiz_answers", "quiz_answered", "quiz_done"}) {
            model_.DirtyVariable(v);
        }
    }
}

void LotScreen::tickGames(float realSeconds) {
    // L'ordinateur lâche son jeton après un court temps de réflexion (temps réel).
    if (!phoneOpen_ || phoneApp_ != "four" || four_.over() || four_.turn() != 1) return;
    fourWait_ += realSeconds;
    if (fourWait_ < 0.7f) return;
    fourWait_ = 0.0f;
    if (const int m = four_.bestMove(5, 0.15f, msgRng_); m >= 0) four_.play(m);
    if (four_.over()) finishGame("four", four_.winner() == 0, four_.winner() == 0 ? 1 : 0);
    refreshFour();
}

void LotScreen::refreshPhoneHome() {
    // Pastilles : le temps qu'il fait maintenant, l'argent du personnage choisi.
    if (weather_ && time_) {
        const sim::WeatherNow now = weather_->at(time_->clock().totalMinutes());
        phoneWeather_ = i18n::tr("weather." + std::string(sim::skyName(now.sky))) + " · " +
                        std::to_string(static_cast<int>(std::lround(now.temperatureC))) + " °C";
    }
    const std::string uid = actorUid();
    phoneMoney_ = game_.economy().format(sim::hasAccounts(save_) && !uid.empty() ? sim::balance(save_, uid)
                                                                                  : save_.value("money", 0LL));
    // Prochaine étape : le conseil le plus utile maintenant (emploi, électricité, eau), sinon le temps de la journée.
    phoneTipTitle_ = i18n::tr("phone.tip.label");
    phoneTipApp_.clear();
    sim::Utilities* bills = time_ ? time_->utilities() : nullptr;
    bool hasJob = false;
    if (live_ && live_->count() > 0) {
        const auto& member = save_["sims"][live_->member(live_->selected())];
        hasJob = member.contains("job");
    }
    if (live_ && live_->count() > 0 && !hasJob) {
        phoneTipText_ = i18n::tr("phone.tip.job", {{"name", live_->name(live_->selected())}});
        phoneTipButton_ = i18n::tr("phone.tip.open", {{"app", i18n::tr("phone.app.jobs")}});
        phoneTipApp_ = "jobs";
    } else if (bills && (bills->bill(sim::Meter::Power) || bills->bill(sim::Meter::Water))) {
        // Une facture à payer : la plus urgente (échéance la plus proche).
        const auto power = bills->bill(sim::Meter::Power);
        const auto water = bills->bill(sim::Meter::Water);
        const bool first = power && (!water || power->dueDay <= water->dueDay);
        const sim::Utilities::Bill& due = first ? *power : *water;
        phoneTipText_ = i18n::tr(first ? "phone.tip.power" : "phone.tip.water",
                                 {{"amount", game_.economy().format(due.amount)},
                                  {"days", std::to_string(std::max(0LL, due.dueDay - time_->clock().day()))}});
        phoneTipButton_ = i18n::tr("phone.tip.open", {{"app", i18n::tr("phone.app.services")}});
        phoneTipApp_ = "services";
    } else {
        phoneTipText_ = i18n::tr("phone.tip.weather", {{"weather", phoneWeather_}});
        phoneTipButton_ = i18n::tr("phone.tip.open", {{"app", i18n::tr("phone.app.weather")}});
        phoneTipApp_ = "weather";
    }
    if (model_) {
        for (const char* v : {"phone_weather", "phone_money", "phone_tip_title", "phone_tip_text", "phone_tip_button",
                              "phone_tip_app", "phone_unread"}) {
            model_.DirtyVariable(v);
        }
    }
}

void LotScreen::refreshPhone() {
    phoneLines_.clear();
    phoneStatus_.clear();
    if (phoneApp_.empty()) refreshPhoneHome();
    if (phoneApp_ == "messages" && chatTab_ == "notices") {
        noticeUnread_ = 0;                                                         // avis lus
        updateBell();
    }
    if (phoneApp_ == "messages") refreshChats();
    if (phoneApp_ == "chat") refreshChat();
    if (phoneApp_ == "games") refreshGames();
    if (phoneApp_ == "four") refreshFour();
    if (phoneApp_ == "quiz") refreshQuiz();
    if (phoneApp_ == "jobs") refreshJobsApp();
    if (phoneApp_ == "bank") refreshBankApp();
    if (phoneApp_ == "palabre") refreshPalabre();
    if (phoneApp_ == "ludo") refreshLudo();
    if (phoneApp_ == "pool") refreshPool();
    if (phoneApp_ == "run") refreshRun();
    if (phoneApp_ == "words") refreshWords();
    if (phoneApp_ == "leaders") refreshLeaders();
    refreshMoreApp();
    phoneCustom_ = phoneApp_ == "chat" || phoneApp_ == "games" || phoneApp_ == "four" || phoneApp_ == "quiz" || phoneApp_ == "jobs" || phoneApp_ == "bank" || phoneApp_ == "palabre" || phoneApp_ == "ludo" || phoneApp_ == "pool" ||
                   phoneApp_ == "run" || phoneApp_ == "words" || phoneApp_ == "leaders" || phoneApp_ == "stocks" ||
                   phoneApp_ == "contacts" || phoneApp_ == "food" || phoneApp_ == "guide" || phoneApp_ == "egov" || phoneApp_ == "agora" ||
                   phoneApp_ == "courses" || phoneApp_ == "fortunes" || phoneApp_ == "cars" || isSchoolApp(phoneApp_) || phoneApp_ == "blink" || phoneApp_ == "store" ||
                   phoneApp_ == "health" || phoneApp_ == "dating" || phoneApp_ == "realty" || phoneApp_ == "taxi" || phoneApp_ == "weather" || phoneApp_ == "services" ||
                   (phoneApp_ == "messages" && chatTab_ != "notices");
    if (model_) model_.DirtyVariable("phone_custom");
    sim::Utilities* bills = time_ ? time_->utilities() : nullptr;
    if (phoneApp_ == "weather-old" && weather_) {
        // Prévisions : aujourd'hui et les quatre jours suivants (le temps est déjà fixé : elles ne se trompent pas).
        const long long today = time_->clock().day();
        const auto days = weather_->forecast(today, 5);
        for (size_t i = 0; i < days.size(); ++i) {
            const long long day = today + static_cast<long long>(i);
            const sim::WeatherNow noon = weather_->at((day - 1) * 24 * 60 + 15 * 60);
            const sim::WeatherNow dawn = weather_->at((day - 1) * 24 * 60 + 5 * 60);
            const std::string when = i == 0 ? i18n::tr("phone.today") : i == 1 ? i18n::tr("phone.tomorrow")
                                                                               : i18n::tr("weekday." + std::to_string((day - 1) % 7));
            phoneLines_.push_back({"", when + " · " + i18n::tr("weather." + std::string(sim::skyName(days[i]))),
                                   std::to_string(static_cast<int>(std::lround(dawn.temperatureC))) + " °C → " +
                                       std::to_string(static_cast<int>(std::lround(noon.temperatureC))) + " °C"});
        }
    } else if (phoneApp_ == "bank-old") {
        refreshBank();
    } else if (phoneApp_ == "messages" && chatTab_ == "notices") {
        for (const std::string& m : messages_) phoneLines_.push_back({"", m, ""});
        if (messages_.empty()) phoneStatus_ = i18n::tr("phone.no_messages");
    } else if (phoneApp_ == "taxi-old" && city_) {
        // Tukki : les lieux de la ville (et la maison quand on est sorti) ; la commande se fait sur la carte.
        const std::string home = save_.contains("home") && save_["home"].is_object() ? save_["home"].value("lot", std::string()) : std::string();
        if (home.empty()) {
            phoneStatus_ = i18n::tr("ride.hint.no_home");
        } else {
            phoneStatus_ = i18n::tr("phone.taxi_where");
            for (const world::Lot& lot : city_->neighborhood().lots) {
                if (lot.id == lotId_ || (lot.residential() && lot.id != home)) continue;
                phoneLines_.push_back({"ride:" + lot.id, lot.id == home ? i18n::tr("phone.taxi_home") : i18n::placeText(lot, "name"),
                                       lot.id == home ? std::string() : i18n::placeText(lot, "activities")});
            }
        }
    } else if (phoneApp_ == "jobs-old" && live_) {
        const auto& member = save_["sims"][live_->member(live_->selected())];
        const std::string age = member.value("age", std::string("young_adult"));
        const std::string current = member.value("job", std::string());
        const auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
        if (age != "young_adult" && age != "adult" && age != "elder") {
            phoneStatus_ = i18n::tr("phone.jobs_too_young", {{"name", live_->name(live_->selected())}});
        } else {
            const sim::Career* now = careers_.find(current);
            phoneStatus_ = now ? i18n::tr("phone.jobs_current", {{"job", now->name}}) : i18n::tr("phone.jobs_none");
            for (const sim::Career& c : careers_.list) {
                const std::string hours = two(c.startHour) + ":" + two(c.startMinute) + " – " + two(c.endHour) + ":" + two(c.endMinute);
                phoneLines_.push_back({c.id == current ? std::string() : "job:" + c.id, c.name,
                                       i18n::tr("phone.job_detail", {{"hours", hours}, {"pay", game_.economy().format(c.monthlyPay)}})});
            }
            if (now) phoneLines_.push_back({"quit_job", i18n::tr("phone.job_quit_line"), ""});
        }
    }
    if (model_) {
        model_.DirtyVariable("phone_open");
        model_.DirtyVariable("phone_app");
        model_.DirtyVariable("phone_lines");
        model_.DirtyVariable("phone_status");
    }
}

void LotScreen::setTool(const std::string& tool) {
    // Mobilier seulement (acheter, déplacer, vendre) : la structure des maisons est fixe (modélisée dans Blender).
    if (tool != "furniture" && tool != "move" && tool != "delete") return;
    if (tenure_.empty()) {
        say(i18n::tr("build.toast.not_yours"));
        return;
    }
    // Un meuble pris en main retourne à sa place si l'on change d'outil sans l'avoir reposé.
    if (moving_ && tool != "move") {
        const Furniture back = *moving_;
        moving_.reset();
        commit([&](Blueprint& b) { return b.place(back); }, 0, i18n::tr("build.done.moved"));
    }
    tool_ = tool;
    dragging_ = false;
    refreshHint();
    costLabel_.clear();
    view_->setGhost({});
    refresh();
}

void LotScreen::refreshHint() {
    if (tenure_.empty()) {  // simple visite
        hint_ = i18n::tr("build.hint.visit");
        return;
    }
    const sim::Economy& eco = game_.economy();
    if (tool_ == "room") hint_ = i18n::tr("build.hint.room", {{"price", eco.format(catalog_->wallPerMeter)}});
    else if (tool_ == "wall") hint_ = i18n::tr("build.hint.wall", {{"price", eco.format(catalog_->wallPerMeter)}});
    else if (tool_ == "door" || tool_ == "window") {
        const auto* type = catalog_->opening(tool_ == "door" ? doorStyle_ : windowStyle_);
        hint_ = i18n::tr("build.hint." + tool_, {{"price", eco.format(type ? type->price : (tool_ == "door" ? catalog_->door : catalog_->window))}});
    } else if (tool_ == "paint") {
        const auto* p = catalog_->paint(paintId_);
        hint_ = i18n::tr("build.hint.paint", {{"price", eco.format(p ? p->price : 0)}});
    } else if (tool_ == "floor") {
        const auto* f = catalog_->floor(floorId_);
        hint_ = i18n::tr("build.hint.floor", {{"price", eco.format(f ? f->price : 0)}});
    }
    else if (tool_ == "furniture") hint_ = i18n::tr("build.hint.furniture");
    else if (tool_ == "delete") hint_ = i18n::tr("build.hint.delete");
    else if (tool_ == "move") hint_ = i18n::tr("build.hint.move");
    else hint_.clear();
}

i18n::Params LotScreen::about(const std::string& name) const {
    // Accords des messages selon le personnage : {il} (il / elle), {e} (« arrivé{e} », « seul{e} »).
    bool female = false;
    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
        if (m.value("first_name", std::string()) == name) female = m.value("sex", std::string()) == "F";
    }
    return {{"name", name}, {"il", female ? "elle" : "il"}, {"e", female ? "e" : ""}};
}

void LotScreen::openCompanions(const std::string& destination) {
    if (!live_) return;
    rideDestination_ = destination;
    companions_.clear();
    for (size_t i = 0; i < live_->count(); ++i) {
        if (i == live_->selected() || !live_->present(i)) continue;
        const auto photo = SaveSystem::portrait(save_, live_->member(i));
        companions_.push_back({static_cast<int>(i), live_->name(i), std::filesystem::exists(photo) ? photo.generic_string() : std::string(), false});
    }
    if (companions_.empty()) {  // personne d'autre ici : il part seul, tout de suite
        departRide();
        return;
    }
    companionsTitle_ = i18n::tr("ride.companions.title", about(live_->name(live_->selected())));
    phoneOpen_ = false;
    refreshPhone();
    if (model_) {
        model_.DirtyVariable("companions");
        model_.DirtyVariable("companions_title");
    }
}

void LotScreen::departRide() {
    // Le personnage choisi et ceux qu'on emmène (fenêtre « Qui vient ? ») montent dans le taxi ; les autres restent ici.
    std::vector<std::string> riders{live_->uid(live_->selected())};
    for (const Companion& c : companions_) {
        if (c.going) riders.push_back(live_->uid(static_cast<size_t>(c.index)));
    }
    companions_.clear();
    if (model_) model_.DirtyVariable("companions");
    const std::string rideClass = save_.value("pending_ride_class", std::string());
    save_.erase("pending_ride_class");
    if (taxiRide_) {
        say(i18n::tr("ride.toast.already"));
        return;
    }
    const auto& lots = city_ ? city_->neighborhood().lots : std::vector<world::Lot>{};
    const auto dest = std::ranges::find(lots, rideDestination_, &world::Lot::id);
    if (!city_ || !lotRoads_ || dest == lots.end() || transport_.classes.empty()) {
        say(i18n::tr("ride.toast.no_route"));
        return;
    }
    // La voiture du foyer garée ici (gamme « own » de l'appli Cab) : le personnage choisi conduit, les autres montent avec
    // lui dans la limite des places ; seul le carburant se paie.
    const bool ownRide = rideClass == kOwnCar;
    const int car = ownRide ? sim::drivableCarAt(save_, lotId_) : -1;
    const sim::CarModel* carModel = car >= 0 ? householdTuning_.car(save_["cars"][static_cast<size_t>(car)].value("model", std::string())) : nullptr;
    if (ownRide) {
        if (!carModel || !familyCarModel(car)) {
            say(i18n::tr("ride.toast.no_car"));
            return;
        }
        std::string age;
        for (const auto& m : save_["sims"]) {
            if (m.value("uid", std::string()) == riders.front()) age = m.value("age", std::string());
        }
        if (age == "baby" || age == "child") {
            say(i18n::tr("ride.toast.too_young", {{"name", actorName()}}));
            return;
        }
        if (static_cast<int>(riders.size()) > carModel->seats) riders.resize(static_cast<size_t>(carModel->seats));
    }
    const sim::RideClass* ride = transport_.find(rideClass);
    if (!ride) ride = &transport_.classes.front();
    // Prix de la course par les routes (comme sur le téléphone), pour tous les passagers.
    const glm::vec2 goal = dest->residential() ? dest->center : world::frontEntrance(*dest, city_->neighborhood().roads);
    const auto route = lotRoads_->route(lot_.center, goal);
    const double km = (route.found ? route.length : glm::distance(lot_.center, goal)) * city_->neighborhood().realScale / 1000.0;
    TaxiRide r;
    r.to = static_cast<int>(dest - lots.begin());
    r.payer = actorUid();
    r.rideClass = ownRide ? std::string(kOwnCar) : ride->id;
    r.quote = transport_.quote(*ride, km, static_cast<int>(riders.size()));
    if (ownRide) {   // une seule voiture, au prix du carburant (durée du trajet : celle de la route)
        r.ownCar = car;
        r.quote.vehicles = 1;
        r.quote.price = sim::fuelCost(householdTuning_, save_["cars"][static_cast<size_t>(car)], km);
    }
    if (sim::hasAccounts(save_) && sim::balance(save_, r.payer) < r.quote.price) {
        say(i18n::tr("ride.toast.too_expensive", {{"name", actorName()}, {"price", game_.economy().format(r.quote.price)}}));
        return;
    }
    // L'identifiant de la transaction est fixé à la commande : la course ne peut pas être payée deux fois.
    r.transactionId = sim::newTransactionId(ownRide ? "carburant" : "taxi");
    r.vehicle = ownRide ? familyCarModel(car) : rideVehicle(ride->id);   // gamme choisie (Éco, Confort, Van) ou voiture du foyer
    // Chacun sort jusqu'au trottoir, côte à côte ; la voiture arrive par la route, d'un peu plus loin, sur la voie du
    // côté du terrain (comme le taxi du travail). La voiture du foyer attend à sa place : on va jusqu'à elle.
    const glm::vec2 out = glm::length(curbRoad_ - lot_.center) > 1e-3f ? glm::normalize(curbRoad_ - lot_.center) : glm::vec2(0.0f, 1.0f);
    glm::vec2 along{-out.y, out.x};
    if (glm::dot(glm::vec2(along.y, -along.x), -out) < 0.0f) along = -along;
    const int taxisWaiting = static_cast<int>(std::ranges::count_if(commutes_, [](const Commute& o) { return o.taxi && !o.school; }));
    glm::vec2 shift = along * (static_cast<float>(taxisWaiting) * kTaxiGap);
    glm::vec2 stop = curbRoad_ + shift;
    glm::vec2 curb = curbLot_ + shift;
    glm::vec2 carDir{0.0f};
    if (ownRide) {
        const auto [road, dir] = parkingSpot(parkedSlot(car));
        stop = road;
        carDir = dir;
        curb = road + glm::vec2(-dir.y, dir.x) * (kCurbFromAxis - 0.9f) - (lot_.center - lot_.size * 0.5f);
        along = -dir;
    }
    for (size_t k = 0; k < riders.size(); ++k) {
        const glm::vec2 spot = curb + along * (static_cast<float>(k) * 0.7f);
        if (live_->leaveHome(riders[k], spot, "outing")) {
            r.riders.push_back(riders[k]);
            r.spots.push_back(spot);
        }
    }
    if (r.riders.empty()) return;
    if (ownRide) {   // déjà là : elle attend le conducteur
        r.path = {true, {stop - carDir * 0.5f, stop}, 0.5f};
        r.travelled = r.path.length;
    } else {
        const glm::vec2 spawn = lotRoads_->nearestRoadPoint(stop + along * kTaxiReach);
        r.path = lotRoads_->route(spawn, lotRoads_->nearestRoadPoint(stop));
        if (!r.path.found || r.path.points.size() < 2) r.path = {true, {stop + along * kTaxiReach, stop}, kTaxiReach};
    }
    const std::string place = i18n::placeText(*dest, "name");
    say(ownRide ? i18n::tr("ride.toast.own_car", {{"name", actorName()}, {"place", place}, {"price", game_.economy().format(r.quote.price)}})
                : i18n::tr("ride.toast.coming", {{"class", i18n::tr("ride.class." + r.rideClass)}, {"place", place},
                                                 {"price", game_.economy().format(r.quote.price)}}));
    AFL_INFO("Tukki {} commandé : {} -> {} ({:.1f} km, {}, {} passager(s))", r.rideClass, lotId_, dest->id, r.quote.km,
             game_.economy().format(r.quote.price), r.riders.size());
    taxiRide_ = std::move(r);
    refreshLive();
}

void LotScreen::advanceTaxiRide(float seconds) {
    if (!taxiRide_ || !live_ || seconds <= 0.0f) return;
    TaxiRide& r = *taxiRide_;
    switch (r.stage) {
    case TaxiRide::Stage::Coming: {
        r.travelled = std::min(r.travelled + kTaxiSpeed * seconds, r.path.length);
        r.arrived = r.travelled >= r.path.length;
        if (!r.arrived) break;
        r.waited += seconds;
        // Tous au trottoir (ou la voiture attend depuis deux minutes : les retardataires montent quand même).
        const bool ready = std::ranges::all_of(r.riders, [&](const std::string& uid) { return live_->atCurb(uid); });
        if (ready || r.waited > 120.0f) {
            AFL_INFO("Tukki : passagers à bord après {:.0f} s d'attente{}", r.waited, ready ? "" : " (retardataires montés d'office)");
            r.stage = TaxiRide::Stage::Boarding;
            r.timer = 0.0f;
        }
        break;
    }
    case TaxiRide::Stage::Boarding:
        r.timer += seconds;
        if (r.timer >= kBoardSeconds * 0.5f && r.timer - seconds < kBoardSeconds * 0.5f) {
            for (const std::string& uid : r.riders) live_->setAway(uid, {});  // ils sont montés
        }
        if (r.timer >= kBoardSeconds) {  // elle repart plus loin sur la route
            const glm::vec2 from = r.path.points.back();
            const glm::vec2 dir = alongRoute(r.path, r.path.length).second;
            const glm::vec2 to = lotRoads_->nearestRoadPoint(from + dir * kTaxiLeave);
            auto next = lotRoads_->route(from, to);
            if (!next.found || next.points.size() < 2 || next.length < 5.0f) next = {true, {from, from + dir * kTaxiLeave}, kTaxiLeave};
            r.path = std::move(next);
            r.travelled = 0.0f;
            r.stage = TaxiRide::Stage::Leaving;
        }
        break;
    case TaxiRide::Stage::Leaving:
        r.travelled += kTaxiSpeed * seconds;
        if (r.travelled >= std::min(r.path.length, 140.0f)) finishTaxiRide();  // loin, hors de vue : la course continue
        break;
    }
}

std::optional<glm::vec2> LotScreen::rideCameraPoint() const {
    if (!live_) return std::nullopt;
    const std::string me = actorUid();
    if (taxiRide_ && taxiRide_->path.points.size() >= 2 && std::ranges::find(taxiRide_->riders, me) != taxiRide_->riders.end()) {
        const TaxiRide& r = *taxiRide_;
        const bool aboard = r.stage == TaxiRide::Stage::Leaving || (r.stage == TaxiRide::Stage::Boarding && r.timer >= kBoardSeconds * 0.5f);
        if (aboard) return alongRoute(r.path, r.stage == TaxiRide::Stage::Boarding ? r.path.length : r.travelled).first;
    }
    for (const Commute& c : commutes_) {
        if (c.uid != me || !c.taxi || c.homeward || c.stage != Commute::Stage::Leaving || c.path.points.size() < 2) continue;
        return alongRoute(c.path, std::min(c.travelled, c.path.length)).first;
    }
    return std::nullopt;
}

void LotScreen::advanceDropOff(float seconds) {
    if (!dropOff_) return;
    DropOff& d = *dropOff_;
    d.timer += seconds;
    if (d.timer < 3.0f) return;   // les passagers descendent
    d.travelled += kTaxiSpeed * seconds;
    if (d.travelled >= d.path.length) dropOff_.reset();
}

void LotScreen::finishTaxiRide() {
    const TaxiRide r = std::move(*taxiRide_);
    taxiRide_.reset();
    const auto& lots = city_->neighborhood().lots;
    const world::Lot& to = lots[static_cast<size_t>(r.to)];
    // La course : sa durée en minutes de jeu, puis le paiement (une seule fois, identifiant de la commande).
    if (time_) time_->advanceTo(time_->clock().totalMinutes() + r.quote.minutes);
    const bool own = r.ownCar >= 0;
    const auto result = sim::applyTransaction(
        save_, {r.transactionId, own ? "carburant" : "taxi",
                (own ? std::string("Carburant") : transport_.appName + " " + r.rideClass) + " : " + lot_.name + " -> " + to.name, to.id,
                -r.quote.price, r.payer});
    if (own) sim::moveCar(save_, static_cast<size_t>(r.ownCar), to.id);   // garée là-bas, elle y attend leur retour
    // Il a payé pour les autres passagers : chacun lui en sait un peu gré.
    if (result == sim::LedgerResult::Applied && r.riders.size() > 1) {
        sim::SocialGraph social = sim::SocialGraph::fromJson(save_.value("social", nlohmann::json::object()));
        for (const std::string& uid : r.riders) {
            if (uid == r.payer) continue;
            sim::Bond& bond = social.bond(r.payer, uid);
            bond.friendship = std::clamp(bond.friendship + game_.economy().treatFriendship, -100.0f, 100.0f);
        }
        save_["social"] = social.toJson();
        sim::addReputation(save_, r.payer, worldLife_.repGenerous);  // il a invité : ça se sait
    }
    const std::string place = i18n::placeText(to, "name");
    save_["pending_toast"] = result == sim::LedgerResult::InsufficientFunds
                                 ? i18n::tr("ride.toast.unpaid", {{"place", place}, {"name", actorName()}})
                                 : i18n::tr(own ? "ride.toast.arrived_car" : "ride.toast.arrived",
                                            {{"place", place}, {"price", game_.economy().format(r.quote.price)}});
    // Ils descendent devant l'entrée du lieu (côté rue) et entrent à pied.
    glm::vec2 step = to.residential() ? to.center : world::frontEntrance(to, city_->neighborhood().roads);
    if (cityWalk_) {
        if (const auto door = cityWalk_->doorstep(r.to)) step = *door;
    }
    AFL_INFO("Tukki arrivé à {} ({})", to.name, game_.economy().format(r.quote.price));
    if (!own) save_["arrival_cab"] = {{"class", r.rideClass}, {"x", step.x}, {"z", step.y}};   // scène de dépose là-bas
    arriveAt(r.to, r.riders, step, r.riders.front());
}

int LotScreen::displayLevels() const {
    // Lieu visité dont l'étage (ou le toit) est modélisé à part : deux niveaux d'affichage, rez-de-chaussée à ciel ouvert
    // ou étage visible ; sinon les niveaux du plan.
    if (visiting_ && view_ && view_->hasRoofParts()) return std::max(2, blueprint_.levels());
    return blueprint_.levels();
}

void LotScreen::setViewLevel(int level) {
    level = std::clamp(level, 0, displayLevels() - 1);
    if (level == viewLevel_ && !levelLabel_.empty()) return;
    viewLevel_ = level;
    levelLabel_ = level == 0 ? i18n::tr("level.ground") : i18n::trPlural("level.upper", level);
    game_.stage().setLotHeight(view_->levelY(std::min(level, blueprint_.levels() - 1)));
    redrawWalls();
    if (model_) {
        model_.DirtyVariable("level_label");
        model_.DirtyVariable("view_level");
    }
}

void LotScreen::rebuild() {
    if (live_) live_->setBlueprint(blueprint_);
    redrawWalls();
    refreshLabels();
}

void LotScreen::redrawWalls() {
    roomCells_ = blueprint_.roomMap();  // pièces fermées : la pluie n'y tombe pas
    const auto mode = wallMode_ == "up" ? build::LotView::WallMode::Up
                      : wallMode_ == "down" ? build::LotView::WallMode::Down
                                            : build::LotView::WallMode::Cutaway;
    view_->rebuild(blueprint_, mode, mode_ == "build", game_.stage().lotCameraDirection(), viewLevel_);
}

void LotScreen::refreshLabels() {
    fundsLabel_ = game_.economy().format(funds());
    canUndo_ = !undo_.empty();
    canRedo_ = !redo_.empty();
}

// Annuler / rétablir : le plan et les fonds reviennent ensemble à l'état précédent.
void LotScreen::undoStep() {
    if (undo_.empty()) return;
    const std::string account = undo_.back().account;
    redo_.push_back({blueprint_, sim::balance(save_, account), account});
    blueprint_ = undo_.back().blueprint;
    if (const long long delta = undo_.back().money - sim::balance(save_, account); delta != 0) {  // l'argent revient (ou repart)
        sim::applyTransaction(save_, {sim::newTransactionId("annulation"), "annulation", "Annulation (construction)",
                                      lotId_, delta, account});
    }
    undo_.pop_back();
    persist();
    say(i18n::tr("common.toast.undone"));
}

void LotScreen::redoStep() {
    if (redo_.empty()) return;
    const std::string account = redo_.back().account;
    undo_.push_back({blueprint_, sim::balance(save_, account), account});
    blueprint_ = redo_.back().blueprint;
    if (const long long delta = redo_.back().money - sim::balance(save_, account); delta != 0) {  // l'argent revient (ou repart)
        sim::applyTransaction(save_, {sim::newTransactionId("annulation"), "annulation", "Rétablissement (construction)",
                                      lotId_, delta, account});
    }
    redo_.pop_back();
    persist();
    say(i18n::tr("common.toast.redone"));
}

void LotScreen::persist() {
    if (live_) storeLive();
    save_["lots"][lotId_] = blueprint_.toJson();
    game_.saves().write(save_);
    rebuild();
    refresh();
}

bool LotScreen::commit(const std::function<bool(Blueprint&)>& change, long long cost, const std::string& done) {
    // Payé par celui qui agit (le personnage choisi), sur son compte.
    if (cost > funds()) {
        say(i18n::tr("build.toast.insufficient", {{"name", actorName()}, {"price", game_.economy().format(cost - funds())}}));
        return false;
    }
    Blueprint next = blueprint_;
    if (!change(next)) return false;
    const std::string account = sim::hasAccounts(save_) ? actorUid() : std::string();
    undo_.push_back({blueprint_, sim::balance(save_, account), account});
    redo_.clear();
    blueprint_ = std::move(next);
    // Registre des transactions : achat (ou remboursement) avec un identifiant unique.
    if (cost != 0) {
        sim::applyTransaction(save_, {sim::newTransactionId(cost > 0 ? "construction" : "remboursement"),
                                      cost > 0 ? "construction" : "remboursement", done, lotId_, -cost, account});
    }
    persist();
    if (cost > 0) say(i18n::tr("build.toast.spent", {{"action", done}, {"price", game_.economy().format(cost)}}));
    else if (cost < 0) say(i18n::tr("build.toast.refunded", {{"action", done}, {"price", game_.economy().format(-cost)}}));
    else say(done);
    return true;
}

void LotScreen::updateHover(float pixelX, float pixelY) {
    lastHoverX_ = pixelX;
    lastHoverY_ = pixelY;
    const auto ground = game_.stage().pickGround(pixelX, pixelY, view_->levelY(viewLevel_));
    hoverValid_ = ground.has_value();
    if (!ground) {
        view_->setGhost({});
        return;
    }
    local_ = *ground - view_->origin();
    const sim::Economy& eco = game_.economy();
    build::LotView::Ghost ghost;
    ghost.level = viewLevel_;
    costLabel_.clear();
    if ((tool_ == "room" || tool_ == "wall") && dragging_) {
        const glm::ivec2 end = nearestPoint(local_);
        const auto edges = tool_ == "room" ? roomEdges(dragStart_, end) : lineEdges(dragStart_, end);
        for (const Edge& e : edges) {
            if (blueprint_.inside(e) && !blueprint_.hasWall(e)) ghost.walls.push_back(e);
        }
        const long long cost = static_cast<long long>(ghost.walls.size()) * catalog_->wallPerMeter;
        ghost.valid = !ghost.walls.empty() && cost <= funds();
        costLabel_ = i18n::tr("build.cost.walls", {{"length", std::to_string(ghost.walls.size())}, {"price", eco.format(cost)}});
    } else if (tool_ == "room" || tool_ == "wall") {
        const glm::ivec2 p = nearestPoint(local_);
        if (p.x >= 0 && p.y >= 0 && p.x <= blueprint_.width() && p.y <= blueprint_.depth()) ghost.cell = glm::ivec2(std::min(p.x, blueprint_.width() - 1), std::min(p.y, blueprint_.depth() - 1));
    } else if (tool_ == "door" || tool_ == "window") {
        const Edge e = nearestEdge(local_);
        const auto* w = blueprint_.wall(e);
        const auto* type = catalog_->opening(tool_ == "door" ? doorStyle_ : windowStyle_);
        const long long price = type ? type->price : (tool_ == "door" ? catalog_->door : catalog_->window);
        ghost.edge = e;
        ghost.valid = w && w->opening == Opening::None && price <= funds();
        costLabel_ = type ? i18n::tr("build.cost.item", {{"item", i18n::trData("opening." + type->id + ".name", type->name)}, {"price", eco.format(price)}})
                          : eco.format(price);
    } else if (tool_ == "paint") {
        ghost.faces = paintTargets();
        const auto* p = catalog_->paint(paintId_);
        const long long cost = p ? p->price * static_cast<long long>(ghost.faces.size()) : 0;
        ghost.valid = !ghost.faces.empty() && cost <= funds();
        if (p && !ghost.faces.empty()) {
            costLabel_ = i18n::tr("build.cost.paint", {{"item", i18n::trData("paint." + p->id + ".name", p->name)},
                                                       {"count", std::to_string(ghost.faces.size())}, {"price", eco.format(cost)}});
        }
    } else if (tool_ == "floor") {
        ghost.cells = floorTargets();
        const auto* f = catalog_->floor(floorId_);
        const long long cost = f ? f->price * static_cast<long long>(ghost.cells.size()) : 0;
        ghost.valid = !ghost.cells.empty() && cost <= funds();
        if (f && !ghost.cells.empty()) {
            costLabel_ = i18n::tr("build.cost.floor", {{"item", i18n::trData("floor." + f->id + ".name", f->name)},
                                                       {"count", std::to_string(ghost.cells.size())}, {"price", eco.format(cost)}});
        }
    } else if (tool_ == "furniture") {
        const auto* type = catalog_->find(furnitureId_);
        if (type) {
            Furniture f{type->id, static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y)), rotation_, type->width,
                        type->depth, viewLevel_, type->hasVariant(furnitureVariant_) ? furnitureVariant_ : std::string()};
            ghost.valid = blueprint_.canPlace(f) && mine(f) && type->price <= funds();
            ghost.furniture = f;
            costLabel_ = i18n::tr("build.cost.item", {{"item", furnitureName(*type)}, {"price", eco.format(type->price)}});
        }
    } else if (tool_ == "delete" || (tool_ == "move" && !moving_)) {
        // Vendre (rouge) ou prendre pour déplacer (vert) : le meuble sous la souris.
        const glm::ivec2 cell{static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y))};
        const int f = blueprint_.furnitureAt(cell.x, cell.y, viewLevel_);
        ghost.valid = tool_ == "move";
        if (f >= 0 && blueprint_.furniture()[static_cast<size_t>(f)].id != "_obstacle") {
            ghost.furniture = blueprint_.furniture()[static_cast<size_t>(f)];
            if (!mine(*ghost.furniture)) ghost.valid = false;  // meuble d'un voisin ou des parties communes
            if (tool_ == "delete") {
                const auto* type = catalog_->find(ghost.furniture->id);
                const long long back = type ? static_cast<long long>(std::lround(static_cast<double>(type->price) * catalog_->refund)) : 0;
                costLabel_ = i18n::tr("build.cost.sell", {{"item", type ? furnitureName(*type) : ghost.furniture->id}, {"price", eco.format(back)}});
            }
        }
    } else if (tool_ == "move" && moving_) {
        // Meuble pris en main : il suit la souris, tourne avec R ; un clic le repose (gratuit).
        Furniture f = *moving_;
        f.x = static_cast<int>(std::floor(local_.x));
        f.z = static_cast<int>(std::floor(local_.y));
        f.rotation = rotation_;
        f.level = viewLevel_;
        ghost.valid = blueprint_.canPlace(f) && mine(f);
        ghost.furniture = f;
    }
    view_->setGhost(ghost);
    model_.DirtyVariable("cost");
}

std::string LotScreen::lockMessage(const build::Furniture& f) const {
    if (const auto* t = catalog_->find(f.id); t && t->fixture) return "build.fixture";
    return "build.not_your_unit";
}

bool LotScreen::mine(const build::Furniture& f) const {
    if (const auto* t = catalog_->find(f.id); t && t->fixture) return false;  // fait partie de la maison
    if (!shared_) return true;
    if (!ownUnit_) return false;
    for (int z = f.z; z < f.z + f.spanZ(); ++z) {
        for (int x = f.x; x < f.x + f.spanX(); ++x) {
            if (!ownUnit_->contains(x, z, f.level)) return false;  // chaque case du meuble dans notre logement
        }
    }
    return true;
}

void LotScreen::press() {
    if (!hoverValid_) return;
    if (tool_ == "move") {
        if (!moving_) {  // prendre le meuble (il quitte sa place, sans être vendu)
            const int index = blueprint_.furnitureAt(static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y)), viewLevel_);
            if (index < 0 || blueprint_.furniture()[static_cast<size_t>(index)].id == "_obstacle") return;
            if (!mine(blueprint_.furniture()[static_cast<size_t>(index)])) {
                say(i18n::tr(lockMessage(blueprint_.furniture()[static_cast<size_t>(index)])));
                return;
            }
            moving_ = blueprint_.furniture()[static_cast<size_t>(index)];
            rotation_ = moving_->rotation;
            commit([&](Blueprint& b) { return b.removeFurniture(index); }, 0, i18n::tr("build.done.picked"));
        } else {  // le reposer
            Furniture f = *moving_;
            f.x = static_cast<int>(std::floor(local_.x));
            f.z = static_cast<int>(std::floor(local_.y));
            f.rotation = rotation_;
            f.level = viewLevel_;
            if (!mine(f)) {
                say(i18n::tr(lockMessage(f)));
                return;
            }
            if (!blueprint_.canPlace(f)) {
                say(i18n::tr("build.toast.no_room"));
                return;
            }
            moving_.reset();
            commit([&](Blueprint& b) { return b.place(f); }, 0, i18n::tr("build.done.moved"));
        }
        updateHover(lastHoverX_, lastHoverY_);
        return;
    }
    if (tool_ != "furniture" && tool_ != "delete") return;  // la structure des maisons ne se modifie pas
    if (tool_ == "room" || tool_ == "wall") {
        dragStart_ = nearestPoint(local_);
        dragging_ = true;
        return;
    }
    if (tool_ == "door" || tool_ == "window") {
        const Edge e = nearestEdge(local_);
        const Opening opening = tool_ == "door" ? Opening::Door : Opening::Window;
        const std::string style = tool_ == "door" ? doorStyle_ : windowStyle_;
        const auto* type = catalog_->opening(style);
        commit([&](Blueprint& b) { return b.setOpening(e, opening, style); },
               type ? type->price : (tool_ == "door" ? catalog_->door : catalog_->window),
               i18n::tr(tool_ == "door" ? "build.done.door_placed" : "build.done.window_placed"));
        return;
    }
    if (tool_ == "paint") {
        const auto faces = paintTargets();
        const auto* p = catalog_->paint(paintId_);
        if (faces.empty() || !p) return;
        commit([&](Blueprint& b) {
            bool changed = false;
            for (const auto& [e, side] : faces) changed |= b.paintWall(e, side, paintId_);
            return changed;
        }, p->price * static_cast<long long>(faces.size()), i18n::trPlural("build.done.painted", static_cast<long long>(faces.size())));
        updateHover(lastHoverX_, lastHoverY_);
        return;
    }
    if (tool_ == "floor") {
        const auto cells = floorTargets();
        const auto* f = catalog_->floor(floorId_);
        if (cells.empty() || !f) return;
        commit([&](Blueprint& b) {
            bool changed = false;
            for (const glm::ivec2& c : cells) changed |= b.setFloor(c.x, c.y, floorId_);
            return changed;
        }, f->price * static_cast<long long>(cells.size()), i18n::trPlural("build.done.floored", static_cast<long long>(cells.size())));
        updateHover(lastHoverX_, lastHoverY_);
        return;
    }
    if (tool_ == "furniture") {
        const auto* type = catalog_->find(furnitureId_);
        if (!type) return;
        const Furniture f{type->id, static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y)), rotation_, type->width,
                          type->depth, viewLevel_, type->hasVariant(furnitureVariant_) ? furnitureVariant_ : std::string()};
        if (!mine(f)) {
            say(i18n::tr(lockMessage(f)));
            return;
        }
        if (!blueprint_.canPlace(f)) {
            say(i18n::tr("build.toast.no_room"));
            return;
        }
        // Meuble d'occasion livré (marché de Palabre) : déjà payé ; il se revendra au prix payé.
        if (deliveredCount(type->id) > 0) {
            if (commit([&](Blueprint& b) { return b.place(f); }, 0, i18n::tr("build.done.placed", {{"item", furnitureName(*type)}}))) {
                auto& list = save_["deliveries"];
                for (size_t i = 0; i < list.size(); ++i) {
                    if (list[i].value("furniture", std::string()) != type->id) continue;
                    save_["second_hand"][type->id].push_back(list[i].value("price", 0LL));
                    list.erase(i);
                    break;
                }
                persist();
                refreshFurnitureLabels();
            }
            return;
        }
        commit([&](Blueprint& b) { return b.place(f); }, type->price, i18n::tr("build.done.placed", {{"item", furnitureName(*type)}}));
        return;
    }
    if (tool_ == "delete") {
        // Vendre : seulement un meuble (jamais un mur, une porte ou une fenêtre : la maison ne change pas).
        const int index = blueprint_.furnitureAt(static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y)), viewLevel_);
        const auto refund = [&](long long price) { return -static_cast<long long>(std::lround(static_cast<double>(price) * catalog_->refund)); };
        if (index >= 0 && blueprint_.furniture()[static_cast<size_t>(index)].id != "_obstacle") {
            if (!mine(blueprint_.furniture()[static_cast<size_t>(index)])) {
                say(i18n::tr(lockMessage(blueprint_.furniture()[static_cast<size_t>(index)])));
                return;
            }
            const auto* type = catalog_->find(blueprint_.furniture()[static_cast<size_t>(index)].id);
            // Une pièce achetée d'occasion se revend au prix payé (pas au prix neuf).
            auto& used = save_["second_hand"][type ? type->id : std::string("_")];
            const bool secondHand = type && used.is_array() && !used.empty();
            const long long price = secondHand ? used.back().get<long long>() : type ? type->price : 0;
            if (commit([&](Blueprint& b) { return b.removeFurniture(index); }, refund(price), i18n::tr("build.done.furniture_removed")) && secondHand) {
                used.erase(used.size() - 1);
                persist();
            }
        }
    }
}

void LotScreen::release() {
    if (!dragging_) return;
    dragging_ = false;
    const glm::ivec2 end = nearestPoint(local_);
    std::vector<Edge> edges = tool_ == "room" ? roomEdges(dragStart_, end) : lineEdges(dragStart_, end);
    std::erase_if(edges, [&](const Edge& e) { return !blueprint_.inside(e) || blueprint_.hasWall(e); });
    view_->setGhost({});
    if (edges.empty()) return;
    const long long cost = static_cast<long long>(edges.size()) * catalog_->wallPerMeter;
    const glm::ivec2 start = dragStart_;
    if (tool_ == "room") {
        commit([&](Blueprint& b) { return b.addRoom(start.x, start.y, end.x, end.y) > 0; }, cost, i18n::tr("build.done.room"));
    } else {
        const bool alongX = std::abs(end.x - start.x) >= std::abs(end.y - start.y);
        const glm::ivec2 to = alongX ? glm::ivec2(end.x, start.y) : glm::ivec2(start.x, end.y);
        commit([&](Blueprint& b) { return b.addWallLine(start.x, start.y, to.x, to.y) > 0; }, cost, i18n::tr("build.done.wall"));
    }
}

void LotScreen::tick() {
    if (live_) live_->setDeferTownies(true);   // terrain chargé : habitants de passage préparés en arrière-plan
    takeQueuedPhoto();   // photos demandées par l'appli Capital, une par image
    takeCatalogPhoto();  // vignettes du catalogue du mode Mobilier, une par image
    // Arrivée sur le terrain : la caméra (proche, à hauteur de personnage) glisse jusqu'au personnage choisi.
    if (!arrivalFramed_ && live_ && live_->count() > 0) {
        const glm::vec3 focus = live_->selectedFocus();
        game_.stage().glideLotTo({focus.x, focus.z});
        arrivalFramed_ = true;
    }
    // Option --photo (développement) : quelques secondes après l'arrivée, mode photo, une photo, puis retour au jeu.
    // Développement : VIVANCE_PHOTO_AT="x,z" (monde) : la photo de contrôle vise ce point de la ville (rue, parking).
    if (arrivalFramed_ && save_.value("test_photo", false) && photoTestFrames_ == 30) {
        if (const char* at = std::getenv("VIVANCE_PHOTO_AT")) {
            float x = 0.0f, z = 0.0f;
            if (std::sscanf(at, "%f,%f", &x, &z) == 2) game_.stage().glideLotTo({x, z});
        }
    }
    if (arrivalFramed_ && save_.value("test_photo", false) && ++photoTestFrames_ >= 90) {
        if (!photoMode_) {
            togglePhotoMode();
            takePhoto();
        } else {
            togglePhotoMode();
            save_.erase("test_photo");
        }
    }
    {
        const uint64_t now = SDL_GetTicks();
        const float real = lastTick_ ? std::min(0.25f, static_cast<float>(now - lastTick_) / 1000.0f) : 0.0f;
        tickLive(real);
        if (debugOpen_ && now - debugAt_ > 400) refreshDebug();  // deux à trois fois par seconde suffisent
    }
    // Caméra continue : ZQSD / WASD ou flèches pour glisser, A / E pour tourner, souris au bord de l'écran.
    const uint64_t now = SDL_GetTicks();
    const float dt = lastTick_ ? std::min(0.1f, static_cast<float>(now - lastTick_) / 1000.0f) : 0.0f;
    lastTick_ = now;
    const Rml::Element* focus = game_.context()->GetFocusElement();
    const bool typing = focus && focus->GetTagName() == "input";
    if (dt > 0.0f && !typing && !game_.settingsOpen()) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        float right = 0.0f;
        float forward = 0.0f;
        float turn = 0.0f;
        // Codes physiques des touches : ZQSD sur un clavier AZERTY, WASD sur un QWERTY.
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) forward += 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) forward -= 1.0f;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) right -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) right += 1.0f;
        if (keys[SDL_SCANCODE_Q]) turn -= 1.0f;
        if (keys[SDL_SCANCODE_E]) turn += 1.0f;
        // Bord de l'écran (seulement au-dessus du terrain, pas des panneaux).
        const Rml::Element* hover = game_.context()->GetHoverElement();
        float mx = 0.0f;
        float my = 0.0f;
        SDL_GetMouseState(&mx, &my);
        int ww = 0;
        int wh = 0;
        if (SDL_Window* window = SDL_GetMouseFocus(); window && window == SDL_GetKeyboardFocus() && hover &&
                                                           hover->GetId() == "map" && !orbiting_ && !panning_) {
            SDL_GetWindowSize(window, &ww, &wh);
            constexpr float kEdge = 6.0f;
            if (mx <= kEdge) right -= 1.0f;
            if (mx >= static_cast<float>(ww) - kEdge) right += 1.0f;
            if (my <= kEdge) forward += 1.0f;
            if (my >= static_cast<float>(wh) - kEdge) forward -= 1.0f;
        }
        const bool shoulder = game_.stage().lotCameraMode() == Stage3D::LotCamera::Follow && live_ && mode_ == "live";
        if (shoulder) {
            // Vue à l'épaule : ZQSD / WASD conduisent le personnage, par rapport à la caméra (Maj : courir) ;
            // la souris tourne la vue, E propose les actions du meuble devant lui (voir onEvent).
            const float yaw = std::atan2(game_.stage().lotCameraDirection().x, game_.stage().lotCameraDirection().y);
            const glm::vec2 ahead{-std::sin(yaw), -std::cos(yaw)};
            const glm::vec2 side{std::cos(yaw), -std::sin(yaw)};
            float keyRight = 0.0f;
            float keyForward = 0.0f;
            if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) keyForward += 1.0f;
            if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) keyForward -= 1.0f;
            if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) keyRight -= 1.0f;
            if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) keyRight += 1.0f;
            live_->steer(side * keyRight + ahead * keyForward, keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);
        } else {
            if (live_) live_->steer({}, false);
            if (right != 0.0f || forward != 0.0f) game_.stage().panLot(right * 0.6f * dt, forward * 0.6f * dt);
            // Vue isométrique : Q / E tournent d'un quart de tour à l'appui (voir onEvent), pas en continu.
            if (turn != 0.0f && game_.stage().lotCameraMode() != Stage3D::LotCamera::Iso) game_.stage().orbitLot(turn * 1.6f * dt);
        }
    }
    {
        // Mode vie : le meuble sous la souris est entouré de blanc (on sait ce que le clic va utiliser).
        int hover = -1;
        int person = -1;
        if (mode_ == "live" && live_) {
            const Rml::Element* over = game_.context()->GetHoverElement();
            float mx = 0.0f;
            float my = 0.0f;
            SDL_GetMouseState(&mx, &my);
            if (SDL_Window* window = SDL_GetMouseFocus(); window && over && over->GetId() == "map") {
                const float density = SDL_GetWindowPixelDensity(window);  // points de la fenêtre -> pixels
                // Une personne sous la souris (famille ou habitant) passe avant les meubles : contour blanc sur elle.
                const auto [rayFrom, rayDir] = game_.stage().pickRay(mx * density, my * density);
                person = live_->personAt(rayFrom, rayDir);
                if (person < 0) hover = furnitureUnder(mx * density, my * density);
            }
        }
        if (hover != hovered_) {
            hovered_ = hover;
            view_->setHighlight(hover);
        }
        hoveredPerson_ = person;
        // Curseur au-dessus de la scène : main qui tient la vue pendant qu'on la tourne ou la déplace, main qui
        // pointe sur un objet qu'on peut utiliser, flèche ailleurs.
        game_.ui().setWorldCursor(orbiting_ || panning_ ? "grabbing" : hover >= 0 || person >= 0 ? "pointer" : "");
    }
    if (live_ && mode_ == "live") {
        // Bulles des discussions, au-dessus des têtes (positions à l'écran, en points de l'interface).
        std::vector<BubbleView> bubbles;
        float ww = 0.0f;
        float wh = 0.0f;
        if (SDL_Window* window = SDL_GetMouseFocus() ? SDL_GetMouseFocus() : SDL_GetKeyboardFocus()) {
            const float density = SDL_GetWindowPixelDensity(window);
            (void)ww;
            (void)wh;
            for (const auto& b : live_->bubbles()) {
                if (const auto px = game_.stage().project(b.position)) {
                    bubbles.push_back({std::to_string(static_cast<int>(px->x / density)) + "px",
                                       std::to_string(static_cast<int>(px->y / density)) + "px", b.icon, b.speaking});
                }
            }
        }
        // Musique : quatre notes par source montent en ondulant, grandissent puis s'effacent, en boucle (décalées).
        if (!music_.empty()) {
            std::vector<NoteView> notes;
            const float t = static_cast<float>(SDL_GetTicks()) / 1000.0f;
            SDL_Window* win = SDL_GetMouseFocus() ? SDL_GetMouseFocus() : SDL_GetKeyboardFocus();
            const float density = win ? SDL_GetWindowPixelDensity(win) : 1.0f;
            for (size_t s = 0; s < music_.size(); ++s) {
                const MusicSource& src = music_[s];
                if (src.level > viewLevel_) continue;
                for (int k = 0; k < 4; ++k) {
                    const float phase = std::fmod(t * 0.42f + static_cast<float>(k) * 0.25f + static_cast<float>(s) * 0.13f, 1.0f);
                    const float sway = std::sin(phase * 6.2832f + static_cast<float>(k) * 1.7f);
                    const glm::vec3 p = src.position + glm::vec3(sway * 0.35f + (static_cast<float>(k % 2) - 0.5f) * 0.4f,
                                                                 phase * 1.4f, std::cos(phase * 5.0f + static_cast<float>(k)) * 0.2f);
                    if (const auto px = game_.stage().project(p)) {
                        const float fade = std::sin(phase * 3.1416f);
                        notes.push_back({std::to_string(static_cast<int>(px->x / density)) + "px",
                                         std::to_string(static_cast<int>(px->y / density)) + "px", iconChar(k % 2 ? "e33c" : "e340"),
                                         std::to_string(fade), std::to_string(static_cast<int>(14.0f + 8.0f * phase)) + "dp"});
                    }
                }
            }
            notes_ = std::move(notes);
            if (model_) model_.DirtyVariable("notes");
        }
        const bool changed = bubbles.size() != bubbles_.size() ||
                             !std::ranges::equal(bubbles, bubbles_, [](const BubbleView& a, const BubbleView& b) {
                                 return a.left == b.left && a.top == b.top && a.speaking == b.speaking && a.icon == b.icon;
                             });
        if (changed) {
            bubbles_ = std::move(bubbles);
            if (model_) model_.DirtyVariable("bubbles");
        }
        // Résultats des discussions : réussite ou non, ce qui a été appris.
        for (const auto& done : live_->takeCompleted()) schoolCompleted(done.uid, done.action);  // devoirs faits
        for (const auto& n : live_->takeSocialNotices()) {
            schoolSocial(n.who, n.other, n.interaction, n.success);  // aider aux devoirs, bulletin commenté
            const std::string what = i18n::tr("social." + n.interaction);
            if (n.tooEarly && !n.success) say(i18n::tr("social.result.too_early", {{"name", n.who}, {"other", n.other}}));
            else say(i18n::tr(n.success ? "social.result.success" : "social.result.fail", {{"name", n.who}, {"other", n.other}, {"what", what}}));
            if (!n.fact.empty()) say(i18n::tr("social.result.learned", {{"name", n.who}, {"other", n.other}, {"fact", factText(n.fact)}}));
            if (relationsOpen_) refreshRelations();
        }
    }
    if (game_.stage().lotCameraMode() == Stage3D::LotCamera::Follow && live_) {
        // Caméra qui suit : la tête du personnage choisi, et le recul possible avant le premier mur.
        // En voiture : la caméra suit la voiture (au-dessus du toit, recul libre).
        if (const auto car = rideCameraPoint()) {
            game_.stage().setFollowTarget(glm::vec3(car->x, 1.6f, car->y), 6.0f);
        } else {
            const glm::vec3 focus = live_->selectedFocus();
            game_.stage().setFollowTarget(focus, followClearance(focus));
        }
    }
    if (wallMode_ == "cutaway") {
        const glm::vec2 dir = game_.stage().lotCameraDirection();
        const int side = (dir.x > 0.25f ? 1 : dir.x < -0.25f ? 2 : 0) + (dir.y > 0.25f ? 3 : dir.y < -0.25f ? 6 : 0);
        if (side != cameraSide_) {
            cameraSide_ = side;
            redrawWalls();
        }
    }
    if (!toast_.empty() && SDL_GetTicks() - toastAt_ > 3000) {
        toast_.clear();
        model_.DirtyVariable("toast");
    }
}

bool LotScreen::onEvent(SDL_Event& event) {
    const Rml::Element* hover = game_.context()->GetHoverElement();
    const bool overMap = hover && hover->GetId() == "map";
    auto pixels = [&](float x, float y) {
        SDL_Window* window = SDL_GetWindowFromID(event.window.windowID);
        const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
        return glm::vec2(x * density, y * density);
    };
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        if (orbiting_ || panning_) {
            const float dx = event.motion.x - lastMouseX_;
            const float dy = event.motion.y - lastMouseY_;
            lastMouseX_ = event.motion.x;
            lastMouseY_ = event.motion.y;
            if (orbiting_) {
                game_.stage().orbitLot(dx * 0.008f);
                game_.stage().tiltLot(dy * 0.005f);
            } else {
                // La vue suit la main : glisser vers la droite emmène le terrain vers la droite.
                game_.stage().panLot(-dx * 0.0012f, dy * 0.0016f);
            }
            return true;
        }
        if (mode_ == "live" || (!overMap && !dragging_)) {
            view_->setGhost({});
            return false;
        }
        const glm::vec2 p = pixels(event.motion.x, event.motion.y);
        updateHover(p.x, p.y);
        return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!overMap) return false;
        if (mode_ == "live" && event.button.button == SDL_BUTTON_LEFT) {
            // Mode vie : un meuble propose ses actions, le sol fait marcher le personnage choisi.
            const glm::vec2 p = pixels(event.button.x, event.button.y);
            closeActions();
            // Une autre personne de la famille : saluer, discuter. Puis un meuble visé en volume (même son haut : l'écran
            // de la télé, une étagère), avant le sol.
            const auto [rayFrom, rayDir] = game_.stage().pickRay(p.x, p.y);
            const int clicked = live_ ? live_->personAt(rayFrom, rayDir) : -1;
            if (event.button.clicks >= 2 && clicked >= 0 && static_cast<size_t>(clicked) < live_->count()) {
                // Double-clic sur quelqu'un de la famille : il devient le personnage choisi, la caméra le suit.
                live_->select(static_cast<size_t>(clicked));
                followUid_.clear();
                followSelected();
                refreshLive();
                return true;
            }
            if (event.button.clicks >= 2 && clicked >= 0) {
                // Double-clic sur un habitant, un passant : la caméra le suit partout où il va dans la ville.
                followUid_ = live_->uid(static_cast<size_t>(clicked));
                game_.stage().followOnLot(true);
                say(i18n::tr("live.toast.following", {{"name", live_->displayName(followUid_)}}));
                return true;
            }
            if (const int person = clicked;
                person >= 0 && static_cast<size_t>(person) != live_->selected()) {
                openPersonActions(static_cast<size_t>(person), event.button.x, event.button.y);
            } else if (parkedCarUnder(rayFrom, rayDir) >= 0 && live_) {
                // La voiture du foyer garée ici : l'appli Cab s'ouvre sur « ma voiture », il reste à choisir où aller.
                phoneOpen_ = true;
                phoneApp_ = "taxi";
                appSel_.clear();
                rideClassSel_ = kOwnCar;
                refreshPhone();
            } else if (const int target = furnitureUnder(p.x, p.y); target >= 0 && live_) {
                openActions(target, event.button.x, event.button.y);
            } else if (live_) {
                // Le sol visé : au niveau affiché s'il y a un plancher à cet endroit, sinon au niveau du dessous (la
                // cour, la terrasse du rez-de-chaussée vues depuis l'étage), jusqu'au rez-de-chaussée.
                for (int lv = viewLevel_; lv >= 0; --lv) {
                    const auto ground = game_.stage().pickGround(p.x, p.y, view_->levelY(lv));
                    if (!ground) continue;
                    const glm::vec2 local = *ground - (lot_.center - lot_.size * 0.5f);
                    if (lv > 0 && !live_->hasGround(local, lv)) continue;
                    if (cityWalk_ && live_->outsideLot(local)) {  // dans la rue : promenade, ou un lieu où aller à pied
                        walkInTown(*ground);
                        break;
                    }
                    const int furniture = live_->furnitureAt(local, lv);
                    if (furniture >= 0) openActions(furniture, event.button.x, event.button.y);
                    else if (!live_->walkTo(local, lv)) say(i18n::tr("live.toast.queue_full"));
                    break;
                }
            }
            game_.playClick();
            refreshLive();
            return true;
        }
        if (event.button.button == SDL_BUTTON_RIGHT || event.button.button == SDL_BUTTON_MIDDLE) {
            (event.button.button == SDL_BUTTON_RIGHT ? orbiting_ : panning_) = true;
            lastMouseX_ = event.button.x;
            lastMouseY_ = event.button.y;
            return true;
        }
        if (event.button.button == SDL_BUTTON_LEFT) {
            const glm::vec2 p = pixels(event.button.x, event.button.y);
            updateHover(p.x, p.y);
            press();
            return true;
        }
        return false;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if ((event.button.button == SDL_BUTTON_RIGHT && orbiting_) || (event.button.button == SDL_BUTTON_MIDDLE && panning_)) {
            orbiting_ = false;
            panning_ = false;
            return true;
        }
        if (event.button.button == SDL_BUTTON_LEFT && dragging_) {
            release();
            return true;
        }
        return false;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!overMap) return false;
        game_.stage().zoomLot(event.wheel.y);
        return true;
    case SDL_EVENT_KEY_DOWN:
        if (event.key.repeat) return false;
        // Mode photo (P en mode vie) : Espace photographie, Échap ou P pour revenir au jeu.
        if (photoMode_) {
            if (event.key.key == SDLK_SPACE) {
                takePhoto();
                return true;
            }
            if (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_P) {
                togglePhotoMode();
                return true;
            }
        } else if (event.key.key == SDLK_P && mode_ == "live") {
            const Rml::Element* focused = game_.context()->GetFocusElement();
            if (!(focused && focused->GetTagName() == "input")) {
                togglePhotoMode();
                return true;
            }
        }
        // T : sortir / ranger le téléphone (mode vie).
        // F3 : panneau de débogage de l'autonomie (développement) : besoins, scores des actions, ce qui bloque.
        if (event.key.key == SDLK_F3 && mode_ == "live") {
            debugOpen_ = !debugOpen_;
            refreshDebug();
            return true;
        }
        // F4 : formes de collision, cases bloquées, corps et chemins (développement).
        if (event.key.key == SDLK_F4 && mode_ == "live") {
            debugShapes_ = !debugShapes_;
            debugShapesTimer_ = 0.0f;
            if (!debugShapes_ && view_) view_->setDebugShapes(nullptr);
            say(debugShapes_ ? "Debug collisions : formes (rouge), décor bloquant (rouge sombre), corps (jaune), chemins (vert)." : "Debug collisions : arrêté.");
            return true;
        }
        if (event.key.scancode == SDL_SCANCODE_T && mode_ == "live") {
            phoneOpen_ = !phoneOpen_;
            phoneApp_.clear();
            refreshPhone();
            return true;
        }
        if (multiLevel_ && (event.key.key == SDLK_PAGEUP || event.key.key == SDLK_PAGEDOWN)) {
            setViewLevel(viewLevel_ + (event.key.key == SDLK_PAGEUP ? 1 : -1));
            return true;
        }
        // Caméras : Tab passe de la vue du dessus (libre ou isométrique, celle d'avant) à l'épaule et inversement ;
        // en isométrique, Q / E tournent d'un quart de tour.
        if (event.key.key == SDLK_TAB) {
            if (cameraMode_ == "follow") {
                setCamera(topCamera_);
            } else {
                topCamera_ = cameraMode_;
                setCamera("follow");
            }
            return true;
        }
        if (game_.stage().lotCameraMode() == Stage3D::LotCamera::Follow && live_ && mode_ == "live" &&
            event.key.scancode == SDL_SCANCODE_E) {
            // Vue à l'épaule : actions du meuble devant le personnage, au milieu de l'écran.
            if (const int furniture = live_->furnitureAhead(); furniture >= 0) {
                int ww = 0;
                int wh = 0;
                SDL_GetWindowSize(SDL_GetKeyboardFocus(), &ww, &wh);
                openActions(furniture, static_cast<float>(ww) * 0.5f, static_cast<float>(wh) * 0.45f);
            } else {
                say(i18n::tr("live.toast.nothing_ahead"));
            }
            return true;
        }
        if (game_.stage().lotCameraMode() == Stage3D::LotCamera::Iso && (event.key.key == SDLK_Q || event.key.key == SDLK_E)) {
            game_.stage().turnIso(event.key.key == SDLK_Q ? -1 : 1);
            return true;
        }
        if (mode_ == "live" && time_) {
            // Vitesse du temps : 0 pause, 1 normale, 2 rapide, 3 ultra-rapide ; Espace : pause / reprise.
            if (event.key.key >= SDLK_0 && event.key.key <= SDLK_3) {
                setSpeed(static_cast<sim::GameSpeed>(event.key.key - SDLK_0));
                return true;
            }
            if (event.key.key == SDLK_SPACE) {
                setSpeed(time_->clock().speed() == sim::GameSpeed::Pause ? sim::GameSpeed::Normal : sim::GameSpeed::Pause);
                return true;
            }
        }
        if (event.key.key == SDLK_HOME) {  // recentrer la caméra sur le terrain
            game_.stage().resetLotCamera();
            return true;
        }
        if (event.key.key == SDLK_R && (tool_ == "furniture" || (tool_ == "move" && moving_))) {
            rotation_ = (rotation_ + 1) % 4;
            return true;
        }
        if ((event.key.mod & SDL_KMOD_CTRL) && event.key.key == SDLK_Z) {
            undoStep();
            return true;
        }
        if ((event.key.mod & SDL_KMOD_CTRL) && event.key.key == SDLK_Y) {
            redoStep();
            return true;
        }
        return false;
    default:
        return false;
    }
}

// ================================================================== mode vie
void LotScreen::setMode(const std::string& mode) {
    if (!canLive_ && mode == "live") return;
    if (!canBuild_ && mode == "build" && canLive_) return;
    mode_ = mode;
    closeActions();
    if (mode_ != "live" && cameraMode_ == "follow") setCamera("free");  // en construction, on voit tout le terrain
    view_->setGhost({});
    dragging_ = false;
    if (mode_ == "live") {
        hint_ = i18n::tr("live.hint");
        costLabel_.clear();
    } else {
        refreshHint();
        if (mode_ == "build") refreshVariants();   // vignettes du catalogue
        if (tenure_ == "tenant") say(i18n::tr("build.toast.tenant"));
    }
    if (live_) storeLive();
    redrawWalls();
    refreshLive();
    refreshClock();
    refresh();
}

void LotScreen::updateDebugShapes(float seconds) {
    // F4 : refait le maillage de contrôle quatre fois par seconde (les personnes bougent).
    if (static bool fromEnv = std::getenv("VIVANCE_DEBUG_COLLISIONS") != nullptr; fromEnv) {   // contrôle au lancement
        fromEnv = false;
        debugShapes_ = true;
    }
    if (!debugShapes_ || !live_ || !view_) return;
    debugShapesTimer_ -= seconds;
    if (debugShapesTimer_ > 0.0f) return;
    debugShapesTimer_ = 0.25f;
    ColorMeshBuilder b;
    b.setBakedLight(false);
    live_->debugShapes(b, view_->origin(), view_->levelY(1));
    view_->setDebugShapes(&b);
}

void LotScreen::tickLive(float realSeconds) {
    if (!live_ || !time_) return;
    updateDebugShapes(realSeconds);
    // Le personnage choisi n'est jamais caché : le décor entre la caméra et sa tête est estompé (shaders).
    // Option Affichage « Voir à travers le décor » (désactivable).
    if (game_.settings().seeThrough && view_ && mode_ == "live" && live_->count() > 0 && live_->present(live_->selected())) {
        const size_t i = live_->selected();
        const glm::vec2 p = view_->origin() + live_->positionOf(i);
        game_.stage().setFocus({p.x, view_->levelY(live_->levelOf(i)) + 1.2f, p.y, 1.1f});
    } else {
        game_.stage().setFocus(glm::vec4(0.0f));
    }
    // En construction, le temps est en pause (on prend le temps d'aménager) ; les personnages restent visibles.
    const bool living = mode_ == "live";
    // Tout le foyer dort ou est au travail : le temps file (vitesse « nuit »), jusqu'au réveil ou au retour du premier
    // (pas pendant qu'un taxi arrive ou repart : on le voit rouler à vitesse normale).
    const bool asleep = living && live_->everyoneAsleep() && commutes_.empty();
    const std::string boostLabel = i18n::tr(live_->everyoneAway() ? "clock.boost_work" : "clock.boost");
    if (boostLabel != clockBoostLabel_) {
        clockBoostLabel_ = boostLabel;
        if (model_) model_.DirtyVariable("clock_boost_label");
    }
    time_->setBoost(asleep ? timeTuning_.sleepMultiplier : 0.0);
    if (asleep != clockBoost_) {
        // Fin de la nuit accélérée (le premier se réveille) : retour à la vitesse normale, pour suivre le matin.
        if (!asleep && time_->clock().speed() != sim::GameSpeed::Pause) setSpeed(sim::GameSpeed::Normal);
        clockBoost_ = asleep;
        if (model_) model_.DirtyVariable("clock_boost");
    }
    if (living) time_->tick(realSeconds);
    const float factor = living ? static_cast<float>(time_->clock().effectiveMultiplier()) : 0.0f;
    live_->update(realSeconds, factor, time_->clock().totalMinutes());
    if (living && footTrip_) advanceFootTrip();
    // Voitures (trajets, Tukki, circulation) avancées avant de placer les personnages : chauffeurs et passagers sont
    // assis dans la voiture à sa position de cette image.
    advanceCommutes(factor > 0.0f ? realSeconds : 0.0f);
    advanceTaxiRide(factor > 0.0f ? realSeconds : 0.0f);  // course Tukki : arrivée, montée, départ
    advanceDropOff(realSeconds);                           // dépose d'une course Cab : la voiture repart
    advanceAmbient(factor > 0.0f ? realSeconds : 0.0f);   // passants et voitures autour du terrain
    seatVehicleOccupants();                                // chauffeurs et passagers dans les voitures
    // Factures : ce que la maison consomme (appareils en marche, eau utilisée) ; coupures en retour.
    if (!visiting_ && !houseVisit_) {   // chez les autres, ce ne sont pas nos factures
        time_->setKwInUse(live_->kwInUse());
        time_->useWater(live_->takeWaterUse());
        if (sim::Utilities* bills = time_->utilities()) live_->setCuts(bills->powerCut(), bills->waterCut());
    }
    // Étages : la vue suit le personnage choisi quand il change de niveau (escalier) ; ceux qui sont au-dessus de
    // l'étage affiché sont cachés.
    if (multiLevel_ && living) {
        const int level = live_->levelOf(live_->selected());
        if (level != followedLevel_) {
            if (viewLevel_ == followedLevel_) setViewLevel(level);
            followedLevel_ = level;
        }
    }
    if (game_.stage().followingOnLot() && !followUid_.empty()) {   // caméra verrouillée sur un habitant
        if (const auto at = live_->focusOf(followUid_)) {
            game_.stage().setLotFollowPoint({at->x, at->z});
        } else {   // il est entré quelque part (bâtiment, voiture) : la caméra le laisse là
            say(i18n::tr("live.toast.follow_lost"));
            followUid_.clear();
            game_.stage().followOnLot(false);
        }
    } else if (game_.stage().followingOnLot()) {  // caméra verrouillée : elle suit le personnage choisi
        const glm::vec3 focus = live_->selectedFocus();
        game_.stage().setLotFollowPoint({focus.x, focus.z});
    }
    // Monté en voiture : la vue du dessus suit la voiture, hors des limites du terrain, jusqu'au lieu suivant.
    game_.stage().setRideFocus(rideCameraPoint());
    std::vector<Stage3D::Actor> actors;
    std::vector<glm::vec3> feet;  // les portes s'ouvrent devant les personnages
    for (const auto& a : live_->actors()) {
        if (a.level > viewLevel_) continue;
        actors.push_back({a.body, a.transform, a.person >= 0 && a.person == hoveredPerson_});
        feet.emplace_back(a.transform[3]);
    }
    // Portes : elles s'ouvrent d'avance pour les chemins qui y passent, au rythme du jeu ; les personnages attendent
    // qu'elles soient ouvertes pour passer (collisions, LiveMode).
    view_->animateDoors(realSeconds * std::max(1.0f, factor), feet, live_->doorRequests());
    view_->setOpenFurniture(live_->furnitureInUse(), realSeconds);   // portes du réfrigérateur pendant qu'on se sert
    live_->setDoorOpenness(view_->doorOpenness());
    live_->setDoorLeaves(view_->doorLeaves());
    game_.stage().showActors(std::move(actors));
    // Météo : lumière, éclairs, effets sur les besoins, et la pluie qui tombe dehors.
    flash_ = std::max(0.0f, flash_ - realSeconds);
    applyWeather();
    if (const auto note = save_.find("pending_toast"); note != save_.end() && note->is_string()) {  // arrivée en taxi : le prix payé
        say(note->get<std::string>());
        save_.erase("pending_toast");
    }
    advanceDeliveries(factor > 0.0f ? realSeconds : 0.0f);
    std::vector<Stage3D::Prop> props = commuteProps();
    for (auto& car : parkedCarProps()) props.push_back(std::move(car));   // voitures du foyer garées ici
    for (auto& car : cityVehicleProps()) props.push_back(std::move(car));   // voitures des habitants et Cab de la ville
    for (const auto& p : live_->props()) props.push_back({p.mesh, p.transform, p.tint, p.model});
    if (weather_) {
        const float rainNow = weather_->at(time_->clock().totalMinutes()).rain;
        for (auto& drop : rainProps(rainNow)) props.push_back(std::move(drop));
        for (auto& p : wildlifeProps(realSeconds, rainNow > 0.05f)) props.push_back(std::move(p));
    }
    game_.stage().showProps(std::move(props));
    game_.stage().showCensors(live_->censorZones());  // mosaïque de pudeur (douche, bain, toilettes)
    game_.stage().showMarker(living && !live_->away(static_cast<int>(live_->selected())) ? std::optional<glm::vec3>(live_->selectedFeet()) : std::nullopt);
    if (!living) return;
    refreshClock();
    for (const auto& n : time_->takeNotices()) {
        // Départ et retour du travail : le trajet a ses propres messages (taxi, prix, à pied).
        if (n.kind.rfind("school_", 0) == 0) {  // école : trajets, bulletins, examens, frais (SchoolApp.cpp)
            schoolNotice(n);
            fundsLabel_ = game_.economy().format(funds());
            continue;
        }
        if (n.kind == "townie_died") {  // un habitant de la ville s'est éteint : son poste sera repris
            say(i18n::tr("time.notice.townie_died", {{"name", n.who}, {"role", i18n::tr("townie.role." + n.detail)}}));
            reportNews("obituary", {{"id", n.uid}, {"name", n.who}, {"role", i18n::tr("townie.role." + n.detail)}});
        } else if (n.kind != "work_leave" && n.kind != "work_end") {
            i18n::Params params = about(n.who);
            params.push_back({"amount", game_.economy().format(n.amount)});
            const bool careerNotice = n.kind == "promoted" || n.kind == "work_warning" || n.kind == "fired";
            params.push_back({"age", n.detail.empty() || careerNotice ? std::string() : i18n::tr("age." + n.detail)});
            if (careerNotice) {   // detail : « <métier>:<échelon> »
                const auto colon = n.detail.find(':');
                const std::string job = n.detail.substr(0, colon);
                params.push_back({"job", i18n::tr("career." + job + ".name")});
                std::string sex;
                for (const auto& m : save_["sims"]) {
                    if (m.value("uid", std::string()) == n.uid) sex = m.value("sex", std::string());
                }
                params.push_back({"title", i18n::trGender("career." + job + ".level" + n.detail.substr(colon + 1), sex)});
            }
            say(i18n::tr("time.notice." + n.kind, params));
        }
        fundsLabel_ = game_.economy().format(funds());
        if (n.kind == "grew_up" && !n.uid.empty()) live_->ageUp(n.uid);   // on le voit grandir, tout de suite
        // L'argent et la maison jouent sur l'humeur.
        if (n.kind == "work_leave" || n.kind == "work_start") storeWorkMood(n.uid);
        if (n.kind == "loan_late") live_->addMoodlet("unpaid_bill", n.who);
        else if (n.kind == "loan_done") live_->addMoodlet("loan_free", n.who);
        if (n.kind == "promoted" || n.kind == "fired") messageEvents_[n.uid].push_back(n.kind);   // les proches réagissent
        if (n.kind == "promoted") live_->addMoodlet("promoted", n.who);
        if (n.kind == "promoted") palabreEvent(n.uid, "promoted", {{"title", i18n::trGender("career." + n.detail.substr(0, n.detail.find(':')) + ".level" + n.detail.substr(n.detail.find(':') + 1),
                                                                    [&] {
                                                                        for (const auto& m : save_["sims"]) {
                                                                            if (m.value("uid", std::string()) == n.uid) return m.value("sex", std::string());
                                                                        }
                                                                        return std::string();
                                                                    }())}}, 1.0f);
        if (n.kind == "salary") {
            for (const auto& m : save_["sims"]) {
                if (m.value("first_name", std::string()) == n.who) palabreEvent(m.value("uid", std::string()), "salary", {{"amount", game_.economy().format(n.amount)}}, 0.4f);
            }
        }
        else if (n.kind == "work_warning") live_->addMoodlet("work_warning", n.who);
        else if (n.kind == "fired") live_->addMoodlet("fired", n.who);
        if (n.kind == "work_leave") {
            // Déjà sur son lieu de travail : il attend l'embauche ; « Le suivre au travail » : le jeu part avec lui.
            if (!atWorkplace(n.uid) && !followToWork(n.uid)) startCommute(n.uid, n.who, false);
        } else if (n.kind == "work_start" && std::ranges::none_of(commutes_, [&](const Commute& c) { return c.uid == n.uid; }) &&
                   !(taxiRide_ && std::ranges::find(taxiRide_->riders, n.uid) != taxiRide_->riders.end())) {   // en route avec le jeu
            if (atWorkplace(n.uid)) startWorkOnSite(n.uid, n.who);
            else startCommute(n.uid, n.who, false);  // pas parti à l'heure (partie chargée entre-temps) : il part maintenant
        } else if (n.kind == "work_end") {
            shiftDayEnd(n.uid, n.who);   // journée jouée sur place : son bilan
            std::erase_if(commutes_, [&](const Commute& c) { return c.uid == n.uid && !c.homeward; });
            live_->cancelLeave(n.uid);  // jamais parti (journée finie avant son départ) : il reste à la maison
            if (!returnHomeAfterWork(n.uid, n.who)) startCommute(n.uid, n.who, true);
        }
        if (n.kind == "salary" || n.kind == "rent_overdue") {                       // la famille réagit par message
            for (const auto& member : save_["sims"]) {
                if (n.kind == "rent_overdue" || member.value("first_name", std::string()) == n.who) {
                    messageEvents_[member.value("uid", std::string())].push_back(n.kind);
                }
            }
        }
        if (n.kind == "salary") live_->addMoodlet("payday", n.who);
        else if (n.kind == "rent_overdue") live_->addMoodlet("rent_trouble");
        else if (n.kind == "power_cut") live_->addMoodlet("power_cut");
        else if (n.kind == "water_cut") live_->addMoodlet("water_cut");
        else if (n.kind == "tax_overdue") live_->addMoodlet("unpaid_bill");
    }
    // Rentrer seul : besoin vital sans solution sur ce lieu ; sans maison (ou sans route), le joueur est prévenu.
    for (const auto& r : live_->takeHomeRequests()) {
        if (!goHomeAlone(r.uid, r.need)) {
            for (size_t i = 0; i < live_->count(); ++i) {
                if (live_->uid(i) == r.uid) say(i18n::tr("live.toast.nothing_here_" + r.need, {{"name", live_->name(i)}}));
            }
        }
    }
    for (const auto& n : live_->takeNotices()) {
        i18n::Params params = about(n.who);
        if (!n.other.empty()) params.emplace_back("other", n.other);
        say(i18n::tr(n.key, params));
    }
    tickMessages();
    tickGames(realSeconds);
    tickMoreGames(realSeconds);
    tickLife();
    if (save_.value("test_leave", false) && live_ && time_) {   // option --sortie : il part comme pour aller au travail
        save_.erase("test_leave");
        startCommute(live_->uid(live_->selected()), live_->name(live_->selected()), false);
    }
    if (save_.contains("test_app") && live_ && time_) {   // option --appli <id> : le téléphone ouvert sur cette appli
        phoneOpen_ = true;
        const std::string wanted = save_["test_app"].get<std::string>();   // « appli » ou « appli:onglet »
        phoneApp_ = wanted.substr(0, wanted.find(':'));
        if (phoneApp_ == "accueil") phoneApp_.clear();   // --appli accueil : l'écran d'accueil du téléphone
        appTab_ = wanted.find(':') == std::string::npos ? std::string() : wanted.substr(wanted.find(':') + 1);
        save_.erase("test_app");
        refreshPhone();
    }
    if (save_.contains("test_ride") && live_ && city_ && time_) {   // option --tukki <lieu> : il commande seul un Tukki
        rideDestination_ = save_["test_ride"].get<std::string>();
        save_.erase("test_ride");
        companions_.clear();
        departRide();
    }
    if (save_.contains("audit_walk") && live_ && city_) {   // option --audit-deplacements
        runWalkAudit();
        return;
    }
    if (save_.contains("save_check") && live_ && time_ && runSaveCheck()) return;   // option --controle-sauvegarde
    if (save_.contains("test_walk") && live_ && cityWalk_ && city_) {   // option --promenade <lieu> : il y va à pied
        const std::string target = save_["test_walk"].get<std::string>();
        save_.erase("test_walk");
        for (const world::Lot& lot : city_->neighborhood().lots) {
            if (lot.id == target) walkInTown(lot.center);
        }
    }
    checkBudgets();
    tickPalabre();
    // Arrivé à l'armoire : la garde-robe (créateur ouvert sur ses vêtements) ; la maison est enregistrée telle quelle
    // et on y revient ensuite.
    for (const auto& request : live_->takeScreenRequests()) {
        if (request.screen != "wardrobe") continue;
        storeLive();
        game_.saves().write(save_);
        game_.show<CreateCharacterScreen>(save_, request.member, lotId_);
        return;
    }
    liveRefresh_ += realSeconds;
    if (liveRefresh_ > 0.25f) {  // libellés des actions en cours, 4 fois par seconde
        liveRefresh_ = 0.0f;
        refreshLive();
        storeLive();
    }
}

void LotScreen::refreshLive() {
    liveMembers_.clear();
    if (!live_) return;
    for (size_t i = 0; i < live_->count(); ++i) {
        const std::string activity = live_->activity(i);
        std::string label = i18n::tr("live.idle");
        if (activity == "walk") label = i18n::tr("live.walking");
        else if (activity.rfind("go_", 0) == 0) label = i18n::tr("live.going", {{"action", i18n::actionText(activity.substr(3))}});
        // Action d'objet (« action.sleep ») ou discussion (« social.talk_weather ») : le libellé de l'une ou de l'autre.
        else if (!activity.empty()) {
            label = i18n::actionText(activity);
        }
        const auto photo = SaveSystem::portrait(save_, live_->member(i));
        const auto mood = live_->mood(i);
        liveMembers_.push_back({static_cast<int>(i), live_->name(i),
                                std::filesystem::exists(photo) ? photo.generic_string() : std::string(), label,
                                i == live_->selected(), i18n::tr("emotion." + mood.emotion), mood.color});
    }
    // Humeur du personnage choisi : son émotion et ce qui la nourrit (les plus forts d'abord).
    {
        const auto mood = live_->mood(live_->selected());
        moodTitle_ = i18n::tr("emotion." + mood.emotion);
        moodColor_ = mood.color;
        moodletChips_.clear();
        for (size_t k = 0; k < mood.moodlets.size() && k < 4; ++k) moodletChips_.push_back({i18n::tr("moodlet." + mood.moodlets[k])});
        if (model_) {
            model_.DirtyVariable("mood_title");
            model_.DirtyVariable("mood_color");
            model_.DirtyVariable("moodlets");
        }
    }
    // File d'actions du personnage choisi : l'action en cours, puis celles en attente (un clic annule).
    queueChips_.clear();
    const auto entries = live_->queue(live_->selected());
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        std::string label = e.action == "walk" ? i18n::tr("live.queue.walk") : i18n::actionText(e.action);
        // « Cuisiner · Thiéboudienne », « Appeler · Gael » (le choix est un plat, ou la personne visée).
        if (!e.choice.empty()) label += " · " + (live_->food().find(e.choice) ? i18n::tr("food." + live_->food().find(e.choice)->look) : e.choice);
        std::string progress;
        if (e.progress >= 0.0f) {  // action en cours : avancement et temps de jeu restant
            progress = std::to_string(static_cast<int>(e.progress * 100.0f)) + "%";
            const long long h = e.remaining / 60;
            const long long m = e.remaining % 60;
            const std::string left = h > 0 ? i18n::tr("live.queue.hours", {{"h", std::to_string(h)}, {"m", (m < 10 ? "0" : "") + std::to_string(m)}})
                                           : i18n::tr("live.queue.minutes", {{"m", std::to_string(m)}});
            label += " · " + left;
        }
        queueChips_.push_back({static_cast<int>(i), label, live_->iconOf(e.action), e.current, progress});
    }
    // Besoins du personnage choisi : jauges colorées (vert : comblé ... rouge : critique) et sens d'évolution.
    needBars_.clear();
    for (const auto& n : live_->needs(live_->selected())) {
        const int percent = static_cast<int>(std::lround(n.value));
        // Rouge = seuil d'autonomie (needs.xml act_below) : la jauge rouge, c'est quand il s'en occupe seul.
        const float red = live_->needsTuning().actBelow;
        const std::string level = n.value >= 70.0f ? "good" : n.value >= 40.0f ? "ok" : n.value >= red ? "low" : "critical";
        const int trend = n.trend > 0.5f ? 1 : n.trend < -9.0f ? -1 : 0;
        needBars_.push_back({i18n::tr("need." + n.id), std::to_string(std::max(percent, 2)) + "%", level, trend});
    }
    if (model_) {
        model_.DirtyVariable("need_bars");
        model_.DirtyVariable("action_queue");
        model_.DirtyVariable("live_members");
        model_.DirtyVariable("mode");
    }
}

void LotScreen::applyWeather() {
    if (!weather_ || !time_) return;
    const sim::WeatherNow now = weather_->at(time_->clock().totalMinutes());
    // Lumière : soleil chaud, ciel gris, voile ocre de l'harmattan ; plus sombre pendant l'averse ; flash d'éclair.
    Stage3D::Atmosphere air;
    switch (now.sky) {
    case sim::Sky::Sunny: air.sun = {1.05f, 1.0f, 0.95f}; break;
    case sim::Sky::Heat: air.sun = {1.15f, 1.03f, 0.86f}; air.ambient = {1.06f, 1.0f, 0.94f}; break;
    case sim::Sky::Cloudy: air.sun = {0.78f, 0.8f, 0.84f}; air.ambient = {1.0f, 1.02f, 1.08f}; break;
    case sim::Sky::Harmattan: air.sun = {0.92f, 0.78f, 0.58f}; air.ambient = {1.18f, 1.02f, 0.82f}; break;
    case sim::Sky::Rain:
    case sim::Sky::Storm: air.sun = {0.82f, 0.84f, 0.9f}; air.ambient = {1.0f, 1.02f, 1.06f}; break;
    }
    const float wet = now.rain;  // assombrit pendant l'averse
    air.sun *= 1.0f - 0.25f * wet;   // la pluie voile la lumière sans plonger la maison dans le noir
    air.ambient *= 1.0f - 0.06f * wet;
    if (now.lightning && time_->clock().totalMinutes() != lastFlashMinute_) {
        lastFlashMinute_ = time_->clock().totalMinutes();
        flash_ = 0.18f;  // un éclair bref, en temps réel
    }
    // Jour et nuit : lever vers 6 h, coucher vers 19 h (latitude tropicale : journées presque égales toute l'année).
    // Lumière dorée à l'aube et au crépuscule, nuit bleutée ; le décor (murs, sols) suit la même lumière.
    const float hour = static_cast<float>(time_->clock().timeOfDayHours());
    const float dawn = glm::smoothstep(5.2f, 7.0f, hour);
    const float dusk = 1.0f - glm::smoothstep(18.0f, 19.8f, hour);
    const float day = std::min(dawn, dusk);                                   // 0 la nuit, 1 en plein jour
    const float golden = day * (1.0f - std::min(glm::smoothstep(7.0f, 8.5f, hour), 1.0f - glm::smoothstep(16.5f, 18.0f, hour)));
    const glm::vec3 night{0.10f, 0.13f, 0.26f};
    air.sun = glm::mix(night, air.sun * glm::mix(glm::vec3(1.0f), glm::vec3(1.12f, 0.86f, 0.62f), golden), day);
    air.ambient *= glm::mix(glm::vec3(0.42f, 0.48f, 0.78f), glm::vec3(1.0f), day);
    air.decor = glm::mix(glm::vec3(0.20f, 0.23f, 0.38f), glm::mix(glm::vec3(1.0f), glm::vec3(1.06f, 0.92f, 0.78f), golden), day) *
                (1.0f - 0.1f * wet);
    if (flash_ > 0.0f) {
        air.sun += glm::vec3(2.2f) * (flash_ / 0.18f);
        air.ambient += glm::vec3(1.2f) * (flash_ / 0.18f);
        air.decor += glm::vec3(0.8f) * (flash_ / 0.18f);
    }
    // Sol mouillé : il se mouille en une vingtaine de minutes d'averse et sèche en deux heures et demie (plus vite
    // par forte chaleur ou sous l'harmattan) ; à l'arrivée, on prend l'état du moment.
    {
        const long long minute = time_->clock().totalMinutes();
        const float dt = static_cast<float>(std::clamp<long long>(minute - wetnessMinute_, 0, 600));
        if (wetness_ < 0.0f) {
            wetness_ = now.rain > 0.05f ? 1.0f : 0.0f;
        } else if (now.rain > 0.05f) {
            wetness_ = std::min(1.0f, wetness_ + dt / 20.0f * (0.5f + now.rain));
        } else {
            const bool dry = now.sky == sim::Sky::Heat || now.sky == sim::Sky::Harmattan;
            wetness_ = std::max(0.0f, wetness_ - dt / (dry ? 80.0f : 150.0f));
        }
        wetnessMinute_ = minute;
        air.wetness = wetness_;
        air.rain = now.rain;
        const bool beach = std::ranges::any_of(lot_.features, [](const world::Feature& f) { return f.type == "beach"; });
        air.groundColor = beach ? glm::vec3(0.72f, 0.60f, 0.40f) : glm::vec3(0.30f, 0.48f, 0.20f);  // linéaire
        // Brume du matin : de l'aube à 8 h 30, plus épaisse par temps humide (saison des pluies, après une averse).
        const float h = static_cast<float>(time_->clock().timeOfDayHours());
        const float morning = glm::smoothstep(4.8f, 6.2f, h) * (1.0f - glm::smoothstep(7.2f, 8.6f, h));
        air.mist = morning * (now.sky == sim::Sky::Harmattan ? 0.25f : 0.55f + 0.45f * std::max(wetness_, now.clouds));
        air.dust = now.haze;
        // Étalonnage : matin frais, fin d'après-midi dorée, nuit bleutée et moins saturée, temps gris plus terne.
        {
            const glm::vec3 neutral(1.0f);
            const glm::vec3 cool(0.95f, 0.99f, 1.06f);
            const glm::vec3 warm(1.07f, 1.0f, 0.88f);
            const glm::vec3 blue(0.88f, 0.95f, 1.12f);
            const float am = glm::smoothstep(5.5f, 6.8f, h) * (1.0f - glm::smoothstep(8.0f, 9.5f, h));
            const float pm = glm::smoothstep(15.0f, 16.8f, h) * (1.0f - glm::smoothstep(18.6f, 19.4f, h));
            glm::vec3 tint = glm::mix(neutral, cool, am);
            tint = glm::mix(tint, warm, pm);
            tint = glm::mix(tint, blue, 1.0f - day);
            const float grey = std::clamp(now.clouds * 0.6f + now.rain * 0.4f, 0.0f, 1.0f);
            const float saturation = glm::mix(1.0f + 0.06f * pm, 0.85f, std::max(1.0f - day, 0.0f)) * (1.0f - 0.15f * grey);
            air.grade = glm::vec4(tint, saturation);
        }
    }
    // Ciel : couleurs de l'heure, soleil et lune à leur place (la lumière vient d'eux), nuages et voiles de la météo.
    {
        const world::SkyTuning::Look look = skyTuning_.at(hour, (static_cast<float>(now.month) - 1.0f) * 30.44f + 15.0f,
                                                          static_cast<double>(time_->clock().totalMinutes()) / 1440.0);
        air.lightDirection = look.lightDirection;
        world::SkyTuning::Weather sw;
        sw.clouds = now.clouds;
        sw.overcast = std::clamp(now.rain * 0.7f + (now.sky == sim::Sky::Rain ? 0.3f : now.sky == sim::Sky::Storm ? 0.45f : 0.0f),
                                 0.0f, 1.0f);
        sw.haze = now.haze;
        sw.wind = now.sky == sim::Sky::Storm ? 3.0f : now.sky == sim::Sky::Rain ? 2.0f : 1.0f;
        sw.day = day;
        sw.golden = golden;
        sw.flash = flash_ / 0.18f;
        game_.stage().setSky(skyTuning_.state(look, sw));
    }
    game_.stage().setAtmosphere(air);
    // Lampes allumées et plafonniers le soir (rien pendant une coupure de courant : la maison s'assombrit).
    std::vector<Stage3D::PointLight> lamps;
    if (live_) {
        for (const auto& l : live_->lights(1.0f - day, viewLevel_)) lamps.push_back({l.position, l.radius, l.color});
    }
    if (view_ && live_) view_->setLitFurniture(live_->powerCut() ? std::vector<int>{} : live_->lampsOn(), 0.45f + 0.55f * (1.0f - day));
    // La nuit : lampadaires et appliques des lieux et des maisons alentour allumés (vraies lumières, globes qui brillent ;
    // Stage3D garde les plus proches de la caméra).
    if (city_) {
        const float night = glm::smoothstep(0.55f, 0.15f, day);
        city_->setLampGlow(0.8f * night);
        if (night > 0.01f) {
            for (const glm::vec3& p : city_->lamps()) {
                lamps.push_back({p - glm::vec3(0.0f, 0.25f, 0.0f), 7.0f, glm::vec3(1.0f, 0.8f, 0.55f) * 1.4f * night});
            }
        }
    }
    lampSpots_.clear();
    if (day < 0.5f) {
        for (const auto& l : lamps) lampSpots_.push_back(l.position);
    }
    game_.stage().setPointLights(std::move(lamps));
    // Les besoins réagissent au temps (la chaleur salit et fatigue...).
    if (live_) {
        const auto effects = weatherTuning_.effects.find(now.sky);
        live_->setAmbientNeeds(effects != weatherTuning_.effects.end() ? effects->second : sim::NeedRates{});
        live_->setWeather(sim::skyName(now.sky));  // émotions : peur de l'orage, beau temps...
    }
    // Carte de l'horloge : le temps et la température.
    const std::string label = i18n::tr("weather." + std::string(sim::skyName(now.sky))) + " · " +
                              std::to_string(static_cast<int>(std::lround(now.temperatureC))) + " °C";
    if (label != weatherLabel_) {
        weatherLabel_ = label;
        if (model_) model_.DirtyVariable("weather_label");
    }
}

std::vector<Stage3D::Prop> LotScreen::wildlifeProps(float realSeconds, bool raining) {
    std::vector<Stage3D::Prop> out;
    wildlifeClock_ += realSeconds;
    const float t = wildlifeClock_;
    const float hour = static_cast<float>(time_->clock().timeOfDayHours());
    auto hash = [](uint32_t a, uint32_t salt) {
        uint32_t h = a * 2654435761u ^ salt * 2246822519u;
        h ^= h >> 15;
        h *= 2654435761u;
        return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
    };
    // Oiseaux : un vol toutes les 40 s environ traverse le terrain le jour, à 14 – 22 m, dans une direction tirée au
    // hasard ; pas sous la pluie. Au bord de mer : mouettes ; ailleurs : moineaux.
    if (!raining && hour > 6.5f && hour < 18.6f) {
        if (!bird_) {
            const bool coast = std::ranges::any_of(lot_.features, [](const world::Feature& f) { return f.type == "beach"; });
            const auto file = game_.root() / "assets" / "city" / "faune" / (coast ? "mouette.glb" : "moineau.glb");
            if (std::filesystem::exists(file)) {
                bird_ = std::make_unique<SkinnedModel>(game_.scene(), file);
                bird_->playAnimation(coast ? "Mouette_Vol" : "Moineau_Vol");
            }
        }
        constexpr float kPeriod = 40.0f;
        constexpr float kSpeed = 9.0f;
        const uint32_t flight = static_cast<uint32_t>(t / kPeriod);
        const float elapsed = std::fmod(t, kPeriod);
        const float span = std::max(lot_.size.x, lot_.size.y) + 90.0f;
        if (bird_ && elapsed * kSpeed < span) {
            bird_->update(t);
            const float a = hash(flight, 1) * 6.2831853f;
            const glm::vec3 dir(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 side(-dir.z, 0.0f, dir.x);
            const glm::vec3 start = glm::vec3(lot_.center.x, 14.0f + 8.0f * hash(flight, 2), lot_.center.y) - dir * (span * 0.5f) +
                                    side * ((hash(flight, 3) - 0.5f) * 20.0f);
            const float yaw = std::atan2(-dir.x, -dir.z);  // l'oiseau regarde vers -Z
            const int count = 3 + static_cast<int>(hash(flight, 4) * 3.0f);
            for (int i = 0; i < count; ++i) {
                const glm::vec3 offset = side * ((static_cast<float>(i) - count * 0.5f) * 1.8f) - dir * (std::abs(i - count / 2) * 1.6f) +
                                         glm::vec3(0.0f, std::sin(t * 1.3f + static_cast<float>(i)) * 0.4f, 0.0f);
                glm::mat4 m = glm::translate(glm::mat4(1.0f), start + dir * (elapsed * kSpeed) + offset);
                m = glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                out.push_back({nullptr, m, glm::vec4(1.0f), bird_.get()});
            }
        }
    }
    // Insectes : la nuit, de petits points lumineux tournent en désordre autour des lampes allumées.
    if (!lampSpots_.empty() && !raining) {
        if (!insect_) {
            ColorMeshBuilder b;
            b.box({-0.008f, -0.008f, -0.008f}, {0.008f, 0.008f, 0.008f}, glm::vec4(1.0f));
            insect_ = std::make_unique<ColorMesh>(game_.scene(), b);
        }
        const size_t lamps = std::min<size_t>(lampSpots_.size(), 8);
        for (size_t l = 0; l < lamps; ++l) {
            for (int i = 0; i < 6; ++i) {
                const float k = static_cast<float>(i) + static_cast<float>(l) * 7.0f;
                const glm::vec3 p = lampSpots_[l] + glm::vec3(std::sin(t * (2.1f + 0.3f * i) + k) * 0.35f,
                                                              std::cos(t * (2.7f + 0.2f * i) + k * 1.7f) * 0.22f - 0.15f,
                                                              std::sin(t * (1.8f + 0.4f * i) + k * 2.3f) * 0.35f);
                out.push_back({insect_.get(), glm::translate(glm::mat4(1.0f), p), glm::vec4(1.0f, 0.92f, 0.7f, 0.85f)});
            }
        }
    }
    return out;
}

std::vector<Stage3D::Prop> LotScreen::rainProps(float rain) {
    std::vector<Stage3D::Prop> out;
    if (rain <= 0.01f) return out;
    if (!rainDrop_) {
        ColorMeshBuilder b;
        b.box({-0.006f, 0.0f, -0.006f}, {0.006f, 0.38f, 0.006f}, glm::vec4(1.0f));
        rainDrop_ = std::make_unique<ColorMesh>(game_.scene(), b);
    }
    if (!rainSplash_) {  // couronne de gouttelettes projetées autour du point d'impact
        ColorMeshBuilder b;
        for (int k = 0; k < 7; ++k) {
            const float a = static_cast<float>(k) / 7.0f * 6.2831853f;
            const glm::vec3 c(std::cos(a) * 0.05f, 0.03f + 0.015f * static_cast<float>(k % 2), std::sin(a) * 0.05f);
            b.box(c - glm::vec3(0.006f), c + glm::vec3(0.006f), glm::vec4(1.0f));
        }
        b.box({-0.03f, 0.0f, -0.03f}, {0.03f, 0.004f, 0.03f}, glm::vec4(1.0f));  // petit disque d'eau au sol
        rainSplash_ = std::make_unique<ColorMesh>(game_.scene(), b);
    }
    // Des traits qui tombent autour du terrain, jamais dans les pièces (les toits abritent).
    const glm::vec2 o = lot_.center - lot_.size * 0.5f;
    const int count = static_cast<int>(420.0f * rain);
    const float now = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    for (int i = 0; i < count; ++i) {
        const auto hash = [i](uint32_t salt) {
            uint32_t h = static_cast<uint32_t>(i) * 2654435761u ^ salt * 2246822519u;
            h ^= h >> 15;
            h *= 2654435761u;
            return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
        };
        const glm::vec2 p = o + glm::vec2(hash(1) * (lot_.size.x + 16.0f) - 8.0f, hash(2) * (lot_.size.y + 16.0f) - 8.0f);
        const glm::ivec2 cell = glm::ivec2(glm::floor(p - o));
        if (cell.x >= 0 && cell.y >= 0 && cell.x < blueprint_.width() && cell.y < blueprint_.depth() &&
            static_cast<size_t>(cell.y * blueprint_.width() + cell.x) < roomCells_.size() &&
            roomCells_[static_cast<size_t>(cell.y * blueprint_.width() + cell.x)] >= 0) {
            continue;  // à l'abri sous un toit
        }
        const float fall = std::fmod(now * 11.0f + hash(3) * 9.0f, 9.0f);  // 0 : départ en haut, 9 : arrivée au sol
        const float y = 9.0f - fall;
        out.push_back({rainDrop_.get(), glm::translate(glm::mat4(1.0f), glm::vec3(p.x, y, p.y)),
                       glm::vec4(0.86f, 0.92f, 1.0f, 0.38f)});
        // Éclaboussure : la goutte précédente vient de toucher le sol (dans les 0,15 s) ; couronne qui s'ouvre et s'efface.
        if (const float since = fall / 11.0f; since < 0.15f) {
            const float k = since / 0.15f;
            glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
            at = glm::scale(at, glm::vec3(0.6f + 1.6f * k, 1.0f - 0.5f * k, 0.6f + 1.6f * k));
            out.push_back({rainSplash_.get(), at, glm::vec4(0.9f, 0.95f, 1.0f, 0.5f * (1.0f - k))});
        }
    }
    return out;
}

void LotScreen::openMenu(int furniture, const std::string& action, const std::string& menuOverride) {
    const live::Interaction* in = live_ ? live_->interaction(action) : nullptr;
    if (!in) return;
    const std::string menu = menuOverride.empty() ? in->menu : menuOverride;
    menuFurniture_ = furniture;
    menuAction_ = action;
    menuTitle_ = i18n::tr("menu.title." + menu);
    menuChoices_.clear();
    const auto add = [&](const live::FoodItem& item, const std::string& tag) {
        const auto image = game_.root() / "assets" / "ui" / "food" / (item.look + ".png");
        menuChoices_.push_back({item.id, i18n::tr("food." + item.look), i18n::tr("food." + item.look + ".desc"), item.hex,
                                std::filesystem::exists(image) ? image.generic_string() : std::string(), tag});
    };
    if (menu == "fridge") {
        // Le frigo : les plats cuisinés qui restent, avec leurs parts.
        for (const auto& s : live_->stock()) {
            if (const live::FoodItem* item = live_->food().find(s.dish)) {
                add(*item, i18n::trPlural("menu.portions", s.portions));
            }
        }
    } else {
        for (const live::FoodItem* item : live_->food().menu(menu)) {
            std::string tag = i18n::tr("menu.minutes", {{"m", std::to_string(item->minutes)}});
            // Lieux (bar, buffet...) : on paie ce qu'on consomme ; le prix s'affiche.
            if (item->price > 0 && menu != "dishes") tag = game_.economy().format(item->price);
            // Cuisiner : les ingrédients de toute la recette (ses parts) se paient une fois.
            if (item->price > 0 && in->portions > 0) {
                tag = i18n::tr("menu.recipe", {{"m", std::to_string(item->minutes)}, {"portions", std::to_string(in->portions)},
                                               {"price", game_.economy().format(item->price)}});
            }
            add(*item, tag);
        }
    }
    if (model_) {
        model_.DirtyVariable("menu_choices");
        model_.DirtyVariable("menu_title");
    }
}

void LotScreen::closeMenu() {
    menuChoices_.clear();
    menuFurniture_ = -1;
    if (model_) model_.DirtyVariable("menu_choices");
}

int LotScreen::furnitureUnder(float pixelX, float pixelY) {
    // Rayon de la caméra contre la boîte de chaque meuble (emprise au sol, hauteur de son modèle) : le plus proche.
    const auto [from, dir] = game_.stage().pickRay(pixelX, pixelY);
    const glm::vec2 o = lot_.center - lot_.size * 0.5f;
    int best = -1;
    float nearest = std::numeric_limits<float>::max();
    const auto& items = blueprint_.furniture();
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& f = items[i];
        if (f.level > viewLevel_) continue;  // étage caché
        // Seuls les objets qui proposent des actions : jamais les emprises du décor d'un lieu (murs, rochers,
        // comptoirs), qui sinon passeraient devant les éléments utilisables.
        const build::FurnitureType* type = catalog_->find(f.id);
        if (!type || type->actions.empty()) continue;
        const float y = view_->levelY(f.level);
        const glm::vec3 lo{o.x + static_cast<float>(f.x) + 0.04f, y, o.y + static_cast<float>(f.z) + 0.04f};
        const glm::vec3 hi{o.x + static_cast<float>(f.x + f.spanX()) - 0.04f, y + view_->furnitureHeight(f) + 0.05f,
                           o.y + static_cast<float>(f.z + f.spanZ()) - 0.04f};
        float tMin = 0.0f;
        float tMax = nearest;
        bool hit = true;
        for (int axis = 0; axis < 3 && hit; ++axis) {
            if (std::abs(dir[axis]) < 1e-6f) {
                hit = from[axis] >= lo[axis] && from[axis] <= hi[axis];
                continue;
            }
            float t0 = (lo[axis] - from[axis]) / dir[axis];
            float t1 = (hi[axis] - from[axis]) / dir[axis];
            if (t0 > t1) std::swap(t0, t1);
            tMin = std::max(tMin, t0);
            tMax = std::min(tMax, t1);
            hit = tMin <= tMax;
        }
        if (hit && tMin < nearest) {
            nearest = tMin;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void LotScreen::setCamera(const std::string& mode) {
    cameraLabel_ = i18n::tr("camera." + (mode == "follow" ? std::string("follow") : mode == "iso" ? std::string("iso") : std::string("free")));
    if (model_) model_.DirtyVariable("camera_label");
    // La caméra qui suit n'a de sens qu'en mode vie, avec quelqu'un à suivre.
    const std::string wanted = mode == "follow" && !(live_ && mode_ == "live" && live_->count() > 0) ? topCamera_ : mode;
    if (wanted != "follow") topCamera_ = wanted;
    if (wanted != "follow" && live_) live_->steer({}, false);  // plus de conduite au clavier
    game_.stage().setLotCameraMode(wanted == "iso"      ? Stage3D::LotCamera::Iso
                                   : wanted == "follow" ? Stage3D::LotCamera::Follow
                                                        : Stage3D::LotCamera::Free);
    cameraMode_ = wanted;
    if (model_) model_.DirtyVariable("camera_mode");
}

float LotScreen::followClearance(const glm::vec3& focus) const {
    // Recul de la caméra qui suit avant le premier mur, le long de sa direction (repère local du terrain, cases
    // de 1 m) : on avance par petits pas et on s'arrête au premier mur franchi.
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    const glm::vec2 dir = game_.stage().lotCameraDirection();
    const float wanted = game_.stage().followDistance();
    glm::vec2 p = glm::vec2(focus.x, focus.z) - origin;
    auto cell = glm::ivec2(glm::floor(p));
    constexpr float kStep = 0.05f;
    for (float d = kStep; d <= wanted; d += kStep) {
        const glm::vec2 q = p + dir * d;
        const auto next = glm::ivec2(glm::floor(q));
        if (next != cell) {
            const bool crossesWall = next.x != cell.x && next.y != cell.y
                                         ? blueprint_.blocked(cell.x, cell.y, next.x, cell.y) || blueprint_.blocked(next.x, cell.y, next.x, next.y)
                                         : blueprint_.blocked(cell.x, cell.y, next.x, next.y);
            if (crossesWall) return std::max(0.6f, d - 0.25f);
            cell = next;
        }
    }
    return wanted;
}

void LotScreen::refreshClock() {
    if (!time_) return;
    const sim::GameClock& clock = time_->clock();
    time_->setLifespan(game_.settings().lifespan);
    if (clock.totalMinutes() == shownMinute_ && clockSpeed_ == static_cast<int>(clock.speed())) return;
    shownMinute_ = clock.totalMinutes();
    auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    clockTime_ = two(clock.hour()) + ":" + two(clock.minute());
    clockDate_ = i18n::tr("clock.date", {{"weekday", i18n::tr("weekday." + std::to_string(clock.weekday()))},
                                         {"day", i18n::current().formatInteger(clock.day())}});
    clockSpeed_ = static_cast<int>(clock.speed());
    if (phoneOpen_ && phoneApp_.empty() && clock.minute() % 10 == 0) refreshPhoneHome();   // accueil du téléphone à jour
    if (model_) {
        model_.DirtyVariable("clock_time");
        model_.DirtyVariable("clock_date");
        model_.DirtyVariable("clock_speed");
    }
}

void LotScreen::setSpeed(sim::GameSpeed speed) {
    if (!time_) return;
    time_->setSpeed(speed);
    refreshClock();
}

void LotScreen::openActions(int furniture, float pixelX, float pixelY) {
    const auto actions = live_->actionsFor(furniture);
    if (actions.empty()) return;
    actionFurniture_ = furniture;
    actionChoices_.clear();
    for (const auto& a : actions) {
        const live::Interaction* in = live_->interaction(a);
        const bool off = in && in->toggles == "lamp" && live_->lampOn(furniture);  // déjà allumée : « Éteindre »
        actionChoices_.push_back({a, i18n::tr("action." + a + (off ? "_off" : ""))});
    }
    const auto& f = blueprint_.furniture()[static_cast<size_t>(furniture)];
    const auto* type = catalog_->find(f.id);
    actionTitle_ = type ? furnitureName(*type) : f.id;
    actionLeft_ = std::to_string(static_cast<int>(pixelX)) + "px";
    actionTop_ = std::to_string(static_cast<int>(pixelY)) + "px";
    refresh();
}

void LotScreen::openPersonActions(size_t person, float pixelX, float pixelY) {
    actionFurniture_ = -1;
    actionChoices_.clear();
    actionPerson_ = static_cast<int>(person);
    actionLeft_ = std::to_string(static_cast<int>(pixelX)) + "px";
    actionTop_ = std::to_string(static_cast<int>(pixelY)) + "px";
    refreshSocial();
    refresh();
}

void LotScreen::refreshDebug() {
    debugAt_ = SDL_GetTicks();
    debugLines_.clear();
    if (debugOpen_ && live_) {
        debugLines_.push_back(live_->name(live_->selected()));
        for (std::string& l : live_->debugLines(live_->selected())) debugLines_.push_back(std::move(l));
    }
    if (model_) {
        model_.DirtyVariable("debug_lines");
        model_.DirtyVariable("debug_open");
    }
}

void LotScreen::refreshSocial() {
    socialItems_.clear();
    socialTabs_.clear();
    if (!live_ || actionPerson_ < 0) return;
    const size_t person = static_cast<size_t>(actionPerson_);
    // Prénom et nom ; un habitant de la ville : son métier aussi (« Karim Afolabi · propriétaire »).
    socialTitle_ = live_->fullName(person);
    if (const std::string role = live_->roleOf(person); !role.empty()) socialTitle_ += " · " + i18n::tr("townie.role." + role);
    // Sous le nom : le lien (famille, ami...) vu par le personnage choisi.
    socialSub_.clear();
    for (const auto& b : live_->bonds(live_->selected())) {
        if (b.person != person) continue;
        socialSub_ = i18n::tr("social.level." + b.friendshipLevel);
        if (!b.romanceLevel.empty()) socialSub_ += " · " + i18n::tr("social.level." + b.romanceLevel);
    }
    // Ambiance de la conversation en cours (laissée par le dernier échange, pendant une heure de jeu).
    if (const std::string vibe = live_->conversationVibe(person); !vibe.empty()) {
        socialSub_ += (socialSub_.empty() ? "" : " · ") + i18n::tr("social.vibe_line", {{"vibe", i18n::tr("social.vibe." + vibe)}});
    }
    const auto& tuning = live_->interactions().social;
    for (const auto& c : tuning.categories) socialTabs_.push_back({c.id, c.icon, i18n::tr("social.category." + c.id)});
    for (const auto& c : live_->socialChoices(person)) {
        // Sujet dont on connaît déjà l'avis de l'autre : le rappel s'affiche sous le libellé.
        const std::string note = !c.reason.empty() ? i18n::tr("social.locked." + c.reason)
                               : !c.hint.empty()   ? i18n::tr("social.topic_hint." + c.hint)
                                                   : std::string();
        socialItems_.push_back({c.id, c.category, i18n::tr("social." + c.id), c.tone, c.usable, note});
    }
    if (std::ranges::none_of(socialItems_, [&](const SocialItem& i) { return i.category == socialCategory_; })) {
        socialCategory_ = socialItems_.empty() ? std::string("chitchat") : socialItems_.front().category;
    }
}

std::string LotScreen::factText(const std::string& fact) const {
    const auto colon = fact.find(':');
    if (colon == std::string::npos || !personality_) return fact;
    const std::string kind = fact.substr(0, colon);
    const std::string id = fact.substr(colon + 1);
    std::string name = id;
    if (kind == "trait") {
        if (const auto* t = personality_->characterTrait(id)) name = t->name;
    } else if (kind == "aspiration") {
        if (const auto* a = personality_->aspiration(id)) name = a->name;
    } else {
        const auto& prefs = personality_->preferences();
        if (const auto it = std::ranges::find(prefs, id, &sim::Preference::id); it != prefs.end()) name = it->name;
    }
    return i18n::tr("social.fact." + kind, {{"name", name}});
}

void LotScreen::refreshRelations() {
    relationCards_.clear();
    if (!live_) return;
    const size_t me = live_->selected();
    relationsTitle_ = i18n::tr("relations.title", {{"name", live_->fullName(me)}});
    const auto& members = save_["sims"];
    for (const auto& b : live_->bonds(me)) {
        RelationCard card;
        card.uid = b.uid;
        if (b.person == live::LiveMode::BondView::kAbsent) {
            // Pas sur ce terrain : nom, photo et rôle repris de la sauvegarde (famille, personnel, habitants).
            size_t memberIndex = members.size();
            for (size_t i = 0; i < members.size(); ++i) {
                if (members[i].value("uid", std::string()) == b.uid) memberIndex = i;
            }
            const nlohmann::json* record = memberIndex < members.size() ? &members[memberIndex] : datingPerson(b.uid);
            if (!record) continue;   // personne disparue (habitant parti de la ville)
            card.name = record->value("first_name", std::string());
            std::string last = record->value("last_name", std::string());
            if (last.empty() && memberIndex < members.size()) last = save_.value("family_name", std::string());
            if (!last.empty()) card.name += " " + last;
            card.photo = contactPhoto(b.uid);
            if (memberIndex < members.size()) {
                card.family.clear();
            } else {
                const std::string role = record->value("role", std::string("resident"));
                card.family = i18n::tr("townie.role." + (role.empty() ? std::string("resident") : role));
                if (!card.family.empty() && card.family[0] >= 'a' && card.family[0] <= 'z') card.family[0] = static_cast<char>(card.family[0] - 32);
            }
        }
        const bool here = b.person != live::LiveMode::BondView::kAbsent;
        if (here) card.name = live_->fullName(b.person);
        const size_t member = here ? live_->member(b.person) : members.size();
        auto photo = here ? SaveSystem::portrait(save_, member) : std::filesystem::path(card.photo);
        if (here && live_->isTownie(b.person)) {
            // Habitant de la ville : sa photo est prise la première fois (dans sa pose du moment), puis gardée avec
            // la sauvegarde ; un successeur a son propre identifiant, donc sa propre photo.
            const auto file = SaveSystem::pathOf(save_);
            photo = file.parent_path() / (file.stem().string() + "-habitant-" + live_->uid(b.person) + ".png");
            if (!std::filesystem::exists(photo)) {
                if (auto* body = live_->bodyOf(b.person); body) {
                    if (const auto head = live_->headOf(b.person)) game_.stage().renderHeadshot(*body, photo, *head);
                }
            }
        }
        card.photo = std::filesystem::exists(photo) ? photo.generic_string() : std::string();
        const std::string sex = member < members.size() ? members[member].value("sex", std::string()) : std::string();
        if (here) card.family = b.family.empty() ? std::string() : sim::FamilyRules::label(b.family, sex);
        // Habitant de la ville : son métier en étiquette (« Serveur »), à la place du lien de famille.
        if (const std::string role = here ? live_->roleOf(b.person) : std::string(); !role.empty() && card.family.empty()) {
            card.family = i18n::tr("townie.role." + role);
            if (!card.family.empty() && card.family[0] >= 'a' && card.family[0] <= 'z') card.family[0] = static_cast<char>(card.family[0] - 32);
        }
        card.level = i18n::tr("social.level." + b.friendshipLevel);
        card.friendship = std::to_string(static_cast<int>((b.friendship + 100.0f) * 0.5f)) + "%";
        card.negative = b.friendship < 0.0f;
        if (!b.romanceLevel.empty()) {
            card.romance = i18n::tr("social.level." + b.romanceLevel);
            card.romanceWidth = std::to_string(static_cast<int>(b.romance)) + "%";
        }
        const auto pct = [](float v) { return std::to_string(static_cast<int>(std::clamp(v, 0.0f, 100.0f))) + "%"; };
        card.trustWidth = pct((b.trust + 100.0f) * 0.5f);
        card.respectWidth = pct((b.respect + 100.0f) * 0.5f);
        card.familiarityWidth = pct(b.familiarity);
        card.jealousyWidth = pct(b.jealousy);
        card.distrust = b.trust < 0.0f;
        card.contempt = b.respect < 0.0f;
        card.jealous = b.jealousy > 0.5f;
        for (const std::string& f : b.facts) card.facts += (card.facts.empty() ? "" : "  ·  ") + factText(f);
        if (b.unknown > 0) card.unknown = i18n::tr("relations.unknown", {{"count", std::to_string(b.unknown)}});
        // Relations vivantes : les trois derniers souvenirs, la brouille, le prochain rendez-vous.
        const std::string meUid = live_->uid(me), otherUid = b.uid;
        const sim::Relations relations(save_);
        const auto memories = relations.memories(meUid, otherUid);
        for (auto it = memories.rbegin(); it != memories.rend() && it - memories.rbegin() < 3; ++it) {
            std::string place = it->params.contains("place") ? it->params.at("place") : std::string();
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == place) place = i18n::placeText(lot, "name");
                }
            }
            card.memories += (card.memories.empty() ? "" : "  ·  ") +
                             i18n::tr("memory." + it->kind, {{"place", place}, {"day", std::to_string(it->day)}});
        }
        if (time_ && relations.grudge(otherUid, meUid, time_->clock().day())) card.grudge = i18n::tr("relations.grudge");
        for (const sim::Appointment& a : relations.appointments(meUid)) {
            if (a.contact != otherUid || !card.date.empty()) continue;
            std::string place = a.lot;
            if (city_) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == a.lot) place = i18n::placeText(lot, "name");
                }
            }
            card.date = i18n::tr("relations.date", {{"place", place}, {"hour", std::to_string(a.hour)}, {"day", std::to_string(a.day)}});
        }
        // Fiche : ce que tout le monde sait de lui en ville (âge, métier, logement, couple).
        const nlohmann::json* info = nullptr;
        for (const auto& m : members) {
            if (m.value("uid", std::string()) == b.uid) info = &m;
        }
        if (!info) info = sim::worldPerson(save_, b.uid);
        if (!info) info = datingPerson(b.uid);
        if (info) {
            if (const std::string age = info->value("age", std::string()); !age.empty()) card.age = i18n::tr("age." + age);
            if (const std::string prof = info->value("profession", std::string()); !prof.empty() && prof != "child") {
                card.job = i18n::tr("world.job." + prof);
            }
            const std::string homeLot = info->value("home_lot", std::string());
            if (city_ && !homeLot.empty()) {
                for (const world::Lot& lot : city_->neighborhood().lots) {
                    if (lot.id == homeLot) card.home = i18n::placeText(lot, "name");
                }
            }
            const auto couple = info->value("couple", nlohmann::json::object());
            const std::string status = couple.value("status", std::string());
            if (status == "married" || status == "couple") {
                std::string partner = couple.value("partner", std::string());
                if (const nlohmann::json* p = sim::worldPerson(save_, partner)) {
                    partner = p->value("first_name", std::string()) + " " + p->value("last_name", std::string());
                }
                card.couple = i18n::tr(status == "married" ? "relations.married" : "relations.partner", {{"name", partner}});
            } else if (status == "single") {
                card.couple = i18n::tr("relations.single");
            }
        }
        relationCards_.push_back(std::move(card));
    }
    relationShown_ = false;
    for (const RelationCard& c : relationCards_) {
        if (!relationUid_.empty() && c.uid == relationUid_) {
            relation_ = c;
            relationShown_ = true;
        }
    }
    if (model_) {
        model_.DirtyVariable("relation");
        model_.DirtyVariable("relation_shown");
        model_.DirtyVariable("relation_cards");
        model_.DirtyVariable("relations_title");
        model_.DirtyVariable("relations_open");
    }
}

void LotScreen::refreshJobs() {
    jobCards_.clear();
    jobsStatus_.clear();
    if (!live_) return;
    const auto& member = save_["sims"][live_->member(live_->selected())];
    const std::string age = member.value("age", std::string("young_adult"));
    const std::string current = member.value("job", std::string());
    const auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    if (std::ranges::none_of(careers_.list, [&](const sim::Career& c) { return c.admits(age); })) {
        jobsStatus_ = i18n::tr("phone.jobs_too_young", {{"name", live_->name(live_->selected())}});
    } else {
        const sim::Career* now = careers_.find(current);
        jobsStatus_ = now ? i18n::tr("phone.jobs_current", {{"job", i18n::tr("career." + now->id + ".name")}}) : i18n::tr("phone.jobs_none");
        for (const sim::Career& c : careers_.list) {
            if (!c.admits(age)) continue;
            std::string days;
            for (int d = 0; d < 7; ++d) {
                if (c.workdays & (1u << d)) days += (days.empty() ? "" : ", ") + i18n::tr("weekday." + std::to_string(d));
            }
            jobCards_.push_back({c.id, i18n::tr("career." + c.id + ".name"), two(c.startHour) + ":" + two(c.startMinute) + " – " + two(c.endHour) + ":" + two(c.endMinute),
                                 days, i18n::tr("jobs.pay", {{"pay", game_.economy().format(c.payAt(c.id == current ? sim::careerLevel(member) : 0))}}), c.id == current});
        }
    }
    if (model_) {
        model_.DirtyVariable("job_cards");
        model_.DirtyVariable("jobs_status");
        model_.DirtyVariable("jobs_open");
    }
}


long long LotScreen::commuteFare(const std::string& uid, bool homeward, int* car) const {
    // Course Cab Éco de la maison au lieu de travail, par les routes ; ou le carburant de la voiture du foyer.
    if (car) *car = -1;
    if (!lotRoads_ || transport_.classes.empty() || !city_) return 0;
    const sim::Career* career = nullptr;
    for (const auto& member : save_["sims"]) {
        if (member.value("uid", std::string()) == uid) career = careers_.find(member.value("job", std::string()));
    }
    const auto& lots = city_->neighborhood().lots;
    if (!career) return 0;
    // Lieu de travail hors écran (careers.xml place vide : bureaux, écoles, commerces hors de la carte) : une course de
    // kOffscreenWorkKm à travers la ville.
    constexpr double kOffscreenWorkKm = 3.0;
    const auto place = std::ranges::find(lots, career->place, &world::Lot::id);
    double km = kOffscreenWorkKm;
    if (place != lots.end()) {
        const auto route = lotRoads_->route(lot_.center, place->center);
        km = (route.found ? route.length : glm::distance(lot_.center, place->center)) * city_->neighborhood().realScale / 1000.0;
    }
    // Voiture du foyer, s'il peut la prendre (garée ici au départ, à son travail au retour) : seul le carburant ;
    // chauffeur sans voiture : il conduit la voiture de service (gratuit).
    const int own = homeward ? sim::carWithDriver(save_, uid) : sim::drivableCarAt(save_, lotId_);
    if (own >= 0) {
        if (car) *car = own;
        return sim::fuelCost(householdTuning_, save_["cars"][static_cast<size_t>(own)], km);
    }
    if (sim::hasStaff(save_, "driver", householdTuning_)) return 0;
    return transport_.quote(transport_.classes.front(), km, 1).price;
}

void LotScreen::startCommute(const std::string& uid, const std::string& name, bool homeward, bool school, bool toHome) {
    if (!live_ || uid.empty() || !lotRoads_) return;
    std::erase_if(commutes_, [&](const Commute& c) { return c.uid == uid; });
    if (homeward && !live_->isAway(uid)) return;  // jamais parti : pas de retour (ni de taxi, ni de course payée)
    Commute c;
    c.uid = uid;
    c.name = name;
    c.homeward = homeward;
    c.school = school;
    c.toHome = toHome;
    if (toHome) {   // de ce lieu à la maison : la voiture du foyer garée ici, sinon un Cab, payé de sa poche
        c.price = homeFare(&c.ownCar);
        if (c.ownCar >= 0) c.vehicle = familyCarModel(c.ownCar);
        if (!c.vehicle) c.ownCar = -1;
        c.taxi = (c.ownCar >= 0 || taxiModel_) && sim::balance(save_, uid) >= c.price;
        if (!c.taxi) c.ownCar = -1;
    } else if (school) {  // car scolaire (abonnement du mois, payé le 1er) ou à pied ; rien à payer en route
        c.price = 0;
        bool bus = false;
        for (const auto& m : save_["sims"]) {
            if (m.value("uid", std::string()) == uid) bus = m.value("school", nlohmann::json::object()).value("bus", false);
        }
        c.taxi = busModel_ && bus;
    } else {
        c.price = commuteFare(uid, homeward, &c.ownCar);
        if (c.ownCar >= 0) c.vehicle = familyCarModel(c.ownCar);   // il prend la voiture du foyer
        if (!c.vehicle) c.ownCar = -1;
        c.taxi = (c.ownCar >= 0 || (taxiModel_ && (c.price > 0 || sim::hasStaff(save_, "driver", householdTuning_)))) &&
                 sim::balance(save_, uid) >= c.price;
        if (!c.taxi) c.ownCar = -1;
    }
    // Chacun son taxi : s'ils partent (ou rentrent) en même temps, les taxis s'arrêtent l'un derrière l'autre, chacun
    // devant son passager.
    const glm::vec2 out = glm::length(curbRoad_ - lot_.center) > 1e-3f ? glm::normalize(curbRoad_ - lot_.center) : glm::vec2(0.0f, 1.0f);
    glm::vec2 along{-out.y, out.x};
    if (glm::dot(glm::vec2(along.y, -along.x), -out) < 0.0f) along = -along;  // sa droite (il roule vers -along) : la maison
    // Le car scolaire prend tous les élèves au même arrêt (un seul car) ; les taxis s'alignent derrière.
    const int slot = school ? 0 : static_cast<int>(std::ranges::count_if(commutes_, [](const Commute& o) { return o.taxi && !o.school; }));
    const glm::vec2 shift = along * (static_cast<float>(slot) * kTaxiGap);
    c.curbLot = curbLot_ + shift;
    glm::vec2 stop = curbRoad_ + shift;
    // Voiture du foyer garée ici : il va à sa voiture (trottoir à côté de la portière du conducteur), elle part de sa place.
    const int parked = c.ownCar >= 0 && !homeward ? parkedSlot(c.ownCar) : -1;
    if (parked >= 0) {
        const auto [road, dir] = parkingSpot(parked);
        stop = road;
        c.curbLot = road + glm::vec2(-dir.y, dir.x) * (kCurbFromAxis - 0.9f) - (lot_.center - lot_.size * 0.5f);
    }
    if (!homeward) {
        if (!live_->leaveHome(uid, c.curbLot, toHome ? "home" : school ? "school" : "work")) return;  // déjà parti
        if (!toHome) {
            say(i18n::tr(school ? (c.taxi ? "school.toast.leave_bus" : "school.toast.leave_walk")
                                : (c.taxi ? "work.toast.leave_taxi" : "work.toast.leave_walk"),
                         {{"name", name}, {"price", game_.economy().format(c.price)}}));
        }
    }
    if (!c.taxi) {
        if (homeward) {  // rentré à pied
            live_->comeBack(uid, c.curbLot, live_->entry());
            say(i18n::tr(school ? "school.toast.back_walk" : "work.toast.back_walk", about(name)));
            return;
        }
        c.stage = Commute::Stage::Waiting;  // il part à pied dès qu'il est dans la rue
        commutes_.push_back(std::move(c));
        return;
    }
    // Le taxi arrive par la route, d'un peu plus loin, sur la voie du côté de la maison (on roule à droite) ; la voiture
    // du foyer qui revient du travail aussi. Garée ici, elle est déjà là : elle attend le conducteur à sa place.
    if (parked >= 0) {
        const glm::vec2 dir = parkingSpot(parked).second;
        c.path = {true, {stop - dir * 0.5f, stop}, 0.5f};
        c.travelled = c.path.length;
        c.stage = Commute::Stage::Waiting;
        commutes_.push_back(std::move(c));
        return;
    }
    const glm::vec2 spawn = lotRoads_->nearestRoadPoint(stop + along * kTaxiReach);
    c.path = lotRoads_->route(spawn, lotRoads_->nearestRoadPoint(stop));
    if (!c.path.found || c.path.points.size() < 2) c.path = {true, {stop + along * kTaxiReach, stop}, kTaxiReach};
    c.stage = Commute::Stage::Approach;
    commutes_.push_back(std::move(c));
}

bool LotScreen::atWorkplace(const std::string& uid) const {
    if (!live_) return false;
    for (const auto& m : save_["sims"]) {
        if (m.value("uid", std::string()) != uid) continue;
        const sim::Career* job = careers_.find(m.value("job", std::string()));
        if (!job || job->place != lotId_) return false;
        for (size_t i = 0; i < live_->count(); ++i) {
            if (live_->uid(i) == uid) return live_->present(i);
        }
    }
    return false;
}

void LotScreen::startWorkOnSite(const std::string& uid, const std::string& name) {
    // Déjà sur son lieu de travail : il prend son poste à l'heure, sans trajet ni taxi.
    live_->cancelLeave(uid);
    for (const auto& m : save_["sims"]) {
        if (m.value("uid", std::string()) != uid) continue;
        // Métier qui se joue sur place : il reste là, à son poste (tickShifts), au lieu de disparaître au travail.
        if (const sim::Career* job = careers_.find(m.value("job", std::string())); job && job->onSite) return;
    }
    sim::NeedRates rates;
    for (const auto& m : save_["sims"]) {
        if (m.value("uid", std::string()) == uid) rates = workNeeds(m);
    }
    live_->setAway(uid, rates);
    say(i18n::tr("work.toast.on_site", {{"name", name}}));
}

bool LotScreen::returnHomeAfterWork(const std::string& uid, const std::string& name) {
    // Journée finie alors que la famille n'est pas à la maison : il rentre chez lui (pas sur ce terrain).
    if (!live_ || !city_ || !time_ || !hasHomeLot() || !live_->isAway(uid)) return false;
    const std::string home = save_["home"].value("lot", std::string());
    if (home.empty() || home == lotId_) return false;
    const long long day = time_->clock().day();
    int car = -1;
    const long long price = commuteFare(uid, true, &car);
    bool taxi = price <= 0;
    if (price > 0) {
        taxi = sim::applyTransaction(save_, {"taxi-travail-" + uid + "-" + std::to_string(day) + "-retour", car >= 0 ? "carburant" : "taxi",
                                             (car >= 0 ? std::string("Carburant") : transport_.appName) + " : travail -> maison", lotId_,
                                             -price, uid}) != sim::LedgerResult::InsufficientFunds;
    }
    if (car >= 0) sim::moveCar(save_, static_cast<size_t>(car), home);   // il rentre avec sa voiture (même sans essence payée)
    for (auto& m : save_["sims"]) {
        if (m.value("uid", std::string()) == uid) m["place"] = home;
    }
    if (save_.contains("live") && save_["live"].contains(home) && save_["live"][home].is_array()) {   // il arrive devant la porte
        auto& there = save_["live"][home];
        for (auto it = there.begin(); it != there.end();) it = it->value("uid", std::string()) == uid ? there.erase(it) : std::next(it);
    }
    live_->sendElsewhere(uid);
    say(i18n::tr(taxi ? "work.toast.home_taxi" : "work.toast.home_walk", {{"name", name}, {"price", game_.economy().format(price)}}));
    fundsLabel_ = game_.economy().format(funds());
    AFL_INFO("Fin du travail de {} : rentre à la maison ({}) depuis {}", name, home, lotId_);
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->present(i)) return true;   // la famille reste ici : lui est rentré seul
    }
    // Plus personne de la famille ici : le jeu le suit à la maison.
    storeLive();
    save_["location"] = {{"neighborhood", city_->neighborhood().id}, {"lot", home}};
    save_["active_sim"] = uid;
    game_.saves().write(save_);
    game_.showSeamless<LotScreen>("loading.lot", save_, home);
    return true;
}

void LotScreen::advanceCommutes(float seconds) {
    if (!live_) return;
    // Personne ne doit rester « en partance » sans trajet en cours (taxi perdu, partie rechargée, jour sans travail) :
    // il redevient libre, à la maison.
    for (const std::string& uid : live_->leavingUids()) {
        if (std::ranges::none_of(commutes_, [&](const Commute& c) { return c.uid == uid && !c.homeward; }) &&
            !(taxiRide_ && std::ranges::find(taxiRide_->riders, uid) != taxiRide_->riders.end())) {
            live_->cancelLeave(uid);
        }
    }
    if (seconds <= 0.0f) return;
    const long long day = time_ ? time_->clock().day() : 0;
    std::vector<std::string> arrived;   // rentrés chez eux (pour rentrer seul) pendant cette image
    for (Commute& c : commutes_) {
        switch (c.stage) {
        case Commute::Stage::Approach:
            c.travelled += kTaxiSpeed * seconds;
            if (c.travelled >= c.path.length) {
                c.travelled = c.path.length;
                c.stage = Commute::Stage::Waiting;
                AFL_INFO("Taxi du travail de {} arrivé à ({:.1f}, {:.1f}), {} m de route", c.name, c.path.points.back().x,
                         c.path.points.back().y, static_cast<int>(c.path.length));
                if (c.homeward) {  // il descend : la course (ou le carburant) est payée à l'arrivée
                    if (c.price > 0) {
                        sim::applyTransaction(save_, {"taxi-travail-" + c.uid + "-" + std::to_string(day) + "-retour", c.ownCar >= 0 ? "carburant" : "taxi",
                                                      (c.ownCar >= 0 ? std::string("Carburant") : transport_.appName) + " : travail -> maison", lotId_,
                                                      -c.price, c.uid});
                    }
                    if (c.ownCar >= 0) sim::moveCar(save_, static_cast<size_t>(c.ownCar), lotId_);   // garée devant la maison
                    live_->comeBack(c.uid, c.curbLot, live_->entry());
                    say(i18n::tr(c.school ? "school.toast.back_bus" : "work.toast.back_taxi",
                                 {{"name", c.name}, {"price", game_.economy().format(c.price)}}));
                    fundsLabel_ = game_.economy().format(funds());
                    c.stage = Commute::Stage::Boarding;
                }
            }
            break;
        case Commute::Stage::Waiting:
            if (!live_->atCurb(c.uid)) break;
            if (!c.taxi && c.toHome) {   // à pied : il rentre chez lui par la rue
                arrived.push_back(c.uid);
                c.stage = Commute::Stage::Leaving;
                c.timer = 1e9f;
                break;
            }
            if (!c.taxi) {  // à pied : il s'en va par la rue
                sim::NeedRates rates;
                for (const auto& m : save_["sims"]) {
                    if (m.value("uid", std::string()) == c.uid) rates = c.school ? schoolNeeds(m) : workNeeds(m);
                }
                live_->setAway(c.uid, rates);
                c.stage = Commute::Stage::Leaving;
                c.timer = 1e9f;  // rien à dessiner : terminé
                break;
            }
            // Il monte : la course est payée au départ (une seule fois par jour, même identifiant ; pour rentrer seul :
            // une par heure).
            if (c.price > 0 && sim::applyTransaction(save_, {c.toHome ? "taxi-maison-" + c.uid + "-" + std::to_string(time_ ? time_->clock().totalMinutes() / 60 : day)
                                                                      : "taxi-travail-" + c.uid + "-" + std::to_string(day) + "-aller",
                                                             c.ownCar >= 0 ? "carburant" : "taxi",
                                                             (c.ownCar >= 0 ? std::string("Carburant") : transport_.appName) +
                                                                 (c.toHome ? " : " + lotName_ + " -> maison" : std::string(" : maison -> travail")),
                                                             lotId_, -c.price, c.uid}) == sim::LedgerResult::InsufficientFunds) {
                c.taxi = false;  // plus assez entre-temps : il y va à pied, le taxi repart à vide (la voiture reste garée)
                c.ownCar = -1;
                c.vehicle = nullptr;
            }
            fundsLabel_ = game_.economy().format(funds());
            c.stage = Commute::Stage::Boarding;
            c.timer = 0.0f;
            break;
        case Commute::Stage::Boarding:
            c.timer += seconds;
            if (c.toHome && c.timer >= kBoardSeconds * 0.5f && c.timer - seconds < kBoardSeconds * 0.5f) {  // monté : il rentre
                if (c.ownCar >= 0) sim::moveCar(save_, static_cast<size_t>(c.ownCar), save_["home"].value("lot", std::string()));
                arrived.push_back(c.uid);
            } else if (!c.homeward && c.timer >= kBoardSeconds * 0.5f && c.timer - seconds < kBoardSeconds * 0.5f) {  // il est monté
                sim::NeedRates rates;
                for (const auto& m : save_["sims"]) {
                    if (m.value("uid", std::string()) == c.uid) rates = c.school ? schoolNeeds(m) : workNeeds(m);
                }
                live_->setAway(c.uid, rates);
                if (c.ownCar >= 0) sim::moveCar(save_, static_cast<size_t>(c.ownCar), "work:" + c.uid);   // la voiture part avec lui
            }
            if (c.timer >= kBoardSeconds) {
                // Il repart plus loin sur la route.
                const glm::vec2 from = c.path.points.back();
                const glm::vec2 dir = alongRoute(c.path, c.path.length).second;
                const glm::vec2 to = lotRoads_->nearestRoadPoint(from + dir * kTaxiLeave);
                auto next = lotRoads_->route(from, to);
                if (!next.found || next.points.size() < 2 || next.length < 5.0f) next = {true, {from, from + dir * kTaxiLeave}, kTaxiLeave};
                c.path = std::move(next);
                c.travelled = 0.0f;
                c.timer = 0.0f;
                c.stage = Commute::Stage::Leaving;
                AFL_INFO("Taxi du travail de {} repart ({} m)", c.name, static_cast<int>(c.path.length));
            }
            break;
        case Commute::Stage::Leaving:
            c.travelled += kTaxiSpeed * seconds;
            break;
        }
    }
    std::erase_if(commutes_, [](const Commute& c) { return c.stage == Commute::Stage::Leaving && (c.travelled >= c.path.length || c.timer > 1e8f); });
    // Rentrés chez eux (après la boucle : suivre le dernier à la maison change d'écran).
    for (size_t k = 0; k < arrived.size(); ++k) arriveHome(arrived[k], k + 1 == arrived.size());
}

bool LotScreen::goHomeAlone(const std::string& uid, const std::string& need) {
    if (!live_ || !city_ || !lotRoads_ || !hasHomeLot()) return false;
    const std::string home = save_["home"].value("lot", std::string());
    if (home.empty() || home == lotId_) return false;
    if (std::ranges::any_of(commutes_, [&](const Commute& c) { return c.uid == uid; })) return true;   // déjà en route
    if (taxiRide_ && std::ranges::find(taxiRide_->riders, uid) != taxiRide_->riders.end()) return true;
    std::string name;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) == uid) name = live_->name(i);
    }
    if (name.empty()) return false;
    startCommute(uid, name, false, false, true);
    const auto it = std::ranges::find(commutes_, uid, &Commute::uid);
    if (it == commutes_.end()) return false;
    const std::string how = it->ownCar >= 0 ? i18n::tr("home.toast.by_car")
                          : it->taxi        ? i18n::tr("home.toast.by_taxi", {{"app", transport_.appName}, {"price", game_.economy().format(it->price)}})
                                            : i18n::tr("home.toast.by_foot");
    say(i18n::tr("home.toast.leave_" + need, {{"name", name}, {"how", how}}));
    AFL_INFO("Rentrer seul : {} rentre à la maison ({}) depuis {} ({})", name, home, lotId_, need);
    return true;
}

long long LotScreen::homeFare(int* car) const {
    if (car) *car = -1;
    if (!lotRoads_ || transport_.classes.empty() || !city_ || !hasHomeLot()) return 0;
    const std::string home = save_["home"].value("lot", std::string());
    const auto& lots = city_->neighborhood().lots;
    const auto target = std::ranges::find(lots, home, &world::Lot::id);
    if (target == lots.end()) return 0;
    const auto route = lotRoads_->route(lot_.center, target->center);
    const double km = (route.found ? route.length : glm::distance(lot_.center, target->center)) * city_->neighborhood().realScale / 1000.0;
    if (const int own = sim::drivableCarAt(save_, lotId_); own >= 0) {
        if (car) *car = own;
        return sim::fuelCost(householdTuning_, save_["cars"][static_cast<size_t>(own)], km);
    }
    return transport_.quote(transport_.classes.front(), km, 1).price;
}

void LotScreen::arriveHome(const std::string& uid, bool follow) {
    if (!live_ || !hasHomeLot()) return;
    const std::string home = save_["home"].value("lot", std::string());
    std::string name;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) == uid) name = live_->name(i);
    }
    for (auto& m : save_["sims"]) {
        if (m.value("uid", std::string()) == uid) m["place"] = home;
    }
    if (save_.contains("live") && save_["live"].contains(home) && save_["live"][home].is_array()) {   // il arrive devant la porte
        auto& there = save_["live"][home];
        for (auto it = there.begin(); it != there.end();) it = it->value("uid", std::string()) == uid ? there.erase(it) : std::next(it);
    }
    live_->sendElsewhere(uid);
    fundsLabel_ = game_.economy().format(funds());
    say(i18n::tr("home.toast.arrived", {{"name", name}}));
    if (!follow || !city_) return;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->present(i)) return;   // la famille reste ici : lui est rentré seul
    }
    // Plus personne de la famille ici : le jeu le suit à la maison.
    storeLive();
    save_["location"] = {{"neighborhood", city_->neighborhood().id}, {"lot", home}};
    save_["active_sim"] = uid;
    game_.saves().write(save_);
    game_.showSeamless<LotScreen>("loading.lot", save_, home);
}

std::vector<Stage3D::Prop> LotScreen::commuteProps() const {
    std::vector<Stage3D::Prop> out;
    for (const Commute& c : commutes_) {
        SkinnedModel* vehicle = c.vehicle ? c.vehicle : c.school ? busModel_.get() : taxiModel_.get();
        if (!vehicle || !c.taxi || c.path.points.size() < 2) continue;
        // Frères et sœurs dans le même car : un seul car dessiné pour ceux qui partent (ou rentrent) ensemble.
        if (c.school && std::ranges::any_of(commutes_, [&](const Commute& o) {
                return &o < &c && o.school && o.taxi && o.homeward == c.homeward && o.stage == c.stage;
            })) {
            continue;
        }
        if (c.stage == Commute::Stage::Waiting && c.homeward) continue;
        const auto [position, direction] = alongRoute(c.path, c.stage == Commute::Stage::Waiting || c.stage == Commute::Stage::Boarding ? c.path.length : c.travelled);
        const glm::vec2 right{-direction.y, direction.x};
        const glm::vec2 p = position + right * kTaxiLane;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        m = glm::rotate(m, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
        out.push_back({nullptr, m, glm::vec4(1.0f), vehicle});
    }
    if (taxiRide_ && taxiRide_->vehicle && taxiRide_->path.points.size() >= 2) {   // course Tukki commandée sur le téléphone
        const TaxiRide& r = *taxiRide_;
        const auto [position, direction] = alongRoute(r.path, r.stage == TaxiRide::Stage::Boarding ? r.path.length : r.travelled);
        const glm::vec2 p = position + glm::vec2(-direction.y, direction.x) * kTaxiLane;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        m = glm::rotate(m, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
        out.push_back({nullptr, m, glm::vec4(1.0f), r.vehicle});
    }
    if (dropOff_ && dropOff_->vehicle && dropOff_->path.points.size() >= 2) {   // Cab qui vient de déposer la famille
        const auto [position, direction] = alongRoute(dropOff_->path, std::min(dropOff_->travelled, dropOff_->path.length));
        const glm::vec2 p = position + glm::vec2(-direction.y, direction.x) * kTaxiLane;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        m = glm::rotate(m, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
        out.push_back({nullptr, m, glm::vec4(1.0f), dropOff_->vehicle});
    }
    if (scooterModel_) {   // scooters des livreurs : sous le livreur en route, garé au bord de la route sinon
        for (const DeliveryRun& r : deliveryRuns_) {
            if (r.path.points.size() < 2 || r.drone) continue;
            glm::vec2 p = r.parked;
            float heading = r.parkedHeading;
            if (r.stage == 0 || r.stage >= 5) {
                const auto [position, direction] = alongRoute(r.path, std::min(r.travelled, r.path.length));
                p = position + glm::vec2(-direction.y, direction.x) * (kTaxiLane + 0.6f);
                heading = std::atan2(direction.x, direction.y);
            }
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
            m = glm::rotate(m, heading + 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
            out.push_back({nullptr, m, glm::vec4(1.0f), scooterModel_.get()});
        }
    }
    if (droneModel_ && droneRotorModel_) {
        for (const DeliveryRun& r : deliveryRuns_) {
            if (!r.drone) continue;
            const float lean = r.stage == 10 || r.stage == 14 ? 0.12f : 0.0f;   // penché vers l'avant en vol
            glm::mat4 m = glm::translate(glm::mat4(1.0f), r.pos);
            m = glm::rotate(m, r.heading, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, lean, glm::vec3(1.0f, 0.0f, 0.0f));
            out.push_back({nullptr, m, glm::vec4(1.0f), droneModel_.get()});
            for (const float sx : {-1.0f, 1.0f}) {
                for (const float sz : {-1.0f, 1.0f}) {
                    glm::mat4 h = glm::translate(m, glm::vec3(sx * 0.42f, 0.36f, sz * 0.42f));
                    h = glm::rotate(h, rotorAngle_ * sx * sz, glm::vec3(0.0f, 1.0f, 0.0f));   // deux sens de rotation
                    out.push_back({nullptr, h, glm::vec4(1.0f), droneRotorModel_.get()});
                }
            }
            if (bagModel_ && !r.order.value("_dropped", false)) {
                out.push_back({nullptr, glm::translate(m, glm::vec3(0.0f, -0.45f, 0.0f)), glm::vec4(1.0f), bagModel_.get()});
            }
        }
    }
    if (bagModel_) {
        for (const auto& [pos, left] : bags_) {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
            m = glm::scale(m, glm::vec3(1.0f));
            out.push_back({nullptr, m, glm::vec4(1.0f), bagModel_.get()});
        }
    }
    return out;
}

namespace {
// Chemin à pied autour d'un terrain (rectangle [0, w] × [0, d], repère du terrain), à « margin » dehors : du point from
// jusqu'au point to, en longeant la clôture par l'extérieur. blocked[i] : ce côté touche un terrain voisin (mur mitoyen,
// autre moitié d'un duplex) : on ne le longe jamais. Côtés : 0 haut (z = 0), 1 droite (x = w), 2 bas (z = d), 3 gauche.
std::vector<glm::vec2> aroundLot(glm::vec2 from, glm::vec2 to, float w, float d, float margin, const std::array<bool, 4>& blocked) {
    const float x0 = -margin, z0 = -margin, x1 = w + margin, z1 = d + margin;
    const float W = x1 - x0, D = z1 - z0;
    const float perimeter = 2.0f * (W + D);
    const auto onEdge = [&](glm::vec2 p) {
        p = glm::vec2(std::clamp(p.x, x0, x1), std::clamp(p.y, z0, z1));
        const float dl = p.x - x0, dr = x1 - p.x, dt = p.y - z0, db = z1 - p.y;
        const float m = std::min({dl, dr, dt, db});
        if (m == dt) return glm::vec2(p.x, z0);
        if (m == dr) return glm::vec2(x1, p.y);
        if (m == db) return glm::vec2(p.x, z1);
        return glm::vec2(x0, p.y);
    };
    const auto param = [&](glm::vec2 p) {
        if (p.y == z0) return p.x - x0;
        if (p.x == x1) return W + (p.y - z0);
        if (p.y == z1) return W + D + (x1 - p.x);
        return 2.0f * W + D + (z1 - p.y);
    };
    const auto edgeAt = [&](float t) {
        t = std::fmod(t + perimeter, perimeter);
        return t < W ? 0 : t < W + D ? 1 : t < 2.0f * W + D ? 2 : 3;
    };
    const glm::vec2 a = onEdge(from);
    const glm::vec2 b = onEdge(to);
    const float ta = param(a), tb = param(b);
    const float forward = std::fmod(tb - ta + perimeter, perimeter);
    // Coût d'un sens : sa longueur, et un très grand détour s'il longe un côté mitoyen (sauf le côté du départ / de
    // l'arrivée, où il est déjà).
    const auto cost = [&](bool cw) {
        const float total = cw ? forward : perimeter - forward;
        float c = total;
        for (float s = 0.5f; s < total - 0.5f; s += 0.5f) {
            const int e = edgeAt(cw ? ta + s : ta - s);
            if (blocked[static_cast<size_t>(e)] && e != edgeAt(ta) && e != edgeAt(tb)) c += 1000.0f;
        }
        return c;
    };
    const bool clockwise = cost(true) <= cost(false);
    const float total = clockwise ? forward : perimeter - forward;
    const std::array<std::pair<float, glm::vec2>, 4> corners{{{0.0f, {x0, z0}}, {W, {x1, z0}}, {W + D, {x1, z1}}, {2.0f * W + D, {x0, z1}}}};
    std::vector<std::pair<float, glm::vec2>> passed;
    for (const auto& [t, c] : corners) {
        const float along = clockwise ? std::fmod(t - ta + perimeter, perimeter) : std::fmod(ta - t + perimeter, perimeter);
        if (along > 1e-3f && along < total - 1e-3f) passed.push_back({along, c});
    }
    std::ranges::sort(passed, {}, &std::pair<float, glm::vec2>::first);
    std::vector<glm::vec2> out{a};
    for (const auto& [t, c] : passed) out.push_back(c);
    out.push_back(b);
    if (glm::distance(b, to) > 1e-3f) out.push_back(to);
    return out;
}
} // namespace

std::vector<glm::vec2> LotScreen::footPathToRoad(glm::vec2 goal) const {
    // Grille de 1 m autour du terrain : une case est praticable si elle n'est dans aucun terrain (clôtures, maisons) ;
    // une case « chaussée » est sur une route. Parcours en largeur depuis le but jusqu'à la première chaussée atteinte.
    if (!city_) return {};
    const auto& hood = city_->neighborhood();
    constexpr int kHalf = 90;
    const glm::vec2 base = glm::floor(goal) - glm::vec2(static_cast<float>(kHalf));
    constexpr int kSize = 2 * kHalf;
    const auto center = [&](int x, int z) { return base + glm::vec2(static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f); };
    const auto inLot = [&](glm::vec2 p) {
        for (const world::Lot& l : hood.lots) {
            const glm::vec2 lo = l.center - l.size * 0.5f - 0.15f, hi = l.center + l.size * 0.5f + 0.15f;
            if (p.x > lo.x && p.x < hi.x && p.y > lo.y && p.y < hi.y) return true;
        }
        return false;
    };
    const auto onRoad = [&](glm::vec2 p) {
        for (const world::Polyline& r : hood.roads) {
            for (size_t i = 1; i < r.points.size(); ++i) {
                const glm::vec2 a = r.points[i - 1], b = r.points[i];
                const glm::vec2 ab = b - a;
                const float t = std::clamp(glm::dot(p - a, ab) / std::max(1e-4f, glm::dot(ab, ab)), 0.0f, 1.0f);
                if (glm::distance(p, a + ab * t) <= r.width * 0.5f) return true;
            }
        }
        return false;
    };
    std::vector<int> prev(static_cast<size_t>(kSize * kSize), -2);
    std::deque<int> open;
    const int start = kHalf * kSize + kHalf;
    prev[static_cast<size_t>(start)] = -1;
    open.push_back(start);
    int found = -1;
    while (!open.empty() && found < 0) {
        const int c = open.front();
        open.pop_front();
        const int cx = c % kSize, cz = c / kSize;
        if (c != start && onRoad(center(cx, cz))) {
            found = c;
            break;
        }
        constexpr int kDx[] = {1, -1, 0, 0}, kDz[] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const int nx = cx + kDx[k], nz = cz + kDz[k];
            if (nx < 0 || nz < 0 || nx >= kSize || nz >= kSize) continue;
            const int n = nz * kSize + nx;
            if (prev[static_cast<size_t>(n)] != -2 || inLot(center(nx, nz))) continue;
            prev[static_cast<size_t>(n)] = c;
            open.push_back(n);
        }
    }
    if (found < 0) return {};
    // De la chaussée jusqu'au but, en ne gardant que les tournants.
    std::vector<glm::vec2> cells;
    for (int c = found; c >= 0; c = prev[static_cast<size_t>(c)]) cells.push_back(center(c % kSize, c / kSize));
    std::vector<glm::vec2> out{cells.front()};
    for (size_t i = 1; i + 1 < cells.size(); ++i) {
        const glm::vec2 d1 = cells[i] - cells[i - 1], d2 = cells[i + 1] - cells[i];
        if (glm::distance(d1, d2) > 1e-3f) out.push_back(cells[i]);
    }
    out.push_back(goal);
    return out;
}

void LotScreen::runWalkAudit() {
    nlohmann::json audit = save_["audit_walk"];
    // Premier terrain : la liste de tous les terrains de la ville (logements de chaque studio / appartement compris).
    if (!audit.contains("queue")) {
        audit["queue"] = nlohmann::json::array();
        for (const world::Lot& lot : city_->neighborhood().lots) {
            if (lot.kind == "land") continue;
            if (lot.residential() && !lot.units.empty()) {
                for (const world::RentalUnit& u : lot.units) audit["queue"].push_back(lot.id + ":" + u.id);
            } else {
                audit["queue"].push_back(lot.id);
            }
        }
        // Reprise (--audit-deplacements <terrain>) : on saute les terrains d'avant.
        if (const std::string from = audit.value("from", std::string()); !from.empty()) {
            auto& q = audit["queue"];
            while (!q.empty() && q.front().get<std::string>().rfind(from, 0) != 0) q.erase(q.begin());
        }
        audit["current"] = "";
        audit["total"] = 0;
    }
    const std::string label = audit.value("current", std::string());
    if (!label.empty()) {
        const auto problems = live_->auditWalk(curbLot_, view_->doorSwings());
        const std::filesystem::path report = audit.value("report", std::string("audit-deplacements.txt"));
        std::ofstream out(report, std::ios::app);
        // Les défauts, puis le plan du terrain (lignes qui suivent « plan niveau »).
        const auto map = std::ranges::find_if(problems, [](const std::string& p) { return p.rfind("plan niveau", 0) == 0; });
        const auto count = static_cast<int>(map - problems.begin());
        out << "== " << label << " (" << lot_.name << ") : " << (count == 0 ? std::string("OK") : std::to_string(count) + " défaut(s)") << "\n";
        for (auto it = problems.begin(); it != problems.end(); ++it) out << (it < map ? "   - " : "     ") << *it << "\n";
        AFL_INFO("[audit] {} : {} défaut(s)", label, count);
        audit["total"] = audit.value("total", 0) + count;
    }
    if (audit["queue"].empty()) {
        AFL_INFO("[audit] terminé : {} défaut(s) en tout", audit.value("total", 0));
        save_.erase("audit_walk");
        game_.requestQuit();
        return;
    }
    const std::string next = audit["queue"].front().get<std::string>();
    audit["queue"].erase(audit["queue"].begin());
    audit["current"] = next;
    const auto colon = next.find(':');
    const std::string lot = next.substr(0, colon);
    nlohmann::json save = save_;
    save["audit_walk"] = audit;
    save.erase("live");  // chacun arrive comme après un trajet
    save["location"] = {{"neighborhood", save.value("location", nlohmann::json::object()).value("neighborhood", std::string("lilas-sur-mer"))}, {"lot", lot}};
    bool home = false;
    for (const world::Lot& l : city_->neighborhood().lots) home |= l.id == lot && l.residential();
    if (home) {  // logement : comme si la famille y habitait (son studio / appartement ouvert)
        save["home"] = {{"lot", lot}, {"neighborhood", save["location"]["neighborhood"]}, {"tenure", "tenant"}, {"rent", 0}, {"paid_through_month", 999}};
        if (colon != std::string::npos) save["home"]["unit"] = next.substr(colon + 1);
    }
    for (auto& member : save["sims"]) member["place"] = lot;
    game_.showLoading<LotScreen>("loading.lot", save, lot);
}

nlohmann::json LotScreen::runtimeState() const {
    nlohmann::json out = {{"lot", lotId_}, {"family", live_ ? live_->runtimeState() : nlohmann::json::array()}};
    nlohmann::json commutes = nlohmann::json::array();
    for (const Commute& c : commutes_) {
        commutes.push_back({{"uid", c.uid}, {"stage", static_cast<int>(c.stage)}, {"homeward", c.homeward}, {"taxi", c.taxi}, {"school", c.school}});
    }
    out["commutes"] = commutes;
    out["cab"] = taxiRide_ ? nlohmann::json{{"stage", static_cast<int>(taxiRide_->stage)}, {"riders", taxiRide_->riders}, {"to", taxiRide_->to},
                                            {"car", taxiRide_->ownCar}}
                           : nlohmann::json();
    nlohmann::json cars = nlohmann::json::array();   // où est chaque voiture du foyer, et laquelle roule
    for (size_t i = 0; i < save_.value("cars", nlohmann::json::array()).size(); ++i) cars.push_back(sim::carLocation(save_, i));
    out["cars"] = cars;
    out["walk_to"] = footTrip_ ? nlohmann::json{{"uid", footTrip_->uid}, {"lot", footTrip_->lot}} : nlohmann::json();
    nlohmann::json deliveries = nlohmann::json::array();
    for (const DeliveryRun& d : deliveryRuns_) deliveries.push_back({{"order", d.order.value("id", std::string())}, {"stage", d.stage}});
    out["deliveries"] = deliveries;
    return out;
}

bool LotScreen::runSaveCheck() {
    nlohmann::json& check = save_["save_check"];
    const long long now = time_->clock().totalMinutes();
    const std::filesystem::path report = check.value("report", std::string("controle-sauvegarde.txt"));
    const auto snapshotFile = [&](const char* which) {
        return report.parent_path() / (report.stem().string() + "-" + which + ".json");
    };
    if (check.value("stage", std::string("play")) == "play") {
        // 1. Le jeu vit (vitesse maximale) le nombre de minutes de jeu demandé.
        if (!check.contains("until")) {
            check["until"] = now + check.value("minutes", 240LL);
            setSpeed(sim::GameSpeed(3));
            AFL_INFO("[sauvegarde] contrôle : {} minutes de jeu sur {}, puis sauvegarde et rechargement", check.value("minutes", 240LL), lotId_);
        }
        if (check.value("life", false)) watchLife();
        if (now < check.value("until", 0LL)) return false;
        if (check.value("life", false)) {   // --controle-vie : rapport des problèmes, pas de rechargement
            setSpeed(sim::GameSpeed::Pause);
            writeLifeReport();
            game_.requestQuit();
            return true;
        }
        // Un écran tout juste ouvert (arrivée sur un lieu) fait d'abord ses premières images, comme pour le joueur.
        if (++checkFrames_ < 30) return false;
        // --attendre-trajets : la sauvegarde attend la fin des trajets en cours (arrivée de la voiture, du Cab...).
        if (check.value("settle", false) && (taxiRide_ || !commutes_.empty() || footTrip_)) return false;
        // La famille vient de partir vers un autre terrain (arrivée en voiture, à pied) : c'est le nouvel écran qui
        // poursuit le contrôle, pas celui-ci.
        if (save_.value("location", nlohmann::json::object()).value("lot", lotId_) != lotId_) return false;
        // 2. Pause et sauvegarde, comme le joueur qui quitte (version A) ; 3. rechargement de la partie écrite.
        setSpeed(sim::GameSpeed::Pause);
        check["stage"] = "reload";
        check["frames"] = 0;
        storeLive();
        game_.saves().write(save_);
        std::ofstream(snapshotFile("A")) << save_.dump(1);
        std::ofstream(snapshotFile("A-vivant")) << runtimeState().dump(1);
        AFL_INFO("[sauvegarde] version A écrite (minute {}), rechargement", now);
        game_.showLoading<LotScreen>("loading.lot", game_.saves().load(SaveSystem::pathOf(save_)), lotId_);
        return true;
    }
    // 4. L'écran rechargé se met en place, temps arrêté (quelques images), puis il est sauvegardé (version B).
    if (time_->clock().speed() != sim::GameSpeed::Pause) setSpeed(sim::GameSpeed::Pause);
    const int frames = check.value("frames", 0) + 1;
    check["frames"] = frames;
    if (frames < 30) return false;
    storeLive();
    game_.saves().write(save_);
    std::ofstream(snapshotFile("B")) << save_.dump(1);
    const nlohmann::json alive = runtimeState();
    std::ofstream(snapshotFile("B-vivant")) << alive.dump(1);
    const auto read = [&](const char* which) {
        std::ifstream in(snapshotFile(which));
        return in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    };
    // La sauvegarde écrite, et ce que le joueur voit (famille, trajets en cours) : les deux doivent revenir identiques.
    const auto saved = diffSaves(read("A"), save_, {"updated_at", "save_check", "_path"});
    const auto seen = diffSaves(read("A-vivant"), alive, {});
    std::ofstream out(report);
    out << "Contrôle de la sauvegarde : " << lotId_ << ", " << check.value("minutes", 240LL) << " minutes de jeu, puis sauvegarde et rechargement\n";
    const auto section = [&](const char* title, const std::vector<std::string>& lines) {
        out << "\n" << title << " : " << (lines.empty() ? std::string("identique") : std::to_string(lines.size()) + " différence(s)") << "\n";
        for (const std::string& d : lines) out << "  - " << d << "\n";
    };
    section("Sauvegarde", saved);
    section("Jeu en cours (famille, trajets)", seen);
    AFL_INFO("[sauvegarde] contrôle terminé : {} + {} différence(s), rapport {}", saved.size(), seen.size(), report.string());
    game_.requestQuit();
    return true;
}

void LotScreen::watchLife() {
    const long long now = time_->clock().totalMinutes();
    const auto when = [&](long long m) {
        return "jour " + std::to_string(m / (24 * 60) + 1) + " " + std::to_string((m / 60) % 24) + " h " + std::to_string(m % 60);
    };
    for (const auto& s : live_->healthState()) {
        const std::string uid = s.value("uid", std::string()), name = s.value("name", std::string());
        const bool fresh = !lifeTracks_.contains(uid);
        LifeTrack& t = lifeTracks_[uid];
        const glm::vec2 pos{s.value("x", 0.0f), s.value("z", 0.0f)};
        const std::string action = s.value("action", std::string());
        if (fresh) {
            t.pos = pos;
            t.movedAt = now;
            t.action = action;
            t.actionSince = now;
        }
        const bool away = s.value("away", false), down = s.value("down", false);
        // Coincé : il doit marcher mais n'avance pas.
        if (glm::length(pos - t.pos) > 0.05f || !s.value("walking", false) || away) {
            t.pos = pos;
            t.movedAt = now;
            t.stuckNoted = false;
        } else if (now - t.movedAt >= 20 && !t.stuckNoted) {
            t.stuckNoted = true;
            lifeIssues_.push_back(when(now) + " · " + name + " coincé : marche sans avancer depuis 20 min (" + std::to_string(pos.x) + ", " +
                                  std::to_string(pos.y) + ", niveau " + std::to_string(s.value("level", 0)) + ")");
        }
        // Action interminable : bien au-delà de sa durée prévue (sommeil : 14 h au plus).
        if (action != t.action) {
            t.action = action;
            t.actionSince = now;
            t.longNoted = false;
            if (!action.empty()) ++t.actions;
        } else if (!action.empty() && !away && !t.longNoted) {
            const long long planned = std::max(0LL, s.value("end", 0LL) - s.value("start", 0LL));
            const long long limit = action == "sleep" ? 14 * 60 : std::max(240LL, planned * 2 + 60);
            if (now - t.actionSince > limit) {
                t.longNoted = true;
                lifeIssues_.push_back(when(now) + " · " + name + " : « " + action + " » dure depuis " + std::to_string(now - t.actionSince) + " min");
            }
        }
        // Besoin à zéro (une fois toutes les 6 h par besoin).
        float lowest = 100.0f;
        for (const auto& [need, v] : s.value("needs", nlohmann::json::object()).items()) {
            const float value = v.get<float>();
            lowest = std::min(lowest, value);
            if (value < 0.5f && !away && (!t.zeroAt.contains(need) || now - t.zeroAt[need] >= 6 * 60)) {
                t.zeroAt[need] = now;
                lifeIssues_.push_back(when(now) + " · " + name + " : besoin « " + need + " » à zéro");
            }
        }
        // Inactif malgré un besoin pressant (sous 15) pendant 90 min : l'autonomie ne trouve rien.
        const bool idle = action.empty() && !s.value("walking", false) && s.value("queue", 0) == 0 && !away && !down && s.value("age", std::string()) != "baby";
        if (!idle || lowest >= 15.0f) {
            t.idleSince = -1;
            t.idleNoted = false;
        } else if (t.idleSince < 0) {
            t.idleSince = now;
        } else if (now - t.idleSince >= 90 && !t.idleNoted) {
            t.idleNoted = true;
            lifeIssues_.push_back(when(now) + " · " + name + " : inactif depuis 90 min avec un besoin sous 15");
        }
    }
}

void LotScreen::writeLifeReport() {
    nlohmann::json& check = save_["save_check"];
    const std::filesystem::path report = check.value("life_report", std::string("controle-vie.txt"));
    std::ofstream out(report);
    out << "Contrôle de la vie : " << lotId_ << ", " << check.value("minutes", 240LL) << " minutes de jeu\n";
    out << "\nProblèmes : " << (lifeIssues_.empty() ? std::string("aucun") : std::to_string(lifeIssues_.size())) << "\n";
    for (const std::string& line : lifeIssues_) out << "  - " << line << "\n";
    out << "\nActions commencées :\n";
    for (const auto& s : live_->healthState()) {
        const auto it = lifeTracks_.find(s.value("uid", std::string()));
        const std::string action = s.value("action", std::string());
        out << "  - " << s.value("name", std::string()) << " : " << (it != lifeTracks_.end() ? it->second.actions : 0)
            << " (en ce moment : " << (action.empty() ? std::string(s.value("walking", false) ? "marche" : "rien") : action)
            << (s.value("away", false) ? ", absent" : "") << ")\n";
    }
    // État final (sauvegarde de la copie) pour l'examiner : <rapport>-fin.json.
    storeLive();
    std::ofstream(report.parent_path() / (report.stem().string() + "-fin.json")) << save_.dump(1);
    AFL_INFO("[vie] contrôle terminé : {} problème(s), rapport {}", lifeIssues_.size(), report.string());
}

void LotScreen::walkInTown(glm::vec2 point) {
    // Clic dans la rue. Sur un lieu de la ville (ou sur sa maison, quand on est en visite) : le personnage choisi y va à
    // pied et on y entre à son arrivée. Sur la maison d'autres gens : on va jusque devant, sans entrer. Ailleurs dans la
    // rue : il s'y promène.
    if (!live_ || !cityWalk_ || !city_ || live_->count() == 0) return;
    const size_t chosen = live_->selected();
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    const auto& lots = city_->neighborhood().lots;
    const std::string homeLot = save_.contains("home") && save_["home"].is_object() ? save_["home"].value("lot", std::string()) : std::string();
    footTrip_.reset();
    if (const int index = cityWalk_->lotAt(point); index >= 0 && lots[static_cast<size_t>(index)].id != lotId_) {
        const world::Lot& lot = lots[static_cast<size_t>(index)];
        const auto step = cityWalk_->doorstep(index);
        if (!step) {
            say(i18n::tr("live.toast.unreachable"));
            return;
        }
        const bool open = !lot.residential() || lot.id == homeLot || !sim::householdName(save_, lot.id).empty();
        if (!live_->walkTo(*step - origin, 0)) {
            say(i18n::tr("live.toast.queue_full"));
            return;
        }
        const std::string place = i18n::placeText(lot, "name");
        AFL_INFO("Promenade : {} part à pied vers {} ({:.0f} m à vol d'oiseau)", live_->name(chosen), lot.name,
                 glm::distance(live_->positionOf(chosen) + origin, *step));
        if (open) {
            footTrip_ = FootTrip{live_->uid(chosen), index, *step};
            say(i18n::tr(lot.id == homeLot ? "walk.toast.home" : "walk.toast.going", {{"name", live_->name(chosen)}, {"place", place}}));
        } else {
            say(i18n::tr("walk.toast.private", {{"place", place}}));
        }
        return;
    }
    const auto spot = cityWalk_->nearestWalkable(point);
    if (!spot || glm::distance(*spot, point) > 1.5f) {  // dans l'eau, hors de la ville
        say(i18n::tr("live.toast.unreachable"));
        return;
    }
    if (!live_->walkTo(*spot - origin, 0)) say(i18n::tr("live.toast.queue_full"));
}

void LotScreen::advanceFootTrip() {
    // Le marcheur a fini son trajet : au seuil, on entre ; ailleurs (arrêté, envoyé faire autre chose), on renonce.
    const FootTrip trip = *footTrip_;
    std::optional<size_t> walker;
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) == trip.uid) walker = i;
    }
    if (!walker || live_->away(static_cast<int>(*walker))) {
        footTrip_.reset();
        return;
    }
    if (!live_->idle(*walker)) return;  // encore en route
    const glm::vec2 here = live_->positionOf(*walker) + (lot_.center - lot_.size * 0.5f);
    footTrip_.reset();
    if (glm::distance(here, trip.step) < 2.0f) enterOnFoot(trip);
}

void LotScreen::enterOnFoot(const FootTrip& trip) {
    // Comme en descendant du taxi, sans course à payer. Ceux qui l'accompagnaient (arrivés au seuil avec lui) entrent
    // aussi.
    const glm::vec2 origin = lot_.center - lot_.size * 0.5f;
    std::vector<std::string> walkers{trip.uid};
    for (size_t i = 0; i < live_->count(); ++i) {
        if (live_->uid(i) != trip.uid && live_->present(i) && live_->idle(i) &&
            glm::distance(live_->positionOf(i) + origin, trip.step) < 4.0f) {
            walkers.push_back(live_->uid(i));
        }
    }
    AFL_INFO("Arrivée à pied à {} ({} personne(s))", city_->neighborhood().lots[static_cast<size_t>(trip.lot)].name, walkers.size());
    arriveAt(trip.lot, walkers, trip.step, trip.uid);
}

void LotScreen::arriveAt(int lot, const std::vector<std::string>& who, glm::vec2 step, const std::string& active) {
    const auto& hood = city_->neighborhood();
    const world::Lot& to = hood.lots[static_cast<size_t>(lot)];
    const auto going = [&](const nlohmann::json& entry) {
        return std::ranges::find(who, entry.value("uid", std::string())) != who.end();
    };
    storeLive();
    // Ici : on les retrouvera à la porte d'entrée (pas dans la rue, à l'autre bout de la ville).
    const glm::vec2 door = live_->entry();
    for (auto& entry : save_["live"][lotId_]) {
        if (!going(entry)) continue;
        entry["x"] = door.x;
        entry["z"] = door.y;
        entry["stand_x"] = door.x;
        entry["stand_z"] = door.y;
        entry["level"] = 0;
        entry["action"] = "";
        entry["posture"] = "";
        entry["stage"] = "";
        entry["furniture"] = -1;
        entry["queue"] = nlohmann::json::array();
    }
    for (auto& member : save_["sims"]) {
        if (member.value("place", std::string()).empty()) member["place"] = lotId_;
        if (going(member)) member["place"] = to.id;
    }
    // Là-bas : devant l'entrée, dans la rue ; ils entrent à pied (quelques mètres vers l'intérieur).
    const glm::vec2 originThere = to.center - to.size * 0.5f;
    const glm::vec2 stepThere = step - originThere;
    const glm::vec2 inward = glm::length(to.size * 0.5f - stepThere) > 1e-3f ? glm::normalize(to.size * 0.5f - stepThere) : glm::vec2(0.0f, -1.0f);
    const glm::vec2 inside = glm::clamp(stepThere + inward * 4.0f, glm::vec2(0.5f), to.size - 0.5f);
    nlohmann::json& there = save_["live"][to.id];
    if (!there.is_array()) there = nlohmann::json::array();
    for (auto it = there.begin(); it != there.end();) it = going(*it) ? there.erase(it) : std::next(it);
    float offset = 0.0f;
    for (const std::string& uid : who) {
        const glm::vec2 at = stepThere + glm::vec2(-inward.y, inward.x) * offset;
        offset += 0.7f;
        there.push_back({{"uid", uid},
                         {"x", at.x},
                         {"z", at.y},
                         {"stand_x", at.x},
                         {"stand_z", at.y},
                         {"level", 0},
                         {"heading", std::atan2(inward.x, inward.y)},
                         {"action", ""},
                         {"queue", nlohmann::json::array({{{"walk", {inside.x, inside.y}}, {"level", 0}}})}});
    }
    save_["location"] = {{"neighborhood", hood.id}, {"lot", to.id}};
    save_["active_sim"] = active;
    game_.saves().write(save_);
    game_.showSeamless<LotScreen>("loading.lot", save_, to.id);
}

std::array<bool, 4> LotScreen::blockedSides() const {
    // Côtés du terrain qui touchent un autre terrain (à moins de 2 m) : haut (z min), droite (x max), bas (z max), gauche.
    std::array<bool, 4> out{};
    if (!city_ || !view_) return out;
    const glm::vec2 lo = view_->origin();
    const glm::vec2 hi = lo + glm::vec2(static_cast<float>(blueprint_.width()), static_cast<float>(blueprint_.depth()));
    constexpr float kGap = 2.0f;
    for (const world::Lot& other : city_->neighborhood().lots) {
        if (other.id == lotId_) continue;
        const glm::vec2 olo = other.center - other.size * 0.5f, ohi = other.center + other.size * 0.5f;
        const bool overlapX = olo.x < hi.x - 0.5f && ohi.x > lo.x + 0.5f;
        const bool overlapZ = olo.y < hi.y - 0.5f && ohi.y > lo.y + 0.5f;
        if (overlapX && ohi.y > lo.y - kGap && ohi.y <= lo.y + 0.5f) out[0] = true;
        if (overlapZ && olo.x < hi.x + kGap && olo.x >= hi.x - 0.5f) out[1] = true;
        if (overlapX && olo.y < hi.y + kGap && olo.y >= hi.y - 0.5f) out[2] = true;
        if (overlapZ && ohi.x > lo.x - kGap && ohi.x <= lo.x + 0.5f) out[3] = true;
    }
    return out;
}

void LotScreen::startDelivery(const nlohmann::json& order) {
    // Le livreur arrive en scooter par la route, sur la voie du côté de la maison, et se gare un peu avant l'arrêt du taxi.
    if (!lotRoads_ || !scooterModel_ || !live_ || !view_) {
        handOver(order);
        return;
    }
    DeliveryRun run;
    run.order = order;
    run.courier = "livreur-" + order.value("id", std::string("x"));
    // Où déposer : devant le grand portail de la clôture (le plus large), côté rue ; maison sans clôture : la porte.
    const auto& gates = blueprint_.gates();
    if (!gates.empty()) {
        const auto widest = std::ranges::max_element(gates, {}, [](const build::Blueprint::Gate& g) { return g.x1 - g.x0; });
        run.target = {static_cast<float>(widest->x0) + 0.5f, static_cast<float>(blueprint_.depth()) + 0.6f};
        run.viaGate = true;
    } else {
        run.target = live_->entry();
    }
    // Chemin à pied (trottoirs, allées entre les maisons) depuis la chaussée la plus proche en marchant ; le scooter se
    // gare là où ce chemin quitte la route. Sans chemin : la route la plus proche à vol d'oiseau.
    const glm::vec2 targetWorld = view_->origin() + run.target;
    const auto foot = run.viaGate ? footPathToRoad(targetWorld) : std::vector<glm::vec2>{};
    for (const glm::vec2 p : foot) run.walk.push_back(p - view_->origin());
    const glm::vec2 roadPoint = lotRoads_->nearestRoadPoint(foot.empty() ? targetWorld : foot.front());
    const glm::vec2 toHouse = glm::length(targetWorld - roadPoint) > 1e-3f ? glm::normalize(targetWorld - roadPoint) : glm::vec2(0.0f, 1.0f);
    glm::vec2 along{-toHouse.y, toHouse.x};
    // Il arrive de +along vers le point d'arrêt : sa droite doit être du côté de la maison.
    if (glm::dot(glm::vec2(along.y, -along.x), toHouse) < 0.0f) along = -along;
    const glm::vec2 spawn = lotRoads_->nearestRoadPoint(roadPoint + along * kTaxiReach);
    run.path = lotRoads_->route(spawn, roadPoint);
    if (!run.path.found || run.path.points.size() < 2) run.path = {true, {roadPoint + along * kTaxiReach, roadPoint}, kTaxiReach};
    // Le livreur : un jeune homme ou une jeune femme de la ville, tiré au hasard (stable pour une commande).
    const unsigned seed = static_cast<unsigned>(std::hash<std::string>{}(run.courier));
    const nlohmann::json look = live_->randomLook(seed % 2 ? "M" : "F", "young_adult", seed);
    const auto [p0, d0] = alongRoute(run.path, 0.0f);
    if (droneModel_) {   // Dlivr livre par drone : pas de livreur, le drone suit la rue en volant bas
        run.drone = true;
        // Il passe au-dessus de la clôture et descend là où le colis sera posé (dropParcel : derrière le grand portail).
        if (run.viaGate) {
            const auto widest = std::ranges::max_element(gates, {}, [](const build::Blueprint::Gate& g) { return g.x1 - g.x0; });
            run.target = {static_cast<float>(widest->x0) + 0.5f, static_cast<float>(blueprint_.depth()) - 1.5f};
        }
        run.stage = 10;
        run.pos = {p0.x, kDroneCruise, p0.y};
        run.heading = std::atan2(d0.x, d0.y);
        AFL_INFO("Livraison {} : drone en route, {} m de rue", order.value("item", std::string()), static_cast<int>(run.path.length));
        deliveryRuns_.push_back(std::move(run));
        say(i18n::tr("food.on_the_way_drone"));
        return;
    }
    const bool added = live_->addVisitor(run.courier, look, p0 - view_->origin(), std::atan2(d0.x, d0.y));
    AFL_INFO("Livraison {} : livreur {} ({}), {} m de route", order.value("item", std::string()), look.value("first_name", std::string()),
             added ? "ajouté" : "NON ajouté", static_cast<int>(run.path.length));
    deliveryRuns_.push_back(std::move(run));
    say(i18n::tr("food.on_the_way"));
}

void LotScreen::handOver(const nlohmann::json& o) {
    // La commande est remise : plat au frigo de la maison (portions), panier dans la réserve.
    const std::string homeLot = hasHomeLot() ? save_["home"].value("lot", std::string()) : std::string();
    if (o.value("kind", std::string()) == "grocery") {
        save_["pantry"] = save_.value("pantry", 0) + o.value("portions", 0);
    } else if (lotId_ == homeLot && live_) {
        live_->addPortions(o.value("dish", std::string()), o.value("portions", 0));
    } else if (!homeLot.empty()) {
        save_["fridge"][homeLot].push_back({{"dish", o.value("dish", std::string())}, {"portions", o.value("portions", 0)}});
    }
    say(i18n::tr("food.arrived", {{"item", i18n::tr("delivery." + o.value("item", std::string()))}}));
    if (live_) live_->addMoodlet("food_delivered", live_->name(live_->selected()));
}

void LotScreen::dropParcel(const DeliveryRun& r) {
    // Le colis est posé sur la première case derrière le grand portail (ou devant la porte) : un objet de la maison
    // (« Colis livré »), qu'on récupère pour aller le ranger au frigo. Son contenu est dans save["parcels"].
    const nlohmann::json& o = r.order;
    build::Cell cell{static_cast<int>(std::floor(r.target.x)), static_cast<int>(std::floor(r.target.y)), 0};
    if (r.viaGate) {
        const auto& gates = blueprint_.gates();
        const auto widest = std::ranges::max_element(gates, {}, [](const build::Blueprint::Gate& g) { return g.x1 - g.x0; });
        cell = {widest->x0, blueprint_.depth() - 2, 0};   // juste derrière le portail, sur le côté (le passage reste libre)
    }
    for (int tries = 0; tries < 6; ++tries) {   // une case libre près de là (pas sur un meuble)
        if (blueprint_.canPlace({"delivery_bag", cell.x, cell.z, 2, 1, 1, 0})) break;
        cell.x = std::min(cell.x + 1, blueprint_.width() - 1);
    }
    auto& parcels = save_["parcels"];
    if (!parcels.is_array()) parcels = nlohmann::json::array();
    parcels.push_back({{"dish", o.value("dish", std::string())}, {"portions", o.value("portions", 0)}, {"kind", o.value("kind", std::string())},
                       {"item", o.value("item", std::string())}, {"x", cell.x}, {"z", cell.z}, {"picked", false}});
    blueprint_.place({"delivery_bag", cell.x, cell.z, 2, 1, 1, 0});
    persist();
    if (save_.value("test_collect", false) && live_) {   // option --livraison : on va le chercher tout de suite (vérification)
        save_.erase("test_collect");
        const auto& items = blueprint_.furniture();
        for (size_t k = 0; k < items.size(); ++k) {
            if (items[k].id == "delivery_bag" && items[k].x == cell.x && items[k].z == cell.z) {
                const bool started = live_->startAction(static_cast<int>(k), "collect_parcel");
                AFL_INFO("Test livraison : colis en ({}, {}), récupération {}", cell.x, cell.z, started ? "commandée" : "REFUSÉE");
            }
        }
    }
    say(i18n::tr("food.arrived", {{"item", i18n::tr("delivery." + o.value("item", std::string()))}}));
    if (live_) live_->addMoodlet("food_delivered", live_->name(live_->selected()));
}

void LotScreen::clearStoredParcels() {
    // Colis rangés au frigo : leur sac quitte la maison.
    if (!live_ || !live_->takeParcelsStored()) return;
    auto& parcels = save_["parcels"];
    bool removed = false;
    for (size_t i = 0; parcels.is_array() && i < parcels.size();) {
        if (!parcels[i].value("stored", false)) {
            ++i;
            continue;
        }
        const auto& items = blueprint_.furniture();
        for (size_t k = 0; k < items.size(); ++k) {
            if (items[k].id == "delivery_bag" && items[k].x == parcels[i].value("x", -1) && items[k].z == parcels[i].value("z", -1)) {
                blueprint_.removeFurniture(static_cast<int>(k));
                removed = true;
                break;
            }
        }
        parcels.erase(i);
    }
    if (removed) persist();
}

void LotScreen::advanceDeliveries(float seconds) {
    clearStoredParcels();
    constexpr float kSeatY = 0.62f;   // hauteur de la selle du scooter
    rotorAngle_ = std::fmod(rotorAngle_ + seconds * 70.0f, 6.2831853f);
    for (DeliveryRun& r : deliveryRuns_) {
        if (!live_ || !view_) break;
        if (r.drone) {
            advanceDrone(r, seconds);
            continue;
        }
        const glm::vec2 origin = view_->origin();
        // Sur la route (arrivée ou départ) : le livreur est assis sur son scooter, qui roule.
        const auto ride = [&](float travelled) {
            const auto [position, direction] = alongRoute(r.path, std::min(travelled, r.path.length));
            const glm::vec2 right{-direction.y, direction.x};
            const glm::vec2 p = position + right * (kTaxiLane + 0.6f);
            live_->rideVisitor(r.courier, p - origin, std::atan2(direction.x, direction.y), kSeatY);
            return std::pair{p, direction};
        };
        switch (r.stage) {
            case 0: {   // il arrive
                r.travelled += kTaxiSpeed * 0.8f * seconds;
                const auto [p, dir] = ride(r.travelled);
                if (r.travelled >= r.path.length) {
                    r.parked = p;
                    r.parkedHeading = std::atan2(dir.x, dir.y);
                    r.stage = 1;
                    r.timer = 0.0f;
                }
                break;
            }
            case 1: {   // il descend, prend le sac et part vers la porte (par le portail si la maison est clôturée)
                r.timer += seconds;
                if (r.timer < 0.8f) break;
                const glm::vec2 side = glm::vec2(std::cos(r.parkedHeading), -std::sin(r.parkedHeading)) * 0.8f;
                (void)side;
                live_->visitorCarry(r.courier, "delivery_bag");
                // Jusqu'au grand portail en marchant sur le trottoir (même s'il n'est pas au bord de la route) ;
                // sans clôture, jusqu'à la porte par le terrain.
                if (r.viaGate && !r.walk.empty()) {
                    // Il suit les trottoirs et les allées jusqu'au grand portail, sans traverser aucun terrain.
                    std::vector<glm::vec2> path{r.parked - origin};
                    path.insert(path.end(), r.walk.begin(), r.walk.end());
                    live_->walkVisitorPath(r.courier, path);
                } else if (r.viaGate) {
                    live_->walkVisitorPath(r.courier, aroundLot(r.parked - origin, r.target, static_cast<float>(blueprint_.width()),
                                                                static_cast<float>(blueprint_.depth()), 0.7f, blockedSides()));
                } else {
                    live_->walkVisitor(r.courier, r.target);
                }
                r.stage = 2;
                {
                    const auto bs = blockedSides();
                    AFL_INFO("Livraison : le livreur marche vers {} ({:.1f}, {:.1f}), côtés mitoyens h{} d{} b{} g{}", r.viaGate ? "le grand portail" : "la porte",
                             r.target.x, r.target.y, bs[0], bs[1], bs[2], bs[3]);
                    AFL_INFO("Livraison : chemin à pied de {} points depuis la route", r.walk.size());
                }
                break;
            }
            case 2:     // il marche jusqu'à la porte
                if (!live_->visitorWalking(r.courier)) {
                    live_->visitorGesture(r.courier, "PickUp", 1.4f);   // il se baisse pour poser le sac
                    r.stage = 3;
                    r.timer = 0.0f;
                }
                break;
            case 3:     // il pose le sac devant la porte, puis repart vers son scooter
                r.timer += seconds;
                if (r.timer >= 0.8f && !r.order.value("_dropped", false)) {
                    r.order["_dropped"] = true;
                    live_->visitorCarry(r.courier, "");
                    dropParcel(r);   // le colis est posé derrière le portail : à récupérer et ranger au frigo
                }
                if (r.timer >= 1.5f) {
                    if (r.viaGate && !r.walk.empty()) {   // il retourne à son scooter par le même chemin
                        std::vector<glm::vec2> back(r.walk.rbegin(), r.walk.rend());
                        back.push_back(r.parked - origin);
                        live_->walkVisitorPath(r.courier, back);
                    } else if (r.viaGate) {
                        auto back = aroundLot(r.target, r.parked - origin, static_cast<float>(blueprint_.width()),
                                              static_cast<float>(blueprint_.depth()), 0.7f, blockedSides());
                        live_->walkVisitorPath(r.courier, back);
                    } else {
                        live_->walkVisitorStraight(r.courier, r.parked - origin);
                    }
                    r.stage = 4;
                }
                break;
            case 4:     // de retour au scooter : il remonte et repart tout droit sur la route
                if (!live_->visitorWalking(r.courier)) {
                    const glm::vec2 dir = glm::normalize(r.path.points.back() - r.path.points[r.path.points.size() - 2]);
                    const glm::vec2 from = r.path.points.back();
                    const glm::vec2 to = lotRoads_ ? lotRoads_->nearestRoadPoint(from + dir * kTaxiReach) : from + dir * kTaxiReach;
                    auto away = lotRoads_ ? lotRoads_->route(from, to) : world::RoadNetwork::Route{};
                    if (!away.found || away.points.size() < 2) away = {true, {from, from + dir * kTaxiReach}, kTaxiReach};
                    r.path = std::move(away);
                    r.travelled = 0.0f;
                    r.stage = 5;
                }
                break;
            default:    // il s'en va
                r.travelled += kTaxiSpeed * 0.8f * seconds;
                ride(r.travelled);
                if (r.travelled >= r.path.length) {
                    live_->removeVisitor(r.courier);
                    r.stage = 99;
                }
                break;
        }
    }
    std::erase_if(deliveryRuns_, [](const DeliveryRun& r) { return r.stage == 99; });
    for (auto& b : bags_) b.second -= seconds;   // le sac reste devant la porte un moment, puis il est rangé
    std::erase_if(bags_, [](const auto& b) { return b.second <= 0.0f; });
}

void LotScreen::advanceDrone(DeliveryRun& r, float seconds) {
    // Le drone suit la rue (r.path) à basse altitude, puis vole droit jusqu'au-dessus du point de dépose (devant le
    // grand portail, ou la porte), descend, lâche le colis (posé sur le terrain : à ranger au frigo), remonte et repart
    // par le même chemin.
    const glm::vec2 drop = view_->origin() + r.target;
    const glm::vec2 roadEnd = r.path.points.back();
    const float leg = glm::length(drop - roadEnd);
    const float total = r.path.length + leg;
    const auto place = [&](float s) {   // position en vol (altitude de croisière) à l'abscisse s du trajet
        s = std::clamp(s, 0.0f, total);
        glm::vec2 p, d;
        if (s <= r.path.length) {
            std::tie(p, d) = alongRoute(r.path, s);
        } else {
            d = leg > 1e-3f ? (drop - roadEnd) / leg : glm::vec2(0.0f, 1.0f);
            p = roadEnd + d * (s - r.path.length);
        }
        r.pos.x = p.x;
        r.pos.z = p.y;
        return d;
    };
    switch (r.stage) {
        case 10: {   // il arrive
            r.travelled += kDroneSpeed * seconds;
            const glm::vec2 d = place(r.travelled);
            r.heading = std::atan2(d.x, d.y);
            r.pos.y = kDroneCruise;
            if (r.travelled >= total) r.stage = 11;
            break;
        }
        case 11:     // il descend au-dessus du point de dépose
            r.pos.y = std::max(kDroneLow, r.pos.y - kDroneClimb * seconds);
            if (r.pos.y <= kDroneLow) {
                r.stage = 12;
                r.timer = 0.0f;
            }
            break;
        case 12:     // il lâche le colis, qui se pose sur le terrain
            r.timer += seconds;
            if (r.timer >= 0.8f && !r.order.value("_dropped", false)) {
                r.order["_dropped"] = true;
                dropParcel(r);
            }
            if (r.timer >= 1.6f) r.stage = 13;
            break;
        case 13:     // il remonte
            r.pos.y = std::min(kDroneCruise, r.pos.y + kDroneClimb * seconds);
            if (r.pos.y >= kDroneCruise) r.stage = 14;
            break;
        default: {   // il repart par le même chemin
            r.travelled -= kDroneSpeed * seconds;
            const glm::vec2 d = place(r.travelled);
            r.heading = std::atan2(-d.x, -d.y);
            if (r.travelled <= 0.0f) r.stage = 99;
            break;
        }
    }
}

void LotScreen::takeJob(const std::string& id) {
    applyForJob(id);
}

void LotScreen::closeActions() {
    if (actionFurniture_ < 0 && actionPerson_ < 0 && actionChoices_.empty()) return;
    actionPerson_ = -1;
    actionFurniture_ = -1;
    socialItems_.clear();
    socialTabs_.clear();
    if (model_) {
        model_.DirtyVariable("social_items");
        model_.DirtyVariable("social_tabs");
    }
    actionChoices_.clear();
    if (model_) model_.DirtyVariable("action_choices");
}

// ================================================================== revêtements, portes et fenêtres
void LotScreen::refreshFinishes() {
    finishChoices_.clear();
    const sim::Economy& eco = game_.economy();
    for (const auto& o : catalog_->openings) {
        finishChoices_.push_back({o.id, o.kind, i18n::trData("opening." + o.id + ".name", o.name), eco.format(o.price), "",
                                  o.id == (o.kind == "door" ? doorStyle_ : windowStyle_)});
    }
    for (const auto& p : catalog_->paints) {
        finishChoices_.push_back({p.id, "paint", i18n::trData("paint." + p.id + ".name", p.name), eco.format(p.price), p.hex, p.id == paintId_});
    }
    for (const auto& f : catalog_->floors) {
        finishChoices_.push_back({f.id, "floor", i18n::trData("floor." + f.id + ".name", f.name), eco.format(f.price), f.hex, f.id == floorId_});
    }
    if (model_) model_.DirtyVariable("finishes");
}

long long LotScreen::openingPrice(const build::WallSegment& wall) const {
    if (const auto* type = catalog_->opening(wall.style)) return type->price;
    return wall.opening == Opening::Door ? catalog_->door : catalog_->window;
}

std::vector<std::pair<build::Edge, int>> LotScreen::paintTargets() const {
    if (!hoverValid_) return {};
    const Edge e = nearestEdge(local_);
    if (!blueprint_.hasWall(e)) return {};
    // Côté visé : celui où se trouve la souris par rapport au mur.
    const int side = e.horizontal ? (local_.y < static_cast<float>(e.z) ? 0 : 1) : (local_.x < static_cast<float>(e.x) ? 0 : 1);
    std::vector<std::pair<Edge, int>> faces;
    if (SDL_GetModState() & SDL_KMOD_SHIFT) {
        // Maj : toutes les faces de la pièce de ce côté.
        const glm::ivec2 cell = e.horizontal ? glm::ivec2(e.x, side == 0 ? e.z - 1 : e.z) : glm::ivec2(side == 0 ? e.x - 1 : e.x, e.z);
        const auto map = blueprint_.roomMap();
        if (cell.x >= 0 && cell.y >= 0 && cell.x < blueprint_.width() && cell.y < blueprint_.depth()) {
            const int room = map[static_cast<size_t>(cell.y * blueprint_.width() + cell.x)];
            if (room >= 0) faces = blueprint_.roomWallSides(room);
        }
    }
    if (faces.empty()) faces.push_back({e, side});
    std::erase_if(faces, [&](const auto& f) { return blueprint_.wall(f.first)->paint[f.second] == paintId_; });
    return faces;
}

std::vector<glm::ivec2> LotScreen::floorTargets() const {
    if (!hoverValid_) return {};
    const glm::ivec2 cell{static_cast<int>(std::floor(local_.x)), static_cast<int>(std::floor(local_.y))};
    if (cell.x < 0 || cell.y < 0 || cell.x >= blueprint_.width() || cell.y >= blueprint_.depth()) return {};
    const auto map = blueprint_.roomMap();
    const int room = map[static_cast<size_t>(cell.y * blueprint_.width() + cell.x)];
    std::vector<glm::ivec2> cells;
    if (room < 0) return cells;  // revêtements dans les pièces seulement
    const bool single = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;  // Maj : une seule case
    for (int z = 0; z < blueprint_.depth(); ++z) {
        for (int x = 0; x < blueprint_.width(); ++x) {
            if (map[static_cast<size_t>(z * blueprint_.width() + x)] != room) continue;
            if (single && glm::ivec2(x, z) != cell) continue;
            if (blueprint_.floor(x, z) != floorId_) cells.push_back({x, z});
        }
    }
    return cells;
}

// ---------------------------------------------------------------- trajets en cours : sauvegarde et reprise
namespace {
nlohmann::json vecJson(glm::vec2 v) { return {v.x, v.y}; }
glm::vec2 vecFrom(const nlohmann::json& j) {
    return j.is_array() && j.size() == 2 ? glm::vec2(j[0].get<float>(), j[1].get<float>()) : glm::vec2(0.0f);
}
nlohmann::json routeJson(const world::RoadNetwork::Route& r) {
    nlohmann::json points = nlohmann::json::array();
    for (const glm::vec2 p : r.points) points.push_back(vecJson(p));
    return {{"found", r.found}, {"points", points}, {"length", r.length}};
}
world::RoadNetwork::Route routeFrom(const nlohmann::json& j) {
    world::RoadNetwork::Route r;
    r.found = j.value("found", false);
    for (const auto& p : j.value("points", nlohmann::json::array())) r.points.push_back(vecFrom(p));
    r.length = j.value("length", 0.0f);
    return r;
}
} // namespace

SkinnedModel* LotScreen::rideVehicle(const std::string& rideClass) {
    const sim::RideClass* ride = transport_.find(rideClass);
    if (!ride && !transport_.classes.empty()) ride = &transport_.classes.front();
    if (!ride) return taxiModel_.get();
    auto& model = rideVehicles_[ride->vehicle];
    if (!model) {
        const auto file = game_.root() / "assets" / "city" / "vehicules" / (ride->vehicle + ".glb");
        try {
            if (std::filesystem::exists(file)) model = std::make_unique<SkinnedModel>(game_.scene(), file);
        } catch (const std::exception& e) {
            AFL_WARN("Véhicule {} non chargé : {}", ride->vehicle, e.what());
        }
    }
    return model ? model.get() : taxiModel_.get();
}

SkinnedModel* LotScreen::familyCarModel(int index) {
    const auto cars = save_.value("cars", nlohmann::json::array());
    if (index < 0 || static_cast<size_t>(index) >= cars.size()) return nullptr;
    const std::string model = cars[static_cast<size_t>(index)].value("model", std::string());
    const sim::CarModel* type = householdTuning_.car(model);
    // Modèle de la voiture achetée (tools/blender/build_voitures.py) ; la moto : le scooter.
    const std::string file = type && type->category == "moto" ? std::string("scooter") : "voiture_" + model;
    return vehicleFile(file);
}

SkinnedModel* LotScreen::vehicleFile(const std::string& file) {
    auto& loaded = familyCarModels_[file];
    if (!loaded) {
        const auto path = game_.root() / "assets" / "city" / "vehicules" / (file + ".glb");
        try {
            if (std::filesystem::exists(path)) loaded = std::make_unique<SkinnedModel>(game_.scene(), path);
        } catch (const std::exception& e) {
            AFL_WARN("Voiture du foyer {} non chargée : {}", file, e.what());
        }
    }
    return loaded.get();
}

std::pair<glm::vec2, glm::vec2> LotScreen::parkingSpot(int slot) const { return parkingSpotAt(lot_, curbRoad_, slot); }

glm::vec2 LotScreen::curbOf(const world::Lot& lot) const {
    if (lot.id == lotId_) return curbRoad_;
    if (!lotRoads_ || !city_) return lot.center;
    const auto& roads = city_->neighborhood().roads;
    return lot.residential() ? lotRoads_->nearestRoadPoint(lot.center)
                             : lotRoads_->nearestRoadPoint(world::frontEntrance(lot, roads) + world::streetSide(lot, roads) * 2.0f);
}

namespace {
// Le long de la clôture d'une parcelle : sens de la rue (on y roule, la parcelle à droite) et demi-longueur de sa façade.
struct Frontage {
    glm::vec2 dir{0.0f, 1.0f};
    float half = 5.0f;
};
Frontage frontageOf(const world::Lot& lot, glm::vec2 curb) {
    const glm::vec2 out = glm::length(curb - lot.center) > 1e-3f ? glm::normalize(curb - lot.center) : glm::vec2(0.0f, 1.0f);
    glm::vec2 along{-out.y, out.x};
    if (glm::dot(glm::vec2(along.y, -along.x), -out) < 0.0f) along = -along;
    Frontage f;
    f.dir = -along;
    f.half = 0.5f * (std::abs(f.dir.x) * lot.size.x + std::abs(f.dir.y) * lot.size.y);
    return f;
}
constexpr float kParkLength = 5.5f;   // une place
constexpr float kParkEnd = 3.0f;      // marge au bout de la clôture
constexpr float kParkTaxi = 4.5f;     // l'arrêt des taxis (au milieu de la façade) reste libre
// Places d'un côté de l'arrêt des taxis.
int sideCapacity(const Frontage& f) {
    return std::max(0, static_cast<int>(std::floor((f.half - kParkEnd - kParkTaxi) / kParkLength)) + 1);
}
} // namespace

int LotScreen::parkingCapacity(const world::Lot& lot) const {
    // Sans garage, on se gare le long de sa propre clôture, des deux côtés de l'arrêt des taxis, jamais devant la parcelle
    // d'à côté (décision du joueur, 2 décembre 2026).
    return 2 * sideCapacity(frontageOf(lot, curbOf(lot))) + (lot.garage ? 1 : 0);
}

std::pair<glm::vec2, glm::vec2> LotScreen::parkingSpotAt(const world::Lot& lot, glm::vec2 curb, int slot) const {
    // Contre le trottoir, le long de la clôture de la parcelle : d'abord en aval de l'arrêt des taxis (en partant du bout
    // de la clôture), puis en amont ; une place de 5,5 m par voiture.
    const Frontage f = frontageOf(lot, curb);
    const int side = std::max(1, sideCapacity(f));
    slot = std::max(0, slot);
    const float offset = slot < side ? f.half - kParkEnd - kParkLength * static_cast<float>(slot)
                                     : -(f.half - kParkEnd - kParkLength * static_cast<float>(slot - side));
    glm::vec2 road = curb + f.dir * offset;
    if (lotRoads_) road = lotRoads_->nearestRoadPoint(road);
    // Contre le trottoir : 0,9 m plus près du bord que la voie des taxis (la carrosserie est dessinée à kTaxiLane de ce
    // point, comme une voiture en route : elle démarre sans sauter de côté).
    return {road + glm::vec2(-f.dir.y, f.dir.x) * 0.9f, f.dir};
}

glm::mat4 LotScreen::parkedCarPose(int slot) const { return parkedCarPoseAt(lot_, curbRoad_, slot); }

glm::mat4 LotScreen::parkedCarPoseAt(const world::Lot& lot, glm::vec2 curb, int slot) const {
    // Maison à garage : la première voiture y est rangée, les suivantes devant (places décalées d'une).
    if (lot.garage) {
        if (slot == 0) {
            const glm::vec3 g = *lot.garage;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(lot.center.x + g.x, 0.03f, lot.center.y + g.y));
            return glm::rotate(m, glm::radians(g.z), glm::vec3(0.0f, 1.0f, 0.0f));
        }
        --slot;
    }
    // Dans la parcelle (allée, cour) : plus jamais sur la chaussée.
    if (const auto& spots = lotSpots(lot); slot >= 0 && static_cast<size_t>(slot) < spots.size()) {
        const glm::vec3 s = spots[static_cast<size_t>(slot)];
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(s.x, 0.03f, s.y));
        return glm::rotate(m, s.z, glm::vec3(0.0f, 1.0f, 0.0f));
    }
    const auto [road, dir] = parkingSpotAt(lot, curb, slot);
    const glm::vec2 p = road + glm::vec2(-dir.y, dir.x) * kTaxiLane;
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
    return glm::rotate(m, std::atan2(-dir.x, -dir.y), glm::vec3(0.0f, 1.0f, 0.0f));
}

const std::vector<glm::vec3>& LotScreen::lotSpots(const world::Lot& lot) const {
    static const std::vector<glm::vec3> kNone;
    if (!city_) return kNone;
    const auto& lots = city_->neighborhood().lots;
    for (size_t i = 0; i < lots.size(); ++i) {
        if (lots[i].id == lot.id) return city_->parking(static_cast<int>(i));
    }
    return kNone;
}

glm::vec2 LotScreen::spotMouth(const glm::mat4& spot) const {
    // Nez vers la parcelle : la rue est derrière la voiture (axe -Z du modèle tourné).
    const glm::vec2 p{spot[3].x, spot[3].z};
    const glm::vec2 out = glm::normalize(glm::vec2(spot[2][0], spot[2][2]));
    return lotRoads_ ? lotRoads_->nearestRoadPoint(p + out * 6.0f) : p + out * 6.0f;
}

int LotScreen::parkedSlot(int index) const {
    const auto cars = save_.value("cars", nlohmann::json::array());
    int slot = 0;
    for (size_t i = 0; i < cars.size(); ++i) {
        if (sim::carLocation(save_, i) != lotId_) continue;
        if (static_cast<int>(i) == index) return slot;
        ++slot;
    }
    return -1;
}

int LotScreen::parkedCarUnder(glm::vec3 from, glm::vec3 dir) {
    // Rayon de la souris contre la boîte englobante de chaque voiture garée ici (dans son repère).
    int best = -1;
    float nearest = 1e9f;
    const auto cars = save_.value("cars", nlohmann::json::array());
    for (size_t i = 0; i < cars.size(); ++i) {
        const int slot = parkedSlot(static_cast<int>(i));
        SkinnedModel* model = slot >= 0 ? familyCarModel(static_cast<int>(i)) : nullptr;
        if (!model) continue;
        const glm::mat4 inverse = glm::inverse(parkedCarPose(slot));
        const glm::vec3 o = glm::vec3(inverse * glm::vec4(from, 1.0f));
        const glm::vec3 d = glm::vec3(inverse * glm::vec4(dir, 0.0f));
        const glm::vec3 lo = model->boundsMin(), hi = model->boundsMax();
        float t0 = 0.0f, t1 = 1e9f;
        bool hit = true;
        for (int a = 0; a < 3 && hit; ++a) {
            if (std::abs(d[a]) < 1e-6f) {
                hit = o[a] >= lo[a] && o[a] <= hi[a];
                continue;
            }
            float ta = (lo[a] - o[a]) / d[a], tb = (hi[a] - o[a]) / d[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            hit = t0 <= t1;
        }
        if (hit && t0 < nearest) nearest = t0, best = static_cast<int>(i);
    }
    return best;
}

std::vector<Stage3D::Prop> LotScreen::parkedCarProps() {
    std::vector<Stage3D::Prop> out;
    const auto cars = save_.value("cars", nlohmann::json::array());
    for (size_t i = 0; i < cars.size(); ++i) {
        const int index = static_cast<int>(i);
        // Celle qui roule (course, trajet du travail) est dessinée en route, pas à sa place.
        if (taxiRide_ && taxiRide_->ownCar == index) continue;
        if (std::ranges::any_of(commutes_, [&](const Commute& c) { return c.ownCar == index; })) continue;
        const int slot = parkedSlot(index);
        if (slot < 0) continue;
        if (SkinnedModel* model = familyCarModel(index)) out.push_back({nullptr, parkedCarPose(slot), glm::vec4(1.0f), model});
    }
    // (Les voitures des habitants et les Cab de la ville : LotScreen::cityVehicleProps, de vrais trajets.)
    return out;
}

glm::mat4 LotScreen::freeParking(const world::Lot& lot, std::vector<glm::vec2>& taken, bool& garageTaken) const {
    const auto pose = [](glm::vec2 road, glm::vec2 dir) {
        const glm::vec2 p = road + glm::vec2(-dir.y, dir.x) * kTaxiLane;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.03f, p.y));
        return glm::rotate(m, std::atan2(-dir.x, -dir.y), glm::vec3(0.0f, 1.0f, 0.0f));
    };
    const auto isFree = [&](glm::vec2 p) {
        return std::ranges::none_of(taken, [&](glm::vec2 q) { return glm::distance(p, q) < kParkLength - 0.3f; });
    };
    // 1. Son garage (une maison qui en a un).
    if (lot.garage && !garageTaken) {
        garageTaken = true;
        const glm::mat4 m = parkedCarPoseAt(lot, curbOf(lot), 0);
        taken.emplace_back(m[3].x, m[3].z);
        return m;
    }
    const glm::vec2 curb = curbOf(lot);
    const Frontage f = frontageOf(lot, curb);
    const glm::vec2 inward = glm::length(lot.center - curb) > 1e-3f ? glm::normalize(lot.center - curb) : glm::vec2(0.0f, -1.0f);
    const auto spotPose = [](glm::vec3 s) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(s.x, 0.03f, s.y));
        return glm::rotate(m, s.z, glm::vec3(0.0f, 1.0f, 0.0f));
    };
    // 2. Dans la parcelle : l'allée, la cour (décision du joueur, 2 décembre 2026 : jamais sur la chaussée).
    for (const glm::vec3& s : lotSpots(lot)) {
        if (!isFree({s.x, s.y})) continue;
        taken.emplace_back(s.x, s.y);
        return spotPose(s);
    }
    // 3. Parcelle pleine, ou sans place (immeuble, lieu bâti jusqu'à la clôture) : le parking du lieu public le plus proche.
    if (city_) {
        const auto& all = city_->neighborhood().lots;
        std::vector<std::pair<float, glm::vec3>> near;
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].residential() || all[i].id == lot.id) continue;
            for (const glm::vec3& s : city_->parking(static_cast<int>(i))) near.emplace_back(glm::distance(glm::vec2(s.x, s.y), lot.center), s);
        }
        std::ranges::sort(near, {}, &std::pair<float, glm::vec3>::first);
        for (const auto& [d, s] : near) {
            if (!isFree({s.x, s.y})) continue;
            taken.emplace_back(s.x, s.y);
            return spotPose(s);
        }
    }
    // 4. Toute la ville pleine (jamais vu) : le long de sa clôture, comme avant.
    const int own = 2 * sideCapacity(f);
    for (int slot = 0; slot < own; ++slot) {
        const auto [road, dir] = parkingSpotAt(lot, curb, slot);
        const glm::mat4 m = pose(road, dir);
        const glm::vec2 p{m[3].x, m[3].z};
        if (!isFree(p)) continue;
        taken.push_back(p);
        return m;
    }
    // 3. Lieu très fréquenté : plus loin dans la même rue, de part et d'autre, jamais devant une maison (une parcelle
    //    habitée), ni dans un carrefour (le point s'écarte de la rue), ni sur une autre voiture.
    static const std::vector<world::Lot> kNoLots;
    const std::vector<world::Lot>& lots = city_ ? city_->neighborhood().lots : kNoLots;
    for (int step = 0; step < 120; ++step) {
        for (const float side : {1.0f, -1.0f}) {
            const float offset = side * (f.half + kParkEnd + kParkLength * static_cast<float>(step));
            const glm::vec2 wanted = curb + f.dir * offset;
            glm::vec2 road = lotRoads_ ? lotRoads_->nearestRoadPoint(wanted) : wanted;
            if (glm::distance(road, wanted) > 1.5f) continue;   // carrefour, virage, bout de rue
            road += glm::vec2(-f.dir.y, f.dir.x) * 0.9f;
            const glm::mat4 m = pose(road, f.dir);
            const glm::vec2 p{m[3].x, m[3].z};
            const glm::vec2 probe = wanted + inward * 8.0f;   // ce qu'il y a derrière le trottoir
            const bool beforeHome = std::ranges::any_of(lots, [&](const world::Lot& other) {
                return other.id != lot.id && other.residential() && other.contains(probe);
            });
            if (beforeHome || !isFree(p)) continue;
            taken.push_back(p);
            return m;
        }
    }
    // Rue entièrement prise (jamais vu) : la place la plus proche le long de sa clôture, même voisine d'une autre voiture.
    const auto [road, dir] = parkingSpotAt(lot, curb, 0);
    return pose(road, dir);
}

void LotScreen::storeLive() {
    if (!live_) return;
    live_->store();
    storeTrips();
    // Bourse : les dépenses pas encore comptées le sont avant d'écrire la partie (sinon elles le seraient au rechargement).
    if (time_) sim::updatePrices(save_, stockTuning_, time_->clock().totalMinutes() / 60, time_->daysPerMonth());
    if (time_) sim::updateBlink(save_, blinkTuning_, time_->clock().totalMinutes() / 60, time_->daysPerMonth());
}

void LotScreen::storeTrips() {
    nlohmann::json trips = nlohmann::json::object();
    // Travail et école : le trajet tel qu'il est (taxi qui arrive, qui attend, qui repart) ; monté ou pas.
    nlohmann::json commutes = nlohmann::json::array();
    for (const Commute& c : commutes_) {
        if (c.stage == Commute::Stage::Leaving && c.timer > 1e8f) continue;   // parti à pied : plus rien à reprendre
        const bool aboard = !c.homeward && (c.stage == Commute::Stage::Leaving ||
                                            (c.stage == Commute::Stage::Boarding && c.timer >= kBoardSeconds * 0.5f));
        commutes.push_back({{"uid", c.uid}, {"name", c.name}, {"homeward", c.homeward}, {"taxi", c.taxi}, {"school", c.school}, {"home", c.toHome},
                            {"stage", static_cast<int>(c.stage)}, {"path", routeJson(c.path)}, {"travelled", c.travelled},
                            {"timer", c.timer}, {"price", c.price}, {"curb", vecJson(c.curbLot)}, {"aboard", aboard}, {"car", c.ownCar}});
    }
    if (!commutes.empty()) trips["commutes"] = commutes;
    // Course Cab commandée : la voiture, les passagers (à leur place au trottoir, ou montés), le prix déjà fixé.
    if (taxiRide_) {
        const TaxiRide& r = *taxiRide_;
        nlohmann::json spots = nlohmann::json::array();
        for (const glm::vec2 s : r.spots) spots.push_back(vecJson(s));
        trips["cab"] = {{"stage", static_cast<int>(r.stage)}, {"to", r.to}, {"riders", r.riders}, {"spots", spots}, {"payer", r.payer},
                        {"class", r.rideClass}, {"transaction", r.transactionId}, {"car", r.ownCar},
                        {"quote", {{"km", r.quote.km}, {"minutes", r.quote.minutes}, {"vehicles", r.quote.vehicles}, {"price", r.quote.price}}},
                        {"path", routeJson(r.path)}, {"travelled", r.travelled}, {"timer", r.timer}, {"waited", r.waited}, {"arrived", r.arrived},
                        {"aboard", r.stage == TaxiRide::Stage::Leaving || (r.stage == TaxiRide::Stage::Boarding && r.timer >= kBoardSeconds * 0.5f)}};
    }
    // Promenade vers un lieu : on y entre en arrivant (le pas restant est dans la file du marcheur, LiveMode::store).
    if (footTrip_) trips["walk"] = {{"uid", footTrip_->uid}, {"lot", footTrip_->lot}, {"step", vecJson(footTrip_->step)}};
    // Livraisons dont le colis n'est pas encore posé : la commande repart (le colis posé, elle est déjà livrée).
    nlohmann::json deliveries = nlohmann::json::array();
    for (const DeliveryRun& d : deliveryRuns_) {
        if (!d.order.value("_dropped", false)) deliveries.push_back(d.order);
    }
    if (!deliveries.empty()) trips["deliveries"] = deliveries;
    if (trips.empty()) {
        if (save_.contains("trips") && save_["trips"].is_object()) save_["trips"].erase(lotId_);
    } else {
        save_["trips"][lotId_] = std::move(trips);
    }
}

void LotScreen::restoreTrips() {
    if (!live_ || !save_.contains("trips") || !save_["trips"].is_object() || !save_["trips"].contains(lotId_)) return;
    const nlohmann::json trips = save_["trips"][lotId_];
    const auto needsOf = [&](const std::string& uid, bool school) {
        for (const auto& m : save_["sims"]) {
            if (m.value("uid", std::string()) == uid) return school ? schoolNeeds(m) : workNeeds(m);
        }
        return sim::NeedRates{};
    };
    for (const auto& j : trips.value("commutes", nlohmann::json::array())) {
        Commute c;
        c.uid = j.value("uid", std::string());
        c.name = j.value("name", std::string());
        c.homeward = j.value("homeward", false);
        c.taxi = j.value("taxi", false);
        c.school = j.value("school", false);
        c.toHome = j.value("home", false);
        c.stage = static_cast<Commute::Stage>(std::clamp(j.value("stage", 0), 0, 3));
        c.path = routeFrom(j.value("path", nlohmann::json::object()));
        c.travelled = j.value("travelled", 0.0f);
        c.timer = j.value("timer", 0.0f);
        c.price = j.value("price", 0LL);
        c.curbLot = vecFrom(j.value("curb", nlohmann::json()));
        c.ownCar = j.value("car", -1);
        if (c.ownCar >= 0) c.vehicle = familyCarModel(c.ownCar);
        if (c.ownCar >= 0 && !c.vehicle) c.ownCar = -1;   // voiture vendue entre-temps : un taxi la remplace
        if (c.taxi && c.path.points.size() < 2) continue;   // trajet illisible : la journée suit son cours sans lui
        // Le personnage reprend sa place : en route vers le trottoir (tenue d'école comprise), puis, s'il était déjà
        // monté (ou en taxi pour rentrer), parti.
        if (c.toHome && j.value("aboard", false)) {   // déjà monté pour rentrer : il est chez lui
            arriveHome(c.uid, false);
            continue;
        }
        const std::string purpose = c.toHome ? "home" : c.school ? "school" : "work";
        if (!live_->isAway(c.uid) && !c.homeward) live_->leaveHome(c.uid, c.curbLot, purpose);
        // Retour : encore dans le taxi tant qu'il roule vers la maison ; déposé (taxi qui attend ou repart), il est déjà
        // rentré à pied et le mode vie l'a repris tel qu'il était.
        const bool riding = c.homeward ? c.stage == Commute::Stage::Approach : j.value("aboard", false);
        if (riding) live_->setAway(c.uid, needsOf(c.uid, c.school), purpose);
        commutes_.push_back(std::move(c));
    }
    if (const auto cab = trips.find("cab"); cab != trips.end() && cab->is_object()) {
        TaxiRide r;
        r.stage = static_cast<TaxiRide::Stage>(std::clamp(cab->value("stage", 0), 0, 2));
        r.to = cab->value("to", -1);
        r.riders = cab->value("riders", std::vector<std::string>{});
        for (const auto& s : cab->value("spots", nlohmann::json::array())) r.spots.push_back(vecFrom(s));
        r.payer = cab->value("payer", std::string());
        r.rideClass = cab->value("class", std::string());
        r.transactionId = cab->value("transaction", std::string());
        const auto q = cab->value("quote", nlohmann::json::object());
        r.quote = {q.value("km", 0.0), q.value("minutes", 0), q.value("vehicles", 1), q.value("price", 0LL)};
        r.path = routeFrom(cab->value("path", nlohmann::json::object()));
        r.travelled = cab->value("travelled", 0.0f);
        r.timer = cab->value("timer", 0.0f);
        r.waited = cab->value("waited", 0.0f);
        r.arrived = cab->value("arrived", false);
        r.ownCar = cab->value("car", -1);
        r.vehicle = r.ownCar >= 0 ? familyCarModel(r.ownCar) : rideVehicle(r.rideClass);
        if (!r.vehicle) r.vehicle = rideVehicle(r.rideClass);
        if (r.path.points.size() >= 2 && !r.riders.empty()) {
            const bool aboard = cab->value("aboard", false);
            for (size_t k = 0; k < r.riders.size(); ++k) {
                live_->leaveHome(r.riders[k], k < r.spots.size() ? r.spots[k] : curbLot_, "outing");
                if (aboard) live_->setAway(r.riders[k], {}, "outing");
            }
            taxiRide_ = std::move(r);
        }
    }
    if (const auto walk = trips.find("walk"); walk != trips.end() && walk->is_object()) {
        footTrip_ = FootTrip{walk->value("uid", std::string()), walk->value("lot", -1), vecFrom(walk->value("step", nlohmann::json()))};
    }
    for (const auto& order : trips.value("deliveries", nlohmann::json::array())) startDelivery(order);
    AFL_INFO("Trajets repris sur {} : {} trajet(s) du travail ou de l'école, course Cab {}, promenade {}, {} livraison(s)", lotId_,
             commutes_.size(), taxiRide_ ? "oui" : "non", footTrip_ ? "oui" : "non", deliveryRuns_.size());
}

} // namespace afl::game
