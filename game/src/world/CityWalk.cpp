#include "world/CityWalk.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

#include <glm/geometric.hpp>

namespace afl::game::world {

namespace {
constexpr float kLotMargin = 0.1f;      // bord des parcelles (clôtures, haies) : fermé un peu au-delà
constexpr float kRoadCost = 4.0f;       // la chaussée coûte plus que le trottoir : on la traverse, on ne la longe pas
constexpr float kMaxCrossing = 10.0f;   // un raccourci lissé ne traverse pas plus de 10 m de chaussée
constexpr float kSample = 0.25f;        // pas de vérification d'une ligne droite

float distanceToSegment(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(1e-6f, glm::dot(ab, ab)), 0.0f, 1.0f);
    return glm::distance(p, a + ab * t);
}

bool nearPolyline(glm::vec2 p, const Polyline& line, float halfWidth) {
    for (size_t i = 1; i < line.points.size(); ++i) {
        if (distanceToSegment(p, line.points[i - 1], line.points[i]) <= halfWidth) return true;
    }
    return false;
}

bool inArea(glm::vec2 p, glm::vec2 center, glm::vec2 size, float margin) {
    return std::abs(p.x - center.x) <= size.x * 0.5f + margin && std::abs(p.y - center.y) <= size.y * 0.5f + margin;
}
} // namespace

CityWalk::CityWalk(const Neighborhood& hood) : hood_(hood) {
    origin_ = -hood.size * 0.5f;
    columns_ = std::max(1, static_cast<int>(std::ceil(hood.size.x / kCell)));
    rows_ = std::max(1, static_cast<int>(std::ceil(hood.size.y / kCell)));
    cells_.assign(static_cast<size_t>(columns_) * static_cast<size_t>(rows_), Free);
    for (int z = 0; z < rows_; ++z) {
        for (int x = 0; x < columns_; ++x) {
            const glm::vec2 p = centerOf(x, z);
            unsigned char kind = Free;
            if (hood.seaX && p.x < *hood.seaX) kind = Blocked;
            for (const Lot& lot : hood.lots) {
                if (kind == Blocked) break;
                if (inArea(p, lot.center, lot.size, kLotMargin)) kind = Blocked;
            }
            for (const Neighborhood::Pond& pond : hood.ponds) {
                if (kind != Blocked && glm::distance(p, pond.center) <= pond.radius) kind = Blocked;
            }
            if (kind != Blocked) {
                for (const Polyline& river : hood.rivers) {
                    if (!nearPolyline(p, river, river.width * 0.5f)) continue;
                    const bool bridged = std::ranges::any_of(hood.bridges, [&](const Area& b) { return inArea(p, b.center, b.size, 0.0f); });
                    if (!bridged) kind = Blocked;
                }
            }
            if (kind == Free) {
                for (const Polyline& road : hood.roads) {
                    if (nearPolyline(p, road, road.width * 0.5f)) {
                        kind = Road;
                        break;
                    }
                }
            }
            cells_[static_cast<size_t>(index(x, z))] = kind;
        }
    }
}

glm::ivec2 CityWalk::cellOf(glm::vec2 p) const {
    const glm::vec2 c = (p - origin_) / kCell;
    return {static_cast<int>(std::floor(c.x)), static_cast<int>(std::floor(c.y))};
}

glm::vec2 CityWalk::centerOf(int x, int z) const {
    return origin_ + (glm::vec2(static_cast<float>(x), static_cast<float>(z)) + 0.5f) * kCell;
}

unsigned char CityWalk::at(glm::vec2 p) const {
    const glm::ivec2 c = cellOf(p);
    if (!inside(c.x, c.y)) return Blocked;
    return cells_[static_cast<size_t>(index(c.x, c.y))];
}

bool CityWalk::walkable(glm::vec2 p) const { return at(p) != Blocked; }

bool CityWalk::onRoad(glm::vec2 p) const { return at(p) == Road; }

bool CityWalk::clear(glm::vec2 p, float radius) const {
    for (const glm::vec2 o : {glm::vec2(0.0f), glm::vec2(radius, 0.0f), glm::vec2(-radius, 0.0f), glm::vec2(0.0f, radius), glm::vec2(0.0f, -radius)}) {
        if (!walkable(p + o)) return false;
    }
    return true;
}

std::optional<glm::vec2> CityWalk::nearestWalkable(glm::vec2 p) const {
    if (walkable(p)) return p;
    const glm::ivec2 c = cellOf(p);
    const int reach = static_cast<int>(12.0f / kCell);
    std::optional<glm::vec2> best;
    float bestDistance = std::numeric_limits<float>::max();
    for (int r = 1; r <= reach && !best; ++r) {  // anneaux de plus en plus larges : le premier trouvé est le plus proche à une case près
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                const int x = c.x + dx, z = c.y + dz;
                if (!inside(x, z) || cells_[static_cast<size_t>(index(x, z))] == Blocked) continue;
                const glm::vec2 q = centerOf(x, z);
                if (const float d = glm::distance(p, q); d < bestDistance) {
                    bestDistance = d;
                    best = q;
                }
            }
        }
    }
    return best;
}

