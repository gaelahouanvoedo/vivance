// Créateur de personnage : composer toute la famille (jusqu'à 8 membres) avant de commencer.
#include "Game.hpp"
#include "Screens.hpp"
#include "Stage3D.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"
#include "cas/NameBank.hpp"
#include "cas/PortraitFraming.hpp"
#include "sim/Personality.hpp"
#include "sim/School.hpp"
#include "HouseholdLibrary.hpp"
#include "i18n/Localization.hpp"

#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <sstream>

#include <pugixml.hpp>

#include <RmlUi/Core.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_mouse.h>

#include "afl/core/Log.hpp"
#include "UiEvents.hpp"

namespace afl::game {
namespace {

bool isAdultAge(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }


using EventArgs = const Rml::VariantList&;
#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, EventArgs args)

constexpr size_t kMaxMembers = 8;
constexpr float kRotateStep = std::numbers::pi_v<float> / 6.0f;
constexpr std::array kChipColors{"#10B981", "#F5B83D", "#F0524F", "#22C1C3", "#8E5CF7", "#FF9575", "#0E9F6E", "#FFD06B"};

// Diplôme universitaire « licence_x », « master_x », « doctorat_x » -> {niveau, filière} ; {"", ""} sinon.
std::pair<std::string, std::string> universityDegree(const std::string& diploma) {
    for (const char* level : {"licence", "master", "doctorat"}) {
        const std::string prefix = std::string(level) + "_";
        if (diploma.rfind(prefix, 0) == 0) return {level, diploma.substr(prefix.size())};
    }
    return {};
}

// Catégories du panneau : titre et sous-titre dans data/lang (cas.category.<id>.label / .subtitle).
struct CategoryInfo {
    const char* id;
    const char* icon;  // caractère de la police d'icônes (Phosphor)
};
constexpr std::array kCategories{
    CategoryInfo{"identity", "\uE4C2"},  CategoryInfo{"body", "\uE3A8"},       CategoryInfo{"face", "\uE436"},
    CategoryInfo{"traits", "\uE924"},    CategoryInfo{"aspiration", "\uE46A"}, CategoryInfo{"preferences", "\uE2A8"},
    CategoryInfo{"relations", "\uE582"}, CategoryInfo{"hair", "\uEAE0"},       CategoryInfo{"top", "\uE670"},
    CategoryInfo{"bottom", "\uEC88"},    CategoryInfo{"outfit", "\uEA7E"},     CategoryInfo{"shoes", "\uE80C"},
    CategoryInfo{"hat", "\uEA28"},       CategoryInfo{"brows", "\uE222"},      CategoryInfo{"eyes", "\uE220"},
    CategoryInfo{"skin", "\uE210"},      CategoryInfo{"tattoos", "\uE3AC"},     CategoryInfo{"accessories", "\uE816"},
    CategoryInfo{"path", "\uE922"},
};
const CategoryInfo& categoryInfo(const std::string& id) {
    for (const auto& c : kCategories) {
        if (id == c.id) return c;
    }
    return kCategories[0];
}
// Icônes des curseurs du corps (les curseurs du visage n'en ont pas).
const std::map<std::string, std::string> kSliderIcons{{"weight", "\uE750"}, {"muscle", "\uE0B6"}, {"height", "\uEB04"}};
// Catégories qui proposent « rien » en première case (intitulé : cas.none.<catégorie>).
constexpr std::array kOptionalCategories{"hair", "hat", "shoes", "accessories"};

std::string& slotOf(cas::Appearance& look, const std::string& category) {
    if (category == "skin") return look.skin;
    if (category == "eyes") return look.eyes;
    if (category == "hair") return look.hair;
    if (category == "shoes") return look.shoes;
    if (category == "hat") return look.hat;
    if (category == "brows") return look.brows;
    if (category == "top") return look.top;
    if (category == "bottom") return look.bottom;
    return look.outfit;
}

std::string firstCodePoint(const std::string& text) {  // initiale UTF-8 (É, À...)
    if (text.empty()) return "?";
    size_t length = 1;
    while (length < text.size() && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) ++length;
    return text.substr(0, length);
}

std::string trim(std::string text) {
    text.erase(0, text.find_first_not_of(' '));
    text.erase(text.find_last_not_of(' ') + 1);
    return text;
}

// « Femme · Jeune adulte » : sexe et tranche d'âge d'un membre.
std::string memberInfo(const std::string& sex, const std::string& age) {
    return i18n::tr("cas.member_info", {{"sex", i18n::tr(sex == "M" ? "sex.male" : "sex.female")},
                                        {"age", i18n::tr("age." + age)}});
}

std::string displayName(const std::string& firstName) {
    return firstName.empty() ? i18n::tr("cas.no_first_name") : firstName;
}

} // namespace

CreateCharacterScreen::CreateCharacterScreen(Game& game) : Screen(game, "cas") {
    if (!cas::Catalog::exists(game_.root())) {
        AFL_WARN("Contenus du créateur absents : génère-les avec tools/blender/build_cas_assets.py");
        game_.show<NewFamilyScreen>();
        return;
    }
    catalog_ = std::make_unique<cas::Catalog>(game_.root());
    names_ = std::make_unique<cas::NameBank>(game_.root());
    loadPersonality();
    {
        const sim::SchoolTuning school = sim::SchoolTuning::load(game_.root());
        for (const sim::Major& m : school.majors) degreeMajors_.push_back(m.id);   // licences proposées
        // Classes de l'école et cycles du collège, par âge (les mêmes que dans le jeu).
        for (const sim::Establishment& e : school.establishments) {
            if (e.university) continue;
            for (const sim::SchoolLevel* l : school.levelsAt(e.id)) {
                for (const std::string& age : e.ages) classesByAge_[age].push_back(l->id);
                classWithSeries_[l->id] = l->series;
            }
        }
    }
    {
        // Diplômes de départ et compétences qu'ils donnent (data/tuning/diplomas.xml).
        pugi::xml_document doc;
        if (doc.load_file((game_.root() / "data" / "tuning" / "diplomas.xml").c_str())) {
            const auto skillsOf = [](const pugi::xml_node& n) {
                std::map<std::string, int> out;
                std::istringstream words(n.attribute("skills").as_string());
                for (std::string w; words >> w;) {
                    if (const auto colon = w.find(':'); colon != std::string::npos) out[w.substr(0, colon)] = std::atoi(w.c_str() + colon + 1);
                }
                return out;
            };
            const auto root = doc.child("StartingDiplomas");
            for (auto n : root.children("Diploma")) diplomaSkills_[n.attribute("id").as_string()] = skillsOf(n);
            for (auto n : root.children("Certificate")) {
                certDomains_.push_back(n.attribute("domain").as_string());
                diplomaSkills_["certificat_" + certDomains_.back()] = skillsOf(n);
            }
            for (auto n : root.children("Series")) {
                bacSeries_.push_back(n.attribute("id").as_string());
                diplomaSkills_["bac_" + bacSeries_.back()] = skillsOf(n);
            }
            for (auto n : root.children("Licence")) {
                const std::string major = n.attribute("major").as_string();
                diplomaSkills_["licence_" + major] = skillsOf(n);
                majorBac_[major] = n.attribute("bac").as_string();
            }
        }
    }
    character_ = std::make_unique<cas::CharacterAssembly>(game_.scene(), *catalog_);
    {
        const auto ages = catalog_->ages("F");
        const bool hasYoungAdult = std::ranges::find(ages, "young_adult") != ages.end();
        members_.push_back(randomSim("F", hasYoungAdult || ages.empty() ? "young_adult" : ages.front()));
    }
    familyName_ = names_->lastName(rng_);
    quitLabel_ = i18n::tr("common.quit");
    undo_.emplace_back();
    redo_.emplace_back();

    Stage3D& stage = game_.stage();
    stage.setFraming(Stage3D::Framing::Creator);
    stage.showCharacter(character_.get());
    stage.setHeading(0.0f);

    auto model = beginModel();
    if (auto item = model.RegisterStruct<GridItem>()) {
        item.RegisterMember("id", &GridItem::id);
        item.RegisterMember("label", &GridItem::label);
        item.RegisterMember("thumb", &GridItem::thumb);
        item.RegisterMember("color", &GridItem::color);
        item.RegisterMember("selected", &GridItem::selected);
    }
    if (auto slider = model.RegisterStruct<SliderRow>()) {
        slider.RegisterMember("id", &SliderRow::id);
        slider.RegisterMember("label", &SliderRow::label);
        slider.RegisterMember("icon", &SliderRow::icon);
        slider.RegisterMember("value", &SliderRow::value);
    }
    if (auto card = model.RegisterStruct<AspirationCard>()) {
        card.RegisterMember("id", &AspirationCard::id);
        card.RegisterMember("name", &AspirationCard::name);
        card.RegisterMember("description", &AspirationCard::description);
        card.RegisterMember("color", &AspirationCard::color);
        card.RegisterMember("icon", &AspirationCard::icon);
        card.RegisterMember("bonus", &AspirationCard::bonus);
        card.RegisterMember("reward", &AspirationCard::reward);
        card.RegisterMember("locked", &AspirationCard::locked);
        card.RegisterMember("selected", &AspirationCard::selected);
    }
    model.RegisterArray<std::vector<AspirationCard>>();
    if (auto row = model.RegisterStruct<PreferenceRow>()) {
        row.RegisterMember("id", &PreferenceRow::id);
        row.RegisterMember("name", &PreferenceRow::name);
        row.RegisterMember("state", &PreferenceRow::state);
    }
    model.RegisterArray<std::vector<PreferenceRow>>();
    if (auto theme = model.RegisterStruct<Theme>()) {
        theme.RegisterMember("id", &Theme::id);
        theme.RegisterMember("name", &Theme::name);
    }
    model.RegisterArray<std::vector<Theme>>();
    if (auto chip = model.RegisterStruct<TraitChip>()) {
        chip.RegisterMember("id", &TraitChip::id);
        chip.RegisterMember("name", &TraitChip::name);
        chip.RegisterMember("description", &TraitChip::description);
        chip.RegisterMember("selected", &TraitChip::selected);
        chip.RegisterMember("blocked", &TraitChip::blocked);
    }
    model.RegisterArray<std::vector<TraitChip>>();
    model.Bind("trait_groups", &traitGroups_);
    model.Bind("trait_group", &traitGroup_);
    model.Bind("trait_chips", &traitChips_);
    model.Bind("chosen_traits", &chosenTraits_);
    model.Bind("trait_count", &traitCount_);
    model.BindEventCallback("set_trait_group", AFL_EVENT {
        traitGroup_ = args.empty() ? traitGroup_ : args[0].Get<std::string>();
        refreshPersonality();
        refresh();
    });
    model.BindEventCallback("toggle_trait", AFL_EVENT {
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        auto traits = look().traits;
        if (const auto it = std::ranges::find(traits, id); it != traits.end()) {
            traits.erase(it);
        } else if (static_cast<int>(traits.size()) < personality_->maxTraits(look().age) &&
                   !personality_->conflicts(id, traits)) {
            traits.push_back(id);
        } else {
            return;  // trait incompatible ou nombre maximum atteint
        }
        change([&](cas::Appearance& a) { a.traits = traits; });
    });
    if (auto option = model.RegisterStruct<RelationOption>()) {
        option.RegisterMember("type", &RelationOption::type);
        option.RegisterMember("label", &RelationOption::label);
        option.RegisterMember("selected", &RelationOption::selected);
        option.RegisterMember("allowed", &RelationOption::allowed);
    }
    model.RegisterArray<std::vector<RelationOption>>();
    if (auto row = model.RegisterStruct<RelationRow>()) {
        row.RegisterMember("index", &RelationRow::index);
        row.RegisterMember("name", &RelationRow::name);
        row.RegisterMember("initial", &RelationRow::initial);
        row.RegisterMember("info", &RelationRow::info);
        row.RegisterMember("color", &RelationRow::color);
        row.RegisterMember("sentence", &RelationRow::sentence);
        row.RegisterMember("options", &RelationRow::options);
    }
    model.RegisterArray<std::vector<RelationRow>>();
    if (auto preview = model.RegisterStruct<MemberPreview>()) {
        preview.RegisterMember("initial", &MemberPreview::initial);
        preview.RegisterMember("name", &MemberPreview::name);
        preview.RegisterMember("info", &MemberPreview::info);
        preview.RegisterMember("color", &MemberPreview::color);
        preview.RegisterMember("photo", &MemberPreview::photo);
    }
    model.RegisterArray<std::vector<MemberPreview>>();
    if (auto row = model.RegisterStruct<HouseholdRow>()) {
        row.RegisterMember("path", &HouseholdRow::path);
        row.RegisterMember("name", &HouseholdRow::name);
        row.RegisterMember("info", &HouseholdRow::info);
        row.RegisterMember("members", &HouseholdRow::members);
    }
    model.RegisterArray<std::vector<HouseholdRow>>();
    model.Bind("relation_rows", &relationRows_);
    model.Bind("relation_target", &relationTarget_);
    model.BindEventCallback("relation_target", AFL_EVENT {
        if (args.empty()) return;
        relationTarget_ = args[0].Get<int>();
        refreshRelations();
        refresh();
    });
    model.Bind("households", &households_);
    model.Bind("show_library", &showLibrary_);
    model.Bind("show_save", &showSave_);
    model.Bind("save_name", &saveName_);
    model.BindEventCallback("open_save", AFL_EVENT {
        // Fenêtre d'enregistrement : nom du foyer proposé à partir du nom de famille.
        saveName_ = trim(familyName_).empty() ? i18n::tr("cas.save.default_name")
                                              : i18n::tr("household.default_name", {{"family", trim(familyName_)}});
        showSave_ = true;
        refresh();
    });
    model.BindEventCallback("cancel_save", AFL_EVENT {
        showSave_ = false;
        refresh();
    });
    model.Bind("toast", &toast_);
    model.BindEventCallback("set_relation", AFL_EVENT {
        if (args.size() < 2) return;
        const int other = args[0].Get<int>();
        const std::string type = args[1].Get<std::string>();
        std::vector<sim::MemberProfile> profiles;
        for (const auto& m : members_) profiles.push_back({m.sex, m.age});
        if (!type.empty() && !sim::FamilyRules::allowed(type, current_, other, profiles, relations_)) return;
        const bool same = sim::FamilyRules::current(current_, other, relations_) == type;
        sim::FamilyRules::set(current_, other, same ? std::string() : type, relations_);  // 2e clic : retire le lien
        pruneRelations();  // liens déduits (frères et sœurs, grands-parents, couple des parents...)
        refreshAll();
    });
    model.BindEventCallback("save_household", AFL_EVENT {
        const std::string name = trim(saveName_);
        if (name.empty()) return;
        HouseholdLibrary library(game_.userDirectory() / "Editor Data" / "Foyers");
        const auto file = library.save(name, trim(familyName_), membersJson(), sim::FamilyRules::toJson(relations_));
        std::vector<std::filesystem::path> photos;
        for (const auto& p : portraits_) photos.push_back(p.file);
        library.savePortraits(file, photos);
        showSave_ = false;
        toast_ = i18n::tr("cas.toast.saved", {{"name", name}});
        refresh();
    });
    model.BindEventCallback("toggle_library", AFL_EVENT {
        showLibrary_ = !showLibrary_;
        refreshLibrary();
        refresh();
    });
    model.BindEventCallback("load_household", AFL_EVENT {
        if (!args.empty()) loadHousehold(args[0].Get<std::string>());
    });
    model.Bind("aspirations", &aspirations_);
    model.Bind("preference_rows", &preferenceRows_);
    model.Bind("themes", &themes_);
    model.Bind("theme", &theme_);
    model.Bind("preference_count", &preferenceCount_);
    model.Bind("preference_error", &preferenceError_);
    model.BindEventCallback("pick_aspiration", AFL_EVENT {
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        const auto* asp = personality_->aspiration(id);
        if (!asp || !personality_->allowed(*asp, look().age)) return;
        change([&](cas::Appearance& a) { a.aspiration = id; });
    });
    model.BindEventCallback("set_theme", AFL_EVENT {
        theme_ = args.empty() ? theme_ : args[0].Get<std::string>();
        preferenceError_.clear();
        refreshPersonality();
        refresh();
    });
    model.BindEventCallback("set_preference", AFL_EVENT {
        if (args.size() < 2) return;
        const std::string id = args[0].Get<std::string>();
        const int state = std::clamp(args[1].Get<int>(), -1, 1);
        const auto& prefs = look().preferences;
        const auto current = prefs.contains(id) ? prefs.at(id) : 0;
        if (state == current) return;
        const auto count = [&](int value) {
            return static_cast<int>(std::ranges::count_if(prefs, [&](const auto& kv) { return kv.second == value; }));
        };
        if (state == 1 && count(1) >= personality_->maxLikes()) {
            preferenceError_ = i18n::trPlural("cas.preferences.max_likes", personality_->maxLikes());
            refresh();
            return;
        }
        if (state == -1 && count(-1) >= personality_->maxDislikes()) {
            preferenceError_ = i18n::trPlural("cas.preferences.max_dislikes", personality_->maxDislikes());
            refresh();
            return;
        }
        preferenceError_.clear();
        change([&](cas::Appearance& a) {
            if (state == 0) a.preferences.erase(id);
            else a.preferences[id] = state;
        });
    });
    if (auto age = model.RegisterStruct<AgeChip>()) {
        age.RegisterMember("id", &AgeChip::id);
        age.RegisterMember("label", &AgeChip::label);
    }
    model.RegisterArray<std::vector<AgeChip>>();
    if (auto chip = model.RegisterStruct<MemberChip>()) {
        chip.RegisterMember("initial", &MemberChip::initial);
        chip.RegisterMember("name", &MemberChip::name);
        chip.RegisterMember("photo", &MemberChip::photo);
        chip.RegisterMember("color", &MemberChip::color);
        chip.RegisterMember("selected", &MemberChip::selected);
    }
    model.RegisterArray<std::vector<GridItem>>();
    model.RegisterArray<std::vector<SliderRow>>();
    model.RegisterArray<std::vector<MemberChip>>();
    model.Bind("first_name", &firstName_);
    model.Bind("family_name", &familyName_);
    model.Bind("sex", &sex_);
    model.Bind("age", &age_);
    model.Bind("ages", &ages_);
    model.Bind("tab", &tab_);
    model.Bind("category", &category_);
    model.Bind("group", &group_);
    model.Bind("age_label", &ageLabel_);
    model.Bind("funds_visible", &fundsVisible_);
    model.Bind("funds_label", &fundsLabel_);
    model.Bind("funds_total", &fundsTotal_);
    model.Bind("funds_can_add", &fundsCanAdd_);
    model.Bind("funds_can_remove", &fundsCanRemove_);
    model.BindEventCallback("funds_share", AFL_EVENT {
        // Fortune de cet adulte, par pas de StartingFunds step ; le foyer ne dépasse pas StartingFunds max.
        const auto& eco = game_.economy();
        const long long room = std::max(0LL, eco.startingFundsMax - fundsHousehold());
        long long& mine = fundsShare(static_cast<size_t>(current_));
        const long long step = (args.empty() ? 1 : args[0].Get<int>()) * eco.startingFundsStep;
        mine = std::clamp(mine + step, 0LL, mine + room);
        refreshFunds();
        refresh();
    });
    model.Bind("diploma_visible", &diplomaVisible_);
    model.Bind("diploma_levels", &diplomaLevels_);
    model.Bind("diploma_level", &diplomaLevel_);
    model.Bind("diploma_majors", &diplomaMajors_);
    model.Bind("diploma_major", &diplomaMajor_);
    model.Bind("diploma_series", &diplomaSeries_);
    model.Bind("diploma_serie", &diplomaSerie_);
    model.Bind("diploma_domains", &diplomaDomains_);
    model.Bind("diploma_domain", &diplomaDomain_);
    model.Bind("diploma_skills", &diplomaSkillsText_);
    model.Bind("class_visible", &classVisible_);
    model.Bind("class_levels", &classLevels_);
    model.Bind("class_level", &classLevel_);
    model.Bind("class_series", &classSeries_);
    model.Bind("class_serie", &classSerie_);
    model.BindEventCallback("set_class", AFL_EVENT {
        // « <niveau> » (cp, ce, cm, premier_cycle, second_cycle) ou « series:<série> ».
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        change([&](cas::Appearance& a) {
            if (id.rfind("series:", 0) == 0) a.schoolSeries = id.substr(7);
            else a.schoolClass = id;
        }, "class");
    });
    model.BindEventCallback("set_diploma", AFL_EVENT {
        // « none », « certificat » (domaine gardé ou le premier), « domain:<domaine> », « brevet », « bac » (série gardée
        // ou la première), « series:<série> », « licence » / « master » / « doctorat » (filière gardée ou la première),
        // « major:<filière> ».
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        change([&](cas::Appearance& a) {
            const auto [degree, major] = universityDegree(a.diploma);
            if (id == "none") a.diploma.clear();
            else if (id.rfind("major:", 0) == 0) a.diploma = (degree.empty() ? std::string("licence") : degree) + "_" + id.substr(6);
            else if (id.rfind("series:", 0) == 0) a.diploma = "bac_" + id.substr(7);
            else if (id.rfind("domain:", 0) == 0) a.diploma = "certificat_" + id.substr(7);
            else if (id == "certificat") a.diploma = a.diploma.rfind("certificat_", 0) == 0 || certDomains_.empty() ? a.diploma : "certificat_" + certDomains_.front();
            else if (id == "bac") a.diploma = a.diploma.rfind("bac_", 0) == 0 || bacSeries_.empty() ? a.diploma : "bac_" + bacSeries_.front();
            else if (id == "licence" || id == "master" || id == "doctorat") {
                // Même filière en changeant de niveau ; sinon la première.
                if (!major.empty()) a.diploma = id + "_" + major;
                else if (!degreeMajors_.empty()) a.diploma = id + "_" + degreeMajors_.front();
            }
            else a.diploma = id;
        }, "diploma");
    });
    model.BindEventCallback("set_group", AFL_EVENT {
        // Rouvre la dernière catégorie utilisée dans cette famille (ou la première).
        static const std::map<std::string, std::string> first{
            {"identity", "identity"}, {"look", "body"}, {"style", "outfit"}, {"mind", "traits"}};
        const std::string group = args.empty() ? "style" : args[0].Get<std::string>();
        const auto last = lastCategory_.find(group);
        const auto fallback = first.find(group);
        if (last == lastCategory_.end() && fallback == first.end()) return;
        selectCategory(last != lastCategory_.end() ? last->second : fallback->second);
    });
    hasSeparates_ = !catalog_->items("top", "F").empty() || !catalog_->items("top", "M").empty();
    model.Bind("has_separates", &hasSeparates_);
    model.Bind("name_order", &nameOrder_);
    if (auto filter = model.RegisterStruct<GridFilter>()) {
        filter.RegisterMember("id", &GridFilter::id);
        filter.RegisterMember("label", &GridFilter::label);
    }
    model.RegisterArray<std::vector<GridFilter>>();
    model.Bind("grid_filters", &gridFilters_);
    model.Bind("grid_filter", &gridFilter_);
    model.Bind("show_grid_filter", &showGridFilter_);
    model.Bind("accessory_zone", &accessoryZone_);
    model.BindEventCallback("set_accessory_zone", AFL_EVENT {
        accessoryZone_ = args.empty() ? "glasses" : args[0].Get<std::string>();
        gridFilter_ = "all";
        refreshItems();
        applyFocus();
        refresh();
    });
    model.BindEventCallback("set_grid_filter", AFL_EVENT {
        gridFilter_ = args.empty() ? "all" : args[0].Get<std::string>();
        refreshItems();
        refresh();
    });
    model.Bind("category_label", &categoryLabel_);
    model.Bind("category_icon", &categoryIcon_);
    model.Bind("category_subtitle", &categorySubtitle_);
    model.Bind("is_grid", &isGrid_);
    model.Bind("confirm_quit", &confirmQuit_);
    model.Bind("show_help", &showHelp_);
    model.Bind("error", &error_);
    model.Bind("quit_label", &quitLabel_);
    model.Bind("can_add", &canAdd_);
    model.Bind("can_remove", &canRemove_);
    model.Bind("items", &items_);
    model.Bind("skins", &skinChips_);
    model.Bind("cloth_colors", &clothColors_);
    model.BindEventCallback("set_cloth_color", AFL_EVENT {
        // Couleur du vêtement de la catégorie ouverte (vide : couleur d'origine).
        const std::string hex = args.empty() ? std::string() : args[0].Get<std::string>();
        const std::string slot = category_;
        change([&](cas::Appearance& a) {
            if (hex.empty()) a.colors.erase(slot);
            else a.colors[slot] = hex;
        }, "cloth_color");
    });
    model.BindEventCallback("pick_skin", AFL_EVENT {
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        if (!id.empty()) change([&](cas::Appearance& a) { a.skin = id; });
    });
    model.Bind("sliders", &sliders_);
    model.Bind("members", &chips_);

    model.BindEventCallback("first_name_changed", [this](Rml::DataModelHandle, Rml::Event& event, EventArgs) {
        if (const auto typed = ui::changedValue(event)) firstName_ = *typed;  // la variable liée n'est pas encore à jour
        look().firstName = firstName_;
        refreshMembers();
        refresh();
    });
    model.BindEventCallback("random_names", AFL_EVENT {
        // Le dé : prénom selon le sexe du personnage + nom de famille, tirés de data/tuning/names.xml.
        look().firstName = names_->firstName(look().sex, rng_);
        firstName_ = look().firstName;
        familyName_ = names_->lastName(rng_);
        error_.clear();
        refreshMembers();
        refresh();
    });
    model.BindEventCallback("set_sex", AFL_EVENT {
        const std::string sex = args.empty() ? "F" : args[0].Get<std::string>();
        if (sex == look().sex) return;
        change([&](cas::Appearance& a) {
            const std::string name = a.firstName;
            const auto ages = catalog_->ages(sex);
            const std::string age = std::ranges::find(ages, a.age) != ages.end() ? a.age
                                    : ages.empty()                              ? a.age
                                                                                : ages.front();
            a = randomSim(sex, age);
            a.firstName = name;
        });
    });
    model.BindEventCallback("age_changed", AFL_EVENT { applyAge(age_); });
    model.BindEventCallback("prev_category", AFL_EVENT {
        const auto it = std::ranges::find_if(kCategories, [&](const CategoryInfo& c) { return category_ == c.id; });
        const auto index = static_cast<size_t>(it - kCategories.begin());
        selectCategory(kCategories[(index + kCategories.size() - 1) % kCategories.size()].id);
    });
    model.BindEventCallback("next_category", AFL_EVENT {
        const auto it = std::ranges::find_if(kCategories, [&](const CategoryInfo& c) { return category_ == c.id; });
        const auto index = static_cast<size_t>(it - kCategories.begin());
        selectCategory(kCategories[(index + 1) % kCategories.size()].id);
    });
    model.BindEventCallback("toggle_help", AFL_EVENT {
        showHelp_ = !showHelp_;
        refresh();
    });
    model.BindEventCallback("toggle_settings", AFL_EVENT { game_.openSettings(); });
    model.BindEventCallback("set_age", AFL_EVENT { applyAge(args.empty() ? "young_adult" : args[0].Get<std::string>()); });
    model.BindEventCallback("set_tab", AFL_EVENT {
        tab_ = args.empty() ? "body" : args[0].Get<std::string>();
        refreshSliders();
        refresh();
    });
    model.BindEventCallback("set_category", AFL_EVENT {
        selectCategory(args.empty() ? "outfit" : args[0].Get<std::string>());
    });
    model.BindEventCallback("pick", AFL_EVENT {
        const std::string id = args.empty() ? std::string() : args[0].Get<std::string>();
        change([&](cas::Appearance& a) {
            if (category_ == "accessories") {   // un accessoire au plus par zone ; « Aucun » retire celui de la zone
                if (id.empty()) {
                    a.accessories.erase(accessoryZone_);
                } else {
                    a.accessories[accessoryZone_] = id;
                }
                return;
            }
            slotOf(a, category_) = id;
            // Une tenue complète remplace haut et bas ; un haut ou un bas remplace la tenue complète.
            if (category_ == "outfit") {
                a.top.clear();
                a.bottom.clear();
            } else if (category_ == "top" || category_ == "bottom") {
                a.outfit.clear();
            }
            dressFor(a);
        });
    });
    model.BindEventCallback("slider_changed", [this](Rml::DataModelHandle, Rml::Event& event, EventArgs args) {
        const auto index = static_cast<size_t>(args.empty() ? 0 : args[0].Get<int>());
        if (index >= sliders_.size()) return;
        sliders_[index].value = ui::changedNumber(event, sliders_[index].value);  // valeur du curseur à cet instant
        const SliderRow row = sliders_[index];
        change([&](cas::Appearance& a) { a.sliders[row.id] = row.value; }, "slider:" + row.id);
        if (row.id == "height") applyFocus();
    });
    model.BindEventCallback("randomize", AFL_EVENT {
        change([&](cas::Appearance& a) {
            const std::string name = a.firstName;
            a = randomSim(a.sex, a.age);
            a.firstName = name;
        });
    });
    model.BindEventCallback("undo", AFL_EVENT { undoStep(); });
    model.BindEventCallback("redo", AFL_EVENT { redoStep(); });
    model.Bind("can_undo", &canUndo_);
    model.Bind("can_redo", &canRedo_);
    model.BindEventCallback("rotate", AFL_EVENT {
        const float direction = args.empty() ? 1.0f : static_cast<float>(args[0].Get<int>());
        game_.stage().setHeading(game_.stage().heading() + direction * kRotateStep);
    });
    model.BindEventCallback("add_member", AFL_EVENT {
        if (members_.size() >= static_cast<size_t>(game_.settings().maxFamilySize)) return;
        members_.push_back(randomSim());
        undo_.emplace_back();
        redo_.emplace_back();
        current_ = static_cast<int>(members_.size()) - 1;
        lastAction_.clear();
        showMember();
    });
    model.BindEventCallback("select_member", AFL_EVENT {
        const int index = args.empty() ? 0 : args[0].Get<int>();
        if (index < 0 || index >= static_cast<int>(members_.size())) return;
        current_ = index;
        lastAction_.clear();
        tattooIndex_ = look().tattoos.empty() ? -1 : 0;
        showMember();
    });
    model.BindEventCallback("remove_member", AFL_EVENT {
        if (members_.size() <= 1) return;
        const auto index = static_cast<size_t>(current_);
        members_.erase(members_.begin() + static_cast<std::ptrdiff_t>(index));
        if (index < fundsShares_.size()) fundsShares_.erase(fundsShares_.begin() + static_cast<std::ptrdiff_t>(index));
        if (index < portraits_.size()) portraits_.erase(portraits_.begin() + static_cast<std::ptrdiff_t>(index));
        sim::FamilyRules::removeMember(static_cast<int>(index), relations_);
        pruneRelations();
        undo_.erase(undo_.begin() + static_cast<std::ptrdiff_t>(index));
        redo_.erase(redo_.begin() + static_cast<std::ptrdiff_t>(index));
        current_ = std::min(current_, static_cast<int>(members_.size()) - 1);
        showMember();
    });
    model.BindEventCallback("validate", AFL_EVENT {
        const std::string family = trim(familyName_);
        if (family.empty()) {
            error_ = i18n::tr("cas.error.family_name");
            refresh();
            return;
        }
        // Nouvelle partie (fonds de départ) ou mise à jour de la famille d'une partie existante.
        nlohmann::json save = editing_ ? *editing_
                                       : game_.saves().create(family, nlohmann::json::array(), fundsHousehold());
        save["family_name"] = family;
        // Partie existante : chaque membre garde ce que le créateur ne connaît pas (besoins, métier, état de jeu) ;
        // seules l'apparence et l'identité sont remplacées. Retrouvé par son identifiant, sinon par sa place.
        nlohmann::json members = membersJson();
        // Nouvelle famille : part des fonds de départ de chacun (comptes ouverts par la banque, sim::ensureAccounts).
        // Diplômes de départ : le plus haut choisi et ceux d'avant (examens marqués passés : on ne les repasse pas).
        if (!editing_) {
            for (size_t i = 0; i < members.size(); ++i) {
                const bool adult = isAdultAge(members_[i].age);
                members[i]["funds_share"] = adult ? std::max(0LL, fundsShare(i)) : 0LL;
                std::string top = members_[i].diploma;
                // Enfants et ados : la classe ou le cycle choisi (le jeu en déduit les jours déjà passés dans l'âge) ;
                // un ado a le certificat, et le brevet s'il est au second cycle.
                if (!adult) {
                    top.clear();
                    if (const std::string& level = members_[i].schoolClass; !level.empty()) {
                        members[i]["start_level"] = level;
                        if (!members_[i].schoolSeries.empty()) members[i]["start_series"] = members_[i].schoolSeries;
                        if (members_[i].age == "teen") top = classWithSeries_[level] ? "brevet" : "certificat";
                    }
                }
                if (top.empty()) continue;
                const bool certificate = top == "certificat" || top.rfind("certificat_", 0) == 0;
                // Domaine du certificat (s'il est le plus haut diplôme choisi).
                const std::string domain = top.rfind("certificat_", 0) == 0 ? top.substr(11) : std::string();
                nlohmann::json diplomas = nlohmann::json::array();
                nlohmann::json exams = nlohmann::json::object();
                if (top == "bac" && !bacSeries_.empty()) top = "bac_" + bacSeries_.front();
                // Série du bac : celle choisie, ou celle qui mène à la filière de la licence.
                std::string series;
                if (top.rfind("bac_", 0) == 0) series = top.substr(4);
                const auto [degree, major] = universityDegree(top);
                if (const auto m = majorBac_.find(major); !major.empty() && m != majorBac_.end()) series = m->second;
                const std::string level = top.rfind("bac_", 0) == 0 ? "bac" : !degree.empty() ? degree
                                        : certificate ? "certificat" : top;
                // Diplômes obtenus, du premier au plus haut : licence, master et doctorat dans la même filière.
                for (const std::string id : {"certificat", "brevet", "bac", "licence", "master", "doctorat"}) {
                    const bool university = id == "licence" || id == "master" || id == "doctorat";
                    if (university && degree.empty()) break;
                    const std::string full = university ? id + "_" + major : id;
                    const bool licence = university;
                    nlohmann::json entry = {{"id", full}, {"mention", "fair"}, {"average", 12.0f}, {"day", 0}};
                    if (id == std::string("bac") && !series.empty()) entry["series"] = series;
                    if (id == std::string("certificat") && !domain.empty()) entry["domain"] = domain;
                    diplomas.push_back(std::move(entry));
                    if (!licence) exams[full] = {{"passed", true}, {"average", 12.0f}, {"mention", "fair"}, {"day", 0}};
                    if (id == level) break;
                }
                members[i]["diplomas"] = std::move(diplomas);
                members[i]["exams"] = std::move(exams);
                // Compétences de départ données par le diplôme (data/tuning/diplomas.xml).
                nlohmann::json skills = members[i].value("skills", nlohmann::json::object());
                for (const auto& [skill, value] : startingSkills(top)) skills[skill] = std::max(skills.value(skill, 0), value);
                if (!skills.empty()) members[i]["skills"] = std::move(skills);
            }
        }
        if (editing_ && editing_->contains("sims")) {
            const nlohmann::json& before = (*editing_)["sims"];
            for (size_t i = 0; i < members.size(); ++i) {
                const std::string uid = members[i].value("uid", std::string());
                const nlohmann::json* old = nullptr;
                for (const auto& o : before) {
                    if (!uid.empty() && o.value("uid", std::string()) == uid) old = &o;
                }
                if (!old && uid.empty() && i < before.size()) old = &before[i];
                if (old) {
                    nlohmann::json merged = *old;
                    merged.update(members[i]);
                    members[i] = std::move(merged);
                }
            }
        }
        save["sims"] = std::move(members);
        save["relationships"] = sim::FamilyRules::toJson(relations_);
        game_.saves().write(save);
        // Photos des membres conservées avec la partie (menus, choix de la maison).
        std::error_code ignored;
        for (size_t i = 0; i < 8; ++i) {
            const auto target = SaveSystem::portrait(save, i);
            if (i < portraits_.size() && !portraits_[i].file.empty() && std::filesystem::exists(portraits_[i].file)) {
                if (!std::filesystem::equivalent(portraits_[i].file, target, ignored)) {
                    std::filesystem::copy_file(portraits_[i].file, target, std::filesystem::copy_options::overwrite_existing,
                                               ignored);
                }
            } else {
                std::filesystem::remove(target, ignored);
            }
        }
        if (!returnLot_.empty()) {  // garde-robe : retour dans la maison, avec la nouvelle tenue
            game_.showLoading<LotScreen>("loading.lot", save, returnLot_);
            return;
        }
        game_.show<NeighborhoodScreen>(save);
    });
    model.BindEventCallback("quit", AFL_EVENT { onEscape(); });
    bindTattoos(model);

    selectCategory(category_);
    showMember();
    open("create_character.rml");
}

CreateCharacterScreen::CreateCharacterScreen(Game& game, nlohmann::json save) : CreateCharacterScreen(game) {
    if (!catalog_) return;  // contenus absents : l'écran de secours est déjà affiché
    editing_ = std::move(save);
    applyFamily(*editing_, [this](size_t i) { return SaveSystem::portrait(*editing_, i); });
    toast_ = i18n::tr("cas.toast.editing", {{"family", familyName_}});
    showMember();
}

CreateCharacterScreen::CreateCharacterScreen(Game& game, nlohmann::json save, size_t member, std::string returnLot)
    : CreateCharacterScreen(game, std::move(save)) {
    if (!catalog_) return;
    returnLot_ = std::move(returnLot);
    current_ = std::clamp(static_cast<int>(member), 0, std::max(0, static_cast<int>(members_.size()) - 1));
    toast_ = i18n::tr("cas.toast.wardrobe");
    selectCategory("outfit");  // directement sur les vêtements
    showMember();
}

CreateCharacterScreen::~CreateCharacterScreen() {
    Stage3D& stage = game_.stage();
    stage.showCharacter(nullptr);
    stage.setFraming(Stage3D::Framing::Menu);
    stage.setHeading(0.0f);
}

void CreateCharacterScreen::onEscape() {
    if (!returnLot_.empty() && editing_) {  // garde-robe : on rentre dans la maison sans rien changer
        game_.showLoading<LotScreen>("loading.lot", *editing_, returnLot_);
        return;
    }
    if (!confirmQuit_) {  // 1er appui : confirmation, la famille n'est pas encore enregistrée
        confirmQuit_ = true;
        quitLabel_ = i18n::tr("cas.quit_unsaved");  // affiche aussi le bandeau de confirmation
        refresh();
        return;
    }
    game_.show<MainMenuScreen>();
}

bool CreateCharacterScreen::onEvent(SDL_Event& event) {
    if (!catalog_) return false;
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        if ((event.key.mod & SDL_KMOD_CTRL) && !event.key.repeat) {
            const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
            if (event.key.key == SDLK_Z && !shift) { undoStep(); return true; }
            if (event.key.key == SDLK_Y || (event.key.key == SDLK_Z && shift)) { redoStep(); return true; }
        }
        return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            const Rml::Element* hover = game_.context()->GetHoverElement();
            if (hover && hover->GetId() == "stage-area") {
                dragging_ = true;  // glisser sur la zone centrale fait tourner le personnage
                return true;
            }
        }
        return false;
    case SDL_EVENT_MOUSE_MOTION:
        if (dragging_) {
            game_.stage().setHeading(game_.stage().heading() + event.motion.xrel * 0.01f);
        }
        return false;  // l'interface doit continuer à suivre la souris
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (dragging_ && event.button.button == SDL_BUTTON_LEFT) {
            dragging_ = false;
            return true;
        }
        return false;
    default:
        return false;
    }
}

