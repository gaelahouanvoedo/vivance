#include "i18n/Localization.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"

namespace afl::game::i18n {
namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// Texte d'un fichier de langue : bords retirés ; un retour à la ligne et son indentation deviennent
// une seule espace (les longs textes peuvent être écrits sur plusieurs lignes dans le XML).
std::string clean(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size();) {
        if (isSpace(raw[i])) {
            size_t end = i;
            bool newline = false;
            while (end < raw.size() && isSpace(raw[end])) {
                newline |= raw[end] == '\n' || raw[end] == '\r';
                ++end;
            }
            if (newline) {
                if (!out.empty() && end < raw.size()) out += ' ';
            } else if (!out.empty() && end < raw.size()) {
                out.append(raw.substr(i, end - i));  // espaces voulues à l'intérieur d'une ligne
            }
            i = end;
        } else {
            out += raw[i++];
        }
    }
    return out;
}

std::string_view genderCode(Gender gender) {
    switch (gender) {
    case Gender::Female: return "f";
    case Gender::Male: return "m";
    default: return {};
    }
}

bool isFormName(std::string_view name) {
    return name == "zero" || name == "one" || name == "other";
}

int toInt(std::string_view text) {
    int value = -1;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    return ec == std::errc() && ptr == text.data() + text.size() ? value : -1;
}

std::string twoDigits(int value) {
    return (value < 10 ? "0" : "") + std::to_string(value);
}

// Fin d'un jeton « [[...]] » à partir de start (après « [[ »), en sautant les expressions {{...}}.
size_t tokenEnd(std::string_view text, size_t start) {
    int depth = 0;
    for (size_t i = start; i + 1 < text.size(); ++i) {
        if (text[i] == '{' && text[i + 1] == '{') {
            ++depth;
            ++i;
        } else if (text[i] == '}' && text[i + 1] == '}' && depth > 0) {
            --depth;
            ++i;
        } else if (depth == 0 && text[i] == ']' && text[i + 1] == ']') {
            return i;
        }
    }
    return std::string_view::npos;
}

// Découpe « clé|a=1|b={{x | y}} » sur les « | » hors expressions de données.
std::vector<std::string_view> splitToken(std::string_view token) {
    std::vector<std::string_view> parts;
    int depth = 0;
    size_t begin = 0;
    for (size_t i = 0; i < token.size(); ++i) {
        if (i + 1 < token.size() && token[i] == '{' && token[i + 1] == '{') {
            ++depth;
            ++i;
        } else if (i + 1 < token.size() && token[i] == '}' && token[i + 1] == '}' && depth > 0) {
            --depth;
            ++i;
        } else if (depth == 0 && token[i] == '|') {
            parts.push_back(token.substr(begin, i - begin));
            begin = i + 1;
        }
    }
    parts.push_back(token.substr(begin));
    return parts;
}

std::string_view trimView(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

} // namespace

Gender genderOf(std::string_view sex) {
    if (sex == "F" || sex == "f") return Gender::Female;
    if (sex == "M" || sex == "m") return Gender::Male;
    return Gender::Neutral;
}

const std::vector<std::string>& Localization::languages() {
    static const std::vector<std::string> list{"fr", "en"};
    return list;
}

std::string_view Localization::pluralCategory(std::string_view language, long long count) {
    const long long n = count < 0 ? -count : count;
    // Français : 0 et 1 au singulier (« 0 membre ») ; anglais et par défaut : 1 seul (« 0 members »).
    if (language == "fr") return n < 2 ? "one" : "other";
    return n == 1 ? "one" : "other";
}

