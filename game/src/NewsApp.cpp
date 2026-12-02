// Agora, le journal de Lilas-sur-Mer : articles tirés des événements réels de la partie (sim/News, data/tuning/news.xml).
// Les événements sont notés là où le jeu les vit (économie des habitants, décès, vie de la famille) ; l'édition du matin
// relève la météo du jour, le programme des événements de la ville, la Bourse et la trésorerie.
#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "i18n/WorldText.hpp"
#include "world/NeighborhoodView.hpp"
#include "live/LiveMode.hpp"
#include "sim/Ledger.hpp"
#include "sim/News.hpp"
#include "sim/StockMarket.hpp"
#include "sim/Weather.hpp"

#include <algorithm>
#include <cmath>

namespace afl::game {
namespace {

std::string whenText(long long minute) {
    const long long day = minute / (24 * 60) + 1;
    const int h = static_cast<int>((minute / 60) % 24);
    return i18n::tr("egov.when", {{"day", std::to_string(day)}, {"hour", std::to_string(h)}});
}

i18n::Params paramsOf(const nlohmann::json& p) {
    i18n::Params out;
    for (const auto& [k, v] : p.items()) {
        if (v.is_string()) out.push_back({k, v.get<std::string>()});
        else if (v.is_number()) out.push_back({k, std::to_string(v.get<long long>())});
    }
    return out;
}

} // namespace

std::string LotScreen::familyName(const std::string& uid) const {
    for (const auto& m : save_.value("sims", nlohmann::json::array())) {
        if (m.value("uid", std::string()) == uid) return m.value("first_name", std::string()) + " " + m.value("last_name", std::string());
    }
    return {};
}

void LotScreen::reportNews(const std::string& kind, const nlohmann::json& params) {
    if (!time_) return;
    sim::reportNews(save_, newsTuning_, kind, params, time_->clock().totalMinutes());
}

void LotScreen::tickNews() {
    if (!time_ || !sim::takeEdition(save_, newsTuning_, time_->clock().totalMinutes())) return;
    const long long minute = time_->clock().totalMinutes();
    const long long day = time_->clock().day();
    const std::string dayId = std::to_string(day);
    // Météo du jour : le temps est déjà fixé (sim/Weather est déterministe), le journal ne se trompe pas.
    if (weather_) {
        const sim::WeatherNow noon = weather_->at((day - 1) * 24 * 60 + 15 * 60);
        const sim::WeatherNow dawn = weather_->at((day - 1) * 24 * 60 + 5 * 60);
        reportNews("daily_weather", {{"id", dayId}, {"sky", i18n::tr("weather." + std::string(sim::skyName(noon.sky)))},
                                     {"min", std::to_string(static_cast<int>(std::lround(dawn.temperatureC)))},
                                     {"max", std::to_string(static_cast<int>(std::lround(noon.temperatureC)))}});
    }
    // Programme du jour : les événements de la ville (concerts, matchs, marché du soir...) qui ont lieu aujourd'hui.
    for (const sim::CityEvent& e : feedTuning_.events) {
        if (!(e.weekdays & (1u << static_cast<unsigned>((day - 1) % 7)))) continue;
        std::string place = e.lot;
        if (city_) {
            for (const world::Lot& lot : city_->neighborhood().lots) {
                if (lot.id == e.lot) place = i18n::placeText(lot, "name");
            }
        }
        reportNews("daily_agenda", {{"id", dayId + ":" + e.id}, {"event", i18n::tr("event." + e.id)}, {"place", place},
                                    {"hour", std::to_string(e.hour)}, {"icon", e.icon}});
    }
    // Bourse : la plus forte hausse et la plus forte baisse de la veille (vrais cours, sim/StockMarket).
    std::string upId, downId;
    double up = 0.0, down = 0.0;
    for (const sim::Company& c : stockTuning_.companies) {
        if (!sim::calibrated(save_, c.id)) continue;
        const double ch = sim::change(save_, stockTuning_, c.id, 1);
        if (ch > up) { up = ch; upId = c.id; }
        if (ch < down) { down = ch; downId = c.id; }
    }
    if (!upId.empty() || !downId.empty()) {
        const auto pct = [](double v) {
            const int tenths = static_cast<int>(std::lround(v * 1000.0));
            return (tenths >= 0 ? "+" : "-") + std::to_string(std::abs(tenths) / 10) + "," + std::to_string(std::abs(tenths) % 10) + " %";
        };
        reportNews("daily_market", {{"id", dayId}, {"up", upId.empty() ? i18n::tr("news.none") : i18n::tr("stock." + upId + ".name")},
                                    {"up_pct", upId.empty() ? std::string() : pct(up)},
                                    {"down", downId.empty() ? i18n::tr("news.none") : i18n::tr("stock." + downId + ".name")},
                                    {"down_pct", downId.empty() ? std::string() : pct(down)}});
    }
    // Trésorerie de la ville (taxes, factures, loyers reçus moins salaires publics et pensions versés).
    reportNews("daily_treasury", {{"id", dayId}, {"amount", game_.economy().format(sim::cityTreasury(save_))}});
    (void)minute;
}

void LotScreen::refreshNews() {
    appRows_.clear();
    appNote_.clear();
    appValue_.clear();
    if (!time_) return;
    if (appTab_.empty()) appTab_ = "front";
    const long long minute = time_->clock().totalMinutes();
    const auto row = [&](const nlohmann::json& it) {
        const std::string kind = it.value("kind", std::string());
        const sim::NewsStory* story = newsTuning_.find(kind);
        const nlohmann::json p = it.value("p", nlohmann::json::object());
        const auto params = paramsOf(p);
        const std::string icon = p.contains("icon") ? iconChar(p.value("icon", std::string())) : story ? story->icon : std::string();
        const std::string section = story ? story->section : std::string("city");
        return BankRow{kind, icon, i18n::tr("news." + kind + ".title", params), i18n::tr("news." + kind + ".body", params),
                       whenText(it.value("minute", 0LL)), section, i18n::tr("news.section." + section), {},
                       story && story->importance >= 3};
    };
    if (appTab_ == "front") {
        for (const auto& it : sim::frontPage(save_, newsTuning_, minute, 12)) appRows_.push_back(row(it));
    } else {
        for (const auto& it : sim::newsItems(save_)) {
            const sim::NewsStory* story = newsTuning_.find(it.value("kind", std::string()));
            if (story && story->section == appTab_ && appRows_.size() < 40) appRows_.push_back(row(it));
        }
    }
    appValue_ = i18n::tr("news.edition", {{"day", std::to_string(time_->clock().day())}});
    if (model_) {
        for (const char* v : {"app_tab", "app_rows", "app_note", "app_value"}) model_.DirtyVariable(v);
    }
}

} // namespace afl::game
