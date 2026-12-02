#include "SaveDiff.hpp"

#include <algorithm>
#include <cmath>

namespace afl::game {

namespace {

std::string brief(const nlohmann::json& v) {
    std::string text = v.dump();
    if (text.size() > 120) text = text.substr(0, 117) + "...";
    return text;
}

struct Differ {
    double tolerance;
    size_t limit;
    std::vector<std::string> out;

    void add(const std::string& path, const std::string& what) {
        if (out.size() < limit) out.push_back((path.empty() ? std::string("(racine)") : path) + " : " + what);
    }

    void compare(const nlohmann::json& a, const nlohmann::json& b, const std::string& path) {
        if (out.size() >= limit) return;
        if (a.is_number() && b.is_number()) {
            const double x = a.get<double>(), y = b.get<double>();
            if (std::abs(x - y) > tolerance * std::max(1.0, std::max(std::abs(x), std::abs(y)))) add(path, brief(a) + " -> " + brief(b));
            return;
        }
        if (a.type() != b.type()) {
            add(path, brief(a) + " -> " + brief(b));
            return;
        }
        if (a.is_object()) {
            for (const auto& [key, value] : a.items()) {
                const std::string child = path.empty() ? key : path + "." + key;
                if (!b.contains(key)) add(child, "disparu (" + brief(value) + ")");
                else compare(value, b[key], child);
            }
            for (const auto& [key, value] : b.items()) {
                if (!a.contains(key)) add(path.empty() ? key : path + "." + key, "apparu (" + brief(value) + ")");
            }
            return;
        }
        if (a.is_array()) {
            if (a.size() != b.size()) add(path, "taille " + std::to_string(a.size()) + " -> " + std::to_string(b.size()));
            for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) compare(a[i], b[i], path + "[" + std::to_string(i) + "]");
            return;
        }
        if (a != b) add(path, brief(a) + " -> " + brief(b));
    }
};

} // namespace

std::vector<std::string> diffSaves(const nlohmann::json& before, const nlohmann::json& after, const std::vector<std::string>& ignore,
                                   double tolerance, size_t limit) {
    nlohmann::json a = before, b = after;
    for (const std::string& key : ignore) {
        if (a.is_object()) a.erase(key);
        if (b.is_object()) b.erase(key);
    }
    Differ d{tolerance, limit, {}};
    d.compare(a, b, "");
    return d.out;
}

} // namespace afl::game
