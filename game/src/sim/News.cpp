#include "News.hpp"

#include "afl/core/Error.hpp"
#include "IconText.hpp"

#include <algorithm>
#include <pugixml.hpp>

namespace afl::game::sim {

const NewsStory* NewsTuning::find(const std::string& kind) const {
    for (const NewsStory& s : stories) {
        if (s.kind == kind) return &s;
    }
    return nullptr;
}

NewsTuning NewsTuning::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    const auto root = doc.child("News");
    NewsTuning out;
    out.keep = std::max(10, root.attribute("keep").as_int(150));
    out.editionHour = std::clamp(root.attribute("edition_hour").as_int(6), 0, 23);
    out.frontDays = std::max(1, root.attribute("front_days").as_int(2));
    for (auto s : root.children("Section")) out.sections.push_back(s.attribute("id").as_string());
    for (auto s : root.children("Story")) {
        NewsStory story;
        story.kind = s.attribute("kind").as_string();
        story.section = s.attribute("section").as_string("city");
        story.icon = iconChar(s.attribute("icon").as_string("e2c2"));
        story.importance = std::clamp(s.attribute("importance").as_int(1), 1, 3);
        out.stories.push_back(std::move(story));
    }
    return out;
}

void reportNews(nlohmann::json& save, const NewsTuning& tuning, const std::string& kind, const nlohmann::json& params, long long minute) {
    if (!tuning.find(kind)) return;
    auto& news = save["news"];
    if (!news.is_object()) news = nlohmann::json::object();
    auto& items = news["items"];
    if (!items.is_array()) items = nlohmann::json::array();
    const std::string id = params.is_object() ? params.value("id", std::string()) : std::string();
    if (!id.empty()) {
        for (const auto& it : items) {
            if (it.value("kind", std::string()) == kind && it.value("p", nlohmann::json::object()).value("id", std::string()) == id) return;
        }
    }
    items.push_back({{"kind", kind}, {"minute", minute}, {"p", params.is_object() ? params : nlohmann::json::object()}});
    if (items.size() > static_cast<size_t>(tuning.keep)) items.erase(items.begin(), items.begin() + static_cast<long>(items.size() - static_cast<size_t>(tuning.keep)));
}

std::vector<nlohmann::json> newsItems(const nlohmann::json& save) {
    std::vector<nlohmann::json> out;
    const auto items = save.value("news", nlohmann::json::object()).value("items", nlohmann::json::array());
    for (auto it = items.rbegin(); it != items.rend(); ++it) out.push_back(*it);
    std::stable_sort(out.begin(), out.end(), [](const nlohmann::json& a, const nlohmann::json& b) { return a.value("minute", 0LL) > b.value("minute", 0LL); });
    return out;
}

std::vector<nlohmann::json> frontPage(const nlohmann::json& save, const NewsTuning& tuning, long long minute, size_t max) {
    std::vector<nlohmann::json> out;
    const long long since = minute - static_cast<long long>(tuning.frontDays) * 24 * 60;
    for (const auto& it : newsItems(save)) {
        if (it.value("minute", 0LL) >= since) out.push_back(it);
    }
    const auto weight = [&](const nlohmann::json& it) {
        const NewsStory* s = tuning.find(it.value("kind", std::string()));
        return s ? s->importance : 0;
    };
    std::stable_sort(out.begin(), out.end(), [&](const nlohmann::json& a, const nlohmann::json& b) { return weight(a) > weight(b); });
    if (out.size() > max) out.resize(max);
    return out;
}

bool takeEdition(nlohmann::json& save, const NewsTuning& tuning, long long minute) {
    const long long day = minute / (24 * 60) + 1;
    if ((minute / 60) % 24 < tuning.editionHour) return false;
    auto& news = save["news"];
    if (!news.is_object()) news = nlohmann::json::object();
    if (news.value("edition_day", 0LL) >= day) return false;
    news["edition_day"] = day;
    return true;
}

} // namespace afl::game::sim
