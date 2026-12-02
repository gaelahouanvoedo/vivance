#include "sim/Billiards.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace afl::game::sim {
namespace {

constexpr float kFriction = 0.55f;      // décélération (unités / s²)
constexpr float kCushion = 0.82f;       // énergie gardée au rebond sur une bande
constexpr float kMaxSpeed = 3.2f;       // vitesse de la blanche à pleine puissance
constexpr float kStop = 0.01f;
constexpr std::array<std::pair<float, float>, 6> kPockets = {{
    {0.0f, 0.0f}, {1.0f, -0.01f}, {2.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.01f}, {2.0f, 1.0f},
}};
constexpr float kHeadX = 0.5f;          // point de départ de la blanche
constexpr float kFootX = 1.5f;          // sommet du triangle

} // namespace

Billiards::Billiards() {
    balls_[0] = {kHeadX, 0.5f};
    // Triangle : 5 rangées, la noire au centre de la troisième ; pleines et rayées mélangées.
    constexpr std::array<int, 15> order = {1, 9, 2, 10, 8, 3, 11, 4, 12, 5, 13, 6, 14, 7, 15};
    const float dx = kRadius * std::sqrt(3.0f) * 1.01f;
    size_t k = 0;
    for (int row = 0; row < 5; ++row) {
        for (int i = 0; i <= row; ++i) {
            const int id = order[k++];
            balls_[static_cast<size_t>(id)] = {kFootX + row * dx, 0.5f + (i - row * 0.5f) * kRadius * 2.02f};
        }
    }
}

bool Billiards::moving() const {
    return std::ranges::any_of(balls_, [](const Ball& b) { return !b.in && (std::abs(b.vx) > 0.0f || std::abs(b.vy) > 0.0f); });
}

int Billiards::remaining(int group) const {
    int n = 0;
    for (int i = 1; i < 16; ++i) n += !balls_[static_cast<size_t>(i)].in && groupOf(i) == group && i != 8 ? 1 : 0;
    return n;
}

bool Billiards::shoot(float angle, float power) {
    if (over() || moving() || shot_) return false;
    power = std::clamp(power, 0.05f, 1.0f);
    balls_[0].vx = std::cos(angle) * kMaxSpeed * power;
    balls_[0].vy = std::sin(angle) * kMaxSpeed * power;
    shot_ = true;
    firstHit_ = -1;
    pocketed_.clear();
    foul_ = 0;
    return true;
}

void Billiards::step(float dt) {
    for (auto& b : balls_) {
        if (b.in) continue;
        const float speed = std::hypot(b.vx, b.vy);
        if (speed <= 0.0f) continue;
        const float slowed = std::max(0.0f, speed - kFriction * dt);
        if (slowed < kStop) {
            b.vx = b.vy = 0.0f;
        } else {
            b.vx *= slowed / speed;
            b.vy *= slowed / speed;
        }
        b.x += b.vx * dt;
        b.y += b.vy * dt;
    }
    // Poches.
    for (size_t i = 0; i < balls_.size(); ++i) {
        Ball& b = balls_[i];
        if (b.in) continue;
        for (const auto& [px, py] : kPockets) {
            if (std::hypot(b.x - px, b.y - py) < kPocket) {
                b.in = true;
                b.vx = b.vy = 0.0f;
                pocketed_.push_back(static_cast<int>(i));
                break;
            }
        }
    }
    // Bandes.
    for (auto& b : balls_) {
        if (b.in) continue;
        if (b.x < kRadius) { b.x = kRadius; b.vx = std::abs(b.vx) * kCushion; }
        if (b.x > kWidth - kRadius) { b.x = kWidth - kRadius; b.vx = -std::abs(b.vx) * kCushion; }
        if (b.y < kRadius) { b.y = kRadius; b.vy = std::abs(b.vy) * kCushion; }
        if (b.y > kHeight - kRadius) { b.y = kHeight - kRadius; b.vy = -std::abs(b.vy) * kCushion; }
    }
    // Chocs entre billes (élastiques, masses égales).
    for (size_t i = 0; i < balls_.size(); ++i) {
        for (size_t j = i + 1; j < balls_.size(); ++j) {
            Ball& a = balls_[i];
            Ball& c = balls_[j];
            if (a.in || c.in) continue;
            const float dx = c.x - a.x, dy = c.y - a.y;
            const float d = std::hypot(dx, dy);
            if (d <= 0.0f || d >= 2.0f * kRadius) continue;
            const float nx = dx / d, ny = dy / d;
            const float overlap = 2.0f * kRadius - d;
            a.x -= nx * overlap * 0.5f;
            a.y -= ny * overlap * 0.5f;
            c.x += nx * overlap * 0.5f;
            c.y += ny * overlap * 0.5f;
            const float rel = (a.vx - c.vx) * nx + (a.vy - c.vy) * ny;
            if (rel <= 0.0f) continue;
            a.vx -= rel * nx;
            a.vy -= rel * ny;
            c.vx += rel * nx;
            c.vy += rel * ny;
            if (i == 0 && firstHit_ < 0) firstHit_ = static_cast<int>(j);
        }
    }
}

void Billiards::update(float seconds) {
    if (!shot_) return;
    const int steps = std::clamp(static_cast<int>(seconds / 0.002f), 1, 60);
    for (int s = 0; s < steps; ++s) step(seconds / static_cast<float>(steps));
    if (!moving()) judge();
}

