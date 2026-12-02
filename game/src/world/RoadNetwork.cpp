#include "RoadNetwork.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

#include <glm/geometric.hpp>

namespace afl::game::world {
namespace {

constexpr float kMerge = 0.5f;  // deux points plus proches que ça sont le même carrefour

struct Segment {
    glm::vec2 a;
    glm::vec2 b;
    float half = 3.0f;  // demi-largeur de la chaussée
    size_t road = 0;
    std::vector<float> cuts{0.0f, 1.0f};  // positions (0..1) des carrefours le long du segment
};

float cross(glm::vec2 u, glm::vec2 v) {
    return u.x * v.y - u.y * v.x;
}

float projectParam(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    return std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
}

} // namespace

int RoadNetwork::node(glm::vec2 p) {
    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (glm::distance(nodes_[i], p) < kMerge) return static_cast<int>(i);
    }
    nodes_.push_back(p);
    adjacency_.emplace_back();
    return static_cast<int>(nodes_.size() - 1);
}

void RoadNetwork::connect(int a, int b) {
    if (a == b) return;
    for (int e : adjacency_[static_cast<size_t>(a)]) {
        const Edge& edge = edges_[static_cast<size_t>(e)];
        if ((edge.a == a && edge.b == b) || (edge.a == b && edge.b == a)) return;
    }
    edges_.push_back({a, b, glm::distance(nodes_[static_cast<size_t>(a)], nodes_[static_cast<size_t>(b)])});
    const int index = static_cast<int>(edges_.size() - 1);
    adjacency_[static_cast<size_t>(a)].push_back(index);
    adjacency_[static_cast<size_t>(b)].push_back(index);
}

RoadNetwork::RoadNetwork(const std::vector<Polyline>& roads) {
    std::vector<Segment> segments;
    for (size_t r = 0; r < roads.size(); ++r) {
        const auto& pts = roads[r].points;
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            if (glm::distance(pts[i], pts[i + 1]) > 1e-3f) segments.push_back({pts[i], pts[i + 1], roads[r].width * 0.5f, r});
        }
    }
    // Croisements entre routes différentes.
    for (size_t i = 0; i < segments.size(); ++i) {
        for (size_t j = i + 1; j < segments.size(); ++j) {
            Segment& s = segments[i];
            Segment& o = segments[j];
            if (s.road == o.road) continue;
            const glm::vec2 d1 = s.b - s.a;
            const glm::vec2 d2 = o.b - o.a;
            const float den = cross(d1, d2);
            if (std::abs(den) < 1e-6f) continue;
            const float t = cross(o.a - s.a, d2) / den;
            const float u = cross(o.a - s.a, d1) / den;
            constexpr float eps = 1e-4f;
            if (t >= -eps && t <= 1.0f + eps && u >= -eps && u <= 1.0f + eps) {
                s.cuts.push_back(std::clamp(t, 0.0f, 1.0f));
                o.cuts.push_back(std::clamp(u, 0.0f, 1.0f));
            }
        }
    }
    // Raccords en T : une route qui s'arrête au bord d'une autre y est reliée.
    std::vector<std::pair<glm::vec2, glm::vec2>> connectors;
    for (size_t r = 0; r < roads.size(); ++r) {
        const auto& pts = roads[r].points;
        if (pts.size() < 2) continue;
        for (const glm::vec2 end : {pts.front(), pts.back()}) {
            for (Segment& o : segments) {
                if (o.road == r) continue;
                const float u = projectParam(end, o.a, o.b);
                const glm::vec2 hit = o.a + (o.b - o.a) * u;
                const float gap = glm::distance(end, hit);
                if (gap > kMerge && gap <= o.half + roads[r].width * 0.5f + 0.5f) {
                    o.cuts.push_back(u);
                    connectors.emplace_back(end, hit);
                }
            }
        }
    }
    for (Segment& s : segments) {
        std::ranges::sort(s.cuts);
        int previous = -1;
        for (const float t : s.cuts) {
            const int current = node(s.a + (s.b - s.a) * t);
            if (previous >= 0) connect(previous, current);
            previous = current;
        }
    }
    for (const auto& [a, b] : connectors) connect(node(a), node(b));
}