// ================================================================== état et rafraîchissement
void CreateCharacterScreen::change(const std::function<void(cas::Appearance&)>& mutate, const std::string& action) {
    // Les mouvements continus d'un même curseur ne créent qu'une seule étape d'annulation.
    if (action.empty() || action != lastAction_) {
        undo_[static_cast<size_t>(current_)].push_back(look());
        redo_[static_cast<size_t>(current_)].clear();
    }
    lastAction_ = action;
    toast_.clear();
    mutate(look());
    applyLook();
    error_.clear();
    confirmQuit_ = false;
    quitLabel_ = i18n::tr("common.quit");
    refreshAll();
}

void CreateCharacterScreen::showMember() {
    firstName_ = look().firstName;
    applyLook();
    refreshAll();
}

cas::Appearance CreateCharacterScreen::randomSim(const std::string& sex, const std::string& age) {
    cas::Appearance a = cas::Appearance::random(*catalog_, *names_, rng_, sex, age);
    a.aspiration = personality_->randomAspiration(a.age, rng_);
    a.preferences = personality_->randomPreferences(rng_);
    a.traits = personality_->randomTraits(a.age, rng_);
    return a;
}

void CreateCharacterScreen::refreshPersonality() {
    aspirations_.clear();
    for (const auto& asp : personality_->aspirations()) {
        const auto* bonus = personality_->trait(asp.bonusTrait);
        const auto* reward = personality_->trait(asp.rewardTrait);
        aspirations_.push_back({asp.id, asp.name, asp.description, asp.color,
                                "../../assets/ui/aspirations/" + asp.icon + ".png",
                                bonus ? bonus->name + " — " + bonus->description : "",
                                reward ? reward->name + " — " + reward->description : "",
                                !personality_->allowed(asp, look().age), asp.id == look().aspiration});
    }
    traitChips_.clear();
    chosenTraits_.clear();
    const auto& chosen = look().traits;
    const bool full = static_cast<int>(chosen.size()) >= personality_->maxTraits(look().age);
    for (const auto& trait : personality_->traits()) {
        const bool selected = std::ranges::find(chosen, trait.id) != chosen.end();
        if (trait.category == traitGroup_) {
            traitChips_.push_back({trait.id, trait.name, trait.description, selected,
                                   !selected && (full || personality_->conflicts(trait.id, chosen))});
        }
    }
    for (const auto& id : chosen) {
        if (const auto* trait = personality_->characterTrait(id)) {
            chosenTraits_.push_back({trait->id, trait->name, trait->description, true, false});
        }
    }
    traitCount_ = i18n::trPlural("cas.traits.count", personality_->maxTraits(look().age),
                                 {{"chosen", std::to_string(chosen.size())}});

    preferenceRows_.clear();
    int likes = 0;
    int dislikes = 0;
    for (const auto& [id, state] : look().preferences) {
        (state > 0 ? likes : dislikes)++;
    }
    for (const auto& pref : personality_->preferences()) {
        if (pref.category != theme_) continue;
        const auto it = look().preferences.find(pref.id);
        preferenceRows_.push_back({pref.id, pref.name, it != look().preferences.end() ? it->second : 0});
    }
    preferenceCount_ = i18n::tr("cas.preferences.count", {{"likes", std::to_string(likes)},
                                                         {"max_likes", std::to_string(personality_->maxLikes())},
                                                         {"dislikes", std::to_string(dislikes)},
                                                         {"max_dislikes", std::to_string(personality_->maxDislikes())}});
}