int CityWalk::lotAt(glm::vec2 p) const {
    for (size_t i = 0; i < hood_.lots.size(); ++i) {
        if (hood_.lots[i].contains(p)) return static_cast<int>(i);
    }
    return -1;
}

std::optional<glm::vec2> CityWalk::doorstep(int lot) const {
    if (lot < 0 || lot >= static_cast<int>(hood_.lots.size())) return std::nullopt;
    const Lot& l = hood_.lots[static_cast<size_t>(lot)];
    const glm::vec2 side = streetSide(l, hood_.roads);
    return nearestWalkable(frontEntrance(l, hood_.roads) + side * 1.0f);
}

bool CityWalk::straight(glm::vec2 a, glm::vec2 b) const {
    const float len = glm::distance(a, b);
    const int steps = std::max(1, static_cast<int>(std::ceil(len / kSample)));
    float road = 0.0f;
    int changes = 0;
    unsigned char previous = at(a);
    for (int i = 1; i <= steps; ++i) {
        const unsigned char k = at(glm::mix(a, b, static_cast<float>(i) / static_cast<float>(steps)));
        if (k == Blocked) return false;
        if (k == Road) road += len / static_cast<float>(steps);
        if (k != previous) ++changes;
        previous = k;
    }
    return changes <= 2 && road <= kMaxCrossing;
}

std::vector<glm::vec2> CityWalk::path(glm::vec2 from, glm::vec2 to) const {
    const auto start = nearestWalkable(from);
    if (!start || !walkable(to)) return {};
    const glm::ivec2 s = cellOf(*start), g = cellOf(to);
    if (!inside(s.x, s.y) || !inside(g.x, g.y)) return {};
    const size_t count = cells_.size();
    std::vector<float> cost(count, std::numeric_limits<float>::max());
    std::vector<int> previous(count, -1);
    std::vector<unsigned char> closed(count, 0);
    using Node = std::pair<float, int>;  // (coût estimé, case)
    std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
    const auto heuristic = [&](int x, int z) {
        const float dx = static_cast<float>(std::abs(x - g.x)), dz = static_cast<float>(std::abs(z - g.y));
        return (std::max(dx, dz) + 0.41421356f * std::min(dx, dz));
    };
    const int startIndex = index(s.x, s.y), goalIndex = index(g.x, g.y);
    cost[static_cast<size_t>(startIndex)] = 0.0f;
    open.emplace(heuristic(s.x, s.y), startIndex);
    constexpr int kDx[] = {1, -1, 0, 0, 1, 1, -1, -1};
    constexpr int kDz[] = {0, 0, 1, -1, 1, -1, 1, -1};
    bool found = false;
    while (!open.empty()) {
        const int c = open.top().second;
        open.pop();
        if (closed[static_cast<size_t>(c)]) continue;
        closed[static_cast<size_t>(c)] = 1;
        if (c == goalIndex) {
            found = true;
            break;
        }
        const int cx = c % columns_, cz = c / columns_;
        for (int k = 0; k < 8; ++k) {
            const int nx = cx + kDx[k], nz = cz + kDz[k];
            if (!inside(nx, nz)) continue;
            const int n = index(nx, nz);
            const unsigned char kind = cells_[static_cast<size_t>(n)];
            if (kind == Blocked || closed[static_cast<size_t>(n)]) continue;
            // En diagonale, on ne coupe pas un coin fermé.
            if (k >= 4 && (cells_[static_cast<size_t>(index(cx + kDx[k], cz))] == Blocked ||
                           cells_[static_cast<size_t>(index(cx, cz + kDz[k]))] == Blocked)) {
                continue;
            }
            const float step = (k >= 4 ? 1.41421356f : 1.0f) * (kind == Road ? kRoadCost : 1.0f);
            const float next = cost[static_cast<size_t>(c)] + step;
            if (next < cost[static_cast<size_t>(n)]) {
                cost[static_cast<size_t>(n)] = next;
                previous[static_cast<size_t>(n)] = c;
                open.emplace(next + heuristic(nx, nz), n);
            }
        }
    }
    if (!found) return {};
    std::vector<glm::vec2> cells;
    for (int c = goalIndex; c >= 0; c = previous[static_cast<size_t>(c)]) cells.push_back(centerOf(c % columns_, c / columns_));
    std::ranges::reverse(cells);
    cells.front() = *start;
    cells.back() = to;
    // Lissage : d'un point, ligne droite vers le plus lointain qu'on atteint sans couper une parcelle ni longer la
    // chaussée en biais.
    std::vector<glm::vec2> out{from};
    if (glm::distance(from, *start) > 1e-3f) out.push_back(*start);
    size_t i = 0;
    while (i + 1 < cells.size()) {
        size_t j = i + 1;
        for (size_t k = i + 2; k < cells.size() && straight(cells[i], cells[k]); ++k) j = k;
        out.push_back(cells[j]);
        i = j;
    }
    return out;
}

float CityWalk::length(const std::vector<glm::vec2>& points) {
    float total = 0.0f;
    for (size_t i = 1; i < points.size(); ++i) total += glm::distance(points[i - 1], points[i]);
    return total;
}

} // namespace afl::game::world
