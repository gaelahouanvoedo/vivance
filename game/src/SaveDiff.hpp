#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game {

// Différences entre deux sauvegardes (contrôle « sauvegarder puis recharger = identique », --controle-sauvegarde) :
// une ligne par valeur qui diffère, ajoutée ou disparue, avec son chemin (« sims[0].needs.hunger : 62.4 -> 61 »).
// ignore : clés de premier niveau sans intérêt (date d'écriture, chemin du fichier...). Les nombres à virgule sont
// égaux à tolerance près (arrondis d'écriture) ; un entier et un nombre à virgule de même valeur sont égaux.
std::vector<std::string> diffSaves(const nlohmann::json& before, const nlohmann::json& after, const std::vector<std::string>& ignore,
                                   double tolerance = 1e-6, size_t limit = 500);

} // namespace afl::game
