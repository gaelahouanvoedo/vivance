#include "Relationships.hpp"
#include "Personality.hpp"
#include "i18n/Localization.hpp"

#include <algorithm>

namespace afl::game::sim {
namespace {

constexpr int kTeen = 2;
constexpr int kYoungAdult = 3;
constexpr int kAdult = 4;

bool romantic(const std::string& type) {
    return type == "partner" || type == "fiance" || type == "spouse";
}

// Conversion perspective (vue de self) -> lien stocké.
Relation toRelation(const std::string& perspective, int self, int other) {
    if (perspective == "child") return {other, self, "parent"};
    if (perspective == "grandchild") return {other, self, "grandparent"};
    return {self, other, perspective};
}

int count(const std::vector<Relation>& relations, const std::string& type, int to, int except) {
    return static_cast<int>(std::ranges::count_if(relations, [&](const Relation& r) {
        return r.type == type && r.to == to && r.from != except;
    }));
}

const Relation* between(int a, int b, const std::vector<Relation>& relations) {
    for (const auto& r : relations) {
        if ((r.from == a && r.to == b) || (r.from == b && r.to == a)) return &r;
    }
    return nullptr;
}

} // namespace

const std::vector<std::string>& FamilyRules::perspectives() {
    static const std::vector<std::string> list{"sibling", "partner", "fiance", "spouse",
                                               "parent",  "child",   "grandparent", "grandchild"};
    return list;
}

std::string FamilyRules::label(const std::string& p, const std::string& sex) {
    // Intitulés accordés dans data/lang (relation.<type> : formes <f> et <m>).
    if (std::ranges::find(perspectives(), p) == perspectives().end()) return i18n::tr("relation.none");
    return i18n::trGender("relation." + p, sex);
}

std::string FamilyRules::current(int self, int other, const std::vector<Relation>& relations) {
    const Relation* r = between(self, other, relations);
    if (!r || r->type == "none") return {};
    if (r->type == "parent") return r->from == self ? "parent" : "child";
    if (r->type == "grandparent") return r->from == self ? "grandparent" : "grandchild";
    return r->type;
}

bool FamilyRules::allowed(const std::string& perspective, int self, int other, const std::vector<MemberProfile>& members,
                          const std::vector<Relation>& relations) {
    const Relation rel = toRelation(perspective, self, other);
    const MemberProfile& from = members[static_cast<size_t>(rel.from)];
    const MemberProfile& to = members[static_cast<size_t>(rel.to)];
    const int a = ageRank(from.age);
    const int b = ageRank(to.age);
    // Les autres liens du foyer, sans celui de cette paire (il serait remplacé).
    std::vector<Relation> others;
    std::ranges::copy_if(relations, std::back_inserter(others), [&](const Relation& r) {
        return !((r.from == self && r.to == other) || (r.from == other && r.to == self));
    });

    if (rel.type == "sibling") return true;
    if (romantic(rel.type)) {
        if (from.sex == to.sex) return false;  // relation amoureuse : un homme et une femme
        const int minAge = rel.type == "partner" ? kTeen : kYoungAdult;
        if (a < minAge || b < minAge) return false;
        if ((a == kTeen) != (b == kTeen)) return false;  // un ado ne sort qu'avec un ado
        for (const auto& r : others) {  // un seul lien amoureux par personne
            if (romantic(r.type) && (r.from == rel.from || r.to == rel.from || r.from == rel.to || r.to == rel.to)) return false;
        }
        return true;
    }
    if (rel.type == "parent") {
        if (a < kYoungAdult || a <= b) return false;
        if (count(others, "parent", rel.to, rel.from) >= 2) return false;
        for (const auto& r : others) {  // deux parents d'un même enfant : un père et une mère
            if (r.type == "parent" && r.to == rel.to && members[static_cast<size_t>(r.from)].sex == from.sex) return false;
        }
        return true;
    }
    if (rel.type == "grandparent") {
        return a >= kAdult && a - b >= 2 && count(others, "grandparent", rel.to, rel.from) < 4;
    }
    return false;
}

void FamilyRules::set(int self, int other, const std::string& perspective, std::vector<Relation>& relations) {
    std::erase_if(relations, [&](const Relation& r) {
        return (r.from == self && r.to == other) || (r.from == other && r.to == self);
    });
    // Lien retiré : on le marque pour qu'il ne soit pas déduit de nouveau.
    relations.push_back(perspective.empty() ? Relation{self, other, "none"} : toRelation(perspective, self, other));
}

bool FamilyRules::inferred(int self, int other, const std::vector<Relation>& relations) {
    const Relation* r = between(self, other, relations);
    return r && r->inferred;
}

void FamilyRules::prune(const std::vector<MemberProfile>& members, std::vector<Relation>& relations) {
    const int n = static_cast<int>(members.size());
    std::vector<Relation> kept;
    for (const auto& r : relations) {
        if (r.inferred || r.from >= n || r.to >= n) continue;  // les liens déduits sont recalculés
        if (r.type == "none" || allowed(current(r.from, r.to, relations), r.from, r.to, members, kept)) kept.push_back(r);
    }
    relations = std::move(kept);

    // Déductions, répétées jusqu'à stabilité (un lien déduit peut en entraîner d'autres).
    auto has = [&](int a, int b) { return between(a, b, relations) != nullptr; };
    auto isParent = [&](int p, int c) {
        return std::ranges::any_of(relations, [&](const Relation& r) { return r.type == "parent" && r.from == p && r.to == c; });
    };
    auto add = [&](const std::string& perspective, int self, int other) {
        if (has(self, other) || !allowed(perspective, self, other, members, relations)) return false;
        Relation r = toRelation(perspective, self, other);
        r.inferred = true;
        relations.push_back(r);
        return true;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (int a = 0; a < n; ++a) {
            for (int b = 0; b < n; ++b) {
                if (a == b || has(a, b)) continue;
                for (int p = 0; p < n; ++p) {
                    if (p == a || p == b) continue;
                    // a et b enfants de p -> frères et sœurs.
                    if (a < b && isParent(p, a) && isParent(p, b)) changed |= add("sibling", a, b);
                    // p parent de a et a parent de b -> p grand-parent de b.
                    if (isParent(a, p) && isParent(p, b)) changed |= add("grandparent", a, b);
                    // a frère ou sœur de p, et b parent de p -> b parent de a.
                    if (current(a, p, relations) == "sibling" && isParent(b, p)) changed |= add("parent", b, a);
                    // a et b parents de p -> un couple.
                    if (a < b && isParent(a, p) && isParent(b, p)) changed |= add("partner", a, b);
                    if (has(a, b)) break;
                }
            }
        }
    }
}

void FamilyRules::removeMember(int index, std::vector<Relation>& relations) {
    std::erase_if(relations, [&](const Relation& r) { return r.from == index || r.to == index; });
    for (auto& r : relations) {
        if (r.from > index) --r.from;
        if (r.to > index) --r.to;
    }
}

nlohmann::json FamilyRules::toJson(const std::vector<Relation>& relations) {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& r : relations) {
        if (!r.inferred) list.push_back({{"from", r.from}, {"to", r.to}, {"type", r.type}});  // déduits : recalculés
    }
    return list;
}

} // namespace afl::game::sim