void Localization::load(const std::filesystem::path& directory, const std::string& language) {
    auto readTable = [&](const std::string& code, bool required) {
        const auto file = directory / (code + ".xml");
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            if (required) fail("Textes du jeu introuvables : " + file.string());
            AFL_WARN("Langue « {} » indisponible : textes en français", code);
            return false;
        }
        const std::string xml((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        loadTable(code, xml);
        return true;
    };
    readTable(std::string(kReference), true);
    const bool available = language == kReference || readTable(language, false);
    setLanguage(available ? language : std::string(kReference));
    AFL_INFO("Langue du jeu : {} ({} textes)", language_, active().entries.size());
}

void Localization::loadTable(const std::string& language, std::string_view xml) {
    pugi::xml_document doc;
    if (const auto result = doc.load_buffer(xml.data(), xml.size()); !result) {
        fail("Textes du jeu illisibles (" + language + ") : " + result.description() + " à l'octet " +
             std::to_string(result.offset));
    }
    const auto root = doc.child("Strings");
    Table table;
    if (const auto format = root.child("Format")) {
        table.thousands = format.attribute("thousands").as_string(table.thousands.c_str());
        table.decimal = format.attribute("decimal").as_string(table.decimal.c_str());
    }
    for (const auto node : root.children("Text")) {
        const std::string key = node.attribute("key").as_string();
        if (key.empty()) continue;
        Entry entry;
        bool hasForms = false;
        for (const auto form : node.children()) {
            if (form.type() != pugi::node_element) continue;
            const std::string_view name = form.name();
            if (isFormName(name)) {
                entry.forms[std::string(name)] = clean(form.child_value());
                hasForms = true;
            } else if (name == "f" || name == "m") {
                bool nested = false;
                for (const auto sub : form.children()) {
                    if (sub.type() == pugi::node_element && isFormName(sub.name())) {
                        entry.forms[std::string(name) + "." + sub.name()] = clean(sub.child_value());
                        nested = true;
                    }
                }
                if (!nested) entry.forms[std::string(name)] = clean(form.child_value());
                hasForms = true;
            }
        }
        if (!hasForms) entry.forms[""] = clean(node.child_value());
        if (table.entries.contains(key)) AFL_WARN("Texte en double ({}) : {}", language, key);
        table.entries[key] = std::move(entry);
    }
    tables_[language] = std::move(table);
}

void Localization::setLanguage(const std::string& language) {
    language_ = tables_.contains(language) ? language : std::string(kReference);
}

const Localization::Table& Localization::active() const {
    static const Table empty;
    if (const auto it = tables_.find(language_); it != tables_.end()) return it->second;
    if (const auto it = tables_.find(kReference); it != tables_.end()) return it->second;
    return empty;
}

const Localization::Entry* Localization::find(std::string_view key, bool& fromActive) const {
    fromActive = false;
    if (const auto table = tables_.find(language_); table != tables_.end()) {
        if (const auto it = table->second.entries.find(key); it != table->second.entries.end()) {
            fromActive = true;
            return &it->second;
        }
    }
    if (language_ != kReference) {
        if (const auto table = tables_.find(kReference); table != tables_.end()) {
            if (const auto it = table->second.entries.find(key); it != table->second.entries.end()) return &it->second;
        }
    }
    return nullptr;
}

bool Localization::has(std::string_view key) const {
    bool fromActive = false;
    return find(key, fromActive) != nullptr;
}

std::string Localization::resolve(const Entry& entry, Gender gender, long long count) const {
    const std::string g(genderCode(gender));
    std::vector<std::string> order;
    if (count >= 0) {
        const std::string p(pluralCategory(language_, count));
        if (count == 0) {  // forme « zero » facultative (« Aucun membre »)
            if (!g.empty()) order.push_back(g + ".zero");
            order.push_back("zero");
        }
        if (!g.empty()) order.push_back(g + "." + p);
        order.push_back(p);
    }
    if (!g.empty()) {
        order.push_back(g);
        order.push_back(g + ".other");
    }
    order.insert(order.end(), {"", "other", "one", "m", "f", "m.other", "f.other"});
    for (const auto& form : order) {
        if (const auto it = entry.forms.find(form); it != entry.forms.end()) return it->second;
    }
    return entry.forms.empty() ? std::string() : entry.forms.begin()->second;
}

void Localization::reportMissing(std::string_view key, bool unknownEverywhere) const {
    const std::string id = language_ + ":" + std::string(key);
    {
        std::scoped_lock lock(reportedMutex_);
        if (!reported_.insert(id).second) return;
    }
    if (unknownEverywhere) AFL_WARN("Texte inconnu : « {} » (ajoute-le dans data/lang/fr.xml)", key);
    else AFL_WARN("Traduction manquante ({}) : « {} »", language_, key);
}

std::string Localization::format(std::string_view key, std::string_view fallback, bool dataKey, const Params& params,
                                 Gender gender, long long count) const {
    Params all = params;
    if (count >= 0) all.emplace_back("count", formatInteger(count));
    bool fromActive = false;
    if (const Entry* entry = find(key, fromActive)) {
        if (!fromActive && language_ != kReference) reportMissing(key, false);
        return substitute(resolve(*entry, gender, count), all);
    }
    if (dataKey) {
        if (language_ != kReference) reportMissing(key, false);
        return substitute(fallback, all);
    }
    reportMissing(key, true);
    return std::string(key);
}

std::string Localization::text(std::string_view key, const Params& params) const {
    return format(key, {}, false, params, Gender::Neutral, -1);
}

std::string Localization::plural(std::string_view key, long long count, const Params& params) const {
    return format(key, {}, false, params, Gender::Neutral, count);
}

std::string Localization::gendered(std::string_view key, Gender gender, const Params& params, long long count) const {
    return format(key, {}, false, params, gender, count);
}

std::string Localization::data(std::string_view key, std::string_view fallback, const Params& params, Gender gender) const {
    return format(key, fallback, true, params, gender, -1);
}

std::string Localization::substitute(std::string_view pattern, const Params& params) {
    if (params.empty() || pattern.find('{') == std::string_view::npos) return std::string(pattern);
    std::string out;
    out.reserve(pattern.size() + 16);
    for (size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{' && (i + 1 >= pattern.size() || pattern[i + 1] != '{')) {
            const size_t close = pattern.find('}', i + 1);
            if (close != std::string_view::npos) {
                const std::string_view name = pattern.substr(i + 1, close - i - 1);
                const auto it = std::ranges::find_if(params, [&](const auto& p) { return p.first == name; });
                if (it != params.end()) {
                    out += it->second;
                    i = close + 1;
                    continue;
                }
            }
        } else if (pattern[i] == '{') {  // « {{ » : expression de données de l'interface, recopiée telle quelle
            const size_t close = pattern.find("}}", i + 2);
            const size_t end = close == std::string_view::npos ? pattern.size() : close + 2;
            out.append(pattern.substr(i, end - i));
            i = end;
            continue;
        }
        out += pattern[i++];
    }
    return out;
}

std::string Localization::formatInteger(long long value) const {
    const std::string digits = std::to_string(value < 0 ? -value : value);
    const std::string& separator = active().thousands;
    std::string out = value < 0 ? "-" : "";
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += separator;
        out += digits[i];
    }
    return out;
}

std::string Localization::formatMoney(long long amount, std::string_view symbol) const {
    return text("format.money", {{"amount", formatInteger(amount)}, {"symbol", std::string(symbol)}});
}

std::string Localization::formatDateTime(std::string_view iso) const {
    // AAAA-MM-JJTHH:MM[:SS]
    if (iso.size() < 16 || iso[4] != '-' || iso[7] != '-' || iso[13] != ':') return text("date.unknown");
    const int year = toInt(iso.substr(0, 4));
    const int month = toInt(iso.substr(5, 2));
    const int day = toInt(iso.substr(8, 2));
    const int hour = toInt(iso.substr(11, 2));
    const int minute = toInt(iso.substr(14, 2));
    if (year < 0 || month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return text("date.unknown");
    }
    const int hour12 = hour % 12 == 0 ? 12 : hour % 12;
    return text("format.datetime", {{"year", std::to_string(year)},
                                    {"month", twoDigits(month)},
                                    {"day", twoDigits(day)},
                                    {"day_number", std::to_string(day)},
                                    {"month_name", text("date.month." + std::to_string(month))},
                                    {"hour", twoDigits(hour)},
                                    {"hour12", std::to_string(hour12)},
                                    {"minute", twoDigits(minute)},
                                    {"ampm", text(hour < 12 ? "date.am" : "date.pm")}});
}

std::string Localization::translateMarkup(std::string_view input) const {
    size_t open = input.find("[[");
    if (open == std::string_view::npos) return std::string(input);
    std::string out;
    out.reserve(input.size() + 32);
    size_t cursor = 0;
    while (open != std::string_view::npos) {
        const size_t close = tokenEnd(input, open + 2);
        if (close == std::string_view::npos) break;
        out.append(input.substr(cursor, open - cursor));
        const auto parts = splitToken(input.substr(open + 2, close - open - 2));
        Params params;
        for (size_t i = 1; i < parts.size(); ++i) {
            const size_t equal = parts[i].find('=');
            if (equal == std::string_view::npos) continue;
            params.emplace_back(std::string(trimView(parts[i].substr(0, equal))), std::string(trimView(parts[i].substr(equal + 1))));
        }
        out += text(trimView(parts.front()), params);
        cursor = close + 2;
        open = input.find("[[", cursor);
    }
    out.append(input.substr(cursor));
    return out;
}

// ------------------------------------------------------------------ accès global
namespace {
Localization* g_current = nullptr;
}

Localization& current() {
    static Localization empty;  // aucune table : les clés (ou textes de secours) sont renvoyées
    return g_current ? *g_current : empty;
}

void install(Localization* localization) {
    g_current = localization;
}

} // namespace afl::game::i18n
