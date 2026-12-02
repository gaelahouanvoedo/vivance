#pragma once

#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Tattoos.hpp"

namespace afl::game::cas {

class Catalog;
class NameBank;

// Zones des accessoires (lunettes, bijoux, barbes : tools/blender/build_jewelry.py) : un accessoire au plus par zone ;
// catégorie du catalogue acc_<zone>, emplacement acc_<zone> de CharacterAssembly. La barbe (hommes) est rendue comme
// des cheveux et prend leur couleur ; elle n'est jamais retirée (nuit, nage).
inline constexpr std::array<const char*, 8> kAccessoryZones{"beard", "glasses", "earrings", "necklace", "bracelet", "ring", "navel",
                                                                 "anklet"};

// Apparence d'un personnage : données pures, sauvegardées telles quelles dans la partie
// (mêmes clés JSON que le prototype). Indépendante du rendu.
// Couleurs naturelles des cheveux (créateur, habitants) : noir, bruns, châtains, auburn, roux, blonds, gris, blanc.
inline constexpr const char* kHairColors[] = {"#17130F", "#2E2119", "#4A3426", "#6E5139", "#6B2E1E", "#A4552A",
                                              "#9C7F55", "#D2B27A", "#E4D7BF", "#8C8783", "#E6E2DC"};

struct Appearance {
    std::string firstName;
    std::string sex = "F";
    std::string age = "young_adult";  // baby, child, teen, young_adult, adult, elder
    std::string skin;
    std::string eyes;
    std::string hair;   // vide = sans
    std::string brows;
    std::string outfit;  // tenue complète (robe, costume...) ; exclut haut et bas
    std::string top;     // haut
    std::string bottom;  // bas
    std::string shoes;  // vide = pieds nus
    std::string hat;    // vide = aucun
    std::map<std::string, std::string> accessories;  // zone (kAccessoryZones) -> accessoire ; zone absente = rien
    std::map<std::string, float> sliders;  // -1 .. 1
    std::vector<Tattoo> tattoos;           // du premier posé au dernier (le dernier passe par-dessus)
    std::string aspiration;                // vide = aucune (bébés)
    std::string diploma;                   // plus haut diplôme au départ : vide, certificat, brevet, bac, licence_<filière>
    std::string schoolClass;               // enfants : classe (cp, ce, cm) ; ados : cycle (premier_cycle, second_cycle)
    std::string schoolSeries;              // ados en second cycle : série (scientifique, littéraire)
    // emplacement (top, bottom, outfit, shoes, hat, hair : cheveux et sourcils) -> teinte « #rrggbb »
    std::map<std::string, std::string> colors;
    std::vector<std::string> traits;       // traits de caractère (1 à 3 selon l'âge)
    std::map<std::string, int> preferences;  // id -> +1 aime / -1 déteste (absent = neutre)

    nlohmann::json toJson() const;
    static Appearance fromJson(const nlohmann::json& data);
    static Appearance random(const Catalog& catalog, const NameBank& names, std::mt19937& rng,
                             const std::string& sex = {}, const std::string& age = {});
    bool operator==(const Appearance&) const = default;
};


} // namespace afl::game::cas
