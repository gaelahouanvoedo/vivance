#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Agora, le journal de Lilas-sur-Mer : des articles écrits à partir de ce qui arrive vraiment dans la ville (faillites,
// achats et saisies des habitants, décès, mariages, promotions et diplômes de la famille, programme des événements de la
// ville, météo du jour, Bourse, trésorerie). Rien n'est inventé : chaque article vient d'un événement noté par le jeu
// (reportNews) ou d'un relevé de l'état de la ville le matin (édition du jour). Logique pure, tuning data/tuning/news.xml,
// état save["news"] : {"items": [{kind, minute, p: {…}}], "edition_day"}.

struct NewsStory {
    std::string kind;        // economy_bankrupt, obituary, family_wedding, daily_weather...
    std::string section;     // city, economy, society, agenda (textes : news.section.<id>)
    std::string icon;        // pictogramme (caractère Phosphor, déjà converti)
    int importance = 1;      // à la une : les plus importants d'abord (1 à 3)
};

struct NewsTuning {
    std::vector<NewsStory> stories;
    std::vector<std::string> sections;   // ordre des onglets (après « À la une »)
    int keep = 150;                      // articles gardés
    int editionHour = 6;                 // heure de l'édition du matin
    int frontDays = 2;                   // à la une : les articles de ces derniers jours
    const NewsStory* find(const std::string& kind) const;
    static NewsTuning load(const std::filesystem::path& file);
};

// Note un article (params : textes déjà rédigés, mis dans les gabarits news.<kind>.title / .body). Un même événement
// (kind + clé facultative « id » des params) n'est noté qu'une fois.
void reportNews(nlohmann::json& save, const NewsTuning& tuning, const std::string& kind, const nlohmann::json& params, long long minute);
// Articles, les plus récents d'abord.
std::vector<nlohmann::json> newsItems(const nlohmann::json& save);
// À la une : articles des frontDays derniers jours, par importance puis récence (au plus max).
std::vector<nlohmann::json> frontPage(const nlohmann::json& save, const NewsTuning& tuning, long long minute, size_t max);
// Édition du matin : vrai une fois par jour, à partir de editionHour (la marque est posée).
bool takeEdition(nlohmann::json& save, const NewsTuning& tuning, long long minute);

} // namespace afl::game::sim
