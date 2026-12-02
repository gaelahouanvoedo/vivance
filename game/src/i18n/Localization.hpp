#pragma once

#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace afl::game::i18n {

// Paramètres d'un texte : « {name} » est remplacé par la valeur de « name ».
using Params = std::vector<std::pair<std::string, std::string>>;

// Genre grammatical d'un texte accordé (Père / Mère, Fiancé / Fiancée...).
enum class Gender { Neutral, Female, Male };
// Sexe d'un personnage (« F » / « M ») -> genre grammatical.
Gender genderOf(std::string_view sex);

// Tables de textes du jeu (data/lang/<langue>.xml), indexées par des clés stables (« menu.new_game »).
//
// Recherche d'un texte : langue choisie -> français (langue de référence) -> texte de secours fourni
// par l'appelant (données du tuning) -> la clé elle-même. Chaque clé manquante est signalée une seule
// fois dans le journal. Un texte peut avoir des formes : pluriel (zero / one / other, selon les règles
// de la langue : 0 est au singulier en français, au pluriel en anglais) et genre (f / m), combinables.
class Localization {
public:
    Localization() = default;
    Localization(const Localization&) = delete;
    Localization& operator=(const Localization&) = delete;

    // Langues proposées au joueur (codes des fichiers data/lang).
    static const std::vector<std::string>& languages();
    static constexpr std::string_view kReference = "fr";

    // Charge le français (référence) et la langue demandée depuis un dossier data/lang.
    // Une langue inconnue retombe sur le français. Lève une erreur si le français est illisible.
    void load(const std::filesystem::path& directory, const std::string& language);
    // Ajoute (ou remplace) la table d'une langue depuis un texte XML : tests et outils.
    void loadTable(const std::string& language, std::string_view xml);
    // Langue active (doit avoir une table chargée, sinon la référence est utilisée).
    void setLanguage(const std::string& language);
    const std::string& language() const { return language_; }

    // Texte d'interface : la clé doit exister au moins en français.
    std::string text(std::string_view key, const Params& params = {}) const;
    // Texte accordé en nombre ; le paramètre {count} est ajouté (nombre formaté selon la langue).
    std::string plural(std::string_view key, long long count, const Params& params = {}) const;
    // Texte accordé en genre (« F » / « M » ou Gender), et en nombre si count >= 0.
    std::string gendered(std::string_view key, Gender gender, const Params& params = {}, long long count = -1) const;
    // Texte d'une donnée de jeu : le français vient du tuning (fallback), les autres langues de leur table.
    // Aucun signalement en français (c'est normal) ; signalé une fois dans les autres langues.
    std::string data(std::string_view key, std::string_view fallback, const Params& params = {},
                     Gender gender = Gender::Neutral) const;
    bool has(std::string_view key) const;

    // « 1 000 000 » (fr) / « 1,000,000 » (en) : séparateur des milliers de la langue.
    std::string formatInteger(long long value) const;
    // Montant avec son symbole monétaire (« 1 000 FCFA ») selon le modèle de la langue.
    std::string formatMoney(long long amount, std::string_view symbol) const;
    // Date et heure ISO 8601 (« 2026-11-20T14:05:00 ») -> texte de la langue.
    std::string formatDateTime(std::string_view iso) const;

    // Remplace les jetons « [[clé]] » ou « [[clé|nom=valeur|...]] » d'un texte d'interface (RML).
    // Les valeurs peuvent contenir des expressions de données RmlUi ({{...}}), laissées intactes.
    std::string translateMarkup(std::string_view input) const;

    // Remplace « {nom} » par les paramètres ; les accolades inconnues ou doublées restent telles quelles.
    static std::string substitute(std::string_view pattern, const Params& params);

    // Catégorie de pluriel d'un nombre dans une langue : "zero" n'est jamais renvoyé (forme optionnelle).
    static std::string_view pluralCategory(std::string_view language, long long count);

private:
    // Un texte et ses formes : "" (forme simple), "one", "other", "zero", "f", "m", "f.one", "m.other"...
    struct Entry {
        std::map<std::string, std::string, std::less<>> forms;
    };
    struct Table {
        std::map<std::string, Entry, std::less<>> entries;
        std::string thousands = " ";
        std::string decimal = ",";
    };

    const Entry* find(std::string_view key, bool& fromActive) const;
    const Table& active() const;
    std::string resolve(const Entry& entry, Gender gender, long long count) const;
    void reportMissing(std::string_view key, bool unknownEverywhere) const;
    std::string format(std::string_view key, std::string_view fallback, bool dataKey, const Params& params,
                       Gender gender, long long count) const;

    std::map<std::string, Table, std::less<>> tables_;
    std::string language_{kReference};
    mutable std::mutex reportedMutex_;
    mutable std::set<std::string, std::less<>> reported_;
};

// ------------------------------------------------------------------ accès global
// Localisation active du jeu (installée par main) ; sans elle, les fonctions renvoient les clés
// (ou le texte de secours des données), ce qui suffit aux tests de logique pure.
Localization& current();
void install(Localization* localization);

inline std::string tr(std::string_view key, const Params& params = {}) { return current().text(key, params); }
inline std::string trPlural(std::string_view key, long long count, const Params& params = {}) {
    return current().plural(key, count, params);
}
inline std::string trGender(std::string_view key, std::string_view sex, const Params& params = {}) {
    return current().gendered(key, genderOf(sex), params);
}
// Libellé d'une action : action d'objet (« action.sleep ») ou discussion (« social.ask_likes ») ; jamais le nom technique.
inline std::string actionText(const std::string& id) {
    if (current().has("action." + id) || !current().has("social." + id)) return tr("action." + id);
    return tr("social." + id);
}
inline std::string trData(std::string_view key, std::string_view fallback, const Params& params = {}) {
    return current().data(key, fallback, params);
}

} // namespace afl::game::i18n
