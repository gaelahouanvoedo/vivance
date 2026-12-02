#include "Tattoos.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numbers>
#include <sstream>

#include <pugixml.hpp>
#include <stb_image.h>

#include "afl/core/Log.hpp"

namespace afl::game::cas {
namespace {

// Conversions sRGB <-> linéaire par tables (la composition touche des centaines de milliers de cases).
const std::array<float, 256>& toLinear() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const float c = static_cast<float>(i) / 255.0f;
            t[static_cast<size_t>(i)] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table;
}

constexpr int kFromLinearSize = 4096;
const std::array<uint8_t, kFromLinearSize>& fromLinear() {
    static const std::array<uint8_t, kFromLinearSize> table = [] {
        std::array<uint8_t, kFromLinearSize> t{};
        for (int i = 0; i < kFromLinearSize; ++i) {
            const float c = static_cast<float>(i) / (kFromLinearSize - 1);
            const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
            t[static_cast<size_t>(i)] = static_cast<uint8_t>(std::clamp(std::lround(s * 255.0f), 0L, 255L));
        }
        return t;
    }();
    return table;
}

std::array<float, 3> linearColor(const std::string& hex) {
    if (hex.size() != 7 || hex[0] != '#') return {0.02f, 0.02f, 0.02f};
    std::array<float, 3> c{};
    for (size_t i = 0; i < 3; ++i) {
        c[i] = toLinear()[static_cast<size_t>(std::stoi(hex.substr(1 + 2 * i, 2), nullptr, 16))];
    }
    return c;
}

template <typename T>
T readLe(const std::byte* p) {
    T value;
    std::memcpy(&value, p, sizeof(T));  // fichiers petit-boutistes, comme la machine (x86-64, ARM64)
    return value;
}

std::vector<std::string> words(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

} // namespace

// ================================================================== Tattoo

nlohmann::json Tattoo::toJson() const {
    return {{"design", design}, {"zone", zone}, {"ink", ink}, {"size", size}, {"x", x},
            {"y", y},           {"angle", angle}, {"opacity", opacity}, {"flip", flip}};
}

std::optional<Tattoo> Tattoo::fromJson(const nlohmann::json& data) {
    if (!data.is_object()) return std::nullopt;
    Tattoo t;
    t.design = data.value("design", std::string());
    t.zone = data.value("zone", std::string());
    t.ink = data.value("ink", std::string());
    if (t.design.empty() || t.zone.empty()) return std::nullopt;
    auto number = [&](const char* key, float fallback) {
        const auto it = data.find(key);
        return it != data.end() && it->is_number() ? it->get<float>() : fallback;
    };
    t.size = number("size", t.size);
    t.x = number("x", t.x);
    t.y = number("y", t.y);
    t.angle = number("angle", t.angle);
    t.opacity = std::clamp(number("opacity", t.opacity), 0.0f, 1.0f);
    t.flip = data.value("flip", false);
    return t;
}

std::string signature(const std::vector<Tattoo>& tattoos) {
    std::string key;
    for (const Tattoo& t : tattoos) key += t.toJson().dump() + ";";
    return key;
}

// ================================================================== ZoneMap / DesignImage

std::optional<ZoneMap> ZoneMap::parse(std::span<const std::byte> bytes) {
    constexpr size_t kHeader = 40;
    if (bytes.size() < kHeader || std::memcmp(bytes.data(), "ATZ1", 4) != 0) return std::nullopt;
    const std::byte* p = bytes.data();
    ZoneMap map;
    map.skinWidth = readLe<uint16_t>(p + 4);
    map.skinHeight = readLe<uint16_t>(p + 6);
    map.x0 = readLe<uint16_t>(p + 8);
    map.y0 = readLe<uint16_t>(p + 10);
    map.width = readLe<uint16_t>(p + 12);
    map.height = readLe<uint16_t>(p + 14);
    map.cylinder = static_cast<uint8_t>(p[16]) == 1;
    map.circumference = readLe<float>(p + 20);
    map.sMin = readLe<float>(p + 24);
    map.sMax = readLe<float>(p + 28);
    map.tMin = readLe<float>(p + 32);
    map.tMax = readLe<float>(p + 36);
    if (map.width <= 0 || map.height <= 0 || map.x0 + map.width > map.skinWidth || map.y0 + map.height > map.skinHeight) {
        return std::nullopt;
    }
    int length = 0;
    char* raw = stbi_zlib_decode_malloc(reinterpret_cast<const char*>(p + kHeader), static_cast<int>(bytes.size() - kHeader),
                                        &length);
    if (!raw) return std::nullopt;
    const size_t count = static_cast<size_t>(map.width) * static_cast<size_t>(map.height);
    if (static_cast<size_t>(length) != count * sizeof(Texel)) {
        std::free(raw);
        return std::nullopt;
    }
    static_assert(sizeof(Texel) == 6);
    map.texels.resize(count);
    std::memcpy(map.texels.data(), raw, count * sizeof(Texel));
    std::free(raw);
    return map;
}

float DesignImage::sample(float u, float v, bool repeatU) const {
    if (width <= 0 || height <= 0) return 0.0f;
    if (repeatU) u -= std::floor(u);
    if (v < 0.0f || v > 1.0f || u < 0.0f || u > 1.0f) return 0.0f;
    const float fx = u * static_cast<float>(width) - 0.5f;
    const float fy = v * static_cast<float>(height) - 0.5f;
    const int x = static_cast<int>(std::floor(fx));
    const int y = static_cast<int>(std::floor(fy));
    const float ax = fx - static_cast<float>(x);
    const float ay = fy - static_cast<float>(y);
    auto at = [&](int px, int py) -> float {
        if (repeatU) px = ((px % width) + width) % width;
        if (px < 0 || py < 0 || px >= width || py >= height) return 0.0f;
        return alpha[static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)];
    };
    const float top = at(x, y) * (1.0f - ax) + at(x + 1, y) * ax;
    const float bottom = at(x, y + 1) * (1.0f - ax) + at(x + 1, y + 1) * ax;
    return (top * (1.0f - ay) + bottom * ay) / 255.0f;
}

