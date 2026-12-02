#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game {

struct HouseholdSummary {
    std::filesystem::path path;
    std::string name;        // nom donné au foyer à l'enregistrement
    std::string familyName;
    nlohmann::json members;  // pour l'aperçu des membres
    int memberCount = 0;
    std::string savedAt;
};

// Foyers enregistrés depuis le créateur, réutilisables pour de nouvelles parties.
// Un fichier JSON lisible par foyer dans Documents/AfriLife/Editor Data/Foyers :
// le joueur peut les copier, les partager ou les supprimer librement.
class HouseholdLibrary {
public:
    explicit HouseholdLibrary(std::filesystem::path directory);

    std::vector<HouseholdSummary> list() const;  // du plus récent au plus ancien
    // Enregistre (ou remplace, si le même nom existe déjà) ; renvoie le fichier écrit.
    std::filesystem::path save(const std::string& name, const std::string& familyName, const nlohmann::json& members,
                               const nlohmann::json& relationships) const;
    nlohmann::json load(const std::filesystem::path& file) const;
    // Photo du membre n d'un foyer : <foyer>-membre<n>.png à côté du fichier du foyer.
    static std::filesystem::path portrait(const std::filesystem::path& household, size_t member);
    // Copie les photos des membres (vide = pas de photo) à côté du foyer ; retire celles qui ne servent plus.
    void savePortraits(const std::filesystem::path& household, const std::vector<std::filesystem::path>& photos) const;
    const std::filesystem::path& directory() const { return directory_; }

private:
    std::filesystem::path directory_;
};

} // namespace afl::game
