#pragma once

#include <filesystem>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace afl::game::sim {

// ------------------------------------------------------------------ Course de taxi
// Trois voies, la route défile ; on change de voie pour éviter les voitures et prendre les clients. Vitesse qui
// augmente avec le temps ; un choc : fin de la course. Score : clients pris x 100 + distance.
class TaxiRun {
public:
    struct Thing {
        int lane = 0;
        float y = 0.0f;        // 0 en haut, 1 au niveau du taxi
        bool client = false;
        bool taken = false;
    };
    static constexpr int kLanes = 3;
    void start();
    void steer(int direction);   // -1 gauche, +1 droite
    void update(float seconds, std::mt19937& rng);
    int lane() const { return lane_; }
    const std::vector<Thing>& things() const { return things_; }
    int score() const { return static_cast<int>(distance_ * 10.0f) + clients_ * 100; }
    int clients() const { return clients_; }
    bool over() const { return over_; }
    bool running() const { return running_; }
    float speed() const { return speed_; }

private:
    int lane_ = 1;
    float speed_ = 0.45f;      // écrans par seconde
    float distance_ = 0.0f;
    float spawn_ = 0.0f;
    int clients_ = 0;
    bool over_ = false;
    bool running_ = false;
    std::vector<Thing> things_;
};

// ------------------------------------------------------------------ Mots mêlés
// Grille carrée ; les mots sont placés dans 8 directions ; le joueur touche la première puis la dernière lettre.
struct WordList {
    std::string id;
    std::vector<std::string> fr, en;
};
struct WordTuning {
    int size = 10;
    int words = 8;
    std::vector<WordList> themes;
    static WordTuning load(const std::filesystem::path& file);
};
class WordSearch {
public:
    struct Placed {
        std::string word;
        int r = 0, c = 0, dr = 0, dc = 0;
        bool found = false;
    };
    // Grille de size x size avec jusqu'à count mots de la liste (majuscules sans accents).
    bool generate(const std::vector<std::string>& words, int size, int count, std::mt19937& rng);
    int size() const { return size_; }
    char at(int r, int c) const { return grid_[static_cast<size_t>(r * size_ + c)]; }
    const std::vector<Placed>& placed() const { return placed_; }
    // Sélection de (r1, c1) à (r2, c2) : indice du mot trouvé, -1 sinon.
    int select(int r1, int c1, int r2, int c2);
    bool done() const;
    int foundCount() const;
    bool inFound(int r, int c) const;   // la case fait partie d'un mot trouvé
    static std::string normalize(const std::string& word);   // majuscules, sans accents ni espaces

private:
    int size_ = 0;
    std::string grid_;
    std::vector<Placed> placed_;
};

// ------------------------------------------------------------------ défis du jour et classements
struct Challenge {
    std::string id;
    std::string game;    // four, quiz, ludo, billiards, taxi, words, any
    std::string stat;    // win, score, play
    int target = 1;
};
struct ChallengeTuning {
    std::vector<Challenge> list;
    int perDay = 3;
    long long kidReward = 1000;   // argent de poche gagné par un enfant ou un ado (FCFA)
    static ChallengeTuning load(const std::filesystem::path& file);
};
// Défis du jour (toujours les mêmes pour un jour donné).
std::vector<Challenge> dailyChallenges(const ChallengeTuning& tuning, long long day);
// Enregistre une partie (save["games"]) : parties, victoires, meilleur score, et l'avancée des défis du jour.
// Renvoie les défis qui viennent d'être réussis.
std::vector<std::string> recordGame(nlohmann::json& save, const ChallengeTuning& tuning, long long day, const std::string& game,
                                    bool win, int score);
int challengeProgress(const nlohmann::json& save, long long day, const Challenge& c);
bool challengeDone(const nlohmann::json& save, long long day, const Challenge& c);

struct LeaderRow {
    std::string name;
    int score = 0;
    bool family = false;
};
// Classement d'un jeu : records de la famille (save["games"][game]["best_by"]) et scores des habitants (simulés
// d'après leur identifiant, stables).
std::vector<LeaderRow> leaderboard(const nlohmann::json& save, const std::string& game,
                                   const std::vector<std::pair<std::string, std::string>>& townies, int size);

} // namespace afl::game::sim