void CreateCharacterScreen::applyAge(const std::string& age) {
    if (age == look().age) return;
    change([&](cas::Appearance& a) {
        a.age = age;
        a.skin = catalog_->skinForAge(a.skin, a.sex, age);  // même teinte, texture de l'âge
        if (!catalog_->tattoos().allowed(age)) a.tattoos.clear();  // pas de tatouage avant l'adolescence
        dressFor(a);  // vêtements réservés à certains âges (ex. costume) : remplacés par un équivalent permis
        // Aspiration incompatible avec le nouvel âge (bébé, enfant) : on en propose une adaptée.
        const auto* asp = personality_->aspiration(a.aspiration);
        if (!asp || !personality_->allowed(*asp, age)) a.aspiration = personality_->randomAspiration(age, rng_);
        const auto maxTraits = static_cast<size_t>(personality_->maxTraits(age));
        if (a.traits.size() > maxTraits) a.traits.resize(maxTraits);  // limite fixée par data/tuning/traits.xml
    });
}

void CreateCharacterScreen::dressFor(cas::Appearance& a) const {
    auto firstOf = [&](const char* category) {
        const auto items = catalog_->items(category, a.sex, a.age);
        return items.empty() ? std::string() : items.front().id;
    };
    // Contenus non disponibles pour ce sexe / cet âge : retirés (accessoires) ou remplacés (vêtements).
    for (const char* optional : {"hair", "shoes", "hat"}) {
        std::string& slot = slotOf(a, optional);
        if (!slot.empty() && !catalog_->available(optional, slot, a.sex, a.age)) slot.clear();
    }
    std::erase_if(a.accessories, [&](const auto& entry) {
        return entry.second.empty() || !catalog_->available("acc_" + entry.first, entry.second, a.sex, a.age);
    });
    for (const char* required : {"outfit", "top", "bottom"}) {
        std::string& slot = slotOf(a, required);
        if (!slot.empty() && !catalog_->available(required, slot, a.sex, a.age)) slot = firstOf(required);
    }
    // Jamais à moitié habillé : un haut sans bas (ou l'inverse) est complété.
    if (a.outfit.empty()) {
        if (!a.top.empty() && a.bottom.empty()) a.bottom = firstOf("bottom");
        if (a.top.empty() && !a.bottom.empty()) a.top = firstOf("top");
        if (a.top.empty() && a.bottom.empty()) a.outfit = firstOf("outfit");
    }
}

