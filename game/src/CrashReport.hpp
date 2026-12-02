#pragma once

namespace afl_game {

// Écrit dans le journal la cause et la pile d'appels d'un plantage (faute mémoire, abort, exception non rattrapée).
void installCrashReport();

// Mémoire vive occupée par le jeu (ensemble de travail), en Mo ; -1 si inconnue.
long long processMemoryMb();

} // namespace afl_game
