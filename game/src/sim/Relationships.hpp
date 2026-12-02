#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// Lien familial entre deux membres d'un foyer : « from est <type> de to ».
// Types : sibling, partner, fiance, spouse (symétriques) ; parent, grandparent (orientés).
// Vu depuis l'autre membre, parent devient child et grandparent devient grandchild.
// « none » : le joueur a retiré ce lien, il ne doit pas être déduit à nouveau.
struct Relation {
    int from = 0;
    int to = 0;
    std::string type;
    bool inferred = false;  // déduit des autres liens (non enregistré : recalculé au chargement)
};

// Profil minimal d'un membre pour vérifier les règles (sexe "F"/"M", âge baby...elder).
struct MemberProfile {
    std::string sex;
    std::string age;
};

// Règles des liens familiaux du créateur. Les relations amoureuses (partner, fiance, spouse)
// et les couples de parents d'un même enfant sont réservés à un homme et une femme.
class FamilyRules {
public:
    // Types proposés du point de vue de « self » envers « other » (perspective : parent, child...).
    static const std::vector<std::string>& perspectives();
    // Intitulé accordé au sexe de « self » (Père / Mère, Époux / Épouse...), dans la langue du jeu.
    static std::string label(const std::string& perspective, const std::string& sex);

    // Le lien est-il possible entre self et other, compte tenu des autres liens du foyer ?
    static bool allowed(const std::string& perspective, int self, int other,
                        const std::vector<MemberProfile>& members, const std::vector<Relation>& relations);
    // Perspective actuelle de self envers other ("" si aucun lien).
    static std::string current(int self, int other, const std::vector<Relation>& relations);
    // Remplace le lien entre self et other ("" = le retirer).
    static void set(int self, int other, const std::string& perspective, std::vector<Relation>& relations);
    // Retire les liens devenus impossibles (âge ou sexe modifié), puis déduit les liens qui découlent
    // logiquement des autres : enfants d'un même parent -> frères et sœurs ; frère d'un enfant -> enfant du
    // même parent ; parent d'un parent -> grand-parent ; deux parents d'un même enfant -> couple.
    // Les liens posés par le joueur (ou retirés par lui) priment toujours sur les liens déduits.
    static void prune(const std::vector<MemberProfile>& members, std::vector<Relation>& relations);
    static bool inferred(int self, int other, const std::vector<Relation>& relations);
    // Supprime un membre et renumérote les liens restants.
    static void removeMember(int index, std::vector<Relation>& relations);

    static nlohmann::json toJson(const std::vector<Relation>& relations);
};

} // namespace afl::game::sim