// ================================================================== composition

void inkTattoo(std::span<uint8_t> rgba, int width, int height, const ZoneMap& map, const DesignImage& design, bool wrap,
               const std::array<float, 3>& inkLinear, const Tattoo& tattoo) {
    if (map.skinWidth <= 0 || design.width <= 0 || tattoo.size <= 0.0f) return;
    if (rgba.size() < static_cast<size_t>(width) * static_cast<size_t>(height) * 4) return;
    // Texture de peau d'une autre résolution que celle des cartes : correspondance par mise à l'échelle.
    const float scaleX = static_cast<float>(width) / static_cast<float>(map.skinWidth);
    const float scaleY = static_cast<float>(height) / static_cast<float>(map.skinHeight);
    const float aspect = static_cast<float>(design.height) / static_cast<float>(design.width);
    // Bracelet : un nombre entier de motifs fait le tour du membre (pas de raccord visible).
    float tile = tattoo.size;
    if (wrap && map.cylinder && map.circumference > 0.0f) {
        tile = map.circumference / std::max(1.0f, std::round(map.circumference / tattoo.size));
    }
    const float drawnHeight = tile * aspect;
    const float radians = wrap ? 0.0f : tattoo.angle * std::numbers::pi_v<float> / 180.0f;
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    // Rayon d'influence (cm) : on saute vite les cases trop loin du motif.
    const float reach = wrap ? drawnHeight * 0.5f : 0.5f * std::sqrt(tile * tile + drawnHeight * drawnHeight);
    const auto& lin = toLinear();
    const auto& srgb = fromLinear();

    const int x0 = static_cast<int>(std::floor(static_cast<float>(map.x0) * scaleX));
    const int y0 = static_cast<int>(std::floor(static_cast<float>(map.y0) * scaleY));
    const int x1 = std::min(width, static_cast<int>(std::ceil(static_cast<float>(map.x0 + map.width) * scaleX)));
    const int y1 = std::min(height, static_cast<int>(std::ceil(static_cast<float>(map.y0 + map.height) * scaleY)));
    for (int py = std::max(0, y0); py < y1; ++py) {
        const int my = std::clamp(static_cast<int>(static_cast<float>(py) / scaleY) - map.y0, 0, map.height - 1);
        for (int px = std::max(0, x0); px < x1; ++px) {
            const int mx = std::clamp(static_cast<int>(static_cast<float>(px) / scaleX) - map.x0, 0, map.width - 1);
            const ZoneMap::Texel& texel = map.texels[static_cast<size_t>(my) * static_cast<size_t>(map.width) +
                                                     static_cast<size_t>(mx)];
            if (texel.weight == 0) continue;
            float dx = static_cast<float>(texel.s) / ZoneMap::kUnitsPerCm - tattoo.x;
            const float dy = static_cast<float>(texel.t) / ZoneMap::kUnitsPerCm - tattoo.y;
            if (map.cylinder && map.circumference > 0.0f) {  // tour du membre : chemin le plus court
                dx -= map.circumference * std::round(dx / map.circumference);
            }
            if (wrap ? std::abs(dy) > reach : std::abs(dx) > reach || std::abs(dy) > reach) continue;
            const float lx = dx * c + dy * s;
            const float ly = -dx * s + dy * c;
            float u = lx / tile + 0.5f;
            if (tattoo.flip) u = 1.0f - u;
            const float v = 0.5f - ly / drawnHeight;
            const float coverage = design.sample(u, v, wrap) * tattoo.opacity * (static_cast<float>(texel.weight) / 255.0f);
            if (coverage <= 0.002f) continue;
            uint8_t* pixel = rgba.data() + (static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)) * 4;
            for (size_t k = 0; k < 3; ++k) {
                const float skin = lin[pixel[k]];
                const float inked = skin * (1.0f - coverage + coverage * inkLinear[k]);  // encre sous la peau
                pixel[k] = srgb[static_cast<size_t>(std::clamp(inked, 0.0f, 1.0f) * (kFromLinearSize - 1) + 0.5f)];
            }
        }
    }
}

