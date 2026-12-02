#pragma once

#include <array>
#include <random>
#include <vector>

namespace afl::game::sim {

// Billard à 8 billes (« blackball ») sur une table 2:1, physique 2D maison : frottement, chocs élastiques entre
// billes, rebonds sur les bandes, six poches. Unités : la table mesure 2 x 1 (largeur x hauteur), billes de rayon
// kRadius. Bille 0 : la blanche ; 1..7 pleines ; 8 la noire ; 9..15 rayées.
// Règles : le premier joueur qui empoche une pleine ou une rayée (hors casse) prend ce groupe ; on rejoue tant qu'on
// empoche une bille de son groupe ; faute (blanche empochée, aucune bille touchée, ou première bille touchée qui
// n'est pas la sienne) : la main passe et la blanche revient au point de départ. On gagne en empochant la noire
// après son groupe ; noire empochée trop tôt (ou avec la blanche) : perdu.
class Billiards {
public:
    static constexpr float kWidth = 2.0f;
    static constexpr float kHeight = 1.0f;
    static constexpr float kRadius = 0.028f;
    static constexpr float kPocket = 0.062f;   // rayon de capture d'une poche

    struct Ball {
        float x = 0, y = 0, vx = 0, vy = 0;
        bool in = false;   // empochée
    };

    Billiards();
    const std::array<Ball, 16>& balls() const { return balls_; }
    int turn() const { return turn_; }                  // 0 : le joueur, 1 : l'ordinateur
    int group(int player) const { return group_[static_cast<size_t>(player)]; }  // 0 : pas encore, 1 : pleines, 2 : rayées
    bool moving() const;
    int winner() const { return winner_; }
    bool over() const { return winner_ >= 0; }
    int lastFoul() const { return foul_; }             // 1 : dernier coup en faute

    // Tir de la blanche : angle (radians, 0 = vers la droite), puissance 0..1.
    bool shoot(float angle, float power);
    // Avance la physique ; à l'arrêt des billes, le coup est jugé (une seule fois).
    void update(float seconds);
    // Coup de l'ordinateur (angle, puissance) : la meilleure bille de son groupe vers une poche, avec une erreur.
    std::pair<float, float> aiShot(std::mt19937& rng, float error) const;
    // Points de visée (prolongement de la queue) pour l'affichage.
    std::vector<std::pair<float, float>> aimLine(float angle, int dots) const;
    int remaining(int group) const;                    // billes de ce groupe encore sur la table

    static int groupOf(int ball) { return ball == 0 || ball == 8 ? 0 : ball < 8 ? 1 : 2; }

private:
    void judge();
    void step(float dt);
    std::array<Ball, 16> balls_{};
    std::array<int, 2> group_{0, 0};
    int turn_ = 0;
    int winner_ = -1;
    int foul_ = 0;
    bool shot_ = false;        // un coup est en cours (à juger quand tout s'arrête)
    bool broken_ = false;      // la casse a eu lieu
    int firstHit_ = -1;
    std::vector<int> pocketed_;
};

} // namespace afl::game::sim