void CreateCharacterScreen::selectCategory(const std::string& category) {
    category_ = category;
    // Famille de la catégorie (rail de gauche) ; mémorisée pour y revenir au même endroit.
    static const std::map<std::string, std::string> groups{
        {"identity", "identity"},
        {"body", "look"},  {"face", "look"},   {"hair", "look"},  {"brows", "look"}, {"eyes", "look"}, {"skin", "look"},
        {"tattoos", "look"},
        {"top", "style"},  {"bottom", "style"}, {"outfit", "style"}, {"shoes", "style"}, {"hat", "style"},
        {"accessories", "style"},
        {"traits", "mind"}, {"aspiration", "mind"}, {"preferences", "mind"}, {"relations", "identity"}, {"path", "identity"}};
    if (const auto g = groups.find(category); g != groups.end()) {
        group_ = g->second;
        lastCategory_[group_] = category;
    }
    const CategoryInfo& info = categoryInfo(category_);
    categoryLabel_ = i18n::tr(std::string("cas.category.") + info.id + ".label");
    categoryIcon_ = info.icon;
    categorySubtitle_ = i18n::tr(std::string("cas.category.") + info.id + ".subtitle");
    isGrid_ = category_ != "identity" && category_ != "path" && category_ != "body" && category_ != "face" && category_ != "traits" && category_ != "aspiration" &&
              category_ != "preferences" && category_ != "relations" && category_ != "tattoos";
    if (category_ == "body" || category_ == "face") {
        tab_ = category_;  // les curseurs remplacent la grille dans le panneau d'édition
    }
    // Tatouages : le premier tatouage du membre est choisi, le personnage se tourne vers lui, vêtements retirés.
    if (category_ == "tattoos" && tattooIndex_ < 0 && !look().tattoos.empty()) tattooIndex_ = 0;
    if (character_) applyLook();
    refreshTattoos();
    if (category_ == "tattoos") focusTattooZone();
    applyFocus();  // gros plan sur le visage pour les catégories de la tête
    refreshItems();
    refreshSliders();
    refresh();
}

