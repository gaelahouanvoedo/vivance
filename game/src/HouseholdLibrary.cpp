#include "HouseholdLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>

#include "i18n/Localization.hpp"

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game {
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

std::string nowIso() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &t);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &local);
    return buffer;
}

std::string fileName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c) && c < 128) out += static_cast<char>(std::tolower(c));
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return (out.empty() ? "foyer" : out) + ".json";
}

} // namespace

HouseholdLibrary::HouseholdLibrary(fs::path directory) : directory_(std::move(directory)) {
    fs::create_directories(directory_);
}

std::vector<HouseholdSummary> HouseholdLibrary::list() const {
    std::vector<HouseholdSummary> result;
    for (const auto& entry : fs::directory_iterator(directory_)) {
        if (entry.path().extension() != ".json") continue;  // les photos (.png) accompagnent leur foyer
        try {
            const json data = load(entry.path());
            const std::string family = data.value("family_name", std::string("?"));
            const json members = data.value("members", json::array());
            result.push_back({entry.path(), data.value("name", i18n::tr("household.default_name", {{"family", family}})), family, members,
                              static_cast<int>(members.size()), data.value("saved_at", std::string())});
        } catch (const std::exception& e) {
            AFL_WARN("Foyer ignoré ({}) : {}", entry.path().filename().string(), e.what());
        }
    }
    std::ranges::sort(result, std::ranges::greater{}, &HouseholdSummary::savedAt);
    return result;
}

fs::path HouseholdLibrary::save(const std::string& name, const std::string& familyName, const json& members,
                                const json& relationships) const {
    const fs::path path = directory_ / fileName(name);
    const json data = {{"version", 1},         {"name", name}, {"family_name", familyName}, {"saved_at", nowIso()},
                       {"members", members}, {"relationships", relationships}};
    const fs::path tmp = fs::path(path).replace_extension(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) fail("Enregistrement du foyer impossible : " + tmp.string());
        out << data.dump(2);
    }
    fs::rename(tmp, path);
    AFL_INFO("Foyer enregistré : {}", path.string());
    return path;
}

fs::path HouseholdLibrary::portrait(const fs::path& household, size_t member) {
    return household.parent_path() / (household.stem().string() + "-membre" + std::to_string(member + 1) + ".png");
}

void HouseholdLibrary::savePortraits(const fs::path& household, const std::vector<fs::path>& photos) const {
    std::error_code ignored;
    for (size_t i = 0; i < 8; ++i) {
        const fs::path target = portrait(household, i);
        if (i < photos.size() && !photos[i].empty() && fs::exists(photos[i])) {
            if (fs::equivalent(photos[i], target, ignored)) continue;  // déjà la photo de ce foyer
            fs::copy_file(photos[i], target, fs::copy_options::overwrite_existing, ignored);
        } else {
            fs::remove(target, ignored);
        }
    }
}

json HouseholdLibrary::load(const fs::path& file) const {
    std::ifstream in(file, std::ios::binary);
    if (!in) fail("Foyer illisible : " + file.string());
    return json::parse(in);
}

} // namespace afl::game
