#include "sim/Autonomy.hpp"

#include <algorithm>

namespace afl::game::sim {

std::string needBand(const NeedsTuning& tuning, float value) {
    if (value >= 75.0f) return "comfortable";
    if (value >= 50.0f) return "normal";
    if (value >= tuning.actBelow) return "low";
    if (value >= tuning.interruptBelow) return "urgent";
    return "critical";
}

bool fills(const NeedsTuning& tuning, const NeedRates& effects, const std::string& need) {
    const auto it = effects.find(need);
    if (it == effects.end()) return false;
    const int i = tuning.index(need);
    const float decay = i >= 0 ? tuning.needs[static_cast<size_t>(i)].decay : 0.0f;
    return it->second - decay >= tuning.helpsMin;
}

float scoreOffer(const NeedsTuning& tuning, const Needs& needs, const Offer& offer, bool urgent) {
    float s = needs.utility(tuning, offer.effects, offer.hours);
    s += offer.personality * tuning.personalityScale;
    s -= (urgent ? tuning.urgentDistanceCost : tuning.distanceCost) * offer.distance;
    if (offer.repeated) s *= 1.0f - tuning.repeatPenalty;  // il vient de le faire : moins tentant
    return s;
}

std::vector<ScoredOffer> rankOffers(const NeedsTuning& tuning, const Needs& needs, const std::vector<Offer>& offers,
                                    const std::string& need, bool urgent) {
    std::vector<ScoredOffer> out;
    for (const Offer& o : offers) {
        if (!o.blocked.empty() || !fills(tuning, o.effects, need)) continue;
        out.push_back({&o, scoreOffer(tuning, needs, o, urgent), needs.utility(tuning, o.effects, o.hours)});
    }
    std::ranges::stable_sort(out, std::greater<>{}, &ScoredOffer::score);
    return out;
}

const Offer* pickOffer(const std::vector<ScoredOffer>& ranked, size_t topN, float roll) {
    if (ranked.empty()) return nullptr;
    const size_t n = std::min(topN == 0 ? size_t{1} : topN, ranked.size());
    // Poids : le score (au moins un peu pour chacune), la meilleure garde l'avantage sans gagner à chaque fois.
    float total = 0.0f;
    for (size_t i = 0; i < n; ++i) total += std::max(ranked[i].score, 0.01f);
    float r = std::clamp(roll, 0.0f, 0.999999f) * total;
    for (size_t i = 0; i < n; ++i) {
        r -= std::max(ranked[i].score, 0.01f);
        if (r < 0.0f) return ranked[i].offer;
    }
    return ranked[n - 1].offer;
}

} // namespace afl::game::sim
