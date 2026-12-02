#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game {

// Résumé d'une partie pour les menus (lu sans garder tout le fichier en mémoire).
struct SaveSummary {
    std::filesystem::path path;
    std::string familyName;
    std::string updatedAt;  // ISO 8601, heure locale
    int day = 1;
    long long money = 0;
};

// Parties sauvegardées en JSON (même format que le prototype Python : compatibilité totale).
// Emplacement : dossier utilisateur du jeu (%APPDATA%/AfriLife/AfriLife/saves).
class SaveSystem {
public:
    static constexpr int kVersion = 1;

    explicit SaveSystem(std::filesystem::path directory);

    // Copie une fois les parties d'un ancien dossier (prototype) sans écraser l'existant.
    void importLegacy(const std::filesystem::path& legacyDirectory) const;

    std::vector<SaveSummary> list() const;  // de la plus récente à la plus ancienne
    // Nouvelle partie : la famille reçoit les fonds de départ (data/tuning/economy.xml).
    nlohmann::json create(const std::string& familyName, nlohmann::json members, long long startingFunds);
    nlohmann::json load(const std::filesystem::path& file) const;
    void write(nlohmann::json& save) const;  // met à jour updated_at, écriture atomique
    void remove(const std::filesystem::path& file) const;

    static std::filesystem::path pathOf(const nlohmann::json& save);
    // Photo du membre n d'une partie : <partie>-membre<n>.png à côté du fichier.
    static std::filesystem::path portrait(const nlohmann::json& save, size_t member);

private:
    std::filesystem::path directory_;
};

// Date ISO 8601 -> « 20/11/2026 à 14:05 » (fr) / « Nov 20, 2026, 2:05 PM » (en).
std::string formatDate(const std::string& iso);
// « Jour 3 · Fonds 500 000 FCFA » dans la langue du jeu.
std::string householdSummary(int day, const std::string& funds);

} // namespace afl::game