void CreateCharacterScreen::undoStep() {
    auto& stack = undo_[static_cast<size_t>(current_)];
    if (stack.empty()) {
        toast_ = i18n::tr("cas.toast.nothing_to_undo");
        refresh();
        return;
    }
    redo_[static_cast<size_t>(current_)].push_back(look());
    look() = stack.back();
    stack.pop_back();
    lastAction_.clear();
    toast_ = i18n::tr("common.toast.undone");
    showMember();
}

void CreateCharacterScreen::redoStep() {
    auto& stack = redo_[static_cast<size_t>(current_)];
    if (stack.empty()) {
        toast_ = i18n::tr("cas.toast.nothing_to_redo");
        refresh();
        return;
    }
    undo_[static_cast<size_t>(current_)].push_back(look());
    look() = stack.back();
    stack.pop_back();
    lastAction_.clear();
    toast_ = i18n::tr("common.toast.redone");
    showMember();
}

void CreateCharacterScreen::tick() {
    updatePortraits();
    if (nameOrder_ != game_.settings().nameOrder) {  // option modifiée pendant la création
        nameOrder_ = game_.settings().nameOrder;
        model_.DirtyVariable("name_order");
    }
    // Les messages (annulé, enregistré…) s'effacent seuls après 1,5 s.
    constexpr uint64_t kToastMs = 1500;
    const uint64_t now = SDL_GetTicks();
    if (toast_ != shownToast_) {
        shownToast_ = toast_;
        toastShownAt_ = now;
    } else if (!toast_.empty() && now - toastShownAt_ > kToastMs) {
        toast_.clear();
        shownToast_.clear();
        model_.DirtyVariable("toast");
    }
}

