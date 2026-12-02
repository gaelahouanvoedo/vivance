#pragma once

#include <string>

#include "sim/Economy.hpp"
#include "sim/TimeSession.hpp"

namespace afl::game {

// Texte d'une annonce de l'école (TimeSession, kind « school_* ») pour les bulles du terrain et du quartier ; vide
// pour les annonces silencieuses (départ, début et fin de classe : le trajet a ses propres messages).
std::string schoolNoticeText(const sim::TimeSession::Notice& n, const sim::Economy& economy);
// Moyenne sur 20 affichée à la française (« 13,5 »), à partir d'une valeur en dixièmes de point (annonces).
std::string gradeText(long long tenths);
std::string gradeText(float average);

} // namespace afl::game
