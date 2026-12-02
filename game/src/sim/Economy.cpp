#include "Economy.hpp"

#include <algorithm>
#include <cmath>

#include <sstream>

#include <pugixml.hpp>

#include "i18n/Localization.hpp"

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::sim {

Economy Economy::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    const auto root = doc.child("Economy");
    Economy economy;
    const auto currency = root.child("Currency");
    economy.currencyName = currency.attribute("name").as_string(economy.currencyName.c_str());
    economy.currencyPlural = currency.attribute("plural").as_string(economy.currencyPlural.c_str());
    economy.currencySymbol = currency.attribute("symbol").as_string(economy.currencySymbol.c_str());
    economy.subunits = std::max(1LL, currency.attribute("subunits").as_llong(economy.subunits));
    economy.startingFunds = root.child("StartingFunds").attribute("household").as_llong(economy.startingFunds);
    economy.startingFundsMax = root.child("StartingFunds").attribute("max").as_llong(economy.startingFundsMax);
    economy.startingFundsStep = std::max(1LL, root.child("StartingFunds").attribute("step").as_llong(economy.startingFundsStep));
    economy.landGrowth = root.child("Land").attribute("monthly_growth").as_double(economy.landGrowth);
    const auto rental = root.child("Rental");
    economy.depositMonths = rental.attribute("deposit_months").as_int(economy.depositMonths);
    economy.advanceMonths = rental.attribute("advance_months").as_int(economy.advanceMonths);
    const auto bank = root.child("Bank");
    if (const char* list = bank.attribute("transfers").as_string(nullptr)) {
        std::vector<long long> amounts;
        std::istringstream in(list);
        for (long long v; in >> v;) {
            if (v > 0) amounts.push_back(v);
        }
        if (!amounts.empty()) economy.transferAmounts = std::move(amounts);
    }
    economy.transferFriendship = bank.attribute("transfer_friendship").as_float(economy.transferFriendship);
    economy.treatFriendship = bank.attribute("treat_friendship").as_float(economy.treatFriendship);
    AFL_INFO("Économie : fonds de départ {}", economy.format(economy.startingFunds));
    return economy;
}

std::string Economy::format(long long amount) const {
    // Arrondi à l'unité (une course à 10,50 ₳ s'affiche 11 ₳).
    const long long units = static_cast<long long>(std::llround(static_cast<double>(amount) / static_cast<double>(subunits)));
    return i18n::current().formatMoney(units, currencySymbol);
}

long long Economy::landValue(long long basePrice, long long month) const {
    const double months = static_cast<double>(std::max(0LL, month - 1));
    return static_cast<long long>(std::llround(static_cast<double>(basePrice) * std::pow(1.0 + landGrowth, months) / 1000.0) * 1000);
}

} // namespace afl::game::sim
