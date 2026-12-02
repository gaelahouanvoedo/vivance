#include "Blink.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>

#include <pugixml.hpp>

#include "Ledger.hpp"

namespace afl::game::sim {
namespace {

uint32_t hashOf(const std::string& text, long long n, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    for (const char c : text) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    for (int i = 0; i < 8; ++i) h = (h ^ static_cast<uint8_t>((n >> (i * 8)) & 0xFF)) * 16777619u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

// Tirage gaussien déterministe (Box-Muller sur deux hachages).
double gauss(const std::string& id, long long hour) {
    const double u1 = (static_cast<double>(hashOf(id, hour, 0x9e37u) % 1000003u) + 1.0) / 1000004.0;
    const double u2 = static_cast<double>(hashOf(id, hour, 0x7f4au) % 1000003u) / 1000003.0;
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * 3.14159265358979 * u2);
}

bool adultAge(const std::string& age) { return age == "young_adult" || age == "adult" || age == "elder"; }

const nlohmann::json* memberOf(const nlohmann::json& save, const std::string& uid) {
    const auto sims = save.find("sims");   // pas de save.value(...) : on rend un pointeur dans la sauvegarde même
    if (sims == save.end() || !sims->is_array()) return nullptr;
    for (const auto& m : *sims) {
        if (m.value("uid", std::string()) == uid) return &m;
    }
    return nullptr;
}

nlohmann::json& blinkState(nlohmann::json& save) {
    auto& b = save["blink"];
    if (!b.is_object()) b = nlohmann::json::object();
    return b;
}

nlohmann::json* account(nlohmann::json& save, const std::string& uid) {
    auto& b = blinkState(save);
    if (!b.contains("accounts") || !b["accounts"].is_object() || !b["accounts"].contains(uid)) return nullptr;
    return &b["accounts"][uid];
}

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    std::istringstream in(text ? text : "");
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

long long fee(const BlinkTuning& t, double rate, long long amount) {
    return std::max(t.feeMin, static_cast<long long>(std::llround(static_cast<double>(amount) * rate)));
}

} // namespace

const Crypto* BlinkTuning::crypto(const std::string& id) const {
    const auto it = std::ranges::find(cryptos, id, &Crypto::id);
    return it != cryptos.end() ? &*it : nullptr;
}

BlinkTuning BlinkTuning::load(const std::filesystem::path& file) {
    BlinkTuning t;
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) return t;
    const auto root = doc.child("Blink");
    t.interest = std::clamp(root.attribute("interest").as_double(t.interest), 0.0, 0.5);
    t.withdrawFee = std::clamp(root.attribute("withdraw_fee").as_double(t.withdrawFee), 0.0, 0.2);
    t.cryptoFee = std::clamp(root.attribute("crypto_fee").as_double(t.cryptoFee), 0.0, 0.2);
    t.feeMin = std::max(0LL, root.attribute("fee_min").as_llong(t.feeMin));
    t.history = std::max(2, root.attribute("history").as_int(t.history));
    if (const auto a = words(root.attribute("amounts").as_string()); !a.empty()) {
        t.amounts.clear();
        for (const auto& w : a) t.amounts.push_back(std::stoll(w));
    }
    for (auto c : root.children("Crypto")) {
        t.cryptos.push_back({c.attribute("id").as_string(), c.attribute("ticker").as_string(), c.attribute("color").as_string("#C6FF3D"),
                             std::max(1.0, c.attribute("price").as_double(10000.0)), std::max(0.0, c.attribute("volatility").as_double(0.05)),
                             c.attribute("drift").as_double(0.0)});
    }
    return t;
}

// ================================================================== Store

bool installed(const nlohmann::json& save, const std::string& app) {
    const auto list = save.value("phone", nlohmann::json::object()).value("installed", nlohmann::json::array());
    return std::ranges::any_of(list, [&](const auto& a) { return a.is_string() && a.template get<std::string>() == app; });
}

void install(nlohmann::json& save, const std::string& app) {
    if (installed(save, app)) return;
    auto& phone = save["phone"];
    if (!phone.is_object()) phone = nlohmann::json::object();
    if (!phone["installed"].is_array()) phone["installed"] = nlohmann::json::array();
    phone["installed"].push_back(app);
}

