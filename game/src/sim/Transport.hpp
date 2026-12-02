#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace afl::game::sim {

// Déplacements en ville par application de VTC (data/tuning/transport.xml) : gammes, tarifs au kilomètre
// et à la minute, minimum de course, arrondi, places par voiture. Échelle de Dakar, en FCFA.
struct RideClass {
    std::string id;        // « eco », « confort »...
    std::string vehicle;   // modèle 3D de la voiture (assets/city/vehicules/<vehicle>.glb)
    long long base = 500;  // prise en charge
    long long perKm = 200;
    long long perMinute = 20;
    long long minimum = 1000;  // prix minimum d'une course
    int seats = 4;             // passagers par voiture : au-delà, plusieurs voitures
    float speedKmh = 24.0f;    // vitesse moyenne en ville (bouchons compris)
};

struct RideQuote {
    double km = 0.0;
    int minutes = 0;
    int vehicles = 1;
    long long price = 0;  // pour toute la famille (toutes les voitures)
};

struct Transport {
    std::string appName = "Cab";
    long long rounding = 50;  // les prix affichés sont arrondis (au-dessus) à ce pas
    int pickupMinMinutes = 2;
    int pickupMaxMinutes = 8;
    std::vector<RideClass> classes;

    static Transport load(const std::filesystem::path& file);
    const RideClass* find(const std::string& id) const;
    // Prix d'une course de « km » kilomètres pour « passengers » personnes.
    RideQuote quote(const RideClass& ride, double km, int passengers) const;
    // Attente du chauffeur (minutes), stable pour une même course (tirage déterministe).
    int pickupMinutes(unsigned seed) const;
};

} // namespace afl::game::sim
