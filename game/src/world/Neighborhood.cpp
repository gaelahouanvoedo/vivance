#include "Neighborhood.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::world {
namespace {

std::vector<glm::vec2> parsePoints(const std::string& text) {
    std::vector<glm::vec2> points;
    std::istringstream in(text);
    for (std::string pair; in >> pair;) {
        const auto comma = pair.find(',');
        if (comma == std::string::npos) continue;
        points.emplace_back(std::stof(pair.substr(0, comma)), std::stof(pair.substr(comma + 1)));
    }
    return points;
}

glm::vec4 color(const pugi::xml_node& node, const char* name, const char* fallback) {
    return colorFromHex(node.attribute(name).as_string(fallback));
}

} // namespace

glm::vec4 colorFromHex(const std::string& hex) {
    if (hex.size() != 7 || hex[0] != '#') return glm::vec4(1.0f, 0.0f, 1.0f, 1.0f);  // magenta : erreur visible
    auto channel = [&](size_t i) {
        const float c = static_cast<float>(std::stoi(hex.substr(i, 2), nullptr, 16)) / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    return {channel(1), channel(3), channel(5), 1.0f};
}

const Lot* Neighborhood::lot(const std::string& lotId) const {
    const auto it = std::ranges::find(lots, lotId, &Lot::id);
    return it != lots.end() ? &*it : nullptr;
}

std::vector<Neighborhood> Neighborhood::loadAll(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    std::vector<Neighborhood> result;
    for (auto node : doc.child("Neighborhoods").children("Neighborhood")) {
        Neighborhood n;
        n.id = node.attribute("id").as_string();
        n.name = node.attribute("name").as_string();
        n.description = node.attribute("description").as_string();
        n.size = {node.attribute("width").as_float(150.0f), node.attribute("depth").as_float(110.0f)};
        n.ground = color(node, "ground", "#BFDFA4");
        n.groundEdge = color(node, "ground_edge", "#A9D190");
        n.realScale = node.attribute("real_scale").as_float(20.0f);
        if (const auto cam = node.child("Camera")) {
            n.camera.distance = cam.attribute("distance").as_float(n.camera.distance);
            n.camera.pitch = cam.attribute("pitch").as_float(n.camera.pitch);
            n.camera.yaw = cam.attribute("yaw").as_float(n.camera.yaw);
            n.camera.target = {cam.attribute("target_x").as_float(0.0f), cam.attribute("target_z").as_float(4.0f)};
        }
        if (const auto sea = node.child("Sea")) {
            n.seaX = sea.attribute("x").as_float();
            n.sea = color(sea, "color", "#8EC9E8");
        }
        const auto decor = node.child("Decor");
        n.seed = decor.attribute("seed").as_uint(1);
        if (const auto forest = decor.child("Forest")) {
            n.forestMargin = forest.attribute("margin").as_float(120.0f);
            n.forestCount = forest.attribute("count").as_int(800);
            n.forestGround = color(forest, "color", "#AFD596");
        }
        for (auto m : decor.children("Model")) {
            n.decorModels.push_back({std::filesystem::path(std::u8string(
                                         reinterpret_cast<const char8_t*>(m.attribute("file").as_string()))),
                                     m.attribute("replaces").as_string(), m.attribute("outline").as_bool(true)});
        }
        for (auto r : decor.children("Road")) {
            n.roads.push_back({parsePoints(r.attribute("points").as_string()), r.attribute("width").as_float(6.0f),
                               color(r, "color", "#EFE6D8"), color(r, "edge", "#D9CCB9")});
        }
        for (auto r : decor.children("River")) {
            n.rivers.push_back({parsePoints(r.attribute("points").as_string()), r.attribute("width").as_float(8.0f),
                                color(r, "color", "#9CCBE8"), color(r, "bank", "#E9DDB4")});
        }
        for (auto b : decor.children("Bridge")) {
            n.bridges.push_back({{b.attribute("x").as_float(), b.attribute("z").as_float()},
                                 {b.attribute("w").as_float(6.0f), b.attribute("d").as_float(10.0f)},
                                 color(b, "color", "#E3C9A6")});
        }
        for (auto p : decor.children("Park")) {
            n.parks.push_back({{p.attribute("x").as_float(), p.attribute("z").as_float()},
                               {p.attribute("w").as_float(20.0f), p.attribute("d").as_float(20.0f)},
                               color(p, "color", "#A8D68E")});
            if (p.attribute("pond_radius").as_float() > 0.0f) {
                n.ponds.push_back({{p.attribute("pond_x").as_float(), p.attribute("pond_z").as_float()},
                                   p.attribute("pond_radius").as_float(), color(p, "pond", "#9CCBE8")});
            }
        }
        for (auto t : decor.children("Trees")) {
            n.trees.push_back({{t.attribute("x").as_float(), t.attribute("z").as_float()},
                               {t.attribute("w").as_float(), t.attribute("d").as_float()}, t.attribute("count").as_int()});
        }
        for (auto l : node.children("Lot")) {
            Lot lot;
            lot.id = l.attribute("id").as_string();
            lot.kind = l.attribute("kind").as_string(l.child("House") || l.child("Building") ? "home" : "land");
            lot.icon = l.attribute("icon").as_string();
            lot.name = l.attribute("name").as_string();
            lot.description = l.attribute("description").as_string();
            lot.hours = l.attribute("hours").as_string();
            lot.entry = l.attribute("entry").as_string();
            lot.activities = l.attribute("activities").as_string();
            if (const auto m = l.child("Model")) {
                lot.model = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(m.attribute("file").as_string())));
            }
            for (auto f : l.children("Feature")) {
                lot.features.push_back({f.attribute("type").as_string(), f.attribute("count").as_int(0)});
            }
            lot.center = {l.attribute("x").as_float(), l.attribute("z").as_float()};
            lot.size = {l.attribute("w").as_float(16.0f), l.attribute("d").as_float(20.0f)};
            lot.price = l.attribute("price").as_llong();
            lot.investment = l.attribute("investment").as_bool(false);
            lot.rent = l.attribute("rent").as_llong();
            lot.bedrooms = l.attribute("bedrooms").as_int();
            lot.bathrooms = l.attribute("bathrooms").as_int();
            lot.area = l.attribute("area").as_int();
            lot.plan = l.attribute("plan").as_string();
            lot.houseModel = l.attribute("house_model").as_string();
            if (const std::string g = l.attribute("garage").as_string(); !g.empty()) {
                glm::vec3 v{0.0f};
                std::istringstream in(g);
                char comma = 0;
                in >> v.x >> comma >> v.y >> comma >> v.z;
                if (in) lot.garage = v;
            }
            for (auto u : l.children("Unit")) {
                RentalUnit unit{u.attribute("id").as_string(), u.attribute("name").as_string()};
                unit.level = u.attribute("level").as_int(0);
                // cells="x0,z0,x1,z1" ; plusieurs zones séparées par « ; ».
                std::istringstream zones(u.attribute("cells").as_string());
                for (std::string zone; std::getline(zones, zone, ';');) {
                    glm::ivec4 r{0};
                    if (std::sscanf(zone.c_str(), "%d,%d,%d,%d", &r.x, &r.y, &r.z, &r.w) == 4) unit.rects.push_back(r);
                }
                unit.rent = u.attribute("rent").as_llong();
                unit.taken = u.attribute("taken").as_bool();
                lot.units.push_back(std::move(unit));
            }
            for (auto h : l.children()) {
                const std::string tag = h.name();
                if (tag != "Building" && tag != "House") continue;
                HouseShape shape{h.attribute("w").as_float(8.0f), h.attribute("d").as_float(8.0f),
                                 std::max(1, h.attribute("floors").as_int(1)), color(h, "wall", "#F3E6CF"),
                                 color(h, "roof", "#9A7BB8"), std::string(h.attribute("roof_type").as_string("gable")) != "flat",
                                 {h.attribute("offset_x").as_float(), h.attribute("offset_z").as_float()}};
                if (!lot.house) lot.house = shape;
                else lot.annexes.push_back(shape);
            }
            n.lots.push_back(std::move(lot));
        }
        AFL_INFO("Quartier {} : {} parcelles", n.name, n.lots.size());
        result.push_back(std::move(n));
    }
    if (result.empty()) fail("Aucun quartier dans " + file.string());
    return result;
}