void uninstall(nlohmann::json& save, const std::string& app) {
    if (!installed(save, app)) return;
    auto& list = save["phone"]["installed"];
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (it->is_string() && it->get<std::string>() == app) {
            list.erase(it);
            return;
        }
    }
}

// ================================================================== compte

bool hasBlinkAccount(const nlohmann::json& save, const std::string& uid) {
    return save.value("blink", nlohmann::json::object()).value("accounts", nlohmann::json::object()).contains(uid);
}

BlinkResult openBlinkAccount(nlohmann::json& save, const std::string& uid, long long day) {
    const nlohmann::json* m = memberOf(save, uid);
    if (!m || !adultAge(m->value("age", std::string()))) return BlinkResult::NotAdult;
    if (hasBlinkAccount(save, uid)) return BlinkResult::AlreadyOpen;
    blinkState(save)["accounts"][uid] = {{"balance", 0LL}, {"crypto", nlohmann::json::object()}, {"cost", nlohmann::json::object()}, {"opened", day}};
    return BlinkResult::Done;
}

long long blinkBalance(const nlohmann::json& save, const std::string& uid) {
    return save.value("blink", nlohmann::json::object()).value("accounts", nlohmann::json::object())
        .value(uid, nlohmann::json::object()).value("balance", 0LL);
}

BlinkResult blinkDeposit(nlohmann::json& save, const std::string& uid, long long amount) {
    nlohmann::json* a = account(save, uid);
    if (!a) return BlinkResult::NoAccount;
    if (amount <= 0) return BlinkResult::InvalidAmount;
    if (balance(save, uid) < amount) return BlinkResult::InsufficientFunds;
    if (applyTransaction(save, {newTransactionId("vers-blink"), "virement_blink", "Virement vers Blink", "blink", -amount, uid}) != LedgerResult::Applied) {
        return BlinkResult::InsufficientFunds;
    }
    a = account(save, uid);   // la sauvegarde a pu bouger (registre)
    (*a)["balance"] = a->value("balance", 0LL) + amount;
    return BlinkResult::Done;
}

BlinkResult blinkWithdraw(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, long long amount) {
    nlohmann::json* a = account(save, uid);
    if (!a) return BlinkResult::NoAccount;
    if (amount <= 0) return BlinkResult::InvalidAmount;
    if (a->value("balance", 0LL) < amount) return BlinkResult::InsufficientFunds;
    const long long f = std::min(amount, fee(tuning, tuning.withdrawFee, amount));
    (*a)["balance"] = a->value("balance", 0LL) - amount;
    applyTransaction(save, {newTransactionId("depuis-blink"), "virement_blink", "Virement depuis Blink", "blink", amount - f, uid});
    return BlinkResult::Done;
}

// ================================================================== cryptos

double cryptoPrice(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& id) {
    const Crypto* c = tuning.crypto(id);
    return save.value("blink", nlohmann::json::object()).value("price", nlohmann::json::object()).value(id, c ? c->price : 0.0);
}

std::vector<double> cryptoCloses(const nlohmann::json& save, const std::string& id) {
    return save.value("blink", nlohmann::json::object()).value("close", nlohmann::json::object()).value(id, std::vector<double>{});
}

double cryptoChange(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& id, int days) {
    const auto closes = cryptoCloses(save, id);
    const double now = cryptoPrice(save, tuning, id);
    if (closes.empty()) return 0.0;
    const double before = closes[closes.size() > static_cast<size_t>(days) ? closes.size() - 1 - static_cast<size_t>(days) : 0];
    return before > 0.0 ? now / before - 1.0 : 0.0;
}

double cryptoUnits(const nlohmann::json& save, const std::string& uid, const std::string& id) {
    return save.value("blink", nlohmann::json::object()).value("accounts", nlohmann::json::object())
        .value(uid, nlohmann::json::object()).value("crypto", nlohmann::json::object()).value(id, 0.0);
}

