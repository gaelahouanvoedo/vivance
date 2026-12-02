#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <glm/vec4.hpp>

#include "sim/Needs.hpp"

namespace afl::game::live {

// Plat, en-cas ou boisson (data/tuning/food.xml), choisi dans la fenêtre d'une action (Cuisiner, Manger, Boire).
struct FoodItem {
    std::string id;
    std::string menu;      // dishes, snacks, drinks
    int minutes = 10;      // durée de l'action pour ce choix (cuisson d'un plat)
    long long price = 0;   // plats : ingrédients de la recette entière (toutes ses parts), payés en cuisinant
    sim::NeedRates needs;  // effets sur les besoins pendant l'action (remplacent ceux de l'action)
    glm::vec4 color{1.0f};
    std::string hex;  // la même couleur, pour l'interface (« #E39A4F »)
    std::string look;              // modèle et image à montrer (par défaut l'identifiant : un plat du buffet = le plat)
    std::filesystem::path model;  // assets/food/<look>.glb (facultatif)
};

struct FoodCatalog {
    std::vector<FoodItem> items;
    // Anciens identifiants (parties enregistrées avant un changement de carte) -> plat qui les remplace.
    std::map<std::string, std::string> renamed;
    // Le plat de cet identifiant, ou de son remplaçant s'il a été renommé.
    const FoodItem* find(const std::string& id) const;
    std::vector<const FoodItem*> menu(const std::string& menu) const;
    static FoodCatalog load(const std::filesystem::path& root);
};

} // namespace afl::game::live
