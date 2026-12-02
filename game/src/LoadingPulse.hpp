#pragma once

#include <functional>

namespace afl::game {

// Pendant la préparation d'un lieu (construction de l'écran sur le fil principal), le jeu ne dessine plus d'image :
// les étapes longues (chargement d'un personnage, d'un modèle) appellent loadingPulse(), qui dessine l'écran de
// chargement (anneau qui tourne) au plus une fois toutes les 33 ms. Sans écran de chargement : ne fait rien.
void loadingPulse();
// Fixé par la boucle principale : dessine une image de l'interface seule (pas de scène 3D).
void setLoadingPulse(std::function<void()> draw);
// Actif seulement pendant qu'un écran est construit derrière l'écran de chargement.
void enableLoadingPulse(bool on);

} // namespace afl::game