BlinkResult buyCrypto(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, const std::string& id, long long amount) {
    if (!tuning.crypto(id)) return BlinkResult::UnknownCrypto;
    nlohmann::json* a = account(save, uid);
    if (!a) return BlinkResult::NoAccount;
    if (amount <= 0) return BlinkResult::InvalidAmount;
    if (a->value("balance", 0LL) < amount) return BlinkResult::InsufficientFunds;
    const long long f = fee(tuning, tuning.cryptoFee, amount);
    if (f >= amount) return BlinkResult::InvalidAmount;
    const double price = cryptoPrice(save, tuning, id);
    (*a)["balance"] = a->value("balance", 0LL) - amount;
    (*a)["crypto"][id] = a->value("crypto", nlohmann::json::object()).value(id, 0.0) + static_cast<double>(amount - f) / price;
    (*a)["cost"][id] = a->value("cost", nlohmann::json::object()).value(id, 0LL) + amount;
    return BlinkResult::Done;
}

BlinkResult sellCrypto(nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid, const std::string& id, double part) {
    if (!tuning.crypto(id)) return BlinkResult::UnknownCrypto;
    nlohmann::json* a = account(save, uid);
    if (!a) return BlinkResult::NoAccount;
    const double held = a->value("crypto", nlohmann::json::object()).value(id, 0.0);
    if (held <= 1e-12 || part <= 0.0) return BlinkResult::InvalidAmount;
    part = std::min(1.0, part);
    const double units = held * part;
    const auto gross = static_cast<long long>(std::llround(units * cryptoPrice(save, tuning, id)));
    const long long f = std::min(gross, fee(tuning, tuning.cryptoFee, gross));
    (*a)["balance"] = a->value("balance", 0LL) + gross - f;
    (*a)["crypto"][id] = part >= 1.0 ? 0.0 : held - units;
    (*a)["cost"][id] = part >= 1.0 ? 0LL : static_cast<long long>(std::llround(static_cast<double>(a->value("cost", nlohmann::json::object()).value(id, 0LL)) * (1.0 - part)));
    return BlinkResult::Done;
}

long long blinkWorth(const nlohmann::json& save, const BlinkTuning& tuning, const std::string& uid) {
    double v = static_cast<double>(blinkBalance(save, uid));
    for (const Crypto& c : tuning.cryptos) v += cryptoUnits(save, uid, c.id) * cryptoPrice(save, tuning, c.id);
    return static_cast<long long>(std::llround(v));
}

// ================================================================== horloge

void updateBlink(nlohmann::json& save, const BlinkTuning& tuning, long long hour, int daysPerMonth) {
    // Rien tant que personne n'a installé l'appli : le marché ne tourne pas pour rien dans les anciennes parties.
    if (!installed(save, "blink") && !save.contains("blink")) return;
    auto& b = blinkState(save);
    const long long last = b.value("hour", hour);
    if (!b.contains("hour")) {
        b["hour"] = hour;
        for (const Crypto& c : tuning.cryptos) b["price"][c.id] = c.price;
        b["interest_day"] = hour / 24;
        return;
    }
    // Cours : une étape par heure (volatilité et tendance quotidiennes réparties sur 24 h), clôture à minuit.
    for (long long h = std::max(last + 1, hour - 24 * 30); h <= hour; ++h) {
        for (const Crypto& c : tuning.cryptos) {
            const double p = b["price"].value(c.id, c.price);
            const double step = c.drift / 24.0 + c.volatility / std::sqrt(24.0) * gauss(c.id, h);
            b["price"][c.id] = std::max(1.0, p * std::exp(step));
            if (h % 24 == 0) {
                auto& closes = b["close"][c.id];
                if (!closes.is_array()) closes = nlohmann::json::array();
                closes.push_back(b["price"][c.id]);
                while (static_cast<int>(closes.size()) > tuning.history) closes.erase(closes.begin());
            }
        }
    }
    b["hour"] = hour;
    // Intérêts du jour sur le solde (pas sur les cryptos) : taux annuel réparti sur une année de jeu.
    const long long today = hour / 24;
    const long long paid = b.value("interest_day", today);
    if (today > paid && b.contains("accounts") && b["accounts"].is_object()) {
        const double perDay = tuning.interest / (12.0 * std::max(1, daysPerMonth));
        const long long days = std::min(30LL, today - paid);
        for (auto& [uid, a] : b["accounts"].items()) {
            const long long bal = a.value("balance", 0LL);
            a["balance"] = static_cast<long long>(std::llround(static_cast<double>(bal) * std::pow(1.0 + perDay, static_cast<double>(days))));
            a["interest"] = a.value("interest", 0LL) + (a["balance"].get<long long>() - bal);
        }
    }
    b["interest_day"] = today;
}

} // namespace afl::game::sim
