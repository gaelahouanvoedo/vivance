#include "SaveSystem.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <random>

#include "i18n/Localization.hpp"

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game {
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

constexpr const char* kPathKey = "_path";  // clé interne, jamais écrite dans le fichier

std::string nowIso() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &t);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &local);
    return buffer;
}

std::string slug(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c) && c < 128) {
            out += static_cast<char>(std::tolower(c));
        } else if (!out.empty() && out.back() != '-') {
            out += '-';
        }
    }
    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }
    return out.empty() ? "famille" : out;
}

std::string randomId() {
    static std::mt19937 rng{std::random_device{}()};
    static constexpr char hex[] = "0123456789abcdef";
    std::string id(8, '0');
    for (char& c : id) {
        c = hex[rng() % 16];
    }
    return id;
}

} // namespace

SaveSystem::SaveSystem(fs::path directory) : directory_(std::move(directory)) {
    fs::create_directories(directory_);
    AFL_INFO("Sauvegardes : {}", directory_.string());
}

void SaveSystem::importLegacy(const fs::path& legacyDirectory) const {
    if (!fs::is_directory(legacyDirectory)) {
        return;
    }
    int imported = 0;
    for (const auto& entry : fs::directory_iterator(legacyDirectory)) {
        const auto target = directory_ / entry.path().filename();
        if (entry.path().extension() == ".json" && !fs::exists(target)) {
            fs::copy_file(entry.path(), target);
            ++imported;
        }
    }
    if (imported > 0) {
        AFL_INFO("{} partie(s) importée(s) depuis {}", imported, legacyDirectory.string());
    }
}

std::vector<SaveSummary> SaveSystem::list() const {
    std::vector<SaveSummary> saves;
    for (const auto& entry : fs::directory_iterator(directory_)) {
        if (entry.path().extension() != ".json") {
            continue;
        }
        try {
            const json data = load(entry.path());
            saves.push_back({entry.path(), data.value("family_name", std::string("?")),
                             data.value("updated_at", std::string()), data.value("day", 1),
                             data.value("money", 0LL)});
        } catch (const std::exception& e) {
            AFL_WARN("Sauvegarde ignorée ({}) : {}", entry.path().filename().string(), e.what());
        }
    }
    std::ranges::sort(saves, std::ranges::greater{}, &SaveSummary::updatedAt);
    return saves;
}

json SaveSystem::create(const std::string& familyName, json members, long long startingFunds) {
    const std::string id = randomId();
    json save = {
        {"version", kVersion},     {"id", id},     {"family_name", familyName}, {"created_at", nowIso()},
        {"day", 1},                {"money", startingFunds}, {"sims", std::move(members)},
    };
    save[kPathKey] = (directory_ / (slug(familyName) + "-" + id + ".json")).string();
    write(save);
    return save;
}

json SaveSystem::load(const fs::path& file) const {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        fail("Sauvegarde illisible : " + file.string());
    }
    json data = json::parse(in);
    data[kPathKey] = file.string();
    return data;
}

void SaveSystem::write(json& save) const {
    save["updated_at"] = nowIso();
    json payload = save;
    payload.erase(kPathKey);
    const fs::path path = pathOf(save);
    const fs::path tmp = fs::path(path).replace_extension(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            fail("Écriture de la sauvegarde impossible : " + tmp.string());
        }
        out << payload.dump(2);
    }
    fs::rename(tmp, path);  // remplacement atomique : jamais de fichier à moitié écrit
}

void SaveSystem::remove(const fs::path& file) const {
    std::error_code ec;
    fs::remove(file, ec);
    if (ec) {
        AFL_WARN("Suppression impossible ({}) : {}", file.string(), ec.message());
    }
}

fs::path SaveSystem::pathOf(const json& save) {
    return fs::path(save.at(kPathKey).get<std::string>());
}

fs::path SaveSystem::portrait(const json& save, size_t member) {
    const fs::path file = pathOf(save);
    return file.parent_path() / (file.stem().string() + "-membre" + std::to_string(member + 1) + ".png");
}

std::string formatDate(const std::string& iso) {
    return i18n::current().formatDateTime(iso);  // modèle format.datetime de la langue
}

std::string householdSummary(int day, const std::string& funds) {
    // Le joueur suit les jours de la semaine (lundi, mardi...), pas un compteur de jours.
    const int weekday = static_cast<int>((std::max(day, 1) - 1) % 7);
    return i18n::tr("save.summary", {{"weekday", i18n::tr("weekday." + std::to_string(weekday))}, {"funds", funds}});
}

} // namespace afl::game
