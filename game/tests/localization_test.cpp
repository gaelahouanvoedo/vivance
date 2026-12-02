// Tests de la localisation (i18n::Localization) : recherche et secours, paramètres, pluriels, genre,
// formats, jetons RML ; puis cohérence des vrais fichiers data/lang avec l'interface et les données.
#include "i18n/Localization.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include <pugixml.hpp>

using afl::game::i18n::Gender;
using afl::game::i18n::Localization;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

void checkEqual(const std::string& actual, const std::string& expected, int line) {
    if (actual != expected) {
        std::fprintf(stderr, "ÉCHEC ligne %d : « %s » au lieu de « %s »\n", line, actual.c_str(), expected.c_str());
        ++failures;
    }
}
#define CHECK_EQ(actual, expected) checkEqual((actual), (expected), __LINE__)

constexpr const char* kFrench = R"(<?xml version="1.0" encoding="utf-8"?>
<Strings language="fr">
  <Format thousands="&#160;" decimal=","/>
  <Text key="menu.new_game">Nouvelle partie</Text>
  <Text key="menu.only_fr">Seulement en français</Text>
  <Text key="greeting">Bonjour {name} !</Text>
  <Text key="members"><one>{count} membre</one><other>{count} membres</other></Text>
  <Text key="members_zero"><zero>Aucun membre</zero><one>{count} membre</one><other>{count} membres</other></Text>
  <Text key="relation.parent"><f>Mère</f><m>Père</m></Text>
  <Text key="grand"><f><one>{count} grand-mère</one><other>{count} grands-mères</other></f><m><one>{count} grand-père</one><other>{count} grands-pères</other></m></Text>
  <Text key="multiline">Une phrase
      écrite sur   deux lignes.</Text>
  <Text key="format.money">{amount} {symbol}</Text>
  <Text key="format.datetime">{day}/{month}/{year} à {hour}:{minute}</Text>
  <Text key="date.unknown">date inconnue</Text>
  <Text key="date.month.11">novembre</Text>
  <Text key="date.am">du matin</Text>
  <Text key="date.pm">de l'après-midi</Text>
  <Text key="household.title">Famille {family}</Text>
</Strings>)";

constexpr const char* kEnglish = R"(<?xml version="1.0" encoding="utf-8"?>
<Strings language="en">
  <Format thousands="," decimal="."/>
  <Text key="menu.new_game">New game</Text>
  <Text key="greeting">Hello {name}!</Text>
  <Text key="members"><one>{count} member</one><other>{count} members</other></Text>
  <Text key="relation.parent"><f>Mother</f><m>Father</m></Text>
  <Text key="format.money">{amount} {symbol}</Text>
  <Text key="format.datetime">{month_name} {day_number}, {year}, {hour12}:{minute} {ampm}</Text>
  <Text key="date.unknown">unknown date</Text>
  <Text key="date.month.11">November</Text>
  <Text key="date.am">AM</Text>
  <Text key="date.pm">PM</Text>
  <Text key="household.title">The {family} Family</Text>
  <Text key="trait.cheerful.name">Cheerful</Text>
</Strings>)";

void fallbackChain() {
    Localization loc;
    loc.loadTable("fr", kFrench);
    loc.loadTable("en", kEnglish);
    loc.setLanguage("en");
    CHECK_EQ(loc.text("menu.new_game"), "New game");
    CHECK_EQ(loc.text("menu.only_fr"), "Seulement en français");  // anglais absent -> français
    CHECK_EQ(loc.text("menu.unknown"), "menu.unknown");            // absent partout -> la clé
    CHECK(loc.has("menu.only_fr"));
    CHECK(!loc.has("menu.unknown"));
    // Données de jeu : français du tuning en secours, traduction prise dans la table de la langue.
    CHECK_EQ(loc.data("trait.cheerful.name", "Joyeux"), "Cheerful");
    CHECK_EQ(loc.data("trait.gloomy.name", "Mélancolique"), "Mélancolique");
    loc.setLanguage("fr");
    CHECK_EQ(loc.data("trait.cheerful.name", "Joyeux"), "Joyeux");
    CHECK_EQ(loc.text("menu.new_game"), "Nouvelle partie");
    // Langue sans table : retour au français.
    loc.setLanguage("de");
    CHECK_EQ(loc.language(), "fr");
    CHECK_EQ(loc.text("menu.new_game"), "Nouvelle partie");
}