std::filesystem::path CreateCharacterScreen::portraitDirectory() const {
    return game_.userDirectory() / "Editor Data" / "Cache" / "Portraits";
}

void CreateCharacterScreen::updatePortraits() {
    if (!catalog_ || members_.empty()) return;
    portraits_.resize(members_.size());
    const uint64_t now = SDL_GetTicks();
    // Photo terminée : elle remplace l'ancienne sur la carte du membre.
    if (const auto done = game_.stage().takeFinishedPortrait()) {
        Portrait& portrait = portraits_[static_cast<size_t>(current_)];
        std::error_code ignored;
        if (!portrait.file.empty() && portrait.file != *done && portrait.file.parent_path() == portraitDirectory()) {
            std::filesystem::remove(portrait.file, ignored);  // seulement les photos de travail, jamais celles d'un foyer
        }
        portrait.file = *done;
        portrait.look = portraitPending_;
        portraitPending_.clear();
        refreshMembers();
        model_.DirtyVariable("members");
    }
    if (!portraitPending_.empty() || previewingSkin()) return;  // pas de photo en sous-vêtements
    cas::Appearance pose = look();
    pose.firstName.clear();
    const std::string signature = pose.toJson().dump();
    Portrait& portrait = portraits_[static_cast<size_t>(current_)];
    if (signature == portrait.look) {
        portraitChangedAt_ = 0;
        return;
    }
    // Pendant qu'on règle un curseur, on attend que l'apparence se stabilise (0,4 s) ;
    // un membre sans photo est photographié tout de suite.
    if (portraitChangedAt_ == 0) portraitChangedAt_ = now;
    if (!portrait.file.empty() && now - portraitChangedAt_ < 400) return;
    portraitChangedAt_ = 0;
    const auto framing = cas::portraitFraming(*catalog_, look());
    portraitPending_ = signature;
    game_.stage().requestPortrait(portraitDirectory() / ("membre-" + std::to_string(++portraitSerial_) + ".png"),
                                  framing.eyeHeight, framing.frameHeight);
}

void CreateCharacterScreen::refreshAges() {
    ages_.clear();
    for (const std::string& id : catalog_->ages(look().sex)) {
        ages_.push_back({id, i18n::tr("age." + id)});
    }
    ageLabel_ = cas::ageGroup(look().age) ? i18n::tr("age." + look().age) : std::string();
}

void CreateCharacterScreen::applyFocus() {
    // Cadrage calculé sur la taille réelle du personnage (modèle de l'âge × curseur « Taille ») :
    // gros plan centré sur les yeux pour la tête, plan en pied sinon.
    const auto& a = look();
    const auto slider = a.sliders.find("height");
    const float heightM = catalog_->heightCm(a.sex, a.age, slider != a.sliders.end() ? slider->second : 0.0f)
                              .value_or(a.age == "baby" ? 66.0f : a.age == "child" ? 110.0f : 160.0f) / 100.0f;
    // Hauteur des yeux en proportion de la taille : la tête d'un bébé est proportionnellement plus grande.
    static const std::map<std::string, float> eyeRatio{
        {"baby", 0.80f}, {"child", 0.87f}, {"teen", 0.915f}, {"young_adult", 0.93f}, {"adult", 0.93f}, {"elder", 0.925f}};
    const auto ratio = eyeRatio.find(a.age);
    const bool closeUp = category_ == "face" || category_ == "hair" || category_ == "brows" || category_ == "eyes" ||
                         category_ == "hat" ||
                         (category_ == "accessories" && (accessoryZone_ == "beard" || accessoryZone_ == "glasses" || accessoryZone_ == "earrings" ||
                                                         accessoryZone_ == "necklace"));
    const auto* zone = category_ == "tattoos" && tattooIndex_ >= 0 && tattooIndex_ < static_cast<int>(a.tattoos.size())
                           ? catalog_->tattoos().zone(a.tattoos[static_cast<size_t>(tattooIndex_)].zone)
                           : nullptr;
    if (zone) {  // tatouage : plan rapproché sur sa zone
        game_.stage().setCreatorFocus(Stage3D::kStageTop + heightM * zone->height, 1.0f + 0.85f * heightM);
    } else if (closeUp) {
        const float eyes = heightM * (ratio != eyeRatio.end() ? ratio->second : 0.93f);
        // Visée légèrement sous les yeux (la caméra est un peu plus haute) ; recul selon la taille de la tête.
        game_.stage().setCreatorFocus(Stage3D::kStageTop + eyes - 0.03f, 0.75f + 0.45f * heightM);
    } else {
        game_.stage().setCreatorFocus(Stage3D::kStageTop + heightM * 0.52f, 2.4f + 2.3f * heightM);
    }
}

nlohmann::json CreateCharacterScreen::membersJson() {
    nlohmann::json members = nlohmann::json::array();
    for (auto& member : members_) {
        if (trim(member.firstName).empty()) member.firstName = names_->firstName(member.sex, rng_);
        members.push_back(member.toJson());
    }
    return members;
}

void CreateCharacterScreen::loadHousehold(const std::string& path) {
    HouseholdLibrary library(game_.userDirectory() / "Editor Data" / "Foyers");
    const nlohmann::json data = library.load(path);
    applyFamily(data, [&](size_t i) { return HouseholdLibrary::portrait(path, i); });
    showLibrary_ = false;
    toast_ = i18n::tr("cas.toast.loaded", {{"name", familyName_}});
    showMember();
}

void CreateCharacterScreen::applyFamily(const nlohmann::json& data,
                                        const std::function<std::filesystem::path(size_t)>& photoOf) {
    std::vector<cas::Appearance> loaded;
    // Foyers : « members » ; parties : « sims » (même format de membre).
    const auto list = data.contains("members") ? data["members"] : data.value("sims", nlohmann::json::array());
    for (const auto& m : list) loaded.push_back(cas::Appearance::fromJson(m));
    if (loaded.empty()) return;
    members_ = std::move(loaded);
    fundsShares_.clear();
    relations_.clear();
    for (const auto& r : data.value("relationships", nlohmann::json::array())) {
        relations_.push_back({r.value("from", 0), r.value("to", 0), r.value("type", std::string())});
    }
    familyName_ = data.value("family_name", std::string());
    // Photos reprises telles quelles tant que l'apparence ne change pas.
    portraits_.assign(members_.size(), {});
    portraitPending_.clear();
    for (size_t i = 0; i < members_.size(); ++i) {
        const auto photo = photoOf(i);
        if (!std::filesystem::exists(photo)) continue;
        cas::Appearance pose = members_[i];
        pose.firstName.clear();
        portraits_[i] = {photo, pose.toJson().dump()};
    }
    undo_.assign(members_.size(), {});
    redo_.assign(members_.size(), {});
    current_ = 0;
    pruneRelations();
}

void CreateCharacterScreen::pruneRelations() {
    std::vector<sim::MemberProfile> profiles;
    for (const auto& m : members_) profiles.push_back({m.sex, m.age});
    sim::FamilyRules::prune(profiles, relations_);
}

