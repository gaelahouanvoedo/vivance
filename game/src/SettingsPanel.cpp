#include "SettingsPanel.hpp"
#include "Game.hpp"
#include "i18n/Localization.hpp"

#include <cstdio>

#include <RmlUi/Core.h>
#include <map>
#include <cmath>

#include "afl/core/Error.hpp"
#include "UiEvents.hpp"

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {
namespace {

std::string resolutionLabel(int w, int h) {
    return std::to_string(w) + " × " + std::to_string(h);
}

} // namespace

SettingsPanel::SettingsPanel(Game& game) : game_(game) {
    const auto agingFile = game_.root() / "data" / "tuning" / "aging.xml";
    if (std::filesystem::exists(agingFile)) aging_ = sim::AgingTuning::load(agingFile);
    GameSettings& s = game_.settingsForEdit();
    for (const auto& [w, h] : game_.resolutions()) resolutions_.push_back(resolutionLabel(w, h));
    resolution_ = resolutionLabel(s.resolutionWidth, s.resolutionHeight);
    gpu_ = game_.gpuName();
    recommended_ = GameSettings::recommendedQuality(gpu_);

    Rml::DataModelConstructor model = game_.context()->CreateDataModel("settings");
    if (!model) fail("Modèle de données « settings » impossible à créer");
    model.RegisterArray<std::vector<std::string>>();
    model.Bind("tab", &tab_);
    model.Bind("resolutions", &resolutions_);
    model.Bind("resolution", &resolution_);
    model.Bind("gpu", &gpu_);
    model.Bind("recommended", &recommended_);
    model.Bind("fps_label", &fpsLabel_);
    // Affichage
    model.Bind("fullscreen", &s.fullscreen);
    model.Bind("render_scale", &s.renderScale);
    model.Bind("dynamic_resolution", &s.dynamicResolution);
    model.Bind("max_fps", &s.maxFps);
    model.Bind("vsync", &s.vsync);
    model.Bind("see_through", &s.seeThrough);
    model.Bind("shadows_enabled", &s.shadowsEnabled);
    model.Bind("shadows", &s.shadows);
    model.Bind("ambient_occlusion", &s.ambientOcclusion);
    model.Bind("antialiasing", &s.antialiasing);
    model.Bind("depth_of_field", &s.depthOfField);
    model.Bind("motion_blur", &s.motionBlur);
    model.Bind("quality", &s.quality);
    // Audio
    model.Bind("master_volume", &s.masterVolume);
    model.Bind("music_volume", &s.musicVolume);
    model.Bind("effects_volume", &s.effectsVolume);
    model.Bind("ui_volume", &s.uiVolume);
    model.Bind("dialogue_volume", &s.dialogueVolume);
    model.Bind("video_volume", &s.videoVolume);
    // Écran
    model.Bind("field_of_view", &s.fieldOfView);
    model.Bind("brightness", &s.brightness);
    // Simulation
    model.Bind("autonomy", &s.autonomy);
    model.Bind("lifespan", &s.lifespan);
    model.Bind("lifespan_summary", &lifespanSummary_);
    // Jeu
    model.Bind("language", &s.language);
    model.Bind("free_will", &s.freeWill);
    model.Bind("max_family", &s.maxFamilySize);
    model.Bind("manual_driving", &s.manualDriving);
    model.Bind("autosave", &s.autosave);
    model.Bind("autosave_minutes", &s.autosaveMinutes);
    model.Bind("temperature", &s.temperatureUnit);
    model.Bind("height_unit", &s.heightUnit);
    model.Bind("weight_unit", &s.weightUnit);
    model.Bind("name_order", &s.nameOrder);

    model.BindEventCallback("tab", AFL_EVENT {
        tab_ = args.empty() ? "display" : args[0].Get<std::string>();
        model_.DirtyVariable("tab");
    });
    model.BindEventCallback("close", AFL_EVENT { close(); });
    // set(clé, valeur) : boutons à choix (oui / non, unités, préréglages...).
    model.BindEventCallback("set", AFL_EVENT {
        if (args.size() >= 2) set(args[0].Get<std::string>(), args[1].Get<std::string>());
    });
    // Curseurs : la valeur de l'événement, rangée dans le réglage lié au champ (data-value), avant d'appliquer.
    model.BindEventCallback("changed", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        takeSlider(event);
        changed();
    });
    model.BindEventCallback("graphics_changed", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        takeSlider(event);
        changed(true);
    });
    model.BindEventCallback("resolution_changed", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        if (const auto chosen = ui::changedValue(event)) resolution_ = *chosen;
        int w = 0;
        int h = 0;
        if (std::sscanf(resolution_.c_str(), "%d × %d", &w, &h) == 2 || std::sscanf(resolution_.c_str(), "%d x %d", &w, &h) == 2) {
            game_.settingsForEdit().resolutionWidth = w;
            game_.settingsForEdit().resolutionHeight = h;
            changed();
        }
    });
    model.BindEventCallback("detect", AFL_EVENT { set("quality", recommended_); });
    model_ = model.GetModelHandle();
    refreshLabels();
    loadDocument();
}

