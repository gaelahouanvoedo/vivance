#include "sim/Ludo.hpp"

#include <algorithm>

namespace afl::game::sim {
namespace {

// Circuit de 52 cases sur le plateau 15 x 15 (ligne, colonne), à partir de la case de départ du rouge.
constexpr std::array<std::pair<int, int>, 52> kPath = {{
    {6, 1}, {6, 2}, {6, 3}, {6, 4}, {6, 5}, {5, 6}, {4, 6}, {3, 6}, {2, 6}, {1, 6}, {0, 6}, {0, 7}, {0, 8},
    {1, 8}, {2, 8}, {3, 8}, {4, 8}, {5, 8}, {6, 9}, {6, 10}, {6, 11}, {6, 12}, {6, 13}, {6, 14}, {7, 14}, {8, 14},
    {8, 13}, {8, 12}, {8, 11}, {8, 10}, {8, 9}, {9, 8}, {10, 8}, {11, 8}, {12, 8}, {13, 8}, {14, 8}, {14, 7}, {14, 6},
    {13, 6}, {12, 6}, {11, 6}, {10, 6}, {9, 6}, {8, 5}, {8, 4}, {8, 3}, {8, 2}, {8, 1}, {8, 0}, {7, 0}, {6, 0},
}};
constexpr std::array<int, 4> kStart = {0, 13, 26, 39};
// Couloir d'arrivée de chaque couleur (5 cases), puis le centre.
constexpr std::array<std::array<std::pair<int, int>, 5>, 4> kLane = {{
    {{{7, 1}, {7, 2}, {7, 3}, {7, 4}, {7, 5}}},
    {{{1, 7}, {2, 7}, {3, 7}, {4, 7}, {5, 7}}},
    {{{7, 13}, {7, 12}, {7, 11}, {7, 10}, {7, 9}}},
    {{{13, 7}, {12, 7}, {11, 7}, {10, 7}, {9, 7}}},
}};
constexpr std::array<std::pair<int, int>, 4> kCenter = {{{7, 6}, {6, 7}, {7, 8}, {8, 7}}};
// Maisons : coin de chaque couleur ; 4 places.
constexpr std::array<std::pair<int, int>, 4> kBase = {{{2, 2}, {2, 11}, {11, 11}, {11, 2}}};

} // namespace

Ludo::Ludo(int players) : players_(std::clamp(players, 2, 4)) {
    for (auto& p : pos_) p.fill(-1);
}

int Ludo::absolute(int player, int relative) {
    if (relative < 0 || relative > 50) return -1;
    return (kStart[static_cast<size_t>(player)] + relative) % kTrack;
}

bool Ludo::safe(int cell) {
    return cell >= 0 && (cell % 13 == 0 || cell % 13 == 8);
}

std::pair<int, int> Ludo::cell(int player, int token, int relative) {
    const auto p = static_cast<size_t>(player);
    if (relative < 0) return {kBase[p].first + token / 2, kBase[p].second + token % 2};
    if (relative <= 50) return kPath[static_cast<size_t>(absolute(player, relative))];
    if (relative < kHome) return kLane[p][static_cast<size_t>(relative - 51)];
    return kCenter[p];
}

bool Ludo::canMove(int token) const {
    if (!rolled() || over() || token < 0 || token > 3) return false;
    const int p = pos(turn_, token);
    if (p == kHome) return false;
    if (p < 0) return dice_ == 6;
    return p + dice_ <= kHome;
}

std::vector<int> Ludo::movable() const {
    std::vector<int> out;
    for (int t = 0; t < 4; ++t) {
        if (canMove(t)) out.push_back(t);
    }
    return out;
}

int Ludo::rollValue(int value) {
    if (over() || rolled()) return dice_;
    dice_ = std::clamp(value, 1, 6);
    if (movable().empty()) {
        const int v = dice_;
        next();
        return v;
    }
    return dice_;
}

int Ludo::roll(std::mt19937& rng) {
    return rollValue(std::uniform_int_distribution<int>(1, 6)(rng));
}

bool Ludo::move(int token) {
    if (!canMove(token)) return false;
    auto& p = pos_[static_cast<size_t>(turn_)][static_cast<size_t>(token)];
    p = p < 0 ? 0 : p + dice_;
    bool captured = false;
    if (const int cellNow = absolute(turn_, p); cellNow >= 0 && !safe(cellNow)) {
        for (int other = 0; other < players_; ++other) {
            if (other == turn_) continue;
            for (auto& q : pos_[static_cast<size_t>(other)]) {
                if (absolute(other, q) == cellNow) {
                    q = -1;
                    captured = true;
                }
            }
        }
    }
    if (std::ranges::all_of(pos_[static_cast<size_t>(turn_)], [](int v) { return v == kHome; })) {
        winner_ = turn_;
        dice_ = 0;
        return captured;
    }
    // Un 6, une prise ou un pion rentré : on rejoue (trois 6 de suite : le tour passe).
    const bool again = (dice_ == 6 && ++sixes_ < 3) || captured || p == kHome;
    if (again) {
        if (dice_ != 6) sixes_ = 0;
        dice_ = 0;
    } else {
        next();
    }
    return captured;
}

int Ludo::bestToken() const {
    int best = -1;
    int bestScore = -1000;
    for (const int t : movable()) {
        const int from = pos(turn_, t);
        const int to = from < 0 ? 0 : from + dice_;
        int score = to;                                      // avancer le plus loin
        if (from < 0) score += 40;                           // sortir un pion
        if (to == kHome) score += 80;                        // rentrer
        if (to > 50) score += 30;                            // à l'abri dans le couloir
        const int c = absolute(turn_, to);
        if (safe(c)) score += 15;
        for (int other = 0; other < players_; ++other) {     // prendre
            if (other == turn_ || c < 0 || safe(c)) continue;
            for (const int q : pos_[static_cast<size_t>(other)]) {
                if (absolute(other, q) == c) score += 100;
            }
        }
        if (score > bestScore) {
            bestScore = score;
            best = t;
        }
    }
    return best;
}

void Ludo::next() {
    dice_ = 0;
    sixes_ = 0;
    turn_ = (turn_ + 1) % players_;
}

} // namespace afl::game::sim