// ================================================================== TattooCatalog

TattooCatalog::TattooCatalog(const std::filesystem::path& root) : assets_(root / "assets") {
    const auto file = root / "data" / "tuning" / "tattoos.xml";
    pugi::xml_document doc;
    if (!doc.load_file(file.c_str())) {
        AFL_WARN("Tatouages absents : {} (tools/cas/build_tattoos.py)", file.string());
        return;
    }
    const auto top = doc.child("Tattoos");
    ages_ = words(top.attribute("ages").as_string("young_adult adult elder"));
    maxPerSim_ = std::max(0, top.attribute("max_per_sim").as_int(12));
    randomChance_ = std::clamp(top.attribute("random_chance").as_float(0.0f), 0.0f, 1.0f);
    for (auto ink : top.children("Ink")) inks_.push_back({ink.attribute("id").as_string(), ink.attribute("color").as_string()});
    for (auto zone : top.children("Zone")) {
        zones_.push_back({zone.attribute("id").as_string(), std::string(zone.attribute("kind").as_string()) == "cylinder",
                          zone.attribute("map").as_string(), zone.attribute("view").as_float(),
                          zone.attribute("height").as_float(0.5f), zone.attribute("size").as_float(8.0f)});
    }
    for (auto design : top.children("Design")) {
        designs_.push_back({design.attribute("id").as_string(), assets_ / design.attribute("image").as_string(),
                            assets_ / design.attribute("thumb").as_string(), design.attribute("size").as_float(8.0f),
                            design.attribute("wrap").as_bool(false)});
    }
    AFL_INFO("Tatouages : {} motifs, {} zones, {} encres", designs_.size(), zones_.size(), inks_.size());
}

bool TattooCatalog::allowed(const std::string& age) const {
    return !empty() && std::ranges::find(ages_, age) != ages_.end();
}

const TattooInk* TattooCatalog::ink(const std::string& id) const {
    const auto it = std::ranges::find(inks_, id, &TattooInk::id);
    return it != inks_.end() ? &*it : nullptr;
}

const TattooZone* TattooCatalog::zone(const std::string& id) const {
    const auto it = std::ranges::find(zones_, id, &TattooZone::id);
    return it != zones_.end() ? &*it : nullptr;
}

const TattooDesign* TattooCatalog::design(const std::string& id) const {
    const auto it = std::ranges::find(designs_, id, &TattooDesign::id);
    return it != designs_.end() ? &*it : nullptr;
}

const ZoneMap* TattooCatalog::map(const std::string& zoneId, const std::string& sex) const {
    const std::string key = zoneId + ":" + sex;
    if (const auto it = maps_.find(key); it != maps_.end()) return it->second.get();
    std::unique_ptr<ZoneMap>& slot = maps_[key];
    const TattooZone* z = zone(zoneId);
    if (!z) return nullptr;
    std::string relative = z->map;
    if (const auto at = relative.find("{sex}"); at != std::string::npos) relative.replace(at, 5, sex == "M" ? "M" : "F");
    const auto file = assets_ / relative;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        AFL_WARN("Carte de tatouage introuvable : {}", file.string());
        return nullptr;
    }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (auto parsed = ZoneMap::parse(std::as_bytes(std::span(bytes)))) {
        slot = std::make_unique<ZoneMap>(std::move(*parsed));
    } else {
        AFL_WARN("Carte de tatouage illisible : {}", file.string());
    }
    return slot.get();
}