glm::vec2 streetSide(const Lot& lot, const std::vector<Polyline>& roads) {
    auto toPolyline = [](glm::vec2 p, const std::vector<glm::vec2>& pts) {
        float best = 1e9f;
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const glm::vec2 d = pts[i + 1] - pts[i];
            const float len2 = std::max(d.x * d.x + d.y * d.y, 1e-6f);
            const float t = std::clamp(((p.x - pts[i].x) * d.x + (p.y - pts[i].y) * d.y) / len2, 0.0f, 1.0f);
            const glm::vec2 q = pts[i] + d * t;
            best = std::min(best, std::hypot(p.x - q.x, p.y - q.y));
        }
        return best;
    };
    float best = 1e9f;
    glm::vec2 side{0.0f, 1.0f};
    for (const glm::vec2 d : {glm::vec2(0.0f, 1.0f), glm::vec2(0.0f, -1.0f), glm::vec2(1.0f, 0.0f), glm::vec2(-1.0f, 0.0f)}) {
        const glm::vec2 p = lot.center + d * (lot.size * 0.5f + glm::vec2(2.0f));
        float dist = 1e9f;
        for (const Polyline& r : roads) dist = std::min(dist, toPolyline(p, r.points) - r.width * 0.5f);
        if (dist < best) {
            best = dist;
            side = d;
        }
    }
    return side;
}

glm::vec2 frontEntrance(const Lot& lot, const std::vector<Polyline>& roads) {
    return lot.center + streetSide(lot, roads) * lot.size * 0.5f;
}

} // namespace afl::game::world
