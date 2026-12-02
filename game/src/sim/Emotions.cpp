#include "Emotions.hpp"

#include <cstdlib>
#include <sstream>
#include <algorithm>
#include <map>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

const MoodletType* EmotionsTuning::moodlet(const std::string& id) const {
    const auto it = std::ranges::find(moodlets, id, &MoodletType::id);
    return it != moodlets.end() ? &*it : nullptr;
}

const EmotionType* EmotionsTuning::emotion(const std::string& id) const {
    const auto it = std::ranges::find(emotions, id, &EmotionType::id);
    return it != emotions.end() ? &*it : nullptr;
}

EmotionsTuning EmotionsTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    EmotionsTuning out;
    const auto root = doc.child("Emotions");
    out.threshold = root.attribute("threshold").as_float(2.0f);
    for (auto e : root.children("Emotion")) {
        EmotionType t{e.attribute("id").as_string(), e.attribute("color").as_string("#B8A9C9")};
        // face="smile:0.75 sad:0.1" : dosages des expressions du visage
        std::istringstream words(e.attribute("face").as_string(""));
        for (std::string word; words >> word;) {
            const auto colon = word.find(':');
            if (colon == std::string::npos) continue;
            const std::string key = word.substr(0, colon);
            const float value = std::clamp(std::strtof(word.c_str() + colon + 1, nullptr), 0.0f, 1.0f);
            float* slot = key == "smile" ? &t.face.smile : key == "sad" ? &t.face.sad : key == "angry" ? &t.face.angry
                        : key == "surprise" ? &t.face.surprise : key == "droop" ? &t.face.droop : nullptr;
            if (slot) *slot = value;
        }
        out.emotions.push_back(std::move(t));
    }
    for (auto m : root.children("Moodlet")) {
        MoodletType t;
        t.id = m.attribute("id").as_string();
        t.emotion = m.attribute("emotion").as_string("fine");
        t.weight = m.attribute("weight").as_float(1.0f);
        t.minutes = std::max(0, m.attribute("minutes").as_int(0));
        t.when = m.attribute("when").as_string("");
        if (!t.id.empty()) out.moodlets.push_back(t);
    }
    return out;
}

void Mood::add(const EmotionsTuning& tuning, const std::string& id, long long minute) {
    const MoodletType* type = tuning.moodlet(id);
    if (!type || type->minutes <= 0) return;
    const long long until = minute + type->minutes;
    for (Active& a : active_) {
        if (a.id == id) {  // déjà là : il dure plus longtemps, il ne compte pas double
            a.until = std::max(a.until, until);
            return;
        }
    }
    active_.push_back({id, until});
}

void Mood::update(const EmotionsTuning& tuning, long long minute, const NeedsTuning& needsTuning, const Needs& needs,
                  const std::string& weather) {
    std::erase_if(active_, [&](const Active& a) {
        const MoodletType* type = tuning.moodlet(a.id);
        return !type || (a.until > 0 && a.until <= minute) || a.until == 0;  // les conditionnels sont recalculés
    });
    for (const MoodletType& t : tuning.moodlets) {
        if (t.when.empty()) continue;
        bool on = false;
        if (t.when.rfind("need_below:", 0) == 0) {
            const auto rest = t.when.substr(11);
            const auto colon = rest.find(':');
            if (colon != std::string::npos) on = needs.value(needsTuning, rest.substr(0, colon)) < std::stof(rest.substr(colon + 1));
        } else if (t.when.rfind("needs_above:", 0) == 0) {
            const float floor = std::stof(t.when.substr(12));
            on = !needsTuning.needs.empty();
            for (const NeedType& n : needsTuning.needs) on = on && needs.value(needsTuning, n.id) > floor;
        } else if (t.when.rfind("weather:", 0) == 0) {
            on = weather == t.when.substr(8);
        }
        if (on) active_.push_back({t.id, 0});
    }
}

float Mood::strength(const EmotionsTuning& tuning, const std::string& emotion) const {
    float total = 0.0f;
    for (const Active& a : active_) {
        if (const MoodletType* t = tuning.moodlet(a.id); t && t->emotion == emotion) total += t->weight;
    }
    return total;
}

std::string Mood::dominant(const EmotionsTuning& tuning) const {
    std::map<std::string, float> totals;
    for (const Active& a : active_) {
        if (const MoodletType* t = tuning.moodlet(a.id)) totals[t->emotion] += t->weight;
    }
    std::string best = "fine";
    float strongest = tuning.threshold - 1e-4f;
    for (const auto& [emotion, total] : totals) {
        if (total > strongest) {
            strongest = total;
            best = emotion;
        }
    }
    return best;
}

bool Mood::has(const std::string& id) const {
    return std::ranges::any_of(active_, [&](const Active& a) { return a.id == id; });
}

nlohmann::json Mood::toJson() const {
    nlohmann::json out = nlohmann::json::array();
    for (const Active& a : active_) {
        if (a.until > 0) out.push_back({{"id", a.id}, {"until", a.until}});  // les conditionnels se recalculent
    }
    return out;
}

Mood Mood::fromJson(const nlohmann::json& data) {
    Mood mood;
    if (!data.is_array()) return mood;
    for (const auto& a : data) {
        if (a.is_object() && a.contains("id")) mood.active_.push_back({a.value("id", std::string()), a.value("until", 0LL)});
    }
    return mood;
}

} // namespace afl::game::sim