const DesignImage* TattooCatalog::image(const std::string& designId) const {
    if (const auto it = images_.find(designId); it != images_.end()) return it->second.get();
    std::unique_ptr<DesignImage>& slot = images_[designId];
    const TattooDesign* d = design(designId);
    if (!d) return nullptr;
    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(d->image.string().c_str(), &w, &h, &channels, 1);
    if (!pixels) {
        AFL_WARN("Motif de tatouage introuvable : {}", d->image.string());
        return nullptr;
    }
    slot = std::make_unique<DesignImage>();
    slot->width = w;
    slot->height = h;
    slot->alpha.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h));
    stbi_image_free(pixels);
    return slot.get();
}

TattooCatalog::Range TattooCatalog::range(const std::string& zoneId, const std::string& sex) const {
    Range r;
    const ZoneMap* m = map(zoneId, sex);
    if (!m) return r;
    r.xMin = m->sMin;
    r.xMax = m->sMax;
    r.yMin = m->tMin;
    r.yMax = m->tMax;
    const float span = std::min(m->cylinder ? m->circumference : m->sMax - m->sMin, m->tMax - m->tMin);
    r.sizeMin = 2.0f;
    r.sizeMax = std::max(r.sizeMin + 1.0f, m->cylinder ? std::max(span, m->circumference * 0.6f) : span);
    return r;
}

Tattoo TattooCatalog::clamp(Tattoo tattoo, const std::string& sex) const {
    const Range r = range(tattoo.zone, sex);
    tattoo.size = std::clamp(tattoo.size, r.sizeMin, r.sizeMax);
    tattoo.x = std::clamp(tattoo.x, r.xMin, r.xMax);
    tattoo.y = std::clamp(tattoo.y, r.yMin, r.yMax);
    tattoo.angle = std::clamp(tattoo.angle, -180.0f, 180.0f);
    tattoo.opacity = std::clamp(tattoo.opacity, 0.15f, 1.0f);
    return tattoo;
}

Tattoo TattooCatalog::make(const std::string& designId, const std::string& zoneId, const std::string& sex) const {
    Tattoo t;
    t.design = designId;
    t.zone = zoneId;
    t.ink = inks_.empty() ? std::string() : inks_.front().id;
    const TattooDesign* d = design(designId);
    const TattooZone* z = zone(zoneId);
    t.size = d ? d->size : (z ? z->size : t.size);
    if (const ZoneMap* m = map(zoneId, sex)) {
        t.x = m->cylinder ? 0.0f : 0.5f * (m->sMin + m->sMax);
        // Membres : un peu plus près du coude / du genou que de l'attache (le haut de la zone déborde sur l'épaule).
        t.y = m->cylinder ? m->tMin + 0.45f * (m->tMax - m->tMin) : 0.5f * (m->tMin + m->tMax);
        if (zoneId == "chest") t.y = m->tMin + 0.68f * (m->tMax - m->tMin);  // poitrine plutôt que ventre
        if (zoneId == "back") t.y = m->tMin + 0.62f * (m->tMax - m->tMin);   // entre les omoplates
    }
    return clamp(t, sex);
}

std::vector<Tattoo> TattooCatalog::random(const std::string& sex, const std::string& age, std::mt19937& rng) const {
    std::vector<Tattoo> result;
    if (!allowed(age) || randomChance_ <= 0.0f) return result;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    if (unit(rng) >= randomChance_) return result;
    // Endroits qu'on voit sans être déshabillé : bras, avant-bras, mollets.
    std::vector<const TattooZone*> zones;
    for (const auto& z : zones_) {
        if (z.cylinder && z.id.find("thigh") == std::string::npos) zones.push_back(&z);
    }
    if (zones.empty() || designs_.empty()) return result;
    const TattooZone& z = *zones[std::uniform_int_distribution<size_t>(0, zones.size() - 1)(rng)];
    const TattooDesign& d = designs_[std::uniform_int_distribution<size_t>(0, designs_.size() - 1)(rng)];
    Tattoo t = make(d.id, z.id, sex);
    t.ink = inks_[std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < 0.7f
                      ? 0
                      : std::uniform_int_distribution<size_t>(0, inks_.size() - 1)(rng)]
                .id;
    result.push_back(t);
    return result;
}

void TattooCatalog::composite(std::span<uint8_t> rgba, int width, int height, const std::vector<Tattoo>& tattoos,
                              const std::string& sex) const {
    for (const Tattoo& t : tattoos) {
        const TattooDesign* d = design(t.design);
        const TattooZone* z = zone(t.zone);
        if (!d || !z || !fits(*d, *z)) continue;
        const ZoneMap* m = map(t.zone, sex);
        const DesignImage* image = this->image(t.design);
        if (!m || !image) continue;
        const TattooInk* ink = this->ink(t.ink);
        inkTattoo(rgba, width, height, *m, *image, d->wrap, linearColor(ink ? ink->color : "#26232B"), t);
    }
}

} // namespace afl::game::cas
