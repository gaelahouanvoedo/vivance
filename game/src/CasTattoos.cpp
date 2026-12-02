// Créateur de personnage, onglet « Tatouages » : liste des tatouages du membre, zone du corps, motif, encre et
// placement (taille, position, rotation, intensité). Les tatouages sont fusionnés dans la peau par CharacterAssembly
// (cas/Tattoos.cpp) ; ici, seulement l'interface et l'aperçu sans vêtements.
#include "Game.hpp"
#include "Screens.hpp"
#include "Stage3D.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"
#include "i18n/Localization.hpp"
#include "UiEvents.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <RmlUi/Core.h>

namespace afl::game {
namespace {

using EventArgs = const Rml::VariantList&;
#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, EventArgs args)

// Curseurs de placement : identifiant -> champ du tatouage.
constexpr std::array kTattooSliders{"size", "x", "y", "angle", "opacity"};

std::string cm(float value) {
    return i18n::tr("unit.height.cm", {{"value", std::to_string(static_cast<int>(std::lround(value)))}});
}

} // namespace

bool CreateCharacterScreen::previewingSkin() const {
    return category_ == "tattoos" && tattooUndress_ && catalog_ && catalog_->tattoos().allowed(members_[static_cast<size_t>(current_)].age);
}

void CreateCharacterScreen::applyLook() {
    // Onglet Tatouages : vêtements retirés pour voir la peau (sous-vêtements gardés).
    character_->setUndressed(previewingSkin());
    character_->apply(look());
}

void CreateCharacterScreen::focusTattooZone() {
    if (category_ != "tattoos" || tattooIndex_ < 0 || tattooIndex_ >= static_cast<int>(look().tattoos.size())) return;
    if (const auto* zone = catalog_->tattoos().zone(look().tattoos[static_cast<size_t>(tattooIndex_)].zone)) {
        game_.stage().setHeading(zone->view * std::numbers::pi_v<float> / 180.0f);
    }
    applyFocus();
}

void CreateCharacterScreen::changeTattoo(const std::function<void(cas::Tattoo&)>& edit, const std::string& action) {
    if (tattooIndex_ < 0 || tattooIndex_ >= static_cast<int>(look().tattoos.size())) return;
    const auto index = static_cast<size_t>(tattooIndex_);
    change(
        [&](cas::Appearance& a) {
            edit(a.tattoos[index]);
            a.tattoos[index] = catalog_->tattoos().clamp(a.tattoos[index], a.sex);
        },
        action);
}

void CreateCharacterScreen::bindTattoos(Rml::DataModelConstructor& model) {
    if (auto row = model.RegisterStruct<TattooRow>()) {
        row.RegisterMember("index", &TattooRow::index);
        row.RegisterMember("thumb", &TattooRow::thumb);
        row.RegisterMember("label", &TattooRow::label);
        row.RegisterMember("selected", &TattooRow::selected);
    }
    model.RegisterArray<std::vector<TattooRow>>();
    if (auto option = model.RegisterStruct<TattooOption>()) {
        option.RegisterMember("id", &TattooOption::id);
        option.RegisterMember("label", &TattooOption::label);
        option.RegisterMember("thumb", &TattooOption::thumb);
        option.RegisterMember("color", &TattooOption::color);
        option.RegisterMember("selected", &TattooOption::selected);
    }
    model.RegisterArray<std::vector<TattooOption>>();
    model.Bind("tattoo_rows", &tattooRows_);
    model.Bind("tattoo_zones", &tattooZones_);
    model.Bind("tattoo_designs", &tattooDesigns_);
    model.Bind("tattoo_inks", &tattooInks_);
    model.Bind("tattoo_sliders", &tattooSliders_);
    model.Bind("tattoo_index", &tattooIndex_);
    model.Bind("tattoo_allowed", &tattooAllowed_);
    model.Bind("tattoo_can_add", &tattooCanAdd_);
    model.Bind("tattoo_undress", &tattooUndress_);
    model.Bind("tattoo_count", &tattooCount_);

    model.BindEventCallback("tattoo_add", AFL_EVENT {
        const auto& tattoos = catalog_->tattoos();
        if (!tattooCanAdd_) return;
        const cas::TattooZone* zone = tattoos.zone(tattooZone_);
        if (!zone) zone = &tattoos.zones().front();
        const auto design = std::ranges::find_if(tattoos.designs(), [&](const cas::TattooDesign& d) { return tattoos.fits(d, *zone); });
        if (design == tattoos.designs().end()) return;
        change([&](cas::Appearance& a) { a.tattoos.push_back(tattoos.make(design->id, zone->id, a.sex)); });
        tattooIndex_ = static_cast<int>(look().tattoos.size()) - 1;
        refreshTattoos();
        focusTattooZone();
        refresh();
    });
    model.BindEventCallback("tattoo_select", AFL_EVENT {
        if (args.empty()) return;
        tattooIndex_ = std::clamp(args[0].Get<int>(), -1, static_cast<int>(look().tattoos.size()) - 1);
        lastAction_.clear();
        refreshTattoos();
        focusTattooZone();
        refresh();
    });
    model.BindEventCallback("tattoo_remove", AFL_EVENT {
        if (tattooIndex_ < 0 || tattooIndex_ >= static_cast<int>(look().tattoos.size())) return;
        const auto index = static_cast<std::ptrdiff_t>(tattooIndex_);
        change([&](cas::Appearance& a) { a.tattoos.erase(a.tattoos.begin() + index); });
        tattooIndex_ = std::min(tattooIndex_, static_cast<int>(look().tattoos.size()) - 1);
        refreshTattoos();
        refresh();
    });
    model.BindEventCallback("tattoo_zone", AFL_EVENT {
        if (args.empty()) return;
        const std::string id = args[0].Get<std::string>();
        const auto& tattoos = catalog_->tattoos();
        const cas::TattooZone* zone = tattoos.zone(id);
        if (!zone) return;
        tattooZone_ = id;
        if (tattooIndex_ < 0) {  // pas de tatouage choisi : la zone servira au prochain
            refreshTattoos();
            refresh();
            return;
        }
        // Même motif s'il va sur la nouvelle zone (sinon le premier qui y va), recentré ; encre et intensité gardées.
        changeTattoo([&](cas::Tattoo& t) {
            const cas::TattooDesign* design = tattoos.design(t.design);
            std::string designId = t.design;
            if (!design || !tattoos.fits(*design, *zone)) {
                const auto first = std::ranges::find_if(tattoos.designs(), [&](const cas::TattooDesign& d) { return tattoos.fits(d, *zone); });
                designId = first != tattoos.designs().end() ? first->id : t.design;
            }
            cas::Tattoo moved = tattoos.make(designId, id, look().sex);
            moved.ink = t.ink;
            moved.opacity = t.opacity;
            moved.flip = t.flip;
            t = moved;
        });
        focusTattooZone();
    });
    model.BindEventCallback("tattoo_design", AFL_EVENT {
        if (args.empty()) return;
        const std::string id = args[0].Get<std::string>();
        const cas::TattooDesign* design = catalog_->tattoos().design(id);
        if (!design) return;
        changeTattoo([&](cas::Tattoo& t) {
            const cas::TattooDesign* before = catalog_->tattoos().design(t.design);
            // Bracelet <-> motif : la taille de l'un n'a pas de sens pour l'autre.
            if (!before || before->wrap != design->wrap) t.size = design->size;
            if (design->wrap) t.angle = 0.0f;
            t.design = id;
        });
    });
    model.BindEventCallback("tattoo_ink", AFL_EVENT {
        if (args.empty()) return;
        const std::string id = args[0].Get<std::string>();
        changeTattoo([&](cas::Tattoo& t) { t.ink = id; });
    });
    model.BindEventCallback("tattoo_flip", AFL_EVENT { changeTattoo([](cas::Tattoo& t) { t.flip = !t.flip; }); });
    model.BindEventCallback("tattoo_undress", AFL_EVENT {
        tattooUndress_ = !tattooUndress_;
        applyLook();
        refresh();
    });
    model.BindEventCallback("tattoo_slider", [this](Rml::DataModelHandle, Rml::Event& event, EventArgs args) {
        const auto index = static_cast<size_t>(args.empty() ? 0 : args[0].Get<int>());
        if (index >= tattooSliders_.size() || tattooIndex_ < 0) return;
        tattooSliders_[index].value = ui::changedNumber(event, tattooSliders_[index].value);
        const SliderRow row = tattooSliders_[index];
        const auto range = catalog_->tattoos().range(look().tattoos[static_cast<size_t>(tattooIndex_)].zone, look().sex);
        const float v = std::clamp(row.value, 0.0f, 1.0f);
        changeTattoo(
            [&](cas::Tattoo& t) {
                if (row.id == "size") t.size = range.sizeMin + v * (range.sizeMax - range.sizeMin);
                if (row.id == "x") t.x = range.xMin + v * (range.xMax - range.xMin);
                if (row.id == "y") t.y = range.yMin + v * (range.yMax - range.yMin);
                if (row.id == "angle") t.angle = -180.0f + v * 360.0f;
                if (row.id == "opacity") t.opacity = 0.15f + v * 0.85f;
            },
            "tattoo:" + std::to_string(tattooIndex_) + ":" + row.id);
    });
}

void CreateCharacterScreen::refreshTattoos() {
    tattooRows_.clear();
    tattooZones_.clear();
    tattooDesigns_.clear();
    tattooInks_.clear();
    tattooSliders_.clear();
    const auto& tattoos = catalog_->tattoos();
    const cas::Appearance& a = look();
    tattooAllowed_ = tattoos.allowed(a.age);
    if (!tattooAllowed_) {
        tattooIndex_ = -1;
        tattooCanAdd_ = false;
        return;
    }
    const auto uiDir = game_.root() / "data" / "ui";
    auto thumbOf = [&](const std::string& design) {
        const cas::TattooDesign* d = tattoos.design(design);
        return d && std::filesystem::exists(d->thumb) ? std::filesystem::relative(d->thumb, uiDir).generic_string() : std::string();
    };
    if (tattooIndex_ >= static_cast<int>(a.tattoos.size())) tattooIndex_ = static_cast<int>(a.tattoos.size()) - 1;
    for (size_t i = 0; i < a.tattoos.size(); ++i) {
        tattooRows_.push_back({static_cast<int>(i), thumbOf(a.tattoos[i].design), i18n::tr("cas.tattoo.zone." + a.tattoos[i].zone),
                               static_cast<int>(i) == tattooIndex_});
    }
    tattooCanAdd_ = static_cast<int>(a.tattoos.size()) < tattoos.maxPerSim();
    tattooCount_ = i18n::tr("cas.tattoo.count", {{"count", std::to_string(a.tattoos.size())},
                                                 {"max", std::to_string(tattoos.maxPerSim())}});
    const cas::Tattoo* current = tattooIndex_ >= 0 ? &a.tattoos[static_cast<size_t>(tattooIndex_)] : nullptr;
    if (current) tattooZone_ = current->zone;
    const cas::TattooZone* zone = tattoos.zone(tattooZone_);
    for (const auto& z : tattoos.zones()) {
        tattooZones_.push_back({z.id, i18n::tr("cas.tattoo.zone." + z.id), "", "", z.id == tattooZone_});
    }
    if (!current) return;
    for (const auto& d : tattoos.designs()) {
        if (zone && !tattoos.fits(d, *zone)) continue;
        tattooDesigns_.push_back({d.id, "", thumbOf(d.id), "", d.id == current->design});
    }
    for (const auto& ink : tattoos.inks()) {
        tattooInks_.push_back({ink.id, i18n::tr("cas.tattoo.ink." + ink.id), "", ink.color, ink.id == current->ink});
    }
    const cas::TattooDesign* design = tattoos.design(current->design);
    tattooWrap_ = design && design->wrap;
    const auto range = tattoos.range(current->zone, a.sex);
    auto unit = [](float value, float lo, float hi) { return hi > lo ? std::clamp((value - lo) / (hi - lo), 0.0f, 1.0f) : 0.5f; };
    for (const char* id : kTattooSliders) {
        const std::string key(id);
        if (key == "angle" && tattooWrap_) continue;  // un bracelet suit le tour du membre
        std::string label = i18n::tr("cas.tattoo.slider." + key + (key == "x" && zone && zone->cylinder ? "_around" : ""));
        float value = 0.5f;
        if (key == "size") {
            value = unit(current->size, range.sizeMin, range.sizeMax);
            label = i18n::tr("cas.slider.with_value", {{"label", label}, {"value", cm(current->size)}});
        } else if (key == "x") {
            value = unit(current->x, range.xMin, range.xMax);
        } else if (key == "y") {
            value = unit(current->y, range.yMin, range.yMax);
        } else if (key == "angle") {
            value = unit(current->angle, -180.0f, 180.0f);
            label = i18n::tr("cas.slider.with_value",
                             {{"label", label}, {"value", std::to_string(static_cast<int>(std::lround(current->angle))) + "°"}});
        } else if (key == "opacity") {
            value = unit(current->opacity, 0.15f, 1.0f);
            label = i18n::tr("cas.slider.with_value",
                             {{"label", label}, {"value", std::to_string(static_cast<int>(std::lround(current->opacity * 100.0f))) + " %"}});
        }
        tattooSliders_.push_back({key, label, "", value});
    }
}

} // namespace afl::game