void parameters() {
    Localization loc;
    loc.loadTable("fr", kFrench);
    CHECK_EQ(loc.text("greeting", {{"name", "Ama"}}), "Bonjour Ama !");
    CHECK_EQ(loc.text("greeting"), "Bonjour {name} !");  // paramètre non fourni : laissé visible
    CHECK_EQ(Localization::substitute("{a}{b} {a}", {{"a", "1"}, {"b", "2"}}), "12 1");
    // Les expressions de données de l'interface ne sont jamais touchées.
    CHECK_EQ(Localization::substitute("{{name}} et {name}", {{"name", "Kofi"}}), "{{name}} et Kofi");
    CHECK_EQ(loc.text("multiline"), "Une phrase écrite sur   deux lignes.");
}

void plurals() {
    CHECK(Localization::pluralCategory("fr", 0) == "one");
    CHECK(Localization::pluralCategory("fr", 1) == "one");
    CHECK(Localization::pluralCategory("fr", 2) == "other");
    CHECK(Localization::pluralCategory("en", 0) == "other");
    CHECK(Localization::pluralCategory("en", 1) == "one");
    CHECK(Localization::pluralCategory("en", 2) == "other");

    Localization loc;
    loc.loadTable("fr", kFrench);
    loc.loadTable("en", kEnglish);
    CHECK_EQ(loc.plural("members", 0), "0 membre");
    CHECK_EQ(loc.plural("members", 1), "1 membre");
    CHECK_EQ(loc.plural("members", 3), "3 membres");
    CHECK_EQ(loc.plural("members", 1500), "1 500 membres");  // nombre formaté selon la langue
    CHECK_EQ(loc.plural("members_zero", 0), "Aucun membre");      // forme <zero> facultative
    loc.setLanguage("en");
    CHECK_EQ(loc.plural("members", 0), "0 members");
    CHECK_EQ(loc.plural("members", 1), "1 member");
    CHECK_EQ(loc.plural("members", 2), "2 members");
    CHECK_EQ(loc.plural("members", 1500), "1,500 members");
}

void genders() {
    Localization loc;
    loc.loadTable("fr", kFrench);
    loc.loadTable("en", kEnglish);
    CHECK_EQ(loc.gendered("relation.parent", Gender::Female), "Mère");
    CHECK_EQ(loc.gendered("relation.parent", Gender::Male), "Père");
    CHECK_EQ(loc.gendered("relation.parent", afl::game::i18n::genderOf("F")), "Mère");
    CHECK_EQ(loc.gendered("grand", Gender::Female, {}, 1), "1 grand-mère");
    CHECK_EQ(loc.gendered("grand", Gender::Male, {}, 2), "2 grands-pères");
    CHECK_EQ(loc.gendered("greeting", Gender::Male, {{"name", "Kofi"}}), "Bonjour Kofi !");  // pas de forme : texte simple
    loc.setLanguage("en");
    CHECK_EQ(loc.gendered("relation.parent", Gender::Male), "Father");
}

void formats() {
    Localization loc;
    loc.loadTable("fr", kFrench);
    loc.loadTable("en", kEnglish);
    CHECK_EQ(loc.formatInteger(1000000), "1 000 000");
    CHECK_EQ(loc.formatInteger(-950), "-950");
    CHECK_EQ(loc.formatMoney(1500000, "FCFA"), "1 500 000 FCFA");
    CHECK_EQ(loc.formatDateTime("2026-11-20T14:05:09"), "20/11/2026 à 14:05");
    CHECK_EQ(loc.formatDateTime("n'importe quoi"), "date inconnue");
    loc.setLanguage("en");
    CHECK_EQ(loc.formatInteger(1000000), "1,000,000");
    CHECK_EQ(loc.formatMoney(1500000, "FCFA"), "1,500,000 FCFA");
    CHECK_EQ(loc.formatDateTime("2026-11-20T14:05:09"), "November 20, 2026, 2:05 PM");
    CHECK_EQ(loc.formatDateTime("2026-11-20T00:30"), "November 20, 2026, 12:30 AM");
}