void SettingsPanel::loadDocument() {
    document_ = game_.context()->LoadDocument(game_.document("settings.rml").string());
    if (!document_) fail("Écran d'interface introuvable ou invalide : settings.rml");
}

void SettingsPanel::languageChanged() {
    refreshLabels();
    document_->Close();  // fermé à la prochaine mise à jour du contexte ; le nouveau reprend le même modèle
    loadDocument();
    if (open_) open();
}

SettingsPanel::~SettingsPanel() {
    if (document_) document_->Close();
    game_.context()->RemoveDataModel("settings");
}

void SettingsPanel::open() {
    open_ = true;
    model_.DirtyAllVariables();
    document_->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
    document_->PullToFront();
}

void SettingsPanel::close() {
    open_ = false;
    document_->Hide();
}

void SettingsPanel::refreshLabels() {
    {
        // Jours passés dans chaque âge avec la durée de vie choisie (le dernier âge n'a pas de fin).
        const std::string& span = game_.settings().lifespan;
        std::string summary;
        for (const auto& [age, days] : aging_.stages) {
            const int n = aging_.daysIn(age, span);
            if (n <= 0) continue;
            summary += (summary.empty() ? "" : " · ") + i18n::tr("age." + age) + " " + i18n::trPlural("settings.lifespan.days", n);
        }
        lifespanSummary_ = summary.empty() ? i18n::tr("settings.lifespan.no_aging") : summary;
        if (model_) model_.DirtyVariable("lifespan_summary");
    }
    const int fps = game_.settings().maxFps;
    fpsLabel_ = fps == 0 ? i18n::tr("settings.fps.unlimited") : i18n::tr("settings.fps.value", {{"fps", std::to_string(fps)}});
}

void SettingsPanel::set(const std::string& key, const std::string& value) {
    GameSettings& s = game_.settingsForEdit();
    const bool yes = value == "1" || value == "true";
    bool graphics = false;
    if (key == "quality") {
        s.applyQuality(value);
    } else if (key == "fullscreen") s.fullscreen = yes;
    else if (key == "dynamic_resolution") { s.dynamicResolution = yes; graphics = true; }
    else if (key == "vsync") s.vsync = yes;
    else if (key == "see_through") s.seeThrough = yes;
    else if (key == "shadows_enabled") { s.shadowsEnabled = yes; graphics = true; }
    else if (key == "shadows") { s.shadows = value; graphics = true; }
    else if (key == "ambient_occlusion") { s.ambientOcclusion = yes; graphics = true; }
    else if (key == "antialiasing") { s.antialiasing = value; graphics = true; }
    else if (key == "depth_of_field") { s.depthOfField = yes; graphics = true; }
    else if (key == "motion_blur") { s.motionBlur = yes; graphics = true; }
    else if (key == "max_fps") { s.maxFps = std::stoi(value); graphics = true; }
    else if (key == "autonomy") s.autonomy = yes;
    else if (key == "lifespan") s.lifespan = value;
    else if (key == "language") s.language = value;
    else if (key == "free_will") s.freeWill = value;
    else if (key == "max_family") s.maxFamilySize = std::stoi(value);
    else if (key == "manual_driving") s.manualDriving = yes;
    else if (key == "autosave") s.autosave = yes;
    else if (key == "temperature") s.temperatureUnit = value;
    else if (key == "height_unit") s.heightUnit = value;
    else if (key == "weight_unit") s.weightUnit = value;
    else if (key == "name_order") s.nameOrder = value;
    changed(graphics);
}

void SettingsPanel::takeSlider(const Rml::Event& event) {
    GameSettings& s = game_.settingsForEdit();
    const std::map<std::string, int*> fields = {
        {"render_scale", &s.renderScale},       {"master_volume", &s.masterVolume}, {"music_volume", &s.musicVolume},
        {"effects_volume", &s.effectsVolume},   {"ui_volume", &s.uiVolume},         {"dialogue_volume", &s.dialogueVolume},
        {"video_volume", &s.videoVolume},       {"field_of_view", &s.fieldOfView},  {"brightness", &s.brightness}};
    const auto it = fields.find(ui::boundName(event));
    if (it == fields.end()) return;
    *it->second = static_cast<int>(std::lround(ui::changedNumber(event, static_cast<float>(*it->second))));
}
void SettingsPanel::changed(bool graphicsDetail) {
    GameSettings& s = game_.settingsForEdit();
    if (graphicsDetail) s.quality = s.matchingQuality();  // un réglage fin peut quitter le préréglage
    game_.applySettings();
    resolution_ = resolutionLabel(s.resolutionWidth, s.resolutionHeight);
    refreshLabels();
    model_.DirtyAllVariables();
}

} // namespace afl::game