RoadNetwork::Projection RoadNetwork::project(glm::vec2 p) const {
    Projection best;
    float bestDistance = std::numeric_limits<float>::max();
    for (size_t e = 0; e < edges_.size(); ++e) {
        const glm::vec2 a = nodes_[static_cast<size_t>(edges_[e].a)];
        const glm::vec2 b = nodes_[static_cast<size_t>(edges_[e].b)];
        const glm::vec2 hit = a + (b - a) * projectParam(p, a, b);
        const float d = glm::distance(p, hit);
        if (d < bestDistance) {
            bestDistance = d;
            best = {static_cast<int>(e), hit};
        }
    }
    return best;
}

glm::vec2 RoadNetwork::nearestRoadPoint(glm::vec2 p) const {
    const Projection proj = project(p);
    return proj.edge >= 0 ? proj.point : p;
}

RoadNetwork::Route RoadNetwork::route(glm::vec2 from, glm::vec2 to) const {
    Route result;
    const Projection start = project(from);
    const Projection goal = project(to);
    if (start.edge < 0 || goal.edge < 0) return result;
    // Graphe des carrefours + deux nœuds virtuels : départ (n) et arrivée (n + 1), posés sur leurs routes.
    const int n = static_cast<int>(nodes_.size());
    const int source = n;
    const int target = n + 1;
    auto position = [&](int v) {
        return v == source ? start.point : v == target ? goal.point : nodes_[static_cast<size_t>(v)];
    };
    std::vector<std::vector<std::pair<int, float>>> extra(static_cast<size_t>(n + 2));
    auto link = [&](int a, int b) {
        const float d = glm::distance(position(a), position(b));
        extra[static_cast<size_t>(a)].emplace_back(b, d);
        extra[static_cast<size_t>(b)].emplace_back(a, d);
    };
    for (const auto& [v, proj] : {std::pair{source, start}, std::pair{target, goal}}) {
        link(v, edges_[static_cast<size_t>(proj.edge)].a);
        link(v, edges_[static_cast<size_t>(proj.edge)].b);
    }
    if (start.edge == goal.edge) link(source, target);  // même tronçon : tout droit

    std::vector<float> dist(static_cast<size_t>(n + 2), std::numeric_limits<float>::max());
    std::vector<int> previous(static_cast<size_t>(n + 2), -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    dist[static_cast<size_t>(source)] = 0.0f;
    open.emplace(0.0f, source);
    while (!open.empty()) {
        const auto [d, v] = open.top();
        open.pop();
        if (d > dist[static_cast<size_t>(v)]) continue;
        if (v == target) break;
        auto relax = [&](int w, float length) {
            const float candidate = d + length;
            if (candidate < dist[static_cast<size_t>(w)]) {
                dist[static_cast<size_t>(w)] = candidate;
                previous[static_cast<size_t>(w)] = v;
                open.emplace(candidate, w);
            }
        };
        if (v < n) {
            for (int e : adjacency_[static_cast<size_t>(v)]) {
                const Edge& edge = edges_[static_cast<size_t>(e)];
                relax(edge.a == v ? edge.b : edge.a, edge.length);
            }
        }
        for (const auto& [w, length] : extra[static_cast<size_t>(v)]) relax(w, length);
    }
    if (previous[static_cast<size_t>(target)] < 0 && source != target) return result;
    for (int v = target; v >= 0; v = previous[static_cast<size_t>(v)]) {
        const glm::vec2 p = position(v);
        if (result.points.empty() || glm::distance(result.points.back(), p) > 1e-3f) result.points.push_back(p);
        if (v == source) break;
    }
    std::ranges::reverse(result.points);
    result.length = dist[static_cast<size_t>(target)];
    result.found = true;
    return result;
}

} // namespace afl::game::world
