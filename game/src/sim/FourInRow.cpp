#include "FourInRow.hpp"

#include <algorithm>
#include <limits>

namespace afl::game::sim {
namespace {
constexpr int kWin = 1'000'000;
constexpr std::array<int, FourInRow::kColumns> kOrder{3, 2, 4, 1, 5, 0, 6};  // le centre d'abord : meilleure coupe
} // namespace

bool FourInRow::legal(int column) const {
    return !over_ && column >= 0 && column < kColumns && at(0, column) < 0;
}

std::vector<int> FourInRow::moves() const {
    std::vector<int> out;
    for (int c : kOrder) {
        if (legal(c)) out.push_back(c);
    }
    return out;
}

std::vector<int> FourInRow::lineThrough(int row, int column) const {
    const int who = at(row, column);
    for (const auto [dr, dc] : {std::pair{0, 1}, std::pair{1, 0}, std::pair{1, 1}, std::pair{1, -1}}) {
        std::vector<int> line{row * kColumns + column};
        for (const int sign : {1, -1}) {
            for (int k = 1; k < 4; ++k) {
                const int r = row + dr * k * sign, c = column + dc * k * sign;
                if (r < 0 || r >= kRows || c < 0 || c >= kColumns || at(r, c) != who) break;
                line.push_back(r * kColumns + c);
            }
        }
        if (line.size() >= 4) return line;
    }
    return {};
}

int FourInRow::play(int column) {
    if (!legal(column)) return -1;
    int row = kRows - 1;
    while (at(row, column) >= 0) --row;
    cells_[static_cast<size_t>(row * kColumns + column)] = turn_;
    ++played_;
    if (auto line = lineThrough(row, column); !line.empty()) {
        over_ = true;
        winner_ = turn_;
        line_ = std::move(line);
    } else if (played_ == kColumns * kRows) {
        over_ = true;
    }
    turn_ = 1 - turn_;
    return row;
}

int FourInRow::score(int me) const {
    // Chaque fenêtre de 4 cases sans jeton adverse vaut selon le nombre de jetons qu'on y a déjà ; la colonne du centre
    // compte un peu en plus.
    static constexpr std::array<int, 5> kWeight{0, 1, 6, 40, 0};
    int total = 0;
    const auto window = [&](int r, int c, int dr, int dc) {
        int mine = 0, theirs = 0;
        for (int k = 0; k < 4; ++k) {
            const int who = at(r + dr * k, c + dc * k);
            mine += who == me ? 1 : 0;
            theirs += who == 1 - me ? 1 : 0;
        }
        if (theirs == 0) total += kWeight[static_cast<size_t>(mine)];
        if (mine == 0) total -= kWeight[static_cast<size_t>(theirs)];
    };
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kColumns; ++c) {
            if (c + 3 < kColumns) window(r, c, 0, 1);
            if (r + 3 < kRows) window(r, c, 1, 0);
            if (r + 3 < kRows && c + 3 < kColumns) window(r, c, 1, 1);
            if (r + 3 < kRows && c - 3 >= 0) window(r, c, 1, -1);
        }
        total += at(r, 3) == me ? 3 : at(r, 3) == 1 - me ? -3 : 0;
    }
    return total;
}

int FourInRow::search(int depth, int alpha, int beta, int me) const {
    if (over_) {
        if (winner_ < 0) return 0;
        // Gagner vite, perdre tard : le reste de profondeur départage.
        return winner_ == me ? kWin + depth : -kWin - depth;
    }
    if (depth == 0) return score(me);
    const bool maximize = turn_ == me;
    int best = maximize ? std::numeric_limits<int>::min() : std::numeric_limits<int>::max();
    for (int c : moves()) {
        FourInRow next = *this;
        next.play(c);
        const int v = next.search(depth - 1, alpha, beta, me);
        if (maximize) {
            best = std::max(best, v);
            alpha = std::max(alpha, v);
        } else {
            best = std::min(best, v);
            beta = std::min(beta, v);
        }
        if (beta <= alpha) break;
    }
    return best;
}

int FourInRow::bestMove(int depth, float mistakes, std::mt19937& rng) const {
    const auto options = moves();
    if (options.empty()) return -1;
    std::vector<std::pair<int, int>> scored;
    for (int c : options) {
        FourInRow next = *this;
        next.play(c);
        scored.emplace_back(next.search(depth - 1, std::numeric_limits<int>::min(), std::numeric_limits<int>::max(), turn_), c);
    }
    std::ranges::stable_sort(scored, [](const auto& a, const auto& b) { return a.first > b.first; });
    // Une erreur de temps en temps (jamais quand un coup gagne ou évite une défaite immédiate).
    if (scored.size() > 1 && scored[0].first < kWin && scored[1].first > -kWin &&
        std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < mistakes) {
        return scored[1].second;
    }
    return scored[0].second;
}

} // namespace afl::game::sim