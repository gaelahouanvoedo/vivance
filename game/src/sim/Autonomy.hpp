#pragma once

#include <map>
#include <string>
#include <vector>

#include "Needs.hpp"

namespace afl::game::sim {

// Autonomie par scores d'utilité (« Utility AI ») : pour un besoin à combler, chaque action proposée par les objets
// du terrain reçoit un score
//     S(a) = Σ urgence(besoin) × gain(a, besoin) × importance(besoin)   (Needs::utility)
//          + personnalité(a)       (goûts du créateur, traits de caractère)
//          − trajet(a)             (distance jusqu'à l'objet)
//          − répétition(a)         (il vient de le faire)
// Seules les actions possibles (objet libre, atteignable, courant / eau...) et qui comblent vraiment le besoin sont
// classées ; le choix se fait par tirage pondéré parmi les meilleures (pas toujours la même, pour rester vivant).
// Logique pure : le mode vie construit les offres à partir des meubles, de la carte et des personnages.

// Une action proposée par un objet (ou un lieu) au personnage.
struct Offer {
    std::string action;
    int target = -1;            // meuble (rang dans le plan)
    std::string choice;         // plat, boisson... choisi dans la fenêtre de l'action
    NeedRates effects;          // effets sur les besoins pendant l'action (points par heure)
    float hours = 0.5f;         // durée prévue
    float distance = 0.0f;      // mètres jusqu'à l'objet
    float personality = 0.0f;   // bonus (ou malus) de personnalité, avant mise à l'échelle
    bool repeated = false;      // c'est ce qu'il vient de faire seul
    std::string blocked;        // non vide : impossible maintenant (raison, pour le débogage)
};

struct ScoredOffer {
    const Offer* offer = nullptr;
    float score = 0.0f;
    float utility = 0.0f;       // part des besoins (pour le débogage)
};

// Paliers d'un besoin : comfortable (≥ 75), normal (≥ 50), low (≥ act_below), urgent (≥ interrupt_below), critical.
std::string needBand(const NeedsTuning& tuning, float value);

// L'action comble-t-elle vraiment ce besoin (gain net d'au moins helps_min points par heure) ?
bool fills(const NeedsTuning& tuning, const NeedRates& effects, const std::string& need);

float scoreOffer(const NeedsTuning& tuning, const Needs& needs, const Offer& offer, bool urgent);

// Offres possibles qui comblent ce besoin, de la meilleure à la moins bonne.
std::vector<ScoredOffer> rankOffers(const NeedsTuning& tuning, const Needs& needs, const std::vector<Offer>& offers,
                                    const std::string& need, bool urgent);

// Tirage pondéré par le score parmi les topN premières (roll entre 0 et 1) ; nullptr si aucune.
const Offer* pickOffer(const std::vector<ScoredOffer>& ranked, size_t topN, float roll);

// Personnalité : bonus par activité (« cook », « video_games », « chat »...) tirés des goûts (+1 aime, -1 déteste,
// × like_bonus) et des affinités des traits. Les actions du jeu désignent leur activité (interactions.xml activity).
struct PersonalityProfile {
    std::map<std::string, float> bonus;  // activité -> bonus
    std::map<std::string, int> likes;    // activité -> +1 aime, -1 déteste (goûts du créateur)
    std::map<std::string, float> rates;  // besoin -> effet permanent des traits (points par heure)
    float of(const std::string& activity) const {
        const auto it = bonus.find(activity);
        return it != bonus.end() ? it->second : 0.0f;
    }
};

} // namespace afl::game::sim
