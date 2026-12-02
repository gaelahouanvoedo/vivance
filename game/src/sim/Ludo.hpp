#pragma once

#include <array>
#include <random>
#include <utility>
#include <vector>

namespace afl::game::sim {

// Ludo (jeu de petits chevaux) : 2 à 4 joueurs (couleurs 0 rouge, 1 vert, 2 jaune, 3 bleu), 4 pions chacun.
// Position relative d'un pion : -1 à la maison, 0..50 sur le circuit (0 = sa case de départ), 51..55 dans son
// couloir, 56 arrivé. Règles : un 6 pour sortir ; un 6 fait rejouer (pas plus de trois fois de suite) ; on prend un
// pion adverse seul sur une case non protégée (il retourne à la maison) ; cases de départ et étoiles protégées ;
// arrivée au compte exact. Gagne celui qui rentre ses 4 pions.
class Ludo {
public:
    static constexpr int kTrack = 52;
    static constexpr int kHome = 56;
    explicit Ludo(int players = 4);

    int players() const { return players_; }
    int turn() const { return turn_; }
    int dice() const { return dice_; }          // 0 : pas encore lancé
    bool rolled() const { return dice_ > 0; }
    int winner() const { return winner_; }      // -1 : partie en cours
    bool over() const { return winner_ >= 0; }
    int pos(int player, int token) const { return pos_[static_cast<size_t>(player)][static_cast<size_t>(token)]; }

    // Lance le dé (1..6). S'il n'y a aucun coup possible, le tour passe (renvoie la valeur tirée).
    int roll(std::mt19937& rng);
    int rollValue(int value);                    // pour les tests : dé forcé
    bool canMove(int token) const;
    std::vector<int> movable() const;
    // Joue le pion ; renvoie true s'il a pris un pion adverse.
    bool move(int token);
    // Choix de l'ordinateur pour le dé tiré (prendre > rentrer > sortir > se mettre à l'abri > avancer le plus loin).
    int bestToken() const;

    // Case absolue du circuit (0..51) d'une position relative 0..50 pour ce joueur ; -1 hors circuit.
    static int absolute(int player, int relative);
    static bool safe(int absoluteCell);
    // Case du plateau 15 x 15 (ligne, colonne) d'un pion ; base : sa case dans la maison.
    static std::pair<int, int> cell(int player, int token, int relative);

private:
    void next();
    int players_;
    int turn_ = 0;
    int dice_ = 0;
    int sixes_ = 0;
    int winner_ = -1;
    std::array<std::array<int, 4>, 4> pos_{};
};

} // namespace afl::game::sim