void Billiards::judge() {
    shot_ = false;
    const int me = turn_;
    const int other = 1 - me;
    const bool cueIn = std::ranges::find(pocketed_, 0) != pocketed_.end();
    const bool blackIn = std::ranges::find(pocketed_, 8) != pocketed_.end();
    // Attribution des groupes : la première bille empochée (hors casse) décide.
    if (group_[static_cast<size_t>(me)] == 0 && broken_) {
        for (const int b : pocketed_) {
            if (b != 0 && b != 8) {
                group_[static_cast<size_t>(me)] = groupOf(b);
                group_[static_cast<size_t>(other)] = 3 - groupOf(b);
                break;
            }
        }
    }
    const int mine = group_[static_cast<size_t>(me)];
    if (blackIn) {
        // La noire : gagné si son groupe était fini avant ce coup et que la noire a été touchée la première, sinon perdu.
        int ownPocketedNow = 0;
        for (const int b : pocketed_) ownPocketedNow += mine != 0 && b != 0 && b != 8 && groupOf(b) == mine ? 1 : 0;
        const bool clearBefore = mine != 0 && remaining(mine) == 0 && ownPocketedNow == 0;
        const bool legal = clearBefore && !cueIn && firstHit_ == 8;
        winner_ = legal ? me : other;
        broken_ = true;
        return;
    }
    // Billes de son groupe sur la table avant ce coup : tant qu'il en reste, il faut toucher l'une d'elles en premier ;
    // sinon, la noire.
    int ownBefore = mine != 0 ? remaining(mine) : 0;
    for (const int b : pocketed_) ownBefore += mine != 0 && b != 0 && b != 8 && groupOf(b) == mine ? 1 : 0;
    bool foul = cueIn || firstHit_ < 0;
    if (!foul && mine != 0) foul = ownBefore > 0 ? groupOf(firstHit_) != mine : firstHit_ != 8;
    if (!broken_) foul = cueIn;   // à la casse, seule la blanche empochée est une faute
    if (cueIn) {
        balls_[0] = {kHeadX, 0.5f};
        // Place libre au point de départ.
        for (const Ball& b : balls_) {
            if (&b != &balls_[0] && !b.in && std::hypot(b.x - kHeadX, b.y - 0.5f) < 2.0f * kRadius) balls_[0].y = 0.25f;
        }
    }
    bool scoredOwn = false;
    for (const int b : pocketed_) {
        if (b == 0 || b == 8) continue;
        if (mine == 0 || groupOf(b) == mine) scoredOwn = true;
    }
    broken_ = true;
    foul_ = foul ? 1 : 0;
    if (foul || !scoredOwn) turn_ = other;
}

std::pair<float, float> Billiards::aiShot(std::mt19937& rng, float error) const {
    const Ball& cue = balls_[0];
    const int mine = group_[static_cast<size_t>(turn_)];
    float bestAngle = std::numbers::pi_v<float>;
    float bestScore = -1e9f;
    float bestPower = 0.7f;
    for (int i = 1; i < 16; ++i) {
        const Ball& t = balls_[static_cast<size_t>(i)];
        if (t.in) continue;
        const bool target = mine == 0 ? i != 8 : remaining(mine) == 0 ? i == 8 : groupOf(i) == mine;
        if (!target) continue;
        for (const auto& [px, py] : kPockets) {
            // Bille fantôme : là où doit arriver la blanche pour envoyer la bille vers la poche.
            const float tx = px - t.x, ty = py - t.y;
            const float td = std::hypot(tx, ty);
            if (td <= 0.0f) continue;
            const float gx = t.x - tx / td * 2.0f * kRadius, gy = t.y - ty / td * 2.0f * kRadius;
            const float cx = gx - cue.x, cy = gy - cue.y;
            const float cd = std::hypot(cx, cy);
            if (cd <= 0.0f) continue;
            const float cut = (cx * tx + cy * ty) / (cd * td);   // 1 : plein, 0 : impossible
            if (cut < 0.25f) continue;
            const float score = cut * 3.0f - cd - td * 0.8f;
            if (score > bestScore) {
                bestScore = score;
                bestAngle = std::atan2(cy, cx);
                bestPower = std::clamp(0.35f + (cd + td) * 0.25f, 0.35f, 0.95f);
            }
        }
    }
    if (bestScore < -1e8f) {   // aucun angle : on vise la bille la plus proche de son groupe
        for (int i = 1; i < 16; ++i) {
            if (!balls_[static_cast<size_t>(i)].in) {
                bestAngle = std::atan2(balls_[static_cast<size_t>(i)].y - cue.y, balls_[static_cast<size_t>(i)].x - cue.x);
                break;
            }
        }
    }
    std::normal_distribution<float> noise(0.0f, error);
    return {bestAngle + noise(rng), bestPower};
}

std::vector<std::pair<float, float>> Billiards::aimLine(float angle, int dots) const {
    std::vector<std::pair<float, float>> out;
    float x = balls_[0].x, y = balls_[0].y;
    const float dx = std::cos(angle) * 0.07f, dy = std::sin(angle) * 0.07f;
    for (int i = 0; i < dots; ++i) {
        x += dx;
        y += dy;
        if (x < 0.0f || x > kWidth || y < 0.0f || y > kHeight) break;
        out.push_back({x, y});
    }
    return out;
}

} // namespace afl::game::sim
