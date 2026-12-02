// Store du téléphone (applis à installer) et Blink, la néobanque concurrente de Monéo (logique : sim/Blink,
// tuning data/tuning/blink.xml). Vues data/ui/build.rml (store-*, bl-*).
#include "Game.hpp"
#include "IconText.hpp"
#include "Screens.hpp"
#include "i18n/Localization.hpp"
#include "live/LiveMode.hpp"
#include "sim/Blink.hpp"
#include "sim/Ledger.hpp"

#include <cmath>
#include <cstdio>

namespace afl::game {
namespace {

std::string signedPercent(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s%.1f %%", v >= 0.0 ? "+" : "", v * 100.0);
    std::string text = buf;
    for (char& c : text) {
        if (c == '.') c = ',';
    }
    return text;
}

// Applis du Store : identifiant, icône (fichier de assets/ui/apps), installée d'office ou non.
struct StoreApp {
    const char* id;
    const char* logo;
};
constexpr StoreApp kStore[] = {{"blink", "blink.png"}};

} // namespace

void LotScreen::refreshBlinkApp() {
    appRows_.clear();
    appRows2_.clear();
    appRows3_.clear();
    appChips_.clear();
    appChips2_.clear();
    appChart_.clear();
    appTitle_.clear();
    appSub_.clear();
    appNote_.clear();
    appValue_.clear();
    appValue2_.clear();
    appFlag_ = appFlag2_ = false;
    if (!time_ || !live_) return;
    const auto& eco = game_.economy();
    if (phoneApp_ == "store") {
        // Store : chaque appli, sa description, et Installer / Ouvrir.
        for (const StoreApp& a : kStore) {
            const bool in = sim::installed(save_, a.id);
            appRows_.push_back({a.id, std::string("../../assets/ui/apps/") + a.logo, i18n::tr("store.app." + std::string(a.id) + ".name"),
                                i18n::tr("store.app." + std::string(a.id) + ".desc"), i18n::tr("store.app." + std::string(a.id) + ".tag"),
                                i18n::tr(in ? "store.open" : "store.install"), {}, {}, in});
        }
        return;
    }
    // Blink
    sim::updateBlink(save_, blinkTuning_, time_->clock().totalMinutes() / 60, time_->daysPerMonth());
    const std::string me = actorUid();
    appFlag_ = sim::hasBlinkAccount(save_, me);
    appTitle_ = live_->name(live_->selected());
    if (appTab_.empty()) appTab_ = "account";
    if (!appFlag_) {
        const auto& m = save_["sims"][live_->member(live_->selected())];
        const std::string age = m.value("age", std::string());
        appFlag2_ = age == "young_adult" || age == "adult" || age == "elder";   // peut ouvrir un compte
        return;
    }
    const long long bal = sim::blinkBalance(save_, me);
    const long long worth = sim::blinkWorth(save_, blinkTuning_, me);
    appValue_ = eco.format(bal);
    appValue2_ = eco.format(worth - bal);
    appSub_ = eco.format(sim::balance(save_, me));   // ce qu'il a sur Monéo (d'où partent les virements)
    const auto acc = save_["blink"]["accounts"][me];
    appNote_ = eco.format(acc.value("interest", 0LL));
    for (const long long a : blinkTuning_.amounts) appChips_.push_back({std::to_string(a), eco.format(a), std::to_string(a) == appSel_});
    if (std::ranges::none_of(appChips_, [](const BankChip& c) { return c.active; }) && !appChips_.empty()) {
        appSel_ = appChips_.front().id;
        appChips_.front().active = true;
    }
    // Cryptos : cours, variation sur 24 h, ce qu'il en a.
    for (const sim::Crypto& c : blinkTuning_.cryptos) {
        const double price = sim::cryptoPrice(save_, blinkTuning_, c.id);
        const double units = sim::cryptoUnits(save_, me, c.id);
        const double ch = sim::cryptoChange(save_, blinkTuning_, c.id, 1);
        const long long held = static_cast<long long>(std::llround(units * price));
        appRows_.push_back({c.id, c.ticker, i18n::tr("blink.crypto." + c.id), held > 0 ? i18n::tr("blink.held", {{"amount", eco.format(held)}}) : c.ticker,
                            eco.format(static_cast<long long>(std::llround(price))), signedPercent(ch), c.color, {}, ch >= 0.0});
    }
}

void LotScreen::blinkAction(const std::string& action, const std::string& a) {
    if (!time_ || !live_) return;
    const auto& eco = game_.economy();
    if (phoneApp_ == "store") {
        if (action != "row") return;
        if (!sim::installed(save_, a)) {
            sim::install(save_, a);
            say(i18n::tr("store.installed", {{"app", i18n::tr("store.app." + a + ".name")}}));
            if (model_) model_.DirtyVariable("blink_installed");
            blinkInstalled_ = sim::installed(save_, "blink");
        } else {
            phoneApp_ = a;
            appTab_.clear();
            appSel_.clear();
        }
        storeLive();
        refreshPhone();
        refresh();
        return;
    }
    const std::string me = actorUid();
    const std::string name = live_->name(live_->selected());
    const long long amount = appSel_.empty() || appSel_.find_first_not_of("0123456789") != std::string::npos ? 0 : std::stoll(appSel_);
    sim::BlinkResult r = sim::BlinkResult::Done;
    std::string done;
    if (action == "open") {
        if (!hasIdCard(me)) {   // ouverture de compte : pièce d'identité (eGov)
            say(i18n::tr("egov.need_id_blink"));
            return;
        }
        r = sim::openBlinkAccount(save_, me, time_->clock().day());
        done = i18n::tr("blink.opened", {{"name", name}});
    } else if (action == "amount") {
        appSel_ = a;
        refreshPhone();
        return;
    } else if (action == "deposit") {
        r = sim::blinkDeposit(save_, me, amount);
        done = i18n::tr("blink.deposited", {{"amount", eco.format(amount)}});
    } else if (action == "withdraw") {
        r = sim::blinkWithdraw(save_, blinkTuning_, me, amount);
        done = i18n::tr("blink.withdrawn", {{"amount", eco.format(amount)}});
    } else if (action == "buy") {
        r = sim::buyCrypto(save_, blinkTuning_, me, a, amount);
        done = i18n::tr("blink.bought", {{"amount", eco.format(amount)}, {"crypto", i18n::tr("blink.crypto." + a)}});
    } else if (action == "sell") {
        r = sim::sellCrypto(save_, blinkTuning_, me, a, 1.0);
        done = i18n::tr("blink.sold", {{"crypto", i18n::tr("blink.crypto." + a)}});
    } else {
        return;
    }
    switch (r) {
    case sim::BlinkResult::Done: say(done); break;
    case sim::BlinkResult::NotAdult: say(i18n::tr("blink.adults_only")); break;
    case sim::BlinkResult::InsufficientFunds: say(i18n::tr("blink.no_money")); break;
    case sim::BlinkResult::InvalidAmount: say(i18n::tr("blink.invalid")); break;
    default: break;
    }
    fundsLabel_ = eco.format(funds());
    storeLive();
    game_.saves().write(save_);
    refreshPhone();
    refresh();
}

} // namespace afl::game
