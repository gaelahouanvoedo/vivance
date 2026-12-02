#pragma once

// Journée de travail jouée sur place (careers.xml <OnSite>) : le personnage tient le poste d'un membre du personnel du
// lieu et fait le vrai travail du lieu (live/Service.cpp). Chaque client qu'il sert fait monter la performance du jour
// (et lui laisse un pourboire selon son attente) ; chaque client parti sans être servi la fait baisser. La performance
// accumulée remplace celle de l'effort à la fin de la journée (sim::endWorkday).
// Logique pure, testée (game/tests/shift_test.cpp). État : member["career"]["shift"] = {day, lot, started, late, served,
// lost, tips, gain, settled}.

#include <string>

#include <nlohmann/json.hpp>

#include "Careers.hpp"

namespace afl::game::sim {

// Prise de poste (jour, terrain, minute ; retard en minutes après l'heure d'embauche).
void startShift(nlohmann::json& member, long long day, const std::string& lot, long long minute, int lateMinutes, const Career::OnSite& site);
// Service en cours ce jour-là sur ce terrain (et pas encore compté).
bool onShift(const nlohmann::json& member, long long day, const std::string& lot);
// Un client servi par lui (pourboire reçu, centièmes d'ance) ; un client parti sans être servi pendant son service.
void recordServed(nlohmann::json& member, const Career::OnSite& site, long long tip);
void recordLost(nlohmann::json& member, const Career::OnSite& site);
// Bilan du service (pour l'affichage) : clients servis, perdus, pourboires, performance accumulée, retard.
struct ShiftSummary {
    int served = 0, lost = 0;
    long long tips = 0;
    float gain = 0.0f;
    int late = 0;
};
ShiftSummary shiftSummary(const nlohmann::json& member);

} // namespace afl::game::sim
