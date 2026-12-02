// Tests des règles de liens familiaux du créateur (sim::FamilyRules) : contraintes et déductions.
#include "sim/Relationships.hpp"

#include <cstdio>
#include <string>
#include <vector>

using afl::game::sim::FamilyRules;
using afl::game::sim::MemberProfile;
using afl::game::sim::Relation;

namespace {

int failures = 0;

void check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "ÉCHEC ligne %d : %s\n", line, what);
        ++failures;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

std::string link(int self, int other, const std::vector<Relation>& relations) {
    return FamilyRules::current(self, other, relations);
}

// Pose un lien comme le joueur, puis applique les règles (comme le créateur).
void pose(const std::vector<MemberProfile>& members, std::vector<Relation>& relations, int self, int other,
          const std::string& perspective) {
    FamilyRules::set(self, other, perspective, relations);
    FamilyRules::prune(members, relations);
}

void twoParentsMakeACouple() {
    // 0 = Z (père), 1 = Y (mère), 2 = X (fils)
    const std::vector<MemberProfile> m{{"M", "adult"}, {"F", "adult"}, {"M", "child"}};
    std::vector<Relation> r;
    pose(m, r, 2, 0, "child");
    pose(m, r, 2, 1, "child");
    CHECK(link(0, 1, r) == "partner");
    CHECK(FamilyRules::inferred(0, 1, r));
    // Le joueur précise : époux. Le lien posé remplace le lien déduit.
    pose(m, r, 0, 1, "spouse");
    CHECK(link(1, 0, r) == "spouse");
    CHECK(!FamilyRules::inferred(0, 1, r));
}

void childrenOfAParentAreSiblings() {
    // 0 = mère, 1 et 2 = ses enfants
    const std::vector<MemberProfile> m{{"F", "adult"}, {"M", "child"}, {"F", "teen"}};
    std::vector<Relation> r;
    pose(m, r, 0, 1, "parent");
    pose(m, r, 0, 2, "parent");
    CHECK(link(1, 2, r) == "sibling");
}

void siblingOfAChildIsAlsoTheirChild() {
    // 0 = père, 1 = enfant, 2 = frère de l'enfant (lien posé uniquement entre les frères)
    const std::vector<MemberProfile> m{{"M", "adult"}, {"M", "child"}, {"M", "teen"}};
    std::vector<Relation> r;
    pose(m, r, 0, 1, "parent");
    pose(m, r, 1, 2, "sibling");
    CHECK(link(0, 2, r) == "parent");
}

void parentOfAParentIsAGrandparent() {
    // 0 = grand-mère, 1 = père, 2 = petit-fils
    const std::vector<MemberProfile> m{{"F", "elder"}, {"M", "adult"}, {"M", "child"}};
    std::vector<Relation> r;
    pose(m, r, 0, 1, "parent");
    pose(m, r, 1, 2, "parent");
    CHECK(link(0, 2, r) == "grandparent");
    CHECK(link(2, 0, r) == "grandchild");
}

void removedLinkIsNotInferredAgain() {
    const std::vector<MemberProfile> m{{"M", "adult"}, {"F", "adult"}, {"M", "child"}};
    std::vector<Relation> r;
    pose(m, r, 0, 2, "parent");
    pose(m, r, 1, 2, "parent");
    CHECK(link(0, 1, r) == "partner");
    pose(m, r, 0, 1, "");  // parents séparés : le joueur retire le couple déduit
    CHECK(link(0, 1, r).empty());
}

void inferredLinksAreNotSaved() {
    const std::vector<MemberProfile> m{{"F", "adult"}, {"M", "child"}, {"F", "child"}};
    std::vector<Relation> r;
    pose(m, r, 0, 1, "parent");
    pose(m, r, 0, 2, "parent");
    CHECK(FamilyRules::toJson(r).size() == 2);  // seulement les deux liens posés
}

void sameSexCoParentsAreRefused() {
    const std::vector<MemberProfile> m{{"M", "adult"}, {"M", "adult"}, {"F", "child"}};
    std::vector<Relation> r;
    pose(m, r, 0, 2, "parent");
    CHECK(!FamilyRules::allowed("parent", 1, 2, m, r));
}

void removingAMemberRenumbersAndReinfers() {
    // 0 = grand-père, 1 = père, 2 = enfant : sans le père, le lien grand-parent déduit disparaît.
    const std::vector<MemberProfile> m{{"M", "elder"}, {"M", "adult"}, {"F", "child"}};
    std::vector<Relation> r;
    pose(m, r, 0, 1, "parent");
    pose(m, r, 1, 2, "parent");
    FamilyRules::removeMember(1, r);
    FamilyRules::prune({m[0], m[2]}, r);
    CHECK(link(0, 1, r).empty());
}

} // namespace

int main() {
    twoParentsMakeACouple();
    childrenOfAParentAreSiblings();
    siblingOfAChildIsAlsoTheirChild();
    parentOfAParentIsAGrandparent();
    removedLinkIsNotInferredAgain();
    inferredLinksAreNotSaved();
    sameSexCoParentsAreRefused();
    removingAMemberRenumbersAndReinfers();
    if (failures == 0) std::puts("Liens familiaux : tous les tests passent");
    return failures == 0 ? 0 : 1;
}