void markup() {
    Localization loc;
    loc.loadTable("fr", kFrench);
    loc.loadTable("en", kEnglish);
    loc.setLanguage("en");
    CHECK_EQ(loc.translateMarkup("[[menu.new_game]]"), "New game");
    CHECK_EQ(loc.translateMarkup("  [[menu.new_game]] · [[greeting|name=Ama]]  "), "  New game · Hello Ama!  ");
    // Paramètre lié à une donnée de l'interface : l'expression est conservée pour RmlUi.
    CHECK_EQ(loc.translateMarkup("[[household.title|family={{family_name}}]]"), "The {{family_name}} Family");
    CHECK_EQ(loc.translateMarkup("[[household.title|family={{a || b}}]]"), "The {{a || b}} Family");
    CHECK_EQ(loc.translateMarkup("Texte sans jeton"), "Texte sans jeton");
    CHECK_EQ(loc.translateMarkup("[[jeton non fermé"), "[[jeton non fermé");
}

void globalAccess() {
    // Sans localisation installée : clés et textes de secours, jamais de plantage.
    CHECK_EQ(afl::game::i18n::tr("menu.new_game"), "menu.new_game");
    CHECK_EQ(afl::game::i18n::trData("trait.x.name", "Joyeux"), "Joyeux");
    Localization loc;
    loc.loadTable("fr", kFrench);
    afl::game::i18n::install(&loc);
    CHECK_EQ(afl::game::i18n::tr("menu.new_game"), "Nouvelle partie");
    CHECK_EQ(afl::game::i18n::trGender("relation.parent", "M"), "Père");
    CHECK_EQ(afl::game::i18n::trPlural("members", 2), "2 membres");
    afl::game::i18n::install(nullptr);
}

// ------------------------------------------------------------------ fichiers réels du jeu
struct LangFile {
    std::map<std::string, std::set<std::string>> params;  // clé -> paramètres {nom} de toutes ses formes
};

std::set<std::string> placeholders(const std::string& text) {
    std::set<std::string> names;
    static const std::regex pattern(R"(\{([a-z_]+)\})");
    for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern); it != std::sregex_iterator(); ++it) {
        names.insert((*it)[1].str());
    }
    return names;
}

LangFile readLang(const std::filesystem::path& file) {
    LangFile lang;
    pugi::xml_document doc;
    const auto result = doc.load_file(file.c_str());
    CHECK(result);
    if (!result) {
        std::fprintf(stderr, "  %s : %s\n", file.string().c_str(), result.description());
        return lang;
    }
    for (const auto node : doc.child("Strings").children("Text")) {
        auto& names = lang.params[node.attribute("key").as_string()];
        for (const auto text : node.select_nodes(".//text()")) {
            for (const auto& name : placeholders(text.node().value())) {
                // Accords grammaticaux propres à une langue ({il} : il / elle, {e} : féminin) : pas exigés ailleurs.
                if (name != "il" && name != "e") names.insert(name);
            }
        }
    }
    return lang;
}

bool isDataKey(const std::string& key) {
    static const std::vector<std::string> prefixes{"trait.", "trait_category.", "aspiration.", "aspiration_trait.",
                                                   "preference.", "preference_category.", "item.", "slider.",
                                                   "furniture.", "opening.", "paint.", "floor.", "neighborhood.", "place."};
    for (const auto& p : prefixes) {
        if (key.rfind(p, 0) == 0 && !(p == "place." && key.rfind("place.kind.", 0) == 0)) return true;
    }
    return false;
}

