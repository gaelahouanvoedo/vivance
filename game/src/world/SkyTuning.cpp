#include "world/SkyTuning.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/geometric.hpp>
#include <pugixml.hpp>

#include "world/Neighborhood.hpp"

namespace afl::game::world {

namespace {

glm::vec3 rgb(const pugi::xml_node& node, const char* name, const char* fallback) {
    return glm::vec3(colorFromHex(node.attribute(name).as_string(fallback)));
}

constexpr float kDeg = std::numbers::pi_v<float> / 180.0f;

// Direction d'un astre (X est, Y haut, Z sud) depuis la latitude, sa déclinaison et son angle horaire (degrés).
glm::vec3 celestial(float latitude, float declination, float hourAngle) {
    const float phi = latitude * kDeg, dec = declination * kDeg, h = hourAngle * kDeg;
    const float east = -std::cos(dec) * std::sin(h);
    const float north = std::cos(phi) * std::sin(dec) - std::sin(phi) * std::cos(dec) * std::cos(h);
    const float up = std::sin(phi) * std::sin(dec) + std::cos(phi) * std::cos(dec) * std::cos(h);
    return glm::normalize(glm::vec3(east, up, -north));
}

} // namespace

SkyTuning SkyTuning::load(const std::filesystem::path& file) {
    SkyTuning out;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return out;
    const pugi::xml_node root = doc.child("Sky");
    if (const auto sun = root.child("Sun")) {
        out.latitude = sun.attribute("latitude").as_float(out.latitude);
        out.axialTilt = sun.attribute("axial_tilt").as_float(out.axialTilt);
        out.sunDisc = sun.attribute("disc_size").as_float(out.sunDisc);
    }
    if (const auto moon = root.child("Moon")) out.moonCycleDays = std::max(1.0f, moon.attribute("cycle_days").as_float(out.moonCycleDays));
    if (const auto stars = root.child("Stars")) {
        out.starsFadeIn = stars.attribute("fade_in").as_float(out.starsFadeIn);
        out.starsFadeOut = stars.attribute("fade_out").as_float(out.starsFadeOut);
    }
    if (const auto clouds = root.child("Clouds")) {
        out.cloudCoverage = clouds.attribute("coverage").as_float(out.cloudCoverage);
        out.cloudSpeed = clouds.attribute("speed").as_float(out.cloudSpeed);
        out.cloudColor = rgb(clouds, "color", "#FFFFFF");
    }
    for (const auto key : root.children("Key")) {
        out.keys.push_back({key.attribute("hour").as_float(), rgb(key, "sky_top", "#8EC6EE"), rgb(key, "horizon", "#DDF0FA")});
    }
    std::ranges::sort(out.keys, {}, &Key::hour);
    return out;
}

SkyTuning::Look SkyTuning::at(double hour, float dayOfYear, double gameDay) const {
    Look look;
    const float h = static_cast<float>(std::fmod(std::fmod(hour, 24.0) + 24.0, 24.0));
    // Couleurs : interpolation entre les clés horaires (la dernière rejoint la première après minuit).
    if (!keys.empty()) {
        const Key* a = &keys.back();
        const Key* b = &keys.front();
        float span = keys.front().hour + 24.0f - keys.back().hour;
        float t = (h >= keys.back().hour ? h - keys.back().hour : h + 24.0f - keys.back().hour) / std::max(span, 1e-3f);
        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            if (h >= keys[i].hour && h < keys[i + 1].hour) {
                a = &keys[i];
                b = &keys[i + 1];
                t = (h - a->hour) / std::max(b->hour - a->hour, 1e-3f);
                break;
            }
        }
        look.skyTop = glm::mix(a->skyTop, b->skyTop, t);
        look.horizon = glm::mix(a->horizon, b->horizon, t);
    }
    // Soleil : déclinaison selon le jour de l'année, angle horaire de 15° par heure depuis midi solaire.
    const float declination = axialTilt * std::sin(2.0f * std::numbers::pi_v<float> * (dayOfYear - 81.0f) / 365.0f);
    look.sunDirection = celestial(latitude, declination, (h - 12.5f) * 15.0f);
    // Lune : son retard sur le soleil suit la phase (pleine lune : à l'opposé du soleil, levée au coucher).
    look.moonPhase = static_cast<float>(std::fmod(gameDay / moonCycleDays, 1.0));
    look.moonDirection = celestial(latitude, 0.0f, (h - 12.5f - look.moonPhase * 24.0f) * 15.0f);
    // Étoiles : apparaissent en une heure jusqu'à fade_in le soir, s'effacent en une heure jusqu'à fade_out le matin.
    look.stars = h >= 12.0f ? std::clamp(h - (starsFadeIn - 1.0f), 0.0f, 1.0f) : std::clamp(starsFadeOut - h, 0.0f, 1.0f);
    look.coverage = cloudCoverage;
    look.cloudColor = cloudColor;
    // Lumière principale : le soleil jusqu'à la fin du crépuscule (11° sous l'horizon : la lumière dorée du soir vient
    // encore de son côté), sinon la lune ; jamais plus bas que 8° : longues ombres dorées au couchant, le ciel
    // (harmoniques sphériques) éclaire le reste.
    glm::vec3 light = look.sunDirection.y > -0.2f ? look.sunDirection
                      : look.moonDirection.y > 0.0f ? look.moonDirection : glm::vec3(0.3f, 0.8f, 0.5f);
    const float minUp = std::sin(8.0f * kDeg);
    if (light.y < minUp) {
        const glm::vec3 flat = glm::normalize(glm::vec3(light.x, 0.0f, light.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        light = glm::normalize(flat * std::cos(8.0f * kDeg) + glm::vec3(0.0f, minUp, 0.0f));
    }
    look.lightDirection = light;
    return look;
}

SkyPass::State SkyTuning::state(const Look& look, const Weather& w) const {
    SkyPass::State s{};
    const float flash = std::clamp(w.flash, 0.0f, 1.0f);
    const glm::vec3 lift(1.0f + 1.5f * flash);
    s.up.w = std::clamp(std::max(look.coverage, w.clouds), 0.0f, 1.0f);
    s.forward.w = look.stars * (1.0f - 0.75f * std::clamp(w.clouds, 0.0f, 1.0f));
    if (flash > 0.01f) s.forward.w = -flash;  // éclair : dessiné par sky.frag (pas d'étoiles sous l'orage)
    s.top = glm::vec4(look.skyTop * lift, std::clamp(w.haze, 0.0f, 1.0f));
    s.horizon = glm::vec4(look.horizon * lift, std::clamp(w.overcast, 0.0f, 1.0f));
    s.sun = glm::vec4(look.sunDirection, sunDisc * 0.5f * kDeg);
    s.moon = glm::vec4(look.moonDirection, look.moonPhase);
    // Nuages : blancs le jour, dorés au lever et au coucher, de la couleur du ciel nocturne la nuit.
    glm::vec3 cloud = glm::mix(look.skyTop * 0.9f + glm::vec3(0.04f), look.cloudColor, std::clamp(w.day, 0.0f, 1.0f));
    cloud = glm::mix(cloud, cloud * glm::vec3(1.08f, 0.84f, 0.7f), std::clamp(w.golden, 0.0f, 1.0f));
    s.cloud = glm::vec4(cloud * lift, cloudSpeed * w.wind);
    return s;
}

} // namespace afl::game::world