void CreateCharacterScreen::refreshRelations() {
    relationRows_.clear();
    std::vector<sim::MemberProfile> profiles;
    for (const auto& m : members_) profiles.push_back({m.sex, m.age});
    // Membre choisi pour le lien : conservé s'il existe encore, sinon le premier autre membre.
    if (relationTarget_ == current_ || relationTarget_ < 0 || relationTarget_ >= static_cast<int>(members_.size())) {
        relationTarget_ = current_ == 0 && members_.size() > 1 ? 1 : (members_.size() > 1 ? 0 : -1);
    }
    for (int other = 0; other < static_cast<int>(members_.size()); ++other) {
        if (other == current_) continue;
        const auto& m = members_[static_cast<size_t>(other)];
        RelationRow row;
        row.index = other;
        row.name = displayName(m.firstName);
        row.initial = firstCodePoint(m.firstName);
        row.info = memberInfo(m.sex, m.age);
        row.color = kChipColors[static_cast<size_t>(other) % kChipColors.size()];
        const std::string currentType = sim::FamilyRules::current(current_, other, relations_);
        const std::string self = look().firstName.empty() ? i18n::tr("cas.relations.this_character") : look().firstName;
        if (currentType.empty()) {
            row.sentence = i18n::tr("cas.relations.none_with", {{"name", row.name}});
        } else {
            // « Ama est la mère de Kofi » : forme du lien accordée et prête pour la phrase (article, élision).
            const std::string relation = i18n::trGender("relation." + currentType + ".in_sentence", look().sex);
            const bool inferred = sim::FamilyRules::inferred(current_, other, relations_);
            row.sentence = i18n::tr(inferred ? "cas.relations.sentence_inferred" : "cas.relations.sentence",
                                    {{"self", self}, {"relation", relation}, {"name", row.name}});
        }
        for (const auto& type : sim::FamilyRules::perspectives()) {
            const bool allowed = sim::FamilyRules::allowed(type, current_, other, profiles, relations_);
            if (allowed || type == currentType) {
                row.options.push_back({type, sim::FamilyRules::label(type, look().sex), type == currentType, allowed});
            }
        }
        relationRows_.push_back(std::move(row));
    }
}

void CreateCharacterScreen::refreshAll() {
    canUndo_ = !undo_[static_cast<size_t>(current_)].empty();
    canRedo_ = !redo_[static_cast<size_t>(current_)].empty();
    pruneRelations();  // l'âge ou le sexe a pu changer : on retire les liens devenus impossibles
    refreshRelations();
    sex_ = look().sex;
    age_ = look().age;
    // Barbe (hommes adultes) et nombril (adultes) : onglets cachés pour les autres.
    const bool young = age_ == "baby" || age_ == "child" || age_ == "teen";
    if ((accessoryZone_ == "beard" && (sex_ != "M" || young)) || (accessoryZone_ == "navel" && young)) {
        accessoryZone_ = "glasses";
    }
    refreshAges();
    refreshPersonality();
    applyFocus();
    refreshItems();
    refreshSliders();
    refreshTattoos();
    refreshMembers();
    refreshFunds();
    refreshDiploma();
    refresh();
}

long long& CreateCharacterScreen::fundsShare(size_t member) {
    if (fundsShares_.size() <= member) fundsShares_.resize(member + 1, -1);
    return fundsShares_[member];
}

long long CreateCharacterScreen::fundsHousehold() {
    // Somme des fortunes des adultes ; foyer sans adulte : les fonds par défaut (partagés entre les ados).
    long long total = 0;
    bool any = false;
    for (size_t i = 0; i < members_.size(); ++i) {
        if (!isAdultAge(members_[i].age)) continue;
        total += std::max(0LL, fundsShare(i));
        any = true;
    }
    return any ? total : game_.economy().startingFunds;
}

void CreateCharacterScreen::refreshDiploma() {
    // Ados : certificat au plus (ils sont au collège) ; jeunes adultes et plus : jusqu'à la licence.
    cas::Appearance& a = look();
    const bool adult = isAdultAge(a.age);
    // Enfants et ados : la classe ou le cycle (les diplômes d'avant en découlent : certificat au collège, brevet au
    // second cycle) ; adultes : le plus haut diplôme.
    diplomaVisible_ = !editing_ && adult;
    if (!adult) a.diploma.clear();
    classLevels_.clear();
    classSeries_.clear();
    const auto classes = classesByAge_.find(a.age);
    classVisible_ = !editing_ && classes != classesByAge_.end() && !classes->second.empty();
    if (classVisible_) {
        if (std::ranges::find(classes->second, a.schoolClass) == classes->second.end()) a.schoolClass = classes->second.front();
        for (const std::string& l : classes->second) classLevels_.push_back({l, i18n::tr("school.level." + l)});
        if (classWithSeries_[a.schoolClass] && !bacSeries_.empty()) {
            if (std::ranges::find(bacSeries_, a.schoolSeries) == bacSeries_.end()) a.schoolSeries = bacSeries_.front();
            for (const std::string& s : bacSeries_) classSeries_.push_back({s, i18n::tr("cas.series." + s)});
        } else {
            a.schoolSeries.clear();
        }
    } else {
        a.schoolClass.clear();
        a.schoolSeries.clear();
    }
    classLevel_ = a.schoolClass;
    classSerie_ = a.schoolSeries;
    if (a.diploma == "bac" && !bacSeries_.empty()) a.diploma = "bac_" + bacSeries_.front();  // ancien choix sans série
    if (a.diploma == "certificat" && !certDomains_.empty()) a.diploma = "certificat_" + certDomains_.front();  // sans domaine
    diplomaLevels_.clear();
    diplomaMajors_.clear();
    diplomaSeries_.clear();
    diplomaDomains_.clear();
    const bool cert = a.diploma.rfind("certificat_", 0) == 0;
    const auto [degree, major] = universityDegree(a.diploma);
    const bool licence = !degree.empty();
    const bool bac = a.diploma.rfind("bac_", 0) == 0;
    diplomaLevel_ = licence ? degree : bac ? "bac" : cert ? "certificat" : a.diploma.empty() ? "none" : a.diploma;
    diplomaDomain_ = cert ? a.diploma.substr(11) : std::string();
    diplomaMajor_ = major;
    diplomaSerie_ = bac ? a.diploma.substr(4) : std::string();
    diplomaSkillsText_.clear();
    if (!diplomaVisible_) return;
    std::vector<std::string> levels{"none", "certificat"};
    if (adult) {
        levels.push_back("brevet");
        levels.push_back("bac");
        if (!degreeMajors_.empty()) {
            levels.push_back("licence");
            levels.push_back("master");
            levels.push_back("doctorat");
        }
    }
    for (const std::string& l : levels) diplomaLevels_.push_back({l, i18n::tr("cas.diploma." + l)});
    if (licence) {
        for (const std::string& m : degreeMajors_) diplomaMajors_.push_back({m, i18n::tr("cas.major." + m)});
    }
    if (bac) {
        for (const std::string& s : bacSeries_) diplomaSeries_.push_back({s, i18n::tr("cas.series." + s)});
    }
    if (cert) {
        for (const std::string& d : certDomains_) diplomaDomains_.push_back({d, i18n::tr("cas.domain." + d)});
    }
    // Compétences de départ données par ce diplôme (et ceux d'avant).
    for (const auto& [skill, level] : startingSkills(a.diploma)) {
        if (!diplomaSkillsText_.empty()) diplomaSkillsText_ += " · ";
        diplomaSkillsText_ += i18n::tr("skill." + skill) + " " + std::to_string(level);
    }
}

std::map<std::string, int> CreateCharacterScreen::startingSkills(const std::string& diploma) const {
    // Le diplôme choisi et ceux qu'il suppose (brevet, bac de la série qui mène à la filière) ; niveau le plus haut.
    std::vector<std::string> chain;
    if (diploma.empty()) return {};
    if (diploma.rfind("certificat", 0) == 0) {
        chain.push_back(diploma);  // certificat (et son domaine)
    } else {
        chain.push_back("certificat");
        chain.push_back("brevet");
    }
    if (diploma.rfind("bac_", 0) == 0) chain.push_back(diploma);
    // Master et doctorat : les compétences de la licence de la même filière, +1 et +2 (au plus 10).
    const auto [degree, major] = universityDegree(diploma);
    int bonus = 0;
    if (!degree.empty()) {
        const auto bac = majorBac_.find(major);
        if (bac != majorBac_.end() && !bac->second.empty()) chain.push_back("bac_" + bac->second);
        chain.push_back("licence_" + major);
        bonus = degree == "doctorat" ? 2 : degree == "master" ? 1 : 0;
    }
    std::map<std::string, int> out;
    for (const std::string& d : chain) {
        const auto it = diplomaSkills_.find(d);
        if (it == diplomaSkills_.end()) continue;
        const bool university = d.rfind("licence_", 0) == 0;
        for (const auto& [skill, level] : it->second) out[skill] = std::max(out[skill], std::min(10, level + (university ? bonus : 0)));
    }
    return out;
}
void CreateCharacterScreen::refreshFunds() {
    // Seulement pour une nouvelle famille, et pour les adultes (les ados ouvrent un compte vide, les enfants ont de
    // l'argent de poche donné par un adulte).
    // Chaque adulte règle sa propre fortune ; ceux qui n'ont rien réglé reçoivent une part égale des fonds par défaut,
    // dans la limite de ce qui reste sous le maximum du foyer.
    const auto& eco = game_.economy();
    fundsVisible_ = !editing_ && isAdultAge(look().age);
    fundsLabel_.clear();
    fundsTotal_.clear();
    long long set = 0;
    size_t adults = 0;
    for (size_t i = 0; i < members_.size(); ++i) {
        if (!isAdultAge(members_[i].age)) continue;
        ++adults;
        if (fundsShare(i) >= 0) set += fundsShare(i);
    }
    const long long each = adults ? eco.startingFunds / static_cast<long long>(adults) / 1000 * 1000 : 0;
    for (size_t i = 0; i < members_.size(); ++i) {
        if (!isAdultAge(members_[i].age) || fundsShare(i) >= 0) continue;
        fundsShare(i) = std::clamp(each, 0LL, std::max(0LL, eco.startingFundsMax - set));
        set += fundsShare(i);
    }
    if (!fundsVisible_) return;
    const long long mine = fundsShare(static_cast<size_t>(current_));
    const long long total = fundsHousehold();
    fundsLabel_ = eco.format(mine);
    fundsTotal_ = i18n::tr("cas.identity.funds_total", {{"total", eco.format(total)}, {"max", eco.format(eco.startingFundsMax)}});
    fundsCanAdd_ = total < eco.startingFundsMax;
    fundsCanRemove_ = mine > 0;
}

