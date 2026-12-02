#include "Needs.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

int NeedsTuning::index(const std::string& id) const {
    for (size_t i = 0; i < needs.size(); ++i) {
        if (needs[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

NeedsTuning NeedsTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    NeedsTuning out;
    const auto root = doc.child("Needs");
    for (auto n : root.children("Need")) {
        NeedType t;
        t.id = n.attribute("id").as_string();
        t.decay = std::max(0.0f, n.attribute("decay").as_float(5.0f));
        t.weight = std::max(0.0f, n.attribute("weight").as_float(1.0f));
        t.interrupts = n.attribute("interrupts").as_bool(false);
        t.autonomous = n.attribute("autonomous").as_bool(true);
        t.start = std::clamp(n.attribute("start").as_float(80.0f), 0.0f, 100.0f);
        if (!t.id.empty()) out.needs.push_back(t);
    }
    const auto autonomy = root.child("Autonomy");
    out.idleMinutes = std::max(1.0f, autonomy.attribute("idle_minutes").as_float(6.0f));
    out.threshold = std::max(0.0f, autonomy.attribute("threshold").as_float(4.0f));
    out.critical = std::clamp(autonomy.attribute("critical").as_float(15.0f), 0.0f, 100.0f);
    out.retryMinutes = std::max(1.0f, autonomy.attribute("retry_minutes").as_float(30.0f));
    out.actBelow = std::clamp(autonomy.attribute("act_below").as_float(50.0f), 1.0f, 100.0f);
    out.chatChance = std::clamp(autonomy.attribute("chat_chance").as_float(0.35f), 0.0f, 1.0f);
    out.nightStart = std::clamp(autonomy.attribute("night_start").as_int(22), 0, 23);
    out.nightEnd = std::clamp(autonomy.attribute("night_end").as_int(6), 0, 23);
    out.sleepAtNight = std::clamp(autonomy.attribute("sleep_at_night").as_float(75.0f), 0.0f, 100.0f);
    out.helpsMin = std::max(0.0f, autonomy.attribute("helps_min").as_float(5.0f));
    out.socialRest = std::max(0, autonomy.attribute("social_rest").as_int(60));
    out.interruptBelow = std::clamp(autonomy.attribute("interrupt_below").as_float(5.0f), 0.0f, 100.0f);
    out.distanceCost = std::max(0.0f, autonomy.attribute("distance_cost").as_float(0.15f));
    out.urgentDistanceCost = std::max(0.0f, autonomy.attribute("urgent_distance_cost").as_float(0.05f));
    out.repeatPenalty = std::clamp(autonomy.attribute("repeat_penalty").as_float(0.3f), 0.0f, 1.0f);
    out.personalityScale = std::max(0.0f, autonomy.attribute("personality_scale").as_float(0.25f));
    out.likeBonus = autonomy.attribute("like_bonus").as_float(20.0f);
    out.topN = std::max(1, autonomy.attribute("top_n").as_int(3));
    out.afterAction = std::max(0, autonomy.attribute("after_action").as_int(1));
    const auto morning = root.child("Morning");
    out.wakeHour = std::clamp(morning.attribute("wake_hour").as_int(6), 0, 23);
    out.wakeSpread = std::max(0, morning.attribute("wake_spread").as_int(60));
    const auto zero = root.child("AtZero");
    out.faintMinutes = std::max(1, zero.attribute("faint_minutes").as_int(25));
    out.faintHunger = std::clamp(zero.attribute("faint_hunger").as_float(15.0f), 0.0f, 100.0f);
    out.floorSleepMinutes = std::max(1, zero.attribute("floor_sleep_minutes").as_int(150));
    out.accidentHygiene = std::clamp(zero.attribute("accident_hygiene").as_float(40.0f), 0.0f, 100.0f);
    out.selfFeedBelow = std::clamp(zero.attribute("self_feed_below").as_float(10.0f), 0.0f, 100.0f);
    out.feedBabyBelow = std::clamp(zero.attribute("feed_baby_below").as_float(25.0f), 0.0f, 100.0f);
    const auto rest = root.child("Rest");
    out.selfSleepBelow = std::clamp(rest.attribute("self_sleep_below").as_float(10.0f), 0.0f, 100.0f);
    out.bedAtNight = std::clamp(rest.attribute("bed_at_night").as_float(30.0f), 0.0f, 100.0f);
    out.wakeBladder = std::clamp(rest.attribute("wake_bladder").as_float(8.0f), 0.0f, 100.0f);
    out.workFloor = std::clamp(rest.attribute("work_floor").as_float(10.0f), 0.0f, 100.0f);
    out.selfToiletBelow = std::clamp(rest.attribute("self_toilet_below").as_float(10.0f), 0.0f, 100.0f);
    out.changeBabyBelow = std::clamp(rest.attribute("change_baby_below").as_float(25.0f), 0.0f, 100.0f);
    out.selfWashBelow = std::clamp(rest.attribute("self_wash_below").as_float(10.0f), 0.0f, 100.0f);
    out.batheBabyBelow = std::clamp(rest.attribute("bathe_baby_below").as_float(25.0f), 0.0f, 100.0f);
    out.afterWorkShower = std::clamp(rest.attribute("after_work_shower").as_float(40.0f), 0.0f, 100.0f);
    if (const auto order = root.child("Priority").attribute("order"); !order.empty()) {
        std::vector<std::string> wanted;
        std::istringstream words(order.as_string());
        for (std::string id; words >> id;) {
            if (out.index(id) >= 0 && std::ranges::find(wanted, id) == wanted.end()) wanted.push_back(id);
        }
        for (const NeedType& t : out.needs) {  // un besoin oublié dans la liste passe en dernier
            if (std::ranges::find(wanted, t.id) == wanted.end()) wanted.push_back(t.id);
        }
        out.priority = std::move(wanted);
    }
    const auto fun = root.child("Fun");
    out.likeScale = std::max(0.0f, fun.attribute("like_scale").as_float(1.15f));
    out.dislikeScale = std::max(0.0f, fun.attribute("dislike_scale").as_float(0.7f));
    out.wearyMinutes = std::max(0, fun.attribute("weary_minutes").as_int(180));
    out.wearySecond = std::clamp(fun.attribute("weary_second").as_float(0.75f), 0.0f, 1.0f);
    out.wearyMore = std::clamp(fun.attribute("weary_more").as_float(0.5f), 0.0f, 1.0f);
    out.playBabyBelow = std::clamp(fun.attribute("play_baby_below").as_float(25.0f), 0.0f, 100.0f);
    for (const auto age : root.children("Age")) {
        const std::string id = age.attribute("id").as_string("");
        if (id.empty()) continue;
        std::istringstream effects(age.attribute("needs").as_string(""));
        for (std::string e; effects >> e;) {
            if (const auto colon = e.find(':'); colon != std::string::npos) {
                out.ageRates[id][e.substr(0, colon)] = std::strtof(e.c_str() + colon + 1, nullptr);
            }
        }
        if (const auto h = age.attribute("bed_hour"); h) out.bedHour[id] = std::clamp(h.as_int(out.nightStart), 0, 23);
    }
    std::istringstream routine(morning.attribute("actions").as_string(""));
    for (std::string a; routine >> a;) out.morning.push_back(a);
    return out;
}

Needs::Needs(const NeedsTuning& tuning) {
    for (const NeedType& t : tuning.needs) values_.push_back(t.start);
}

void Needs::advance(const NeedsTuning& tuning, double hours, const NeedRates& activity) {
    if (hours <= 0.0) return;
    values_.resize(tuning.needs.size(), 80.0f);
    for (size_t i = 0; i < tuning.needs.size(); ++i) {
        const auto effect = activity.find(tuning.needs[i].id);
        const float rate = (effect != activity.end() ? effect->second : 0.0f) - tuning.needs[i].decay;
        values_[i] = std::clamp(values_[i] + rate * static_cast<float>(hours), 0.0f, 100.0f);
    }
}

float Needs::value(const NeedsTuning& tuning, const std::string& id) const {
    const int i = tuning.index(id);
    return i >= 0 && static_cast<size_t>(i) < values_.size() ? values_[static_cast<size_t>(i)] : 0.0f;
}

void Needs::set(const NeedsTuning& tuning, const std::string& id, float v) {
    const int i = tuning.index(id);
    if (i < 0) return;
    values_.resize(tuning.needs.size(), 80.0f);
    values_[static_cast<size_t>(i)] = std::clamp(v, 0.0f, 100.0f);
}

float Needs::trend(const NeedsTuning& tuning, const std::string& id, const NeedRates& activity) const {
    const int i = tuning.index(id);
    if (i < 0) return 0.0f;
    const auto effect = activity.find(id);
    return (effect != activity.end() ? effect->second : 0.0f) - tuning.needs[static_cast<size_t>(i)].decay;
}

float Needs::utility(const NeedsTuning& tuning, const NeedRates& rates, float hours) const {
    float score = 0.0f;
    for (const auto& [id, rate] : rates) {
        const int i = tuning.index(id);
        if (i < 0) continue;
        const float current = static_cast<size_t>(i) < values_.size() ? values_[static_cast<size_t>(i)] : 80.0f;
        // Points réellement gagnés : l'effet de l'action moins la baisse naturelle du besoin (dormir « 3 points de faim
        // par heure » ralentit la faim, il ne la comble pas), sans dépasser 100. Un effet positif plus faible que la
        // baisse ne rapporte rien ; un effet négatif (l'action fatigue, salit) coûte.
        const float net = rate > 0.0f ? rate - tuning.needs[static_cast<size_t>(i)].decay : rate;
        if (rate > 0.0f && net <= 0.0f) continue;
        const float gain = net > 0.0f ? std::min(net * hours, 100.0f - current) : net * hours;
        const float lack = (100.0f - current) / 100.0f;
        const float urgency = gain > 0.0f ? lack * lack : 0.15f;
        score += gain * urgency * tuning.needs[static_cast<size_t>(i)].weight;
    }
    return score;
}

std::string Needs::mostUrgent(const NeedsTuning& tuning) const {
    // Le besoin le plus pressant sous le seuil d'autonomie : le plus bas, pondéré par son importance (la vessie et la
    // faim pressent plus que le divertissement). Vide : tout va bien.
    std::string best;
    float worst = 0.0f;
    for (size_t i = 0; i < tuning.needs.size() && i < values_.size(); ++i) {
        if (values_[i] >= tuning.actBelow || !tuning.needs[i].autonomous) continue;  // seulement ceux qu'il gère seul
        const float pressure = (tuning.actBelow - values_[i]) * tuning.needs[i].weight;
        if (pressure > worst) {
            worst = pressure;
            best = tuning.needs[i].id;
        }
    }
    return best;
}

std::string Needs::critical(const NeedsTuning& tuning) const {
    std::string worst;
    float lowest = tuning.critical;
    for (size_t i = 0; i < tuning.needs.size() && i < values_.size(); ++i) {
        if (values_[i] < lowest) {
            lowest = values_[i];
            worst = tuning.needs[i].id;
        }
    }
    return worst;
}

nlohmann::json Needs::toJson(const NeedsTuning& tuning) const {
    nlohmann::json out = nlohmann::json::object();
    for (size_t i = 0; i < tuning.needs.size() && i < values_.size(); ++i) out[tuning.needs[i].id] = values_[i];
    return out;
}

Needs Needs::fromJson(const NeedsTuning& tuning, const nlohmann::json& data) {
    Needs needs(tuning);
    if (!data.is_object()) return needs;
    for (size_t i = 0; i < tuning.needs.size(); ++i) {
        if (const auto it = data.find(tuning.needs[i].id); it != data.end() && it->is_number()) {
            needs.values_[i] = std::clamp(it->get<float>(), 0.0f, 100.0f);
        }
    }
    return needs;
}

std::vector<std::string> pressingNeeds(const NeedsTuning& tuning, const Needs& needs, bool night) {
    std::vector<std::string> out;
    for (const std::string& id : tuning.priority) {
        if (tuning.index(id) < 0) continue;
        const float v = needs.value(tuning, id);
        const float below = id == "bladder"   ? tuning.selfToiletBelow
                            : id == "hunger"  ? tuning.selfFeedBelow
                            : id == "energy"  ? (night ? std::max(tuning.selfSleepBelow, tuning.bedAtNight) : tuning.selfSleepBelow)
                            : id == "hygiene" ? tuning.selfWashBelow
                                              : tuning.critical;
        if (v < below) out.push_back(id);
    }
    return out;
}

} // namespace afl::game::sim
