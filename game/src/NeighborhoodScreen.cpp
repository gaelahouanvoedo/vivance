// Choix de la maison : la famille vient d'être créée et choisit où vivre dans le quartier.
#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "SchoolText.hpp"
#include "Stage3D.hpp"
#include "world/NeighborhoodView.hpp"
#include "cas/Catalog.hpp"
#include "cas/CharacterAssembly.hpp"
#include "cas/PortraitFraming.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "sim/CityCouples.hpp"
#include "sim/Ledger.hpp"
#include "sim/Social.hpp"

#include "afl/scene/SkinnedModel.hpp"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <RmlUi/Core.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include "afl/core/Log.hpp"

#define AFL_EVENT [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)

namespace afl::game {
namespace {

constexpr std::array kMemberColors{"#10B981", "#F5B83D", "#F0524F", "#22C1C3", "#8E5CF7", "#FF9575", "#0E9F6E", "#FFD06B"};

std::string firstLetter(const std::string& text) {
    if (text.empty()) return "?";
    size_t length = 1;
    while (length < text.size() && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) ++length;
    return text.substr(0, length);
}

// Sur-titre du panneau d'un lieu (place.kind.<kind> dans data/lang).
std::string kindLabel(const std::string& kind) {
    static constexpr std::array kKinds{"home", "land", "shop", "leisure", "education", "public"};
    const bool known = std::ranges::find(kKinds, kind) != kKinds.end();
    return i18n::tr("place.kind." + (known ? kind : std::string("public")));
}

// Distance lisible : « 2,4 km » (fr) / « 2.4 km » (en).
std::string kilometres(double km) {
    const long long tenths = std::llround(km * 10.0);
    const char separator = i18n::current().language() == "fr" ? ',' : '.';
    return i18n::current().formatInteger(tenths / 10) + separator + std::to_string(tenths % 10);
}

constexpr float kVehicleScale = 2.2f;   // voitures grossies sur la maquette (lisibles vues de haut)
constexpr float kLaneOffset = 1.6f;     // on roule à droite
constexpr float kApproachSpeed = 26.0f; // mètres de maquette par seconde

} // namespace

NeighborhoodScreen::NeighborhoodScreen(Game& game, nlohmann::json save)
    : Screen(game, "hood"), save_(std::move(save)) {
    neighborhoods_ = world::Neighborhood::loadAll(game_.root() / "data" / "tuning" / "neighborhoods.xml");
    const world::Neighborhood& hood = neighborhoods_.front();
    view_ = std::make_unique<world::NeighborhoodView>(game_.scene(), hood);
    // Lieu retiré de la ville (aire de jeux, terrains de foot et de basket, 1er décembre 2026) : une partie laissée là
    // reprend au logement, et les membres qui s'y trouvaient rentrent chez eux.
    if (const std::string home = save_.value("home", nlohmann::json::object()).value("lot", std::string()); !home.empty()) {
        const auto known = [&](const std::string& id) { return std::ranges::any_of(hood.lots, [&](const world::Lot& l) { return l.id == id; }); };
        if (save_.contains("location") && save_["location"].is_object() && !known(save_["location"].value("lot", home))) {
            if (save_.contains("live") && save_["live"].is_object()) save_["live"].erase(save_["location"].value("lot", std::string()));
            save_["location"]["lot"] = home;
        }
        if (save_.contains("sims") && save_["sims"].is_array()) {
            for (auto& member : save_["sims"]) {
                if (member.is_object() && member.contains("place") && member["place"].is_string() &&
                    !member["place"].get<std::string>().empty() && !known(member["place"].get<std::string>())) {
                    member["place"] = home;
                }
            }
        }
    }
    roads_ = std::make_unique<world::RoadNetwork>(hood.roads);
    transport_ = sim::Transport::load(game_.root() / "data" / "tuning" / "transport.xml");
    rideApp_ = transport_.appName;
    // Le temps de la partie reprend là où la sauvegarde l'avait laissé.
    timeTuning_ = sim::TimeTuning::load(game_.root() / "data" / "tuning" / "time.xml");
    careers_ = sim::Careers::load(game_.root() / "data" / "tuning" / "careers.xml");
    aging_ = sim::AgingTuning::load(game_.root() / "data" / "tuning" / "aging.xml");
    time_ = std::make_unique<sim::TimeSession>(save_, timeTuning_, careers_, aging_);
    utilitiesTuning_ = sim::UtilitiesTuning::load(game_.root() / "data" / "tuning" / "utilities.xml");
    bankTuning_ = sim::BankTuning::load(game_.root() / "data" / "tuning" / "bank.xml");
    time_->attachUtilities(utilitiesTuning_);  // factures du foyer (électricité, eau, taxe)
    time_->attachBank(bankTuning_);            // épargne et micro-crédits
    schoolTuning_ = sim::SchoolTuning::load(game_.root());
    time_->attachSchool(schoolTuning_);        // école : les élèves vont en classe même quand on regarde la ville
    time_->setNormalRate(timeTuning_.normalMinutesPerSecond);
    time_->setLifespan(game_.settings().lifespan);
    lastTicks_ = SDL_GetTicks();
    game_.stage().showNeighborhood(view_.get());
    game_.stage().setFraming(Stage3D::Framing::Neighborhood);
    {   // Ciel de l'heure de jeu au-dessus de la maquette de la ville (beau temps).
        const auto tuning = world::SkyTuning::load(game_.root() / "data" / "tuning" / "sky.xml");
        const double hour = time_->clock().timeOfDayHours();
        const float day = std::min(glm::smoothstep(5.2f, 7.0f, static_cast<float>(hour)),
                                   1.0f - glm::smoothstep(18.0f, 19.8f, static_cast<float>(hour)));
        world::SkyTuning::Weather sw;
        sw.day = day;
        game_.stage().setSky(tuning.state(tuning.at(hour, 330.0f, static_cast<double>(time_->clock().totalMinutes()) / 1440.0), sw));
    }

    familyName_ = save_.value("family_name", std::string("?"));
    hoodName_ = i18n::neighborhoodText(hood, "name");
    hoodDescription_ = i18n::neighborhoodText(hood, "description");
    const auto members = save_.value("sims", nlohmann::json::array());
    for (size_t i = 0; i < members.size(); ++i) {
        const std::string name = members[i].value("first_name", std::string());
        const auto photo = SaveSystem::portrait(save_, i);
        const std::string uid = members[i].value("uid", std::string());
        // Au travail, ou pas du voyage (resté sur un autre terrain, pas choisi pour venir) : il ne monte pas dans le
        // taxi et ne paie rien.
        bool atWork = members[i].value("at_work", false) || members[i].value("at_school", false);  // au travail ou en classe
        if (save_.contains("pending_riders")) {
            atWork = atWork || !std::ranges::any_of(save_["pending_riders"], [&](const nlohmann::json& r) { return r.get<std::string>() == uid; });
        } else if (const std::string place = members[i].value("place", std::string());
                   !place.empty() && place != save_.value("location", nlohmann::json::object()).value("lot", std::string())) {
            atWork = true;  // pas là où se trouve la famille
        }
        family_.push_back({name.empty() ? "?" : name, firstLetter(name), kMemberColors[i % kMemberColors.size()],
                           std::filesystem::exists(photo) ? photo.generic_string() : std::string(), uid, false,
                           !atWork && save_.contains("accounts") && save_["accounts"].contains(uid), atWork});
    }

    auto model = beginModel();
    if (auto tag = model.RegisterStruct<LotTag>()) {
        tag.RegisterMember("index", &LotTag::index);
        tag.RegisterMember("name", &LotTag::name);
        tag.RegisterMember("price", &LotTag::price);
        tag.RegisterMember("left", &LotTag::left);
        tag.RegisterMember("top", &LotTag::top);
        tag.RegisterMember("visible", &LotTag::visible);
        tag.RegisterMember("selected", &LotTag::selected);
        tag.RegisterMember("owned", &LotTag::owned);
        tag.RegisterMember("affordable", &LotTag::affordable);
        tag.RegisterMember("house", &LotTag::house);
        tag.RegisterMember("place", &LotTag::place);
        tag.RegisterMember("icon", &LotTag::icon);
        tag.RegisterMember("here", &LotTag::here);
    }
    if (auto option = model.RegisterStruct<RideOption>()) {
        option.RegisterMember("id", &RideOption::id);
        option.RegisterMember("name", &RideOption::name);
        option.RegisterMember("price", &RideOption::price);
        option.RegisterMember("detail", &RideOption::detail);
        option.RegisterMember("selected", &RideOption::selected);
        option.RegisterMember("affordable", &RideOption::affordable);
    }
    model.RegisterArray<std::vector<RideOption>>();
    if (auto unit = model.RegisterStruct<UnitRow>()) {
        unit.RegisterMember("index", &UnitRow::index);
        unit.RegisterMember("name", &UnitRow::name);
        unit.RegisterMember("price", &UnitRow::price);
        unit.RegisterMember("free", &UnitRow::free);
        unit.RegisterMember("mine", &UnitRow::mine);
        unit.RegisterMember("affordable", &UnitRow::affordable);
        unit.RegisterMember("vacant", &UnitRow::vacant);
    }
    model.RegisterArray<std::vector<UnitRow>>();
    model.Bind("units", &units_);
    model.BindEventCallback("rent_unit", AFL_EVENT {
        const int u = args.empty() ? -1 : args[0].Get<int>();
        if (selected_ < 0 || u < 0 || u >= static_cast<int>(units_.size())) return;
        const UnitRow& row = units_[static_cast<size_t>(u)];
        if (row.free && row.affordable) move(selected_, "tenant", row.index);
    });
    model.RegisterArray<std::vector<LotTag>>();
    if (auto member = model.RegisterStruct<FamilyMember>()) {
        member.RegisterMember("name", &FamilyMember::name);
        member.RegisterMember("initial", &FamilyMember::initial);
        member.RegisterMember("color", &FamilyMember::color);
        member.RegisterMember("photo", &FamilyMember::photo);
        member.RegisterMember("payer", &FamilyMember::payer);
        member.RegisterMember("can_pay", &FamilyMember::canPay);
        member.RegisterMember("at_work", &FamilyMember::atWork);
    }
    model.Bind("payer_label", &payerLabel_);
    model.BindEventCallback("choose_payer", AFL_EVENT {
        const int i = args.empty() ? -1 : args[0].Get<int>();
        if (i >= 0 && i < static_cast<int>(family_.size())) choosePayer(family_[static_cast<size_t>(i)].uid);
    });
    model.RegisterArray<std::vector<FamilyMember>>();
    model.Bind("tags", &tags_);
    model.Bind("family", &family_);
    model.Bind("family_name", &familyName_);
    model.Bind("funds", &fundsLabel_);
    model.Bind("hood_name", &hoodName_);
    model.Bind("banner_title", &bannerTitle_);
    model.Bind("hood_description", &hoodDescription_);
    model.Bind("toast", &toast_);
    model.Bind("has_selection", &hasSelection_);
    model.Bind("sel_house", &selHouse_);
    model.Bind("sel_place", &selPlace_);
    model.Bind("sel_kind", &selKind_);
    model.Bind("sel_activities", &selActivities_);
    model.Bind("sel_owned", &selOwned_);
    model.Bind("can_buy", &canBuy_);
    model.Bind("for_sale", &forSale_);
    model.Bind("sel_investment", &selInvestment_);
    model.Bind("land_owned", &landOwned_);
    model.Bind("can_sell", &canSell_);
    model.Bind("sell_label", &sellLabel_);
    model.BindEventCallback("sell_land", AFL_EVENT { sellLand(); });
    model.Bind("sel_name", &selName_);
    model.Bind("sel_facts", &selFacts_);
    model.Bind("sel_description", &selDescription_);
    model.Bind("sel_price", &selPrice_);
    model.Bind("buy_label", &buyLabel_);
    model.Bind("buy_hint", &buyHint_);
    model.BindEventCallback("select_lot", AFL_EVENT { select(args.empty() ? -1 : args[0].Get<int>()); });
    model.BindEventCallback("close_selection", AFL_EVENT { select(-1); });
    model.BindEventCallback("buy", AFL_EVENT { buy(); });
    model.BindEventCallback("rent", AFL_EVENT { rent(); });
    model.Bind("can_rent", &canRent_);
    model.Bind("can_travel", &canTravel_);
    model.Bind("can_enter_place", &canEnterPlace_);
    model.Bind("travel_label", &travelLabel_);
    model.Bind("ride_options", &rideOptions_);
    model.Bind("ride_stage", &rideStage_);
    model.Bind("ride_app", &rideApp_);
    model.Bind("ride_from", &rideFrom_);
    model.Bind("ride_to", &rideTo_);
    model.Bind("ride_summary", &rideSummary_);
    model.Bind("ride_status", &rideStatus_);
    model.Bind("ride_confirm", &rideConfirm_);
    model.Bind("can_confirm_ride", &canConfirmRide_);
    model.Bind("clock_time", &clockTime_);
    model.Bind("clock_date", &clockDate_);
    model.Bind("clock_speed", &clockSpeed_);
    model.BindEventCallback("set_speed", AFL_EVENT {
        if (!args.empty()) setSpeed(static_cast<sim::GameSpeed>(std::clamp(args[0].Get<int>(), 0, 3)));
    });
    model.BindEventCallback("order_taxi", AFL_EVENT { openRide(); });
    model.BindEventCallback("ride_class", AFL_EVENT {
        if (!args.empty()) chooseRide(args[0].Get<Rml::String>());
    });
    model.BindEventCallback("confirm_ride", AFL_EVENT { confirmRide(); });
    model.BindEventCallback("cancel_ride", AFL_EVENT { cancelRide(); });
    model.Bind("rent_label", &rentLabel_);
    model.BindEventCallback("edit_family", AFL_EVENT {
        game_.saves().write(save_);
        game_.show<CreateCharacterScreen>(save_);
    });
    model.BindEventCallback("main_menu", AFL_EVENT { onEscape(); });
    model.BindEventCallback("options", AFL_EVENT { game_.openSettings(); });
    model.BindEventCallback("enter_lot", AFL_EVENT {
        if (selected_ < 0) return;
        game_.saves().write(save_);
        game_.showLoading<LotScreen>("loading.lot", save_, view_->neighborhood().lots[static_cast<size_t>(selected_)].id);
    });

    // Qui paie : le personnage choisi la dernière fois, sinon le payeur des factures.
    {
        std::string active = save_.value("active_sim", std::string());
        if (!save_.contains("accounts") || !save_["accounts"].contains(active)) active = sim::billPayer(save_);
        const auto canPay = [&](const std::string& uid) {
            return std::ranges::any_of(family_, [&](const FamilyMember& m) { return m.uid == uid && m.canPay; });
        };
        if (!canPay(active)) {  // au travail : le premier qui est là et peut payer
            for (const FamilyMember& m : family_) {
                if (m.canPay) {
                    active = m.uid;
                    break;
                }
            }
        }
        choosePayer(active);
    }
    fundsLabel_ = game_.economy().format(funds());
    view_->setOwned(ownedLot());
    if (const auto home = save_.find("home"); home != save_.end() && home->is_object()) {
        tenure_ = home->value("tenure", std::string("owner"));
    }
    for (size_t i = 0; i < family_.size(); ++i) {
        if (family_[i].photo.empty()) missingPhotos_.push_back(i);
    }
    tags_.resize(hood.lots.size());
    refreshClock();
    refreshTags();  // positions valides dès la première image
    select(ownedLot());
    // Taxi commandé depuis le téléphone (mode vie) : la destination est déjà choisie, la commande s'ouvre.
    if (save_.contains("pending_ride")) {
        const std::string to = save_["pending_ride"].get<std::string>();
        save_.erase("pending_ride");
        for (size_t i = 0; i < hood.lots.size(); ++i) {
            if (hood.lots[i].id != to) continue;
            select(static_cast<int>(i));
            openRide();
        }
    }
    open("neighborhood.rml");
}

NeighborhoodScreen::~NeighborhoodScreen() {
    game_.stage().showCharacter(nullptr);
    game_.stage().showNeighborhood(nullptr);
    game_.stage().setSky(std::nullopt);
    game_.stage().setFraming(Stage3D::Framing::Menu);
}

void NeighborhoodScreen::onEscape() {
    // Échap ferme d'abord l'application de VTC ; une course déjà en route se termine (et se paie).
    if (trip_.stage == RideStage::Quote || trip_.stage == RideStage::Waiting) {
        cancelRide();
        return;
    }
    if (trip_.stage == RideStage::Riding) finishRide();
    game_.saves().write(save_);
    game_.show<MainMenuScreen>();
}

void NeighborhoodScreen::retranslate() {
    hoodName_ = i18n::neighborhoodText(view_->neighborhood(), "name");
    hoodDescription_ = i18n::neighborhoodText(view_->neighborhood(), "description");
    fundsLabel_ = game_.economy().format(funds());
    toast_.clear();
    shownMinute_ = -1;
    refreshClock();
    refreshSelection();
    refreshRide();
    refreshTags();
}

// Locataire qui part : loyer au prorata des jours occupés ce mois-ci (positif : jours payés d'avance rendus ; négatif :
// loyers impayés retenus).
static long long leavingRent(const nlohmann::json& save, const sim::TimeSession& time) {
    const auto& home = save["home"];
    if (home.value("tenure", std::string("owner")) != "tenant") return 0;
    return sim::Economy::rentOnLeave(home.value("rent", 0LL), home.value("paid_through_month", time.month()), time.month(),
                                     time.dayOfMonth(), time.daysPerMonth());
}

// Argent récupéré en quittant le logement actuel : revente (propriétaire) ou caution rendue et loyer au prorata
// (locataire).
static long long leavingRefund(const nlohmann::json& save, const std::vector<world::Lot>& lots, int owned,
                               const sim::TimeSession& time) {
    if (owned < 0) return 0;
    const auto& home = save["home"];
    if (home.value("tenure", std::string("owner")) == "tenant") return home.value("deposit", 0LL) + leavingRent(save, time);
    if (save.value("keep_home", false)) return 0;   // gardé (appli Immobilier) : il devient un bien à louer
    return lots[static_cast<size_t>(owned)].price;
}

long long NeighborhoodScreen::funds() const {
    return sim::hasAccounts(save_) ? sim::balance(save_, payerUid_) : save_.value("money", 0LL);
}

void NeighborhoodScreen::choosePayer(const std::string& uid) {
    if (!sim::hasAccounts(save_) || !save_["accounts"].contains(uid)) return;
    for (const FamilyMember& m : family_) {
        if (m.uid == uid && m.atWork) {  // au travail : il ne paie pas d'ici
            toast_ = i18n::tr("live.toast.at_work", {{"name", m.name}});
            toastAt_ = SDL_GetTicks();
            refresh();
            return;
        }
    }
    payerUid_ = uid;
    save_["active_sim"] = uid;
    std::string name;
    for (auto& m : family_) {
        m.payer = m.uid == uid;
        if (m.payer) name = m.name;
    }
    payerLabel_ = i18n::tr("hood.payer", {{"name", name}});
    fundsLabel_ = game_.economy().format(funds());
    if (model_) {
        model_.DirtyVariable("family");
        model_.DirtyVariable("payer_label");
        model_.DirtyVariable("funds");
    }
    if (view_ && !tags_.empty()) {  // écran déjà prêt (pas pendant la construction)
        refreshSelection();
        refreshRide();
        refreshTags();
    }
}

int NeighborhoodScreen::ownedLot() const {
    const auto home = save_.find("home");
    if (home == save_.end() || !home->is_object()) return -1;
    const auto& lots = view_->neighborhood().lots;
    const std::string id = home->value("lot", std::string());
    const auto it = std::ranges::find(lots, id, &world::Lot::id);
    return it != lots.end() ? static_cast<int>(it - lots.begin()) : -1;
}

void NeighborhoodScreen::select(int lot) {
    selected_ = lot;
    view_->setSelected(lot);
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::refreshSelection() {
    const auto& lots = view_->neighborhood().lots;
    // Titre de la carte : choisir où vivre tant que la famille n'a pas de logement, sinon où aller.
    const int home = ownedLot();
    const int location = locationLot();
    bannerTitle_ = home < 0         ? i18n::tr("hood.title")
                   : location == home ? i18n::tr("hood.title_home")
                                      : i18n::tr("hood.title_away", {{"place", i18n::placeText(lots[static_cast<size_t>(location)], "name")}});
    hasSelection_ = selected_ >= 0 && selected_ < static_cast<int>(lots.size());
    if (!hasSelection_) return;
    const world::Lot& lot = lots[static_cast<size_t>(selected_)];
    const sim::Economy& economy = game_.economy();
    selName_ = i18n::placeText(lot, "name");
    selKind_ = kindLabel(lot.kind);
    // Maison d'une famille d'habitants : ni à vendre ni à louer ; on va leur rendre visite comme dans un lieu.
    const std::string household = sim::householdName(save_, lot.id);
    selPlace_ = !lot.residential() || !household.empty();
    selActivities_ = i18n::placeText(lot, "activities");
    // Sorties : un taxi emmène la famille de là où elle est (sa maison au départ) vers un lieu ou chez elle.
    const int here = locationLot();
    const bool atHome = ownedLot() >= 0;
    canTravel_ = trip_.stage == RideStage::None && atHome && selected_ != here &&
                 (!lot.residential() || selected_ == ownedLot());
    travelLabel_ = i18n::tr(selected_ == ownedLot() ? "ride.go_home" : "ride.order", {{"app", transport_.appName}});
    auto travelHint = [&]() -> std::string {
        if (!atHome) return i18n::tr("ride.hint.no_home");
        if (selected_ == here) return i18n::tr("ride.hint.here");
        const auto route = roads_->route(lots[static_cast<size_t>(here)].center, lot.center);
        if (!route.found || transport_.classes.empty()) return {};
        const auto q = transport_.quote(transport_.classes.front(), route.length * view_->neighborhood().realScale / 1000.0,
                                        std::max(1, static_cast<int>(std::ranges::count_if(family_, [](const FamilyMember& m) { return !m.atWork; }))));
        return i18n::tr("ride.hint.estimate", {{"app", transport_.appName},
                                               {"class", i18n::tr("ride.class." + transport_.classes.front().id)},
                                               {"price", economy.format(q.price)},
                                               {"distance", kilometres(q.km)}});
    };
    canEnterPlace_ = selPlace_ && selected_ == here && atHome;
    if (!household.empty()) canTravel_ = trip_.stage == RideStage::None && atHome && selected_ != here;
    if (selPlace_ && !household.empty()) {
        selHouse_ = true;
        selOwned_ = false;
        selDescription_ = i18n::placeText(lot, "description");
        selFacts_ = i18n::tr("hood.facts.household", {{"name", household}, {"count", std::to_string(sim::householdMembers(save_, lot.id).size())}});
        selPrice_ = i18n::tr("hood.not_for_sale");
        canBuy_ = false;
        canRent_ = false;
        units_.clear();
        rentLabel_.clear();
        buyLabel_ = i18n::tr("hood.visit");
        buyHint_ = i18n::tr("hood.hint.household", {{"name", household}}) + " " + travelHint();
        return;
    }
    if (selPlace_) {
        // Lieu de la ville : on s'y rend en taxi ; une fois sur place, on y entre (mode vie).
        selHouse_ = false;
        selOwned_ = false;
        selDescription_ = i18n::placeText(lot, "description");
        selFacts_ = i18n::placeText(lot, "hours");
        selPrice_ = i18n::placeText(lot, "entry");
        canBuy_ = false;
        canRent_ = false;
        rentLabel_.clear();
        buyLabel_ = i18n::tr("hood.go_there");
        buyHint_ = travelHint();
        return;
    }
    selInvestment_ = lot.investment;
    landOwned_ = false;
    canSell_ = false;
    sellLabel_.clear();
    if (lot.investment) {
        // Terrain de placement : sa valeur du moment ; acheté, on voit ce qu'il a rapporté et on peut le revendre.
        const long long value = economy.landValue(lot.price, time_->month());
        const auto props = save_.value("properties", nlohmann::json::array());
        const auto mine = std::ranges::find_if(props, [&](const nlohmann::json& p) { return p.value("lot", std::string()) == lot.id; });
        landOwned_ = mine != props.end();
        selHouse_ = false;
        selOwned_ = false;
        selDescription_ = i18n::placeText(lot, "description");
        selPrice_ = economy.format(value);
        selFacts_ = i18n::tr("hood.facts.investment", {{"area", i18n::current().formatInteger(lot.area > 0 ? lot.area : static_cast<int>(lot.size.x * lot.size.y))},
                                                       {"growth", std::to_string(static_cast<int>(std::lround(economy.landGrowth * 100.0)))}});
        units_.clear();
        rentLabel_.clear();
        canRent_ = false;
        forSale_ = !landOwned_;
        canBuy_ = !landOwned_ && funds() >= value;
        buyLabel_ = i18n::tr("hood.buy_land_investment", {{"price", economy.format(value)}});
        if (landOwned_) {
            const long long paid = mine->value("paid", 0LL);
            const long long gain = value - paid;
            canSell_ = true;
            sellLabel_ = i18n::tr("hood.sell_land", {{"price", economy.format(value)}});
            buyHint_ = i18n::tr("hood.hint.land_owned", {{"paid", economy.format(paid)}, {"gain", economy.format(gain)}});
        } else {
            buyHint_ = funds() >= value ? i18n::tr("hood.hint.land_investment", {{"growth", std::to_string(static_cast<int>(std::lround(economy.landGrowth * 100.0)))}})
                                        : i18n::tr("hood.hint.purchase_missing", {{"price", economy.format(value - funds())}});
        }
        return;
    }
    selHouse_ = lot.house.has_value();
    selOwned_ = selected_ == ownedLot();
    selDescription_ = i18n::placeText(lot, "description");
    selPrice_ = economy.format(lot.price);
    if (lot.price <= 0 && !lot.units.empty()) {
        // Location seulement, logements à part : le loyer le plus bas (« dès … / mois »).
        long long cheapest = lot.units.front().rent;
        for (const world::RentalUnit& u : lot.units) cheapest = std::min(cheapest, u.rent);
        selPrice_ = i18n::tr("hood.price.from", {{"price", economy.format(cheapest)}});
    } else if (lot.price <= 0 && lot.rent > 0) {
        selPrice_ = i18n::tr("hood.per_month", {{"price", economy.format(lot.rent)}});  // location seulement
    }
    const std::string area = i18n::current().formatInteger(lot.area);
    selFacts_ = selHouse_ ? i18n::tr("hood.facts.house", {{"bedrooms", i18n::trPlural("hood.facts.bedrooms", lot.bedrooms)},
                                                          {"bathrooms", i18n::trPlural("hood.facts.bathrooms", lot.bathrooms)},
                                                          {"area", area}})
                          : i18n::tr("hood.facts.land", {{"area", area}});
    // Déménager : un logement acheté est revendu à son prix ; une location prend simplement fin.
    const int owned = ownedLot();
    const long long available = funds() + leavingRefund(save_, lots, owned, *time_);
    const long long entry = economy.rentalEntry(lot.rent);
    forSale_ = lot.price > 0;  // location seulement (duplex...) : pas d'achat possible
    // Maison déjà à nous (achetée dans Nomad, gardée comme bien) : on y emménage sans la racheter.
    const bool ownedProperty = ownsProperty(lot.id);
    canBuy_ = !selOwned_ && forSale_ && (ownedProperty || available >= lot.price);
    canRent_ = !selOwned_ && lot.rent > 0 && available >= entry;
    rentLabel_ = lot.rent > 0 ? i18n::tr("hood.rent_button", {{"price", economy.format(lot.rent)}}) : std::string();
    // Maison partagée : on choisit un des studios libres (pas de location du terrain entier).
    units_.clear();
    const std::string myUnit = selOwned_ ? save_["home"].value("unit", std::string()) : std::string();
    for (size_t u = 0; u < lot.units.size(); ++u) {
        const world::RentalUnit& unit = lot.units[u];
        const bool mine = !myUnit.empty() && unit.id == myUnit;
        units_.push_back({static_cast<int>(u), unit.name, i18n::tr("hood.per_month", {{"price", economy.format(unit.rent)}}),
                          !unit.taken && !mine && !selOwned_, mine, available >= economy.rentalEntry(unit.rent),
                          !unit.taken && !mine});
    }
    if (!lot.units.empty()) {
        rentLabel_.clear();
        // Logements libres : ni loués par un voisin, ni le nôtre.
        const auto freeCount = std::ranges::count_if(lot.units, [&](const world::RentalUnit& u) { return !u.taken && u.id != myUnit; });
        selFacts_ = i18n::tr("hood.facts.shared", {{"units", i18n::trPlural("hood.facts.units", static_cast<long long>(lot.units.size()))},
                                                   {"free", i18n::trPlural("hood.facts.free_units", static_cast<long long>(freeCount))}});
    }
    // Les phrases de l'aide s'enchaînent, séparées par une espace.
    auto sentence = [this](const std::string& text) { buyHint_ += (buyHint_.empty() ? "" : " ") + text; };
    buyHint_.clear();
    if (selOwned_) {
        buyLabel_ = i18n::tr(selHouse_ ? "hood.enter_house" : "hood.build_on_land");
        sentence(i18n::tr(tenure_ == "tenant" ? "hood.hint.tenant" : "hood.hint.owner"));
        if (tenure_ == "tenant") sentence(i18n::tr("hood.hint.rent", {{"price", economy.format(save_["home"].value("rent", lot.rent))}}));
        if (!lot.units.empty()) sentence(i18n::tr("hood.hint.shared_home"));
        if (here != selected_) sentence(travelHint());
    } else {
        buyLabel_ = ownedProperty ? i18n::tr("hood.move_into_property")
                                  : i18n::tr(selHouse_ ? "hood.buy_house" : "hood.buy_land", {{"price", economy.format(lot.price)}});
        if (ownedProperty) {
            sentence(i18n::tr("hood.hint.own_property"));
        } else if (!forSale_) {
            sentence(i18n::tr("hood.hint.rent_only"));
        } else {
            sentence(available >= lot.price
                         ? i18n::tr("hood.hint.after_purchase", {{"price", economy.format(available - lot.price)}})
                         : i18n::tr("hood.hint.purchase_missing", {{"price", economy.format(lot.price - available)}}));
        }
        if (!lot.units.empty()) sentence(i18n::tr("hood.hint.shared"));
        if (lot.rent > 0) {
            sentence(i18n::tr("hood.hint.rental", {{"entry", economy.format(entry)},
                                                   {"deposit", i18n::trPlural("hood.months", economy.depositMonths)},
                                                   {"advance", i18n::trPlural("hood.months", economy.advanceMonths)}}));
            if (available < entry) sentence(i18n::tr("hood.hint.missing", {{"price", economy.format(entry - available)}}));
        }
        if (owned >= 0) sentence(i18n::tr(tenure_ == "owner" ? "hood.hint.sell_current" : "hood.hint.end_rental"));
    }
}

bool NeighborhoodScreen::ownsProperty(const std::string& lot) const {
    for (const auto& p : save_.value("properties", nlohmann::json::array())) {
        if (p.value("lot", std::string()) == lot && p.value("kind", std::string()) == "house") return true;
    }
    return false;
}

void NeighborhoodScreen::buy() {
    if (!canBuy_ || selected_ < 0) return;
    if (view_->neighborhood().lots[static_cast<size_t>(selected_)].investment) {
        buyLand();
        return;
    }
    move(selected_, "owner");
}

// Terrains de placement : la famille les achète sans y habiter (save["properties"]) et les revend plus tard à leur
// valeur du moment (economy.xml Land : hausse chaque mois de jeu). Paiement et recette sur le compte du payeur choisi.
void NeighborhoodScreen::buyLand() {
    const world::Lot& lot = view_->neighborhood().lots[static_cast<size_t>(selected_)];
    const long long value = game_.economy().landValue(lot.price, time_->month());
    if (sim::applyTransaction(save_, {sim::newTransactionId("achat_terrain"), "achat_terrain", "Achat du terrain : " + lot.name, lot.id,
                                      -value, payerUid_}) != sim::LedgerResult::Applied) {
        return;
    }
    if (!save_.contains("properties") || !save_["properties"].is_array()) save_["properties"] = nlohmann::json::array();
    save_["properties"].push_back({{"lot", lot.id}, {"paid", value}, {"month", time_->month()}, {"owner", payerUid_}});
    game_.saves().write(save_);
    fundsLabel_ = game_.economy().format(funds());
    toast_ = i18n::tr("hood.toast.land_bought", {{"name", i18n::placeText(lot, "name")}, {"price", game_.economy().format(value)}});
    toastAt_ = SDL_GetTicks();
    AFL_INFO("Famille {} : achat du terrain {} ({})", familyName_, lot.name, game_.economy().format(value));
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::sellLand() {
    if (!canSell_ || selected_ < 0 || !save_.contains("properties")) return;
    const world::Lot& lot = view_->neighborhood().lots[static_cast<size_t>(selected_)];
    auto& props = save_["properties"];
    const auto it = std::ranges::find_if(props, [&](const nlohmann::json& p) { return p.value("lot", std::string()) == lot.id; });
    if (it == props.end()) return;
    const long long value = game_.economy().landValue(lot.price, time_->month());
    const long long gain = value - it->value("paid", 0LL);
    const std::string owner = it->value("owner", payerUid_);
    if (sim::applyTransaction(save_, {sim::newTransactionId("vente_terrain"), "vente_terrain", "Revente du terrain : " + lot.name, lot.id,
                                      value, owner}) != sim::LedgerResult::Applied) {
        return;
    }
    props.erase(it);
    game_.saves().write(save_);
    fundsLabel_ = game_.economy().format(funds());
    toast_ = i18n::tr(gain >= 0 ? "hood.toast.land_sold" : "hood.toast.land_sold_loss",
                      {{"name", i18n::placeText(lot, "name")}, {"price", game_.economy().format(value)},
                       {"gain", game_.economy().format(gain >= 0 ? gain : -gain)}});
    toastAt_ = SDL_GetTicks();
    AFL_INFO("Famille {} : revente du terrain {} ({}, plus-value {})", familyName_, lot.name, game_.economy().format(value),
             game_.economy().format(gain));
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::rent() {
    if (canRent_ && selected_ >= 0) move(selected_, "tenant");
}

void NeighborhoodScreen::move(int index, const std::string& tenure, int unitIndex) {
    const auto& lots = view_->neighborhood().lots;
    const world::Lot& lot = lots[static_cast<size_t>(index)];
    const sim::Economy& economy = game_.economy();
    // Maison partagée : on ne loue qu'un studio libre, à son loyer ; jamais le terrain entier.
    const world::RentalUnit* unit = unitIndex >= 0 && unitIndex < static_cast<int>(lot.units.size())
                                        ? &lot.units[static_cast<size_t>(unitIndex)] : nullptr;
    if (!lot.units.empty() && (tenure != "tenant" || !unit || unit->taken)) return;
    const long long rent = unit ? unit->rent : lot.rent;
    const std::string placeName = unit ? lot.name + " · " + unit->name : lot.name;
    // Une maison déjà à nous (bien acheté dans Nomad) : rien à payer, elle quitte la liste des biens.
    const bool ownedProperty = tenure == "owner" && ownsProperty(lot.id);
    const long long cost = ownedProperty ? 0 : tenure == "owner" ? lot.price : economy.rentalEntry(rent);  // caution + avance
    const int previous = ownedLot();
    const long long refund = leavingRefund(save_, lots, previous, *time_);
    if (funds() + refund < cost) return;
    // Registre des transactions : revente ou caution rendue d'abord, puis achat ou entrée dans la location.
    if (previous >= 0 && tenure_ == "tenant") {
        // Locataire : caution rendue, puis loyer au prorata des jours occupés (reste du mois payé d'avance rendu, ou
        // loyers impayés retenus).
        const world::Lot& old = lots[static_cast<size_t>(previous)];
        if (const long long deposit = save_["home"].value("deposit", 0LL); deposit > 0) {
            sim::applyTransaction(save_, {sim::newTransactionId("caution_rendue"), "caution_rendue", "Caution rendue : " + old.name,
                                          old.id, deposit, payerUid_});
        }
        if (const long long prorata = leavingRent(save_, *time_); prorata != 0) {
            sim::applyTransaction(save_, {sim::newTransactionId("loyer_prorata"), "loyer_prorata",
                                          (prorata > 0 ? "Loyer rendu (jours non occupés) : " : "Loyer dû au prorata : ") + old.name,
                                          old.id, prorata, payerUid_});
        }
    } else if (previous >= 0 && save_.value("keep_home", false)) {
        // Propriétaire qui garde son logement (appli Immobilier) : il rejoint ses biens, prêt à être loué.
        if (!save_.contains("properties") || !save_["properties"].is_array()) save_["properties"] = nlohmann::json::array();
        save_["properties"].push_back({{"lot", lots[static_cast<size_t>(previous)].id}, {"kind", "house"},
                                       {"paid", lots[static_cast<size_t>(previous)].price}, {"month", time_->month()}, {"owner", payerUid_},
                                       {"rented", false}});
    } else if (refund > 0) {
        sim::applyTransaction(save_, {sim::newTransactionId("revente"), "revente",
                                      "Revente : " + lots[static_cast<size_t>(previous)].name,
                                      lots[static_cast<size_t>(previous)].id, refund, payerUid_});
    }
    if (ownedProperty) {
        auto& props = save_["properties"];
        for (size_t i = 0; i < props.size(); ++i) {
            if (props[i].value("lot", std::string()) == lot.id) {
                props.erase(i);
                break;
            }
        }
    } else if (sim::applyTransaction(save_, {sim::newTransactionId(tenure == "owner" ? "achat_logement" : "location"),
                                      tenure == "owner" ? "achat_logement" : "location",
                                      (tenure == "owner" ? "Achat : " : "Location (caution + avance) : ") + placeName,
                                      lot.id, -cost, payerUid_}) != sim::LedgerResult::Applied) {
        AFL_WARN("Déménagement refusé : fonds insuffisants pour {}", lot.name);
        return;
    }
    const long long money = funds();
    save_["location"] = {{"neighborhood", view_->neighborhood().id}, {"lot", lot.id}};  // on emménage : on y est
    save_["home"] = {{"neighborhood", view_->neighborhood().id}, {"lot", lot.id}, {"tenure", tenure},
                     {"rent", tenure == "tenant" ? rent : 0},
                     {"deposit", tenure == "tenant" ? economy.rentalDeposit(rent) : 0},
                     {"paid_through_month", time_->month()}};  // l'avance couvre le mois en cours
    if (unit) save_["home"]["unit"] = unit->id;
    tenure_ = tenure;
    game_.saves().write(save_);
    fundsLabel_ = game_.economy().format(money);
    view_->setOwned(index);
    toast_ = i18n::tr(tenure == "owner" ? "hood.toast.bought" : "hood.toast.rented",
                      {{"name", unit ? i18n::placeText(lot, "name") + " · " + unit->name : i18n::placeText(lot, "name")}});
    toastAt_ = SDL_GetTicks();
    AFL_INFO("Famille {} : {} {} ({})", familyName_, tenure == "owner" ? "achat de" : "location de", lot.name,
             game_.economy().format(cost));
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::refreshTags() {
    const auto& lots = view_->neighborhood().lots;
    const int owned = ownedLot();
    const int here = locationLot();
    const long long available = funds() + leavingRefund(save_, lots, owned, *time_);
    for (size_t i = 0; i < lots.size(); ++i) {
        const world::Lot& lot = lots[i];
        LotTag& tag = tags_[i];
        tag.index = static_cast<int>(i);
        tag.name = i18n::placeText(lot, "name");
        tag.place = !lot.residential();
        tag.price = tag.place                      ? tag.name
                    : static_cast<int>(i) == owned ? i18n::tr("hood.tag.home")
                    : lot.rent > 0 ? i18n::tr("hood.per_month", {{"price", game_.economy().format(lot.rent)}})
                                   : game_.economy().format(lot.price);
        tag.house = lot.house.has_value();
        tag.place = !lot.residential();
        tag.icon = iconChar(lot.icon);
        tag.owned = static_cast<int>(i) == owned;
        tag.here = static_cast<int>(i) == here && here != owned;
        if (tag.here) tag.price = i18n::tr("ride.tag.here");
        tag.selected = static_cast<int>(i) == selected_;
        tag.affordable = available >= lot.price || (lot.rent > 0 && available >= game_.economy().rentalEntry(lot.rent));
        // Étiquette au-dessus du toit, suivant la caméra (pixels -> coordonnées de l'interface).
        const auto screen = game_.stage().project({lot.center.x, view_->lotTop(static_cast<int>(i)) + 2.5f, lot.center.y});
        tag.visible = screen.has_value();
        if (screen) {
            tag.left = std::to_string(static_cast<int>(screen->x)) + "px";
            tag.top = std::to_string(static_cast<int>(screen->y)) + "px";
        }
    }
}

void NeighborhoodScreen::photographMissingMembers() {
    Stage3D& stage = game_.stage();
    if (photoInProgress_) {
        const auto done = stage.takeFinishedPortrait();
        if (!done) return;
        const size_t member = missingPhotos_.front();
        family_[member].photo = done->generic_string();
        missingPhotos_.erase(missingPhotos_.begin());
        photoInProgress_ = false;
        model_.DirtyVariable("family");
    }
    if (missingPhotos_.empty()) {
        if (sitter_) {
            stage.showCharacter(nullptr);
            sitter_.reset();
        }
        return;
    }
    if (!cas::Catalog::exists(game_.root())) {
        missingPhotos_.clear();
        return;
    }
    if (!catalog_) catalog_ = std::make_unique<cas::Catalog>(game_.root());
    if (!sitter_) sitter_ = std::make_unique<cas::CharacterAssembly>(game_.scene(), *catalog_);
    const size_t member = missingPhotos_.front();
    const cas::Appearance look = cas::Appearance::fromJson(save_["sims"][member]);
    sitter_->apply(look);
    stage.showCharacter(sitter_.get());  // posé hors champ : la maquette n'affiche pas de personnage
    const auto framing = cas::portraitFraming(*catalog_, look);
    stage.requestPortrait(SaveSystem::portrait(save_, member), framing.eyeHeight, framing.frameHeight);
    photoInProgress_ = true;
}

void NeighborhoodScreen::tick() {
    const uint64_t now = SDL_GetTicks();
    time_->tick(static_cast<double>(now - lastTicks_) / 1000.0);
    lastTicks_ = now;
    refreshClock();
    showNotices();
    photographMissingMembers();
    advanceRide();
    refreshTags();
    model_.DirtyVariable("tags");
    if (!toast_.empty() && SDL_GetTicks() - toastAt_ > 3500) {
        toast_.clear();
        model_.DirtyVariable("toast");
    }
}

bool NeighborhoodScreen::onEvent(SDL_Event& event) {
    // Seuls les gestes sur la carte (pas sur les panneaux) pilotent la maquette.
    const Rml::Element* hover = game_.context()->GetHoverElement();
    const bool overMap = hover && hover->GetId() == "map";
    auto pixels = [&](float x, float y) {
        SDL_Window* window = SDL_GetWindowFromID(event.window.windowID);
        const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
        return glm::vec2(x * density, y * density);
    };
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN: {
        // Vitesse du temps : 0 pause, 1 normale, 2 rapide, 3 ultra-rapide ; Espace : pause / reprise.
        if (game_.context()->GetFocusElement() && game_.context()->GetFocusElement()->GetTagName() == "input") return false;
        const SDL_Keycode key = event.key.key;
        if (key >= SDLK_0 && key <= SDLK_3) {
            setSpeed(static_cast<sim::GameSpeed>(key - SDLK_0));
            return true;
        }
        if (key == SDLK_SPACE) {
            setSpeed(time_->clock().speed() == sim::GameSpeed::Pause ? sim::GameSpeed::Normal : sim::GameSpeed::Pause);
            return true;
        }
        return false;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        int lot = -1;
        if (overMap) {
            const glm::vec2 p = pixels(event.motion.x, event.motion.y);
            if (const auto ground = game_.stage().pickGround(p.x, p.y)) lot = view_->lotAt(ground->x, ground->y);
        }
        if (lot != hovered_) {
            hovered_ = lot;
            view_->setHovered(lot);
        }
        return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (!overMap || event.button.button != SDL_BUTTON_LEFT) return false;
        const glm::vec2 p = pixels(event.button.x, event.button.y);
        const auto ground = game_.stage().pickGround(p.x, p.y);
        select(ground ? view_->lotAt(ground->x, ground->y) : -1);
        game_.playClick();
        return true;
    }
    default:
        return false;
    }
}

// ================================================================== sorties en ville (taxi)
int NeighborhoodScreen::locationLot() const {
    const auto location = save_.find("location");
    if (location != save_.end() && location->is_object()) {
        const auto& lots = view_->neighborhood().lots;
        const std::string id = location->value("lot", std::string());
        const auto it = std::ranges::find(lots, id, &world::Lot::id);
        if (it != lots.end()) return static_cast<int>(it - lots.begin());
    }
    return ownedLot();
}

void NeighborhoodScreen::openRide() {
    if (!canTravel_ || selected_ < 0) return;
    const auto& lots = view_->neighborhood().lots;
    Trip trip;
    trip.from = locationLot();
    trip.to = selected_;
    // Vers un lieu : jusqu'à son entrée principale (côté rue de sa façade), pas par l'arrière.
    const world::Lot& dest = lots[static_cast<size_t>(trip.to)];
    trip.route = roads_->route(lots[static_cast<size_t>(trip.from)].center,
                               dest.residential() ? dest.center : world::frontEntrance(dest, view_->neighborhood().roads));
    if (!trip.route.found || trip.route.points.size() < 2) {
        toast_ = i18n::tr("ride.toast.no_route");
        toastAt_ = SDL_GetTicks();
        refresh();
        return;
    }
    trip.stage = RideStage::Quote;
    trip.rideClass = transport_.classes.front().id;
    // Gamme choisie dans l'appli Tukki du téléphone (Éco, Confort, Van).
    if (const std::string chosen = save_.value("pending_ride_class", std::string()); transport_.find(chosen)) trip.rideClass = chosen;
    save_.erase("pending_ride_class");
    // Attente annoncée : stable pour une même demande, différente d'une demande à l'autre.
    trip.pickupMinutes = transport_.pickupMinutes(static_cast<unsigned>(trip.from * 977 + trip.to * 131) ^
                                                  static_cast<unsigned>(SDL_GetTicks() / 1000));
    trip_ = std::move(trip);
    view_->setRoute(trip_.route.points);
    refreshRide();
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::chooseRide(const std::string& id) {
    if (trip_.stage != RideStage::Quote || !transport_.find(id)) return;
    trip_.rideClass = id;
    refreshRide();
    refresh();
}

void NeighborhoodScreen::refreshRide() {
    rideOptions_.clear();
    if (trip_.stage == RideStage::None) {
        rideStage_.clear();
        canConfirmRide_ = false;
        return;
    }
    const auto& lots = view_->neighborhood().lots;
    const sim::Economy& economy = game_.economy();
    const double km = trip_.route.length * view_->neighborhood().realScale / 1000.0;
    const int passengers = std::max(1, static_cast<int>(std::ranges::count_if(family_, [](const FamilyMember& m) { return !m.atWork; })));
    rideStage_ = trip_.stage == RideStage::Quote ? "quote" : trip_.stage == RideStage::Waiting ? "waiting" : "riding";
    rideFrom_ = i18n::placeText(lots[static_cast<size_t>(trip_.from)], "name");
    rideTo_ = i18n::placeText(lots[static_cast<size_t>(trip_.to)], "name");
    for (const sim::RideClass& ride : transport_.classes) {
        const sim::RideQuote q = transport_.quote(ride, km, passengers);
        RideOption option;
        option.id = ride.id;
        option.name = i18n::tr("ride.class." + ride.id);
        option.price = economy.format(q.price);
        option.detail = i18n::trPlural("ride.seats", ride.seats);
        if (q.vehicles > 1) option.detail += " · " + i18n::trPlural("ride.vehicles", q.vehicles);
        option.selected = ride.id == trip_.rideClass;
        option.affordable = funds() >= q.price;
        if (option.selected) trip_.quote = q;
        rideOptions_.push_back(std::move(option));
    }
    rideSummary_ = i18n::tr("ride.summary", {{"distance", kilometres(trip_.quote.km)},
                                             {"minutes", std::to_string(trip_.quote.minutes)}});
    const std::string className = i18n::tr("ride.class." + trip_.rideClass);
    canConfirmRide_ = trip_.stage == RideStage::Quote && funds() >= trip_.quote.price;
    rideConfirm_ = i18n::tr("ride.confirm", {{"class", className}, {"price", economy.format(trip_.quote.price)}});
    switch (trip_.stage) {
    case RideStage::Quote:
        rideStatus_ = canConfirmRide_ ? i18n::trPlural("ride.status.quote", trip_.pickupMinutes)
                                      : i18n::tr("ride.status.too_expensive",
                                                 {{"price", economy.format(trip_.quote.price - funds())}});
        break;
    case RideStage::Waiting:
        rideStatus_ = i18n::trPlural("ride.status.waiting", trip_.pickupMinutes, {{"class", className}});
        break;
    case RideStage::Riding:
        rideStatus_ = i18n::tr("ride.status.riding", {{"place", rideTo_}, {"price", economy.format(trip_.quote.price)}});
        break;
    case RideStage::None:
        break;
    }
}

void NeighborhoodScreen::confirmRide() {
    if (trip_.stage != RideStage::Quote || !canConfirmRide_) return;
    const sim::RideClass* ride = transport_.find(trip_.rideClass);
    if (!ride) return;
    // L'identifiant de la transaction est fixé à la commande : le paiement à l'arrivée ne peut pas être doublé.
    trip_.transactionId = sim::newTransactionId("taxi");
    trip_.stage = RideStage::Waiting;
    trip_.orderedAt = time_->clock().totalMinutes();
    // Le chauffeur arrive par les routes, depuis un carrefour un peu plus loin.
    const glm::vec2 pickup = trip_.route.points.front();
    const glm::vec2 away = glm::normalize(pickup - trip_.route.points[1]);
    const glm::vec2 spawn = roads_->nearestRoadPoint(pickup + away * 60.0f + glm::vec2(-away.y, away.x) * 30.0f);
    trip_.approach = roads_->route(spawn, pickup);
    if (!trip_.approach.found || trip_.approach.length < 1.0f) trip_.stage = RideStage::Riding;
    trip_.travelled = 0.0f;
    trip_.lastTicks = SDL_GetTicks();
    if (vehicleId_ != ride->vehicle) {
        vehicle_.reset();
        vehicleId_ = ride->vehicle;
        const auto file = game_.root() / "assets" / "city" / "vehicules" / (ride->vehicle + ".glb");
        try {
            if (std::filesystem::exists(file)) vehicle_ = std::make_unique<SkinnedModel>(game_.scene(), file);
        } catch (const std::exception& e) {
            AFL_WARN("Véhicule {} non chargé : {}", ride->vehicle, e.what());
        }
    }
    AFL_INFO("Taxi {} commandé : {} -> {} ({:.1f} km, {})", trip_.rideClass, rideFrom_, rideTo_, trip_.quote.km,
             game_.economy().format(trip_.quote.price));
    refreshRide();
    refresh();
}

void NeighborhoodScreen::cancelRide() {
    if (trip_.stage == RideStage::Riding) return;  // on ne descend pas en marche
    trip_ = {};
    view_->setRoute({});
    view_->setVehicle(nullptr, glm::mat4(1.0f));
    refreshRide();
    refreshSelection();
    refresh();
}

void NeighborhoodScreen::placeVehicle(const world::RoadNetwork::Route& path, float travelled) {
    if (!vehicle_ || path.points.size() < 2) {
        view_->setVehicle(nullptr, glm::mat4(1.0f));
        return;
    }
    glm::vec2 position = path.points.back();
    glm::vec2 direction = glm::normalize(path.points.back() - path.points[path.points.size() - 2]);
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
    const glm::vec2 right{-direction.y, direction.x};  // à droite dans le sens de la marche (x, z)
    position += right * kLaneOffset;
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), glm::vec3(position.x, 0.03f, position.y));
    transform = glm::rotate(transform, std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
    view_->setVehicle(vehicle_.get(), glm::scale(transform, glm::vec3(kVehicleScale)));
}

void NeighborhoodScreen::advanceRide() {
    if (trip_.stage != RideStage::Waiting && trip_.stage != RideStage::Riding) return;
    const uint64_t now = SDL_GetTicks();
    const float dt = std::min(0.1f, static_cast<float>(now - trip_.lastTicks) / 1000.0f);
    trip_.lastTicks = now;
    const bool waiting = trip_.stage == RideStage::Waiting;
    const world::RoadNetwork::Route& path = waiting ? trip_.approach : trip_.route;
    // La course dure environ 6 secondes à l'écran (entre 4 et 9), quelle que soit la distance.
    const float speed = waiting ? kApproachSpeed : std::max(path.length / 6.0f, 1.0f);
    trip_.travelled += speed * dt;
    if (trip_.travelled >= path.length) {
        if (!waiting) {
            finishRide();
            return;
        }
        trip_.stage = RideStage::Riding;  // la famille monte
        trip_.travelled = 0.0f;
        refreshRide();
        refresh();
    }
    placeVehicle(trip_.stage == RideStage::Waiting ? trip_.approach : trip_.route, trip_.travelled);
}

void NeighborhoodScreen::finishRide() {
    const auto& lots = view_->neighborhood().lots;
    const world::Lot& from = lots[static_cast<size_t>(trip_.from)];
    const world::Lot& to = lots[static_cast<size_t>(trip_.to)];
    const sim::Economy& economy = game_.economy();
    // L'heure d'arrivée tient compte de l'attente du chauffeur et du trajet (en minutes de jeu).
    time_->advanceTo(trip_.orderedAt + trip_.pickupMinutes + trip_.quote.minutes);
    const auto result = sim::applyTransaction(
        save_, {trip_.transactionId, "taxi", transport_.appName + " " + trip_.rideClass + " : " + from.name + " -> " + to.name,
                to.id, -trip_.quote.price, payerUid_});
    const std::string place = i18n::placeText(to, "name");
    std::string payerName;
    for (const auto& m : family_) {
        if (m.payer) payerName = m.name;
    }
    toast_ = result == sim::LedgerResult::InsufficientFunds
                 ? i18n::tr("ride.toast.unpaid", {{"place", place}, {"name", payerName}})
                 : i18n::tr("ride.toast.arrived", {{"place", place}, {"price", economy.format(trip_.quote.price)}});
    // Il a payé pour toute la famille : chacun lui en sait un peu gré.
    if (result == sim::LedgerResult::Applied && family_.size() > 1 && !payerUid_.empty()) {
        sim::SocialGraph social = sim::SocialGraph::fromJson(save_.value("social", nlohmann::json::object()));
        for (const auto& m : family_) {
            if (m.uid.empty() || m.uid == payerUid_ || m.atWork) continue;
            sim::Bond& bond = social.bond(payerUid_, m.uid);
            bond.friendship = std::clamp(bond.friendship + economy.treatFriendship, -100.0f, 100.0f);
        }
        save_["social"] = social.toJson();
        toast_ += "  " + i18n::tr("ride.toast.paid_by", {{"name", payerName}, {"price", economy.format(trip_.quote.price)}});
    }
    toastAt_ = SDL_GetTicks();
    // Personne à bord (passagers inconnus, tous au travail) : la famille ne change pas de lieu.
    const bool boarded = std::ranges::any_of(family_, [](const FamilyMember& m) { return !m.atWork; });
    if (boarded) save_["location"] = {{"neighborhood", view_->neighborhood().id}, {"lot", to.id}};
    // Les passagers sont maintenant là-bas ; les autres restent où ils étaient.
    for (size_t i = 0; i < family_.size() && i < save_["sims"].size(); ++i) {
        auto& member = save_["sims"][i];
        if (!family_[i].atWork) member["place"] = to.id;
        else if (member.value("place", std::string()).empty()) member["place"] = from.id;
    }
    save_.erase("pending_riders");
    game_.saves().write(save_);
    AFL_INFO("Famille {} arrivée à {} ({})", familyName_, to.name, economy.format(trip_.quote.price));
    const int destination = trip_.to;
    trip_ = {};
    view_->setRoute({});
    view_->setVehicle(nullptr, glm::mat4(1.0f));
    fundsLabel_ = economy.format(funds());
    refreshRide();
    select(destination);
    // La famille descend du taxi et entre dans le lieu (ou chez elle), en mode vie.
    game_.saves().write(save_);
    game_.showLoading<LotScreen>("loading.lot", save_, to.id);
}

// ================================================================== temps du jeu
void NeighborhoodScreen::setSpeed(sim::GameSpeed speed) {
    time_->setSpeed(speed);
    clockSpeed_ = static_cast<int>(speed);
    AFL_INFO("Vitesse du temps : {}", clockSpeed_);
    model_.DirtyVariable("clock_speed");
}

void NeighborhoodScreen::refreshClock() {
    const sim::GameClock& clock = time_->clock();
    time_->setLifespan(game_.settings().lifespan);  // les options peuvent changer en cours de partie
    if (clock.totalMinutes() == shownMinute_) return;
    shownMinute_ = clock.totalMinutes();
    auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    clockTime_ = two(clock.hour()) + ":" + two(clock.minute());
    clockDate_ = i18n::tr("clock.date", {{"weekday", i18n::tr("weekday." + std::to_string(clock.weekday()))},
                                         {"day", i18n::current().formatInteger(clock.day())}});
    clockSpeed_ = static_cast<int>(clock.speed());
    if (model_) {
        model_.DirtyVariable("clock_time");
        model_.DirtyVariable("clock_date");
        model_.DirtyVariable("clock_speed");
    }
}

void NeighborhoodScreen::showNotices() {
    const auto notices = time_->takeNotices();
    if (notices.empty()) return;
    const sim::Economy& economy = game_.economy();
    for (const auto& n : notices) {
        if (n.kind.rfind("school_", 0) == 0) {  // école : textes propres (bulletin, examens, frais)
            if (const std::string text = schoolNoticeText(n, economy); !text.empty()) toast_ = text;
            continue;
        }
        toast_ = i18n::tr("time.notice." + n.kind, {{"name", n.who}, {"amount", economy.format(n.amount)},
                                                    {"age", n.detail.empty() ? std::string() : i18n::tr("age." + n.detail)}});
    }
    toastAt_ = SDL_GetTicks();
    fundsLabel_ = economy.format(funds());
    game_.saves().write(save_);  // salaires et loyers : la sauvegarde suit l'argent du foyer
    refreshSelection();
    refresh();
}

} // namespace afl::game
