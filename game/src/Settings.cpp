#include "Settings.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "afl/core/Log.hpp"

namespace afl::game {
namespace {

std::string oneOf(const std::string& value, std::initializer_list<const char*> allowed, const char* fallback) {
    for (const char* a : allowed) {
        if (value == a) return value;
    }
    return fallback;
}

} // namespace

namespace {

// Préréglages : chacun change vraiment le coût du rendu (échelle de la scène, taille des cartes d'ombre, ombres des
// lampes, occlusion ambiante, anti-crénelage) et les effets.
struct Preset {
    const char* id;
    int scale;
    bool dynamic;
    const char* shadows;
    bool ao;
    const char* aa;
    bool dof;
    bool blur;
    int fps;
};
constexpr Preset kPresets[] = {{"low", 75, true, "low", true, "fxaa", false, false, 60},
                               {"medium", 100, false, "medium", true, "taa", false, false, 60},
                               {"high", 100, false, "high", true, "taa", true, false, 60},
                               {"very_high", 100, false, "ultra", true, "taa", true, true, 144}};

const Preset* presetOf(const std::string& id) {
    for (const Preset& p : kPresets) {
        if (id == p.id) return &p;
    }
    return nullptr;
}

} // namespace

std::pair<unsigned, unsigned> GameSettings::shadowMapSizes() const {
    if (shadows == "low") return {1024u, 0u};       // pas d'ombres de lampes
    if (shadows == "medium") return {1536u, 256u};
    if (shadows == "ultra") return {4096u, 1024u};
    return {2048u, 512u};                           // élevée
}

std::string GameSettings::matchingQuality() const {
    for (const Preset& p : kPresets) {
        if (renderScale == p.scale && dynamicResolution == p.dynamic && shadows == p.shadows && ambientOcclusion == p.ao &&
            antialiasing == p.aa && depthOfField == p.dof && motionBlur == p.blur && maxFps == p.fps) {
            return p.id;
        }
    }
    return "custom";
}

void GameSettings::applyQuality(const std::string& preset) {
    if (const Preset* p = presetOf(preset)) {
        renderScale = p->scale;
        dynamicResolution = p->dynamic;
        shadows = p->shadows;
        ambientOcclusion = p->ao;
        antialiasing = p->aa;
        depthOfField = p->dof;
        motionBlur = p->blur;
        maxFps = p->fps;
        quality = preset;
    }
}

std::string GameSettings::recommendedQuality(const std::string& gpuName) {
    std::string name = gpuName;
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // Puces intégrées : réglage prudent ; cartes dédiées récentes : élevé.
    if (name.find("intel") != std::string::npos || name.find("uhd") != std::string::npos) return "low";
    if (name.find("rtx 40") != std::string::npos || name.find("rtx 50") != std::string::npos ||
        name.find("rx 7") != std::string::npos) {
        return "very_high";
    }
    if (name.find("rtx") != std::string::npos || name.find("radeon rx") != std::string::npos) return "high";
    return "medium";
}

void GameSettings::clamp() {
    renderScale = std::clamp(renderScale, 50, 100);
    if (maxFps != 0) maxFps = std::clamp(maxFps, 30, 240);
    resolutionWidth = std::max(resolutionWidth, 1024);
    resolutionHeight = std::max(resolutionHeight, 600);
    for (int* v : {&masterVolume, &musicVolume, &effectsVolume, &uiVolume, &dialogueVolume, &videoVolume}) *v = std::clamp(*v, 0, 100);
    fieldOfView = std::clamp(fieldOfView, 80, 120);
    brightness = std::clamp(brightness, 50, 150);
    if (lifespan != "very_short" && lifespan != "short" && lifespan != "normal" && lifespan != "long" && lifespan != "off") {
        lifespan = "normal";
    }
    maxFamilySize = std::clamp(maxFamilySize, 4, 8);
    autosaveMinutes = std::clamp(autosaveMinutes, 5, 60);
    if (quality == "very_low") quality = "low";  // ancien préréglage (réglages des premières versions)
    quality = oneOf(quality, {"low", "medium", "high", "very_high", "custom"}, "medium");
    shadows = oneOf(shadows, {"low", "medium", "high", "ultra"}, "high");
    antialiasing = oneOf(antialiasing, {"taa", "fxaa"}, "taa");
    language = oneOf(language, {"fr", "en"}, "fr");
    freeWill = oneOf(freeWill, {"off", "low", "normal", "high"}, "normal");
    temperatureUnit = oneOf(temperatureUnit, {"c", "f"}, "c");
    heightUnit = oneOf(heightUnit, {"cm", "ft"}, "cm");
    weightUnit = oneOf(weightUnit, {"kg", "lb"}, "kg");
    nameOrder = oneOf(nameOrder, {"first_last", "last_first"}, "first_last");
}

nlohmann::json GameSettings::toJson() const {
    return {{"version", 3},
            {"display", {{"fullscreen", fullscreen}, {"resolution", {resolutionWidth, resolutionHeight}},
                         {"render_scale", renderScale}, {"dynamic_resolution", dynamicResolution}, {"max_fps", maxFps},
                         {"vsync", vsync}, {"see_through", seeThrough}, {"shadows_enabled", shadowsEnabled}, {"shadows", shadows}, {"ambient_occlusion", ambientOcclusion},
                         {"antialiasing", antialiasing}, {"depth_of_field", depthOfField}, {"motion_blur", motionBlur},
                         {"quality", quality}}},
            {"audio", {{"master", masterVolume}, {"music", musicVolume}, {"effects", effectsVolume}, {"ui", uiVolume},
                       {"dialogue", dialogueVolume}, {"video", videoVolume}}},
            {"screen", {{"field_of_view", fieldOfView}, {"brightness", brightness}}},
            {"simulation", {{"autonomy", autonomy}, {"lifespan", lifespan}}},
            {"gameplay", {{"language", language}, {"free_will", freeWill}, {"max_family_size", maxFamilySize},
                          {"manual_driving", manualDriving}, {"autosave", autosave}, {"autosave_minutes", autosaveMinutes},
                          {"temperature", temperatureUnit}, {"height", heightUnit}, {"weight", weightUnit},
                          {"name_order", nameOrder}}}};
}

GameSettings GameSettings::fromJson(const nlohmann::json& data) {
    GameSettings s;
    const auto d = data.value("display", nlohmann::json::object());
    s.fullscreen = d.value("fullscreen", s.fullscreen);
    if (const auto r = d.find("resolution"); r != d.end() && r->is_array() && r->size() == 2) {
        s.resolutionWidth = (*r)[0].get<int>();
        s.resolutionHeight = (*r)[1].get<int>();
    }
    s.renderScale = d.value("render_scale", s.renderScale);
    s.dynamicResolution = d.value("dynamic_resolution", s.dynamicResolution);
    s.maxFps = d.value("max_fps", s.maxFps);
    s.vsync = d.value("vsync", s.vsync);
    s.depthOfField = d.value("depth_of_field", s.depthOfField);
    s.motionBlur = d.value("motion_blur", s.motionBlur);
    s.quality = d.value("quality", s.quality);
    s.seeThrough = d.value("see_through", s.seeThrough);
    s.shadowsEnabled = d.value("shadows_enabled", s.shadowsEnabled);
    if (d.contains("shadows")) {
        s.shadows = d.value("shadows", s.shadows);
        s.ambientOcclusion = d.value("ambient_occlusion", s.ambientOcclusion);
        // Version 3 : l'occlusion ambiante fait partie de l'image (relief, objets posés au sol) et passe dans tous les
        // préréglages ; des réglages plus anciens qui l'avaient coupée la retrouvent une fois.
        if (data.value("version", 1) < 3) s.ambientOcclusion = true;
        s.antialiasing = d.value("antialiasing", s.antialiasing);
    } else if (const Preset* p = presetOf(s.quality)) {
        // Réglages d'une version précédente (sans ces options) : celles du préréglage choisi alors.
        s.shadows = p->shadows;
        s.ambientOcclusion = p->ao;
        s.antialiasing = p->aa;
    }
    const auto a = data.value("audio", nlohmann::json::object());
    s.masterVolume = a.value("master", s.masterVolume);
    s.musicVolume = a.value("music", s.musicVolume);
    s.effectsVolume = a.value("effects", s.effectsVolume);
    s.uiVolume = a.value("ui", s.uiVolume);
    s.dialogueVolume = a.value("dialogue", s.dialogueVolume);
    s.videoVolume = a.value("video", s.videoVolume);
    const auto sc = data.value("screen", nlohmann::json::object());
    s.fieldOfView = sc.value("field_of_view", s.fieldOfView);
    s.brightness = sc.value("brightness", s.brightness);
    const auto sim = data.value("simulation", nlohmann::json::object());
    s.autonomy = sim.value("autonomy", s.autonomy);
    s.lifespan = sim.value("lifespan", s.lifespan);
    const auto g = data.value("gameplay", nlohmann::json::object());
    s.language = g.value("language", s.language);
    s.freeWill = g.value("free_will", s.freeWill);
    s.maxFamilySize = g.value("max_family_size", s.maxFamilySize);
    s.manualDriving = g.value("manual_driving", s.manualDriving);
    s.autosave = g.value("autosave", s.autosave);
    s.autosaveMinutes = g.value("autosave_minutes", s.autosaveMinutes);
    s.temperatureUnit = g.value("temperature", s.temperatureUnit);
    s.heightUnit = g.value("height", s.heightUnit);
    s.weightUnit = g.value("weight", s.weightUnit);
    s.nameOrder = g.value("name_order", s.nameOrder);
    s.clamp();
    return s;
}

GameSettings GameSettings::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    try {
        return fromJson(nlohmann::json::parse(in));
    } catch (const std::exception& e) {
        AFL_WARN("Réglages illisibles ({}) : valeurs par défaut. {}", file.string(), e.what());
        return {};
    }
}

void GameSettings::save(const std::filesystem::path& file) const {
    std::filesystem::create_directories(file.parent_path());
    const auto tmp = std::filesystem::path(file).replace_extension(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            AFL_WARN("Enregistrement des réglages impossible : {}", tmp.string());
            return;
        }
        out << toJson().dump(2);
    }
    std::error_code error;
    std::filesystem::rename(tmp, file, error);
    if (error) AFL_WARN("Enregistrement des réglages impossible : {}", error.message());
}

} // namespace afl::game