void CreateCharacterScreen::refreshItems() {
    items_.clear();
    skinChips_.clear();
    for (const auto& swatch : catalog_->skins(look().sex, look().age)) {
        skinChips_.push_back({swatch.id, "", "", swatch.color, swatch.id == look().skin});
    }
    if (!isGrid_) return;
    std::string selected;
    if (category_ == "accessories") {
        const auto it = look().accessories.find(accessoryZone_);
        selected = it != look().accessories.end() ? it->second : std::string();
    } else {
        selected = slotOf(look(), category_);
    }
    const auto uiDir = game_.root() / "data" / "ui";
    if (category_ == "skin" || category_ == "eyes") {
        const auto swatches = category_ == "skin" ? catalog_->skins(look().sex, look().age) : catalog_->eyes();
        for (const auto& swatch : swatches) {
            items_.push_back({swatch.id, "", "", swatch.color, swatch.id == selected});
        }
        return;
    }
    if (std::ranges::find(kOptionalCategories, category_) != kOptionalCategories.end()) {
        items_.push_back({"", i18n::tr("cas.none." + category_), "", "", selected.empty()});
    }
    // Coiffures : filtres par style (courtes, mi-longues, longues, bouclées, attachées ; data/tuning/hair_styles.xml),
    // seulement ceux qui ont au moins une coiffure pour ce personnage. Tout ce que montre la grille va à son sexe et son
    // âge : un filtre « Homme / Mixte » ne voulait rien dire pour le joueur.
    const std::string source = category_ == "accessories" ? "acc_" + accessoryZone_ : category_;
    const auto all = catalog_->items(source, look().sex, look().age);
    gridFilters_.clear();
    if (category_ == "hair") {
        gridFilters_.push_back({"all", i18n::tr("cas.filter.all")});
        for (const std::string& style : catalog_->hairStyles()) {
            if (std::ranges::any_of(all, [&](const cas::Item& i) { return catalog_->hairStyle(i.id) == style; })) {
                gridFilters_.push_back({style, i18n::tr("cas.hair_style." + style)});
            }
        }
    }
    // Couleurs du vêtement porté dans cette catégorie : une palette (teinte appliquée au modèle), plus « d'origine ».
    clothColors_.clear();
    if (category_ == "top" || category_ == "bottom" || category_ == "outfit" || category_ == "shoes" || category_ == "hat") {
        static const char* kPalette[] = {"#FFFFFF", "#2B2B2E", "#8C1A1F", "#1E3A6E", "#2E6B4A", "#C8A15A", "#E7C9A9", "#B4738F", "#6E4B8C", "#E08A3C"};
        const auto current = look().colors.find(category_);
        clothColors_.push_back({"", i18n::tr("cas.color.original"), "", "", current == look().colors.end()});
        for (const char* c : kPalette) clothColors_.push_back({c, "", "", c, current != look().colors.end() && current->second == c});
    } else if (category_ == "hair") {  // couleur des cheveux (et des sourcils) : nuances naturelles
        const auto current = look().colors.find("hair");
        clothColors_.push_back({"", i18n::tr("cas.color.original"), "", "", current == look().colors.end()});
        for (const char* c : cas::kHairColors) {
            clothColors_.push_back({c, "", "", c, current != look().colors.end() && current->second == c});
        }
    }
    // Vêtements : filtres par style (streetwear, old money, Y2K, casual moderne, soirée et luxe, sport ;
    // data/tuning/clothing_styles.xml), seulement les styles qui ont au moins un vêtement pour ce personnage.
    const bool clothing = category_ == "top" || category_ == "bottom" || category_ == "outfit" || category_ == "shoes" || category_ == "hat";
    if (clothing) {
        gridFilters_.push_back({"all", i18n::tr("cas.filter.all")});
        for (const std::string& style : catalog_->clothingStyles()) {
            if (std::ranges::any_of(all, [&](const cas::Item& i) { return catalog_->clothingStyle(i.id, style); })) {
                gridFilters_.push_back({style, i18n::tr("cas.cloth_style." + style)});
            }
        }
    }
    showGridFilter_ = gridFilters_.size() > 2;
    if (!showGridFilter_ || std::ranges::none_of(gridFilters_, [&](const GridFilter& f) { return f.id == gridFilter_; })) {
        gridFilter_ = "all";
    }
    for (const auto& item : all) {
        if (gridFilter_ != "all" && (clothing ? !catalog_->clothingStyle(item.id, gridFilter_) : catalog_->hairStyle(item.id) != gridFilter_)) continue;
        const std::string thumb = std::filesystem::exists(item.thumb)
                                      ? std::filesystem::relative(item.thumb, uiDir).generic_string()
                                      : std::string();
        items_.push_back({item.id, i18n::trData("item." + item.id + ".label", item.label), thumb, "", item.id == selected});
    }
}

void CreateCharacterScreen::refreshSliders() {
    sliders_.clear();
    for (const auto& slider : catalog_->sliders()) {
        if (slider.group != tab_ || !slider.applies(look().sex, look().age)) continue;
        const auto it = look().sliders.find(slider.id);
        const auto icon = kSliderIcons.find(slider.id);
        const float value = it != look().sliders.end() ? it->second : 0.0f;
        std::string label = i18n::trData("slider." + slider.id + ".label", slider.label);
        if (slider.down.empty() && slider.up.empty()) {
            if (const auto cm = catalog_->heightCm(look().sex, look().age, value)) {
                std::string height;
                if (game_.settings().heightUnit == "ft") {
                    const int inches = static_cast<int>(std::lround(*cm / 2.54f));
                    height = i18n::tr("unit.height.ft", {{"feet", std::to_string(inches / 12)},
                                                         {"inches", std::to_string(inches % 12)}});
                } else {
                    height = i18n::tr("unit.height.cm", {{"value", std::to_string(static_cast<int>(std::lround(*cm)))}});
                }
                label = i18n::tr("cas.slider.with_value", {{"label", label}, {"value", height}});
            }
        }
        sliders_.push_back({slider.id, label, icon != kSliderIcons.end() ? icon->second : std::string(), value});
    }
}

void CreateCharacterScreen::refreshMembers() {
    chips_.clear();
    for (size_t i = 0; i < members_.size(); ++i) {
        const std::string& name = members_[i].firstName;
        chips_.push_back({firstCodePoint(name), kChipColors[i % kChipColors.size()], static_cast<int>(i) == current_,
                          displayName(name),
                          i < portraits_.size() && !portraits_[i].file.empty() ? portraits_[i].file.generic_string()
                                                                               : std::string()});
    }
    canAdd_ = members_.size() < std::min(kMaxMembers, static_cast<size_t>(game_.settings().maxFamilySize));
    canRemove_ = members_.size() > 1;
}

void CreateCharacterScreen::loadPersonality() {
    // Les membres ne gardent que des identifiants (traits, aspiration, goûts) : recharger les données
    // pour changer de langue ne touche pas au travail en cours.
    personality_ = std::make_unique<sim::Personality>(game_.root());
    themes_.clear();
    traitGroups_.clear();
    for (const auto& pref : personality_->preferences()) {
        if (std::ranges::find(themes_, pref.category, &Theme::id) == themes_.end()) {
            themes_.push_back({pref.category, pref.categoryName});
        }
    }
    for (const auto& trait : personality_->traits()) {
        if (std::ranges::find(traitGroups_, trait.category, &Theme::id) == traitGroups_.end()) {
            traitGroups_.push_back({trait.category, trait.categoryName});
        }
    }
}

void CreateCharacterScreen::refreshLibrary() {
    households_.clear();
    if (!showLibrary_) return;
    HouseholdLibrary library(game_.userDirectory() / "Editor Data" / "Foyers");
    for (const auto& h : library.list()) {
        HouseholdRow row{h.path.string(), h.name,
                         i18n::trPlural("cas.library.info", h.memberCount, {{"date", formatDate(h.savedAt)}}), {}};
        size_t index = 0;
        for (const auto& data : h.members) {
            const auto photo = HouseholdLibrary::portrait(h.path, index++);
            const cas::Appearance m = cas::Appearance::fromJson(data);
            const auto* skin = catalog_->skin(m.skin);
            row.members.push_back({firstCodePoint(m.firstName), m.firstName.empty() ? "?" : m.firstName,
                                   memberInfo(m.sex, cas::ageGroup(m.age) ? m.age : std::string("adult")),
                                   skin ? skin->color : std::string("#DCC6E0"),
                                   std::filesystem::exists(photo) ? photo.generic_string() : std::string()});
        }
        households_.push_back(std::move(row));
    }
}

void CreateCharacterScreen::retranslate() {
    // Famille en cours, membre choisi, catégorie, onglets et saisies restent tels quels ;
    // seuls les textes calculés ici changent. Les messages passagers sont retirés.
    loadPersonality();
    toast_.clear();
    shownToast_.clear();
    error_.clear();
    preferenceError_.clear();
    quitLabel_ = i18n::tr(confirmQuit_ ? "cas.quit_unsaved" : "common.quit");
    refreshLibrary();
    selectCategory(category_);
    refreshAll();
}

} // namespace afl::game