void gameFiles() {
    const std::filesystem::path root = AFL_SOURCE_DIR;
    const LangFile fr = readLang(root / "data" / "lang" / "fr.xml");
    const LangFile en = readLang(root / "data" / "lang" / "en.xml");

    // Chaque texte d'interface existe dans les deux langues, avec les mêmes paramètres.
    for (const auto& [key, names] : fr.params) {
        const auto it = en.params.find(key);
        if (it == en.params.end()) {
            std::fprintf(stderr, "ÉCHEC : « %s » absent de en.xml\n", key.c_str());
            ++failures;
        } else if (it->second != names && key.rfind("format.", 0) != 0) {  // format.* : choix parmi les champs fournis
            std::fprintf(stderr, "ÉCHEC : « %s » n'a pas les mêmes paramètres en anglais\n", key.c_str());
            ++failures;
        }
    }
    for (const auto& [key, names] : en.params) {
        if (!isDataKey(key) && !fr.params.contains(key)) {
            std::fprintf(stderr, "ÉCHEC : « %s » (en.xml) absent de fr.xml, la langue de référence\n", key.c_str());
            ++failures;
        }
    }

    // Chaque jeton [[clé]] des documents de l'interface existe en français et en anglais.
    static const std::regex token(R"(\[\[([a-z0-9_.]+)[^\]]*\]\])");
    int tokens = 0;
    for (const auto& entry : std::filesystem::directory_iterator(root / "data" / "ui")) {
        if (entry.path().extension() != ".rml") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        for (auto it = std::sregex_iterator(text.begin(), text.end(), token); it != std::sregex_iterator(); ++it) {
            const std::string key = (*it)[1].str();
            ++tokens;
            if (!fr.params.contains(key) || !en.params.contains(key)) {
                std::fprintf(stderr, "ÉCHEC : %s utilise « %s », absent de fr.xml ou en.xml\n",
                             entry.path().filename().string().c_str(), key.c_str());
                ++failures;
            }
        }
    }
    CHECK(tokens > 100);

    // Données de jeu traduites en anglais : obligatoire pour les données écrites à la main ; signalé
    // seulement pour les contenus générés ou en cours de création (catalogue du créateur, villes).
    const auto tuning = root / "data" / "tuning";
    // Tout fichier XML des données doit se lire : une faute de frappe (attribut collé, guillemet oublié) ferait
    // planter le jeu au chargement de l'écran qui l'utilise.
    for (const auto& dir : {tuning, root / "data" / "ui", root / "data" / "lang"}) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
            if (entry.path().extension() != ".xml") continue;
            pugi::xml_document xml;
            const auto result = xml.load_file(entry.path().c_str());
            if (!result) {
                std::fprintf(stderr, "ÉCHEC : %s illisible (%s, octet %lld)\n", entry.path().string().c_str(), result.description(),
                             static_cast<long long>(result.offset));
                ++failures;
            }
        }
    }
    auto need =[&](const std::string& key, bool strict) {
        if (en.params.contains(key)) return;
        std::fprintf(stderr, "%s : traduction anglaise manquante « %s »\n", strict ? "ÉCHEC" : "AVERTISSEMENT", key.c_str());
        if (strict) ++failures;
    };
    pugi::xml_document doc;
    if (doc.load_file((tuning / "traits.xml").c_str())) {
        for (const auto c : doc.child("Traits").children("Category")) {
            need("trait_category." + std::string(c.attribute("id").as_string()) + ".name", true);
            for (const auto t : c.children("Trait")) {
                const std::string id = t.attribute("id").as_string();
                need("trait." + id + ".name", true);
                need("trait." + id + ".description", true);
            }
        }
    }
    if (doc.load_file((tuning / "aspirations.xml").c_str())) {
        for (const auto t : doc.child("Aspirations").children("Trait")) {
            const std::string id = t.attribute("id").as_string();
            need("aspiration_trait." + id + ".name", true);
            need("aspiration_trait." + id + ".description", true);
        }
        for (const auto a : doc.child("Aspirations").children("Aspiration")) {
            const std::string id = a.attribute("id").as_string();
            need("aspiration." + id + ".name", true);
            need("aspiration." + id + ".description", true);
        }
    }
    if (doc.load_file((tuning / "preferences.xml").c_str())) {
        for (const auto c : doc.child("Preferences").children("Category")) {
            need("preference_category." + std::string(c.attribute("id").as_string()) + ".name", true);
            for (const auto p : c.children("Preference")) need("preference." + std::string(p.attribute("id").as_string()) + ".name", true);
        }
    }
    if (doc.load_file((tuning / "build_catalog.xml").c_str())) {
        for (const auto f : doc.child("BuildCatalog").children("Furniture")) {
            need("furniture." + std::string(f.attribute("id").as_string()) + ".name", true);
        }
        // Portes, fenêtres, peintures et sols : noms anglais obligatoires (français dans le catalogue).
        for (const char* kind : {"Opening", "Paint", "Floor"}) {
            const std::string prefix = kind == std::string("Opening") ? "opening." : kind == std::string("Paint") ? "paint." : "floor.";
            for (const auto o : doc.child("BuildCatalog").children(kind)) need(prefix + o.attribute("id").as_string() + ".name", true);
        }
    }
    if (doc.load_file((tuning / "cas_catalog.xml").c_str())) {
        for (const auto c : doc.child("CasCatalog").children("Category")) {
            for (const auto i : c.children("Item")) need("item." + std::string(i.attribute("id").as_string()) + ".label", false);
        }
        for (const auto s : doc.child("CasCatalog").child("Sliders").children("Slider")) {
            need("slider." + std::string(s.attribute("id").as_string()) + ".label", false);
        }
    }
    if (doc.load_file((tuning / "neighborhoods.xml").c_str())) {
        for (const auto n : doc.child("Neighborhoods").children("Neighborhood")) {
            need("neighborhood." + std::string(n.attribute("id").as_string()) + ".name", false);
            for (const auto lot : n.children("Lot")) {
                for (const char* field : {"name", "description", "hours", "entry", "activities"}) {
                    if (*lot.attribute(field).as_string()) {
                        need("place." + std::string(lot.attribute("id").as_string()) + "." + field, false);
                    }
                }
            }
        }
    }

    // Jamais de nom technique à l'écran (« action.ask_likes ») : chaque action, discussion, humeur, métier et rôle des
    // données a son texte en français (action.<id> ou social.<id> pour les actions et les discussions).
    const auto needFr = [&](const std::string& what, const std::vector<std::string>& keys) {
        for (const std::string& k : keys) {
            if (fr.params.contains(k)) return;
        }
        std::fprintf(stderr, "ÉCHEC : %s sans texte français (%s)\n", what.c_str(), keys.front().c_str());
        ++failures;
    };
    if (doc.load_file((tuning / "interactions.xml").c_str())) {
        for (const auto n : doc.first_child().children("Interaction")) {
            const std::string id = n.attribute("id").as_string();
            needFr("action " + id, {"action." + id, "social." + id});
        }
    }
    if (doc.load_file((tuning / "social.xml").c_str())) {
        for (const auto n : doc.first_child().children("Interaction")) {
            const std::string id = n.attribute("id").as_string();
            needFr("discussion " + id, {"social." + id, "action." + id});
        }
    }
    if (doc.load_file((tuning / "emotions.xml").c_str())) {
        for (const auto n : doc.first_child().children("Moodlet")) needFr("humeur", {"moodlet." + std::string(n.attribute("id").as_string())});
    }
    if (doc.load_file((tuning / "world_life.xml").c_str())) {
        for (const auto n : doc.first_child().children("Job")) needFr("métier", {"world.job." + std::string(n.attribute("id").as_string())});
    }

    // Les fichiers se chargent avec le vrai chargeur.
    Localization loc;
    loc.load(root / "data" / "lang", "en");
    CHECK_EQ(loc.language(), "en");
    CHECK_EQ(loc.formatMoney(1000000, "FCFA"), "1,000,000 FCFA");
    CHECK_EQ(loc.gendered("relation.parent", Gender::Female), "Mother");
    loc.load(root / "data" / "lang", "fr");
    CHECK_EQ(loc.formatMoney(1000000, "FCFA"), "1 000 000 FCFA");
    CHECK_EQ(loc.gendered("relation.spouse.in_sentence", Gender::Female), "l'épouse");
}

} // namespace

int main() {
    fallbackChain();
    parameters();
    plurals();
    genders();
    formats();
    markup();
    globalAccess();
    gameFiles();
    if (failures == 0) std::printf("Localisation : tous les tests passent\n");
    return failures == 0 ? 0 : 1;
}
