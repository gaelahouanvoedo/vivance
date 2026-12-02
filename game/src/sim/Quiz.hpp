#pragma once

#include <array>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace afl::game::sim {

// Quiz du continent (appli Jeux du téléphone) : questions de géographie, sciences, musique, histoire, sport, tirées
// au hasard (data/tuning/quiz.xml ; textes quiz.<id>.q, quiz.<id>.a1 .. a4, la bonne réponse étant a1).
struct QuizQuestion {
    std::string id;
    std::string category;
};

struct QuizTuning {
    int roundSize = 6;
    std::vector<QuizQuestion> questions;
    static QuizTuning load(const std::filesystem::path& file);
};

class QuizRound {
public:
    void start(const QuizTuning& tuning, std::mt19937& rng);
    bool done() const { return index_ >= static_cast<int>(picked_.size()); }
    int index() const { return index_; }
    int total() const { return static_cast<int>(picked_.size()); }
    int score() const { return score_; }
    const QuizQuestion* current() const { return done() ? nullptr : &picked_[static_cast<size_t>(index_)]; }
    // Ordre d'affichage des réponses : numéros 1 à 4 (1 = la bonne), mélangés pour chaque question.
    const std::array<int, 4>& order() const { return order_; }
    bool answered() const { return answered_ >= 0; }
    int answered_choice() const { return answered_; }   // position choisie (0..3) ; -1 : pas encore
    bool answer(int position);                          // vrai si c'est la bonne ; une seule fois par question
    void next(std::mt19937& rng);

private:
    void shuffle(std::mt19937& rng);
    std::vector<QuizQuestion> picked_;
    std::array<int, 4> order_{1, 2, 3, 4};
    int index_ = 0;
    int score_ = 0;
    int answered_ = -1;
};

} // namespace afl::game::sim
