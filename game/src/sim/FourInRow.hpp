#pragma once

#include <array>
#include <random>
#include <vector>

namespace afl::game::sim {

// Quatre en ligne, jeu de l'appli Jeux du téléphone : grille de 7 colonnes sur 6 rangées, chacun lâche à son tour un
// jeton dans une colonne (il tombe sur le plus bas libre) ; le premier qui aligne 4 jetons (ligne, colonne ou
// diagonale) gagne ; grille pleine sans alignement : égalité. Le joueur 0 commence.
class FourInRow {
public:
    static constexpr int kColumns = 7;
    static constexpr int kRows = 6;
    FourInRow() = default;
    // Case (rangée 0 = en haut) : -1 vide, sinon le joueur 0 ou 1.
    int at(int row, int column) const { return cells_[static_cast<size_t>(row * kColumns + column)]; }
    int turn() const { return turn_; }
    bool over() const { return over_; }
    int winner() const { return winner_; }               // 0, 1, ou -1 (égalité ; partie en cours : -1)
    bool legal(int column) const;
    std::vector<int> moves() const;
    // Lâche un jeton du joueur au trait ; renvoie la rangée où il tombe, -1 si la colonne est pleine ou la partie finie.
    int play(int column);
    // Cases de l'alignement gagnant (rangée * kColumns + colonne) ; vide tant que personne n'a gagné.
    const std::vector<int>& winningCells() const { return line_; }
    // Coup de l'ordinateur pour le joueur au trait : recherche à depth demi-coups (minimax alpha-bêta), colonnes du
    // centre d'abord ; mistakes (0 à 1) : chance de jouer un coup moins bon.
    int bestMove(int depth, float mistakes, std::mt19937& rng) const;

private:
    int search(int depth, int alpha, int beta, int me) const;
    int score(int me) const;  // évaluation d'une grille sans gagnant : fenêtres de 4 encore possibles
    std::vector<int> lineThrough(int row, int column) const;
    std::array<int, kColumns * kRows> cells_ = [] {
        std::array<int, kColumns * kRows> a{};
        a.fill(-1);
        return a;
    }();
    int turn_ = 0;
    int played_ = 0;
    bool over_ = false;
    int winner_ = -1;
    std::vector<int> line_;
};

} // namespace afl::game::sim