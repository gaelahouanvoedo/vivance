#include "afl/scene/ColorMesh.hpp"
#include "afl/renderer/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include <glm/geometric.hpp>

namespace afl {

void ColorMeshBuilder::strip(int segments, const std::vector<std::pair<glm::vec3, glm::vec4>>& ringA,
                             const std::vector<std::pair<glm::vec3, glm::vec4>>& ringB) {
    const auto base = static_cast<uint32_t>(vertices_.size());
    for (int i = 0; i <= segments; ++i) {
        vertices_.push_back({ringA[static_cast<size_t>(i)].first, ringA[static_cast<size_t>(i)].second});
        vertices_.push_back({ringB[static_cast<size_t>(i)].first, ringB[static_cast<size_t>(i)].second});
    }
    for (uint32_t i = 0; i < static_cast<uint32_t>(segments); ++i) {
        const uint32_t a = base + i * 2;
        indices_.insert(indices_.end(), {a, a + 1, a + 3, a, a + 3, a + 2});
    }
}

void ColorMeshBuilder::ring(float inner, float outer, float y, const glm::vec4& innerColor,
                            const glm::vec4& outerColor, int segments) {
    std::vector<std::pair<glm::vec3, glm::vec4>> a;
    std::vector<std::pair<glm::vec3, glm::vec4>> b;
    for (int i = 0; i <= segments; ++i) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        a.push_back({{inner * c, y, inner * s}, innerColor});
        b.push_back({{outer * c, y, outer * s}, outerColor});
    }
    strip(segments, a, b);
}

void ColorMeshBuilder::wall(float radius, float bottom, float top, const glm::vec4& bottomColor,
                            const glm::vec4& topColor, int segments) {
    std::vector<std::pair<glm::vec3, glm::vec4>> a;
    std::vector<std::pair<glm::vec3, glm::vec4>> b;
    for (int i = 0; i <= segments; ++i) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
        const glm::vec3 dir{std::cos(angle), 0.0f, std::sin(angle)};
        a.push_back({dir * radius + glm::vec3(0, bottom, 0), bottomColor});
        b.push_back({dir * radius + glm::vec3(0, top, 0), topColor});
    }
    strip(segments, a, b);
}

void ColorMeshBuilder::verticalRing(const glm::vec3& center, float inner, float outer, const glm::vec4& color,
                                    int segments) {
    std::vector<std::pair<glm::vec3, glm::vec4>> a;
    std::vector<std::pair<glm::vec3, glm::vec4>> b;
    for (int i = 0; i <= segments; ++i) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
        const glm::vec3 dir{std::cos(angle), std::sin(angle), 0.0f};
        a.push_back({center + dir * inner, color});
        b.push_back({center + dir * outer, color});
    }
    strip(segments, a, b);
}

namespace {

// Lumière « cuite » dans la couleur des volumes : ambiance douce, jamais noire.
glm::vec4 shade(const glm::vec4& color, const glm::vec3& normal) {
    const glm::vec3 light = glm::normalize(glm::vec3(-0.45f, 0.85f, 0.5f));
    const float diffuse = std::max(0.0f, glm::dot(glm::normalize(normal), light));
    const float k = 0.68f + 0.38f * diffuse;
    return {color.r * k, color.g * k, color.b * k, color.a};
}

} // namespace

glm::vec4 ColorMeshBuilder::tone(const glm::vec4& color, const glm::vec3& normal) const {
    return bake_ ? shade(color, normal) : color;
}

void ColorMeshBuilder::quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                            const glm::vec4& color) {
    glm::vec3 normal = glm::cross(b - a, d - a);
    if (normal.y < 0.0f) normal = -normal;  // pans de toit et sols : toujours vers le haut
    const glm::vec4 shaded = tone(color, normal);
    const auto base = static_cast<uint32_t>(vertices_.size());
    for (const glm::vec3& p : {a, b, c, d}) vertices_.push_back({p, shaded});
    indices_.insert(indices_.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void ColorMeshBuilder::box(const glm::vec3& lo, const glm::vec3& hi, const glm::vec4& color) {
    auto face = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 normal) {
        const glm::vec4 shaded = tone(color, normal);
        const auto base = static_cast<uint32_t>(vertices_.size());
        for (const glm::vec3& p : {a, b, c, d}) vertices_.push_back({p, shaded});
        indices_.insert(indices_.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };
    face({lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, {0, 1, 0});   // dessus
    face({lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, {0, 0, 1});   // avant
    face({lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {0, 0, -1});  // arrière
    face({lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {lo.x, hi.y, hi.z}, {lo.x, hi.y, lo.z}, {-1, 0, 0});  // gauche
    face({hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {hi.x, hi.y, lo.z}, {1, 0, 0});   // droite
}

void ColorMeshBuilder::gableRoof(const glm::vec3& lo, const glm::vec3& hi, float ridgeHeight, const glm::vec4& color) {
    const float top = lo.y + ridgeHeight;
    auto triangle = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 normal) {
        const glm::vec4 shaded = tone(color * glm::vec4(1.06f, 1.06f, 1.06f, 1.0f), normal);
        const auto base = static_cast<uint32_t>(vertices_.size());
        for (const glm::vec3& p : {a, b, c}) vertices_.push_back({p, shaded});
        indices_.insert(indices_.end(), {base, base + 1, base + 2});
    };
    if (hi.x - lo.x >= hi.z - lo.z) {  // faîtage selon X : pans vers l'avant et l'arrière
        const float mz = (lo.z + hi.z) * 0.5f;
        quad({lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, top, mz}, {lo.x, top, mz}, color);
        quad({lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, top, mz}, {lo.x, top, mz}, color);
        triangle({lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {lo.x, top, mz}, {-1, 0, 0});
        triangle({hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {hi.x, top, mz}, {1, 0, 0});
    } else {  // faîtage selon Z
        const float mx = (lo.x + hi.x) * 0.5f;
        quad({lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {mx, top, hi.z}, {mx, top, lo.z}, color);
        quad({hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {mx, top, hi.z}, {mx, top, lo.z}, color);
        triangle({lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {mx, top, lo.z}, {0, 0, -1});
        triangle({lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {mx, top, hi.z}, {0, 0, 1});
    }
}

void ColorMeshBuilder::cylinder(const glm::vec3& base, float radius, float height, const glm::vec4& color, int segments) {
    const float step = 2.0f * std::numbers::pi_v<float> / static_cast<float>(segments);
    const glm::vec3 up{0.0f, height, 0.0f};
    const glm::vec4 capColor = tone(color, {0, 1, 0});
    const auto center = static_cast<uint32_t>(vertices_.size());
    vertices_.push_back({base + up, capColor});
    for (int i = 0; i < segments; ++i) {
        const float a0 = step * static_cast<float>(i);
        const float a1 = step * static_cast<float>(i + 1);
        const glm::vec3 d0{std::cos(a0), 0.0f, std::sin(a0)};
        const glm::vec3 d1{std::cos(a1), 0.0f, std::sin(a1)};
        const glm::vec4 side = tone(color, d0 + d1);
        const auto s = static_cast<uint32_t>(vertices_.size());
        for (const glm::vec3& p : {base + d0 * radius, base + d1 * radius, base + d1 * radius + up, base + d0 * radius + up}) {
            vertices_.push_back({p, side});
        }
        indices_.insert(indices_.end(), {s, s + 1, s + 2, s, s + 2, s + 3});
        const auto c = static_cast<uint32_t>(vertices_.size());
        vertices_.push_back({base + d0 * radius + up, capColor});
        vertices_.push_back({base + d1 * radius + up, capColor});
        indices_.insert(indices_.end(), {center, c, c + 1});
    }
}

void ColorMeshBuilder::sphere(const glm::vec3& center, float radius, const glm::vec4& color, int rings, int segments) {
    auto point = [&](int r, int s) {
        const float phi = std::numbers::pi_v<float> * static_cast<float>(r) / static_cast<float>(rings);
        const float theta = 2.0f * std::numbers::pi_v<float> * static_cast<float>(s) / static_cast<float>(segments);
        return glm::vec3(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
    };
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const glm::vec3 n00 = point(r, s);
            const glm::vec3 n01 = point(r, s + 1);
            const glm::vec3 n10 = point(r + 1, s);
            const glm::vec3 n11 = point(r + 1, s + 1);
            const glm::vec3 normal = n00 + n01 + n10 + n11;  // facettes plates : style illustré
            const glm::vec4 shaded = tone(color, glm::length(normal) > 0.0f ? normal : glm::vec3(0, 1, 0));
            const auto base = static_cast<uint32_t>(vertices_.size());
            for (const glm::vec3& n : {n00, n01, n11, n10}) vertices_.push_back({center + n * radius, shaded});
            indices_.insert(indices_.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }
}

void ColorMeshBuilder::ribbon(const std::vector<glm::vec2>& points, float width, float y, const glm::vec4& color) {
    if (points.size() < 2) return;
    const auto base = static_cast<uint32_t>(vertices_.size());
    for (size_t i = 0; i < points.size(); ++i) {
        // Direction moyenne des segments voisins : bords continus dans les virages.
        glm::vec2 dir{0.0f};
        if (i > 0) dir += glm::normalize(points[i] - points[i - 1]);
        if (i + 1 < points.size()) dir += glm::normalize(points[i + 1] - points[i]);
        dir = glm::normalize(dir);
        const glm::vec2 side = glm::vec2(-dir.y, dir.x) * (width * 0.5f);
        vertices_.push_back({{points[i].x + side.x, y, points[i].y + side.y}, color});
        vertices_.push_back({{points[i].x - side.x, y, points[i].y - side.y}, color});
    }
    for (uint32_t i = 0; i + 1 < points.size(); ++i) {
        const uint32_t a = base + i * 2;
        indices_.insert(indices_.end(), {a, a + 1, a + 3, a, a + 3, a + 2});
    }
}

ColorMesh::ColorMesh(SceneRenderer& scene, const ColorMeshBuilder& builder)
    : scene_(scene), gpu_(std::make_shared<Gpu>()), indexCount_(static_cast<uint32_t>(builder.indices().size())) {
    const Device& device = scene.renderer().device();
    gpu_->vertices = uploadBuffer(device, std::as_bytes(std::span(builder.vertices())), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    gpu_->indices = uploadBuffer(device, std::as_bytes(std::span(builder.indices())), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
}

ColorMesh::~ColorMesh() {
    auto gpu = std::move(gpu_);
    scene_.renderer().deferDestroy([gpu] {});
}

void ColorMesh::draw(VkCommandBuffer cmd, const glm::mat4& model, const glm::vec4& tint, bool lit, float surface) const {
    if (scene_.skipping() || (scene_.shadowPass() && tint.a < 1.0f)) return;  // ombres : opaque seulement
    const VkBuffer vertexBuffer = gpu_->vertices.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer, &offset);
    vkCmdBindIndexBuffer(cmd, gpu_->indices.handle(), 0, VK_INDEX_TYPE_UINT32);
    SceneRenderer::ColorPush push{model, tint, glm::vec4(lit ? 1.0f : 0.0f, surface, 0.0f, 0.0f)};
    vkCmdPushConstants(cmd, scene_.colorLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(push), &push);
    vkCmdDrawIndexed(cmd, indexCount_, 1, 0, 0, 0);
}

} // namespace afl
