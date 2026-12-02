#include "CharacterAssembly.hpp"
#include "LoadingPulse.hpp"
#include "Catalog.hpp"

#include <cstdint>
#include <cstdlib>
#include <chrono>
#include <future>
#include <list>
#include <mutex>
#include <array>
#include <span>
#include <cmath>
#include <functional>
#include <limits>

#include <glm/gtc/constants.hpp>
#include <stb_image.h>

#include "afl/core/Log.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/rhi/Gpu.hpp"
#include "afl/scene/SkinnedModel.hpp"

namespace afl::game::cas {
namespace {

constexpr std::array kSlots{"body", "underwear", "undertop", "outfit", "top", "bottom", "hair", "shoes", "hat", "brows", "eyes", "lashes",
                            "acc_beard", "acc_glasses", "acc_earrings", "acc_necklace", "acc_bracelet", "acc_ring", "acc_navel", "acc_anklet"};
// Vêtements qui peuvent cacher une partie du corps.
constexpr std::array kClothing{"underwear", "undertop", "outfit", "top", "bottom", "shoes", "hat"};

// Haut porté par-dessus le bas : son ourlet, secteur par secteur autour du torse (manches exclues). Tout ce qui, dans
// le bas, est au-dessus de l'ourlet et près du torse (ceinture, passants, boutons de la taille) est sous le haut :
// masqué, sinon il ressort à travers le tissu (chaque pièce est ajustée seule sur le corps).
class TopHem {
public:
    explicit TopHem(const SkinnedModel& top) {
        const glm::vec3 lo = top.boundsMin();
        const glm::vec3 hi = top.boundsMax();
        center_ = {(lo.x + hi.x) * 0.5f, (lo.z + hi.z) * 0.5f};
        // Rayon du torse (sans les bras, écartés du corps en pose de repos) : proportionnel à la hauteur du haut.
        torso_ = std::max(0.12f, (hi.y - lo.y) * 0.42f);
        hem_.fill(std::numeric_limits<float>::max());
        for (const glm::vec3& p : top.positions()) {
            const auto [sector, radius] = polar(p);
            if (radius > torso_) continue;  // manches, poignets
            hem_[sector] = std::min(hem_[sector], p.y);
        }
        // Secteur sans sommet (maillage peu dense) : l'ourlet de ses voisins.
        for (int s = 0; s < kSectors; ++s) {
            if (hem_[s] != std::numeric_limits<float>::max()) continue;
            hem_[s] = std::min(hem_[(s + 1) % kSectors], hem_[(s + kSectors - 1) % kSectors]);
            if (hem_[s] == std::numeric_limits<float>::max()) hem_[s] = lo.y;
        }
    }

    // Vrai si un sommet du bas est sous le haut (1 cm au-dessus de l'ourlet : le bas reste visible jusqu'à lui).
    std::function<bool(const glm::vec3&)> covers() const {
        return [shape = *this](const glm::vec3& p) {
            const auto [sector, radius] = shape.polar(p);
            return radius <= shape.torso_ * 1.15f && p.y > shape.hem_[sector] + 0.01f;
        };
    }

private:
    static constexpr int kSectors = 32;
    std::pair<int, float> polar(const glm::vec3& p) const {
        const glm::vec2 d = glm::vec2(p.x, p.z) - center_;
        const float angle = std::atan2(d.y, d.x) + glm::pi<float>();
        const int sector = std::clamp(static_cast<int>(angle / glm::two_pi<float>() * kSectors), 0, kSectors - 1);
        return {sector, glm::length(d)};
    }
    glm::vec2 center_{0.0f};
    float torso_ = 0.2f;
    std::array<float, kSectors> hem_{};
};

} // namespace

CharacterAssembly::CharacterAssembly(SceneRenderer& scene, const Catalog& catalog) : scene_(scene), catalog_(catalog) {}

CharacterAssembly::~CharacterAssembly() {
    parts_.clear();
    // Les textures de peau/yeux peuvent encore être lues par les frames en vol.
    auto textures = std::make_shared<std::map<std::string, std::shared_ptr<Texture>>>(std::move(textures_));
    auto tattooed = std::make_shared<std::unique_ptr<Texture>>(std::move(tattooed_));
    scene_.renderer().deferDestroy([textures, tattooed] {});
}

namespace {

// Peaux et yeux (fichiers PNG de 1 à 2K) : une seule texture par fichier pour tous les personnages, les dernières
// utilisées gardées même sans personnage (passants qui vont et viennent) ; décodage préparé en arrière-plan.
struct DecodedImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;
};
std::mutex gImagesMutex;
std::map<std::string, std::weak_ptr<Texture>> gTextures;
std::list<std::pair<std::string, std::shared_ptr<Texture>>> gRecentTextures;   // plus récente en tête
constexpr size_t kRecentTextures = 6;
std::map<std::string, std::shared_future<std::shared_ptr<DecodedImage>>> gDecoding;

std::shared_ptr<DecodedImage> decodeFile(std::string file) {
    auto out = std::make_shared<DecodedImage>();
    int channels = 0;
    stbi_uc* pixels = stbi_load(file.c_str(), &out->width, &out->height, &channels, 4);
    if (!pixels) return nullptr;
    out->pixels.assign(pixels, pixels + static_cast<size_t>(out->width) * static_cast<size_t>(out->height) * 4);
    stbi_image_free(pixels);
    return out;
}

// Prête : texture déjà en mémoire, ou image décodée ; sinon le décodage part en arrière-plan.
bool imageReady(const std::string& file) {
    std::lock_guard lock(gImagesMutex);
    if (const auto it = gTextures.find(file); it != gTextures.end() && !it->second.expired()) return true;
    if (const auto it = gDecoding.find(file); it != gDecoding.end()) {
        return it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    gDecoding.emplace(file, std::async(std::launch::async, decodeFile, file).share());
    return false;
}

void keepRecent(const std::string& file, const std::shared_ptr<Texture>& texture) {
    std::erase_if(gRecentTextures, [&](const auto& entry) { return entry.first == file; });
    gRecentTextures.emplace_front(file, texture);
    if (gRecentTextures.size() > kRecentTextures) gRecentTextures.pop_back();
}

} // namespace

bool CharacterAssembly::prepare(const Catalog& catalog, const Appearance& look) {
    // Les pièces : celles d'apply (même catalogue, même règle), sans l'aperçu de la peau du créateur.
    bool ready = true;
    const auto want = [&](const std::string& slot, const std::string& item) {
        const auto file = catalog.model(look.sex, look.age, slot, item);
        if (std::filesystem::exists(file) && !SkinnedModel::prefetch(file)) ready = false;
    };
    want("body", "");
    want("underwear", "briefs");
    for (const auto& [slot, item] : {std::pair{"outfit", &look.outfit}, std::pair{"top", &look.top}, std::pair{"bottom", &look.bottom},
                                     std::pair{"hair", &look.hair}, std::pair{"shoes", &look.shoes}, std::pair{"hat", &look.hat},
                                     std::pair{"brows", &look.brows}}) {
        if (!item->empty()) want(slot, *item);
    }
    for (const auto& [zone, id] : look.accessories) {
        if (!id.empty()) want("acc_" + zone, id);
    }
    want("eyes", "");
    want("lashes", "");
    if (const Swatch* skin = catalog.skin(look.skin); skin && !imageReady(skin->texture.string())) ready = false;
    if (const Swatch* eye = catalog.eye(look.eyes); eye && !imageReady(eye->texture.string())) ready = false;
    return ready;
}

void CharacterAssembly::clearSharedTextures() {
    std::lock_guard lock(gImagesMutex);
    gRecentTextures.clear();
    gDecoding.clear();
}

VkImageView CharacterAssembly::texture(const std::filesystem::path& file) {
    const std::string key = file.string();
    if (auto it = textures_.find(key); it != textures_.end()) {
        return it->second->view();
    }
    std::shared_ptr<Texture> tex;
    std::shared_ptr<DecodedImage> decoded;
    {
        std::lock_guard lock(gImagesMutex);
        if (const auto it = gTextures.find(key); it != gTextures.end()) tex = it->second.lock();
        if (!tex) {
            if (const auto it = gDecoding.find(key); it != gDecoding.end() && it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                decoded = it->second.get();
                gDecoding.erase(it);
            }
        }
    }
    if (!tex) {
        if (!decoded) decoded = decodeFile(key);   // pas préparé : décodé ici
        if (!decoded) {
            AFL_WARN("Texture du créateur introuvable : {}", key);
            return scene_.whiteTexture();
        }
        tex = std::make_shared<Texture>(scene_.renderer().device(), static_cast<uint32_t>(decoded->width),
                                        static_cast<uint32_t>(decoded->height), VK_FORMAT_R8G8B8A8_SRGB,
                                        std::as_bytes(std::span(decoded->pixels)), true);
    }
    {
        std::lock_guard lock(gImagesMutex);
        gTextures[key] = tex;
        keepRecent(key, tex);
    }
    textures_[key] = tex;
    return tex->view();
}

namespace {

// Dernières peaux décodées (créateur : chaque réglage d'un tatouage recompose la même peau). Fil principal seulement.
struct DecodedSkin {
    std::string file;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;
};
const DecodedSkin* decodedSkin(const std::filesystem::path& file) {
    static std::array<DecodedSkin, 2> cache;
    static size_t next = 0;
    const std::string key = file.string();
    for (const DecodedSkin& skin : cache) {
        if (skin.file == key) return &skin;
    }
    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(key.c_str(), &w, &h, &channels, 4);
    if (!pixels) return nullptr;
    DecodedSkin& slot = cache[next];
    next = (next + 1) % cache.size();
    slot.file = key;
    slot.width = w;
    slot.height = h;
    slot.pixels.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    return &slot;
}

} // namespace

VkImageView CharacterAssembly::tattooedSkin(const Swatch& skin, const Appearance& look, const std::string& key) {
    if (tattooedKey_ == key && tattooed_) return tattooed_->view();
    const DecodedSkin* base = decodedSkin(skin.texture);
    if (!base) {
        AFL_WARN("Texture du créateur introuvable : {}", skin.texture.string());
        return scene_.whiteTexture();
    }
    std::vector<uint8_t> pixels = base->pixels;
    catalog_.tattoos().composite(pixels, base->width, base->height, look.tattoos, look.sex);
    auto tex = std::make_unique<Texture>(scene_.renderer().device(), static_cast<uint32_t>(base->width),
                                         static_cast<uint32_t>(base->height), VK_FORMAT_R8G8B8A8_SRGB,
                                         std::as_bytes(std::span(pixels)), true);
    if (tattooed_) {  // l'ancienne peau peut encore être lue par les images en vol
        auto old = std::make_shared<std::unique_ptr<Texture>>(std::move(tattooed_));
        scene_.renderer().deferDestroy([old] {});
    }
    tattooed_ = std::move(tex);
    tattooedKey_ = key;
    return tattooed_->view();
}

std::unique_ptr<SkinnedModel> CharacterAssembly::loadPart(const std::filesystem::path& file) {
    auto part = std::make_unique<SkinnedModel>(scene_, file);
    for (const auto& library : animationLibraries_) part->addAnimationLibrary(library);
    loadingPulse();  // préparation d'un lieu : l'écran de chargement continue de tourner
    return part;
}

std::map<std::string, std::filesystem::path> CharacterAssembly::partsOf(const Appearance& look) const {
    std::map<std::string, std::filesystem::path> wanted;
    auto want = [&](const std::string& slot, const std::string& item) {
        const auto file = catalog_.model(look.sex, look.age, slot, item);
        if (std::filesystem::exists(file)) wanted[slot] = file;
    };
    // Corps séparé (contenus récents) : les vêtements se superposent et cachent la peau qu'ils couvrent.
    // Contenus anciens : le corps est inclus dans la tenue.
    want("body", "");
    // Sous-vêtement porté par tous, sous les vêtements (tools/blender/build_underwear.py) ; pas en maillot de bain.
    const bool swim = std::ranges::any_of(std::array{std::pair{"outfit", &look.outfit}, std::pair{"bottom", &look.bottom}},
                                          [&](const auto& slot) { return catalog_.isSwimwear(slot.first, *slot.second); });
    if (!swim || undressed_) want("underwear", "briefs");
    // Aperçu de la peau (tatouages) : vêtements retirés, sous-vêtements seulement. Femmes : haut en bandeau
    // (tools/blender/build_underwear.py) ; s'il n'existe pas, le haut du corps reste habillé.
    bool coverTorso = false;
    if (undressed_ && look.sex == "F") {
        want("undertop", "bandeau");
        coverTorso = !wanted.contains("undertop");
    }
    const bool dressed = !undressed_;
    if (!look.outfit.empty() && (dressed || coverTorso)) want("outfit", look.outfit);
    if (!look.top.empty() && (dressed || coverTorso)) want("top", look.top);
    if (!look.bottom.empty() && dressed) want("bottom", look.bottom);
    // Chapeau porté : la coiffure est retirée (choix du joueur : une coiffure et un chapeau ajustés chacun sur la tête se
    // traversaient) ; elle revient dès qu'il l'enlève (nuit, nage).
    const bool hatOn = !look.hat.empty() && dressed;
    if (!look.hair.empty() && !hatOn) want("hair", look.hair);
    if (!look.shoes.empty() && dressed) want("shoes", look.shoes);
    if (hatOn) want("hat", look.hat);
    if (!look.brows.empty()) want("brows", look.brows);
    // Accessoires (lunettes, bijoux) : gardés même pour l'aperçu de la peau.
    for (const auto& [zone, id] : look.accessories) {
        if (!id.empty()) want("acc_" + zone, id);
    }
    want("eyes", "");
    want("lashes", "");
    return wanted;
}

void CharacterAssembly::apply(const Appearance& look) {
    // Durée de chaque étape (journal si l'ensemble dépasse 50 ms : à-coups à la création des personnages).
    using Clock = std::chrono::steady_clock;
    auto mark = Clock::now();
    const auto start = mark;
    double ms[6]{};
    const auto lap = [&](int i) {
        const auto now = Clock::now();
        ms[i] += std::chrono::duration<double, std::milli>(now - mark).count();
        mark = now;
    };
    sex_ = look.sex;
    // Tous les envois vers le GPU de ce personnage (pièces, textures, triangles masqués) en un seul lot : une attente.
    UploadBatch batch(scene_.renderer().device());
    const std::map<std::string, std::filesystem::path> wanted = partsOf(look);

    bool reloaded = false;
    for (const char* slot : kSlots) {
        const auto it = wanted.find(slot);
        const bool needed = it != wanted.end();
        if (needed && loaded_[slot] == it->second) continue;
        if (!needed && !parts_.contains(slot)) continue;
        // La pièce retirée reste en réserve (on la remettra : habits du matin après la nuit).
        if (const auto old = parts_.find(slot); old != parts_.end()) {
            spare_[loaded_[slot]] = std::move(old->second);
            while (spare_.size() > kMaxSpare) spare_.erase(spare_.begin());  // créateur : on essaie beaucoup de pièces
        }
        parts_.erase(slot);
        loaded_.erase(slot);
        if (needed) {
            if (auto kept = spare_.find(it->second); kept != spare_.end()) {
                parts_[slot] = std::move(kept->second);
                spare_.erase(kept);
            } else {
                parts_[slot] = loadPart(it->second);
            }
            if (!animationLibraries_.empty()) parts_[slot]->playAnimation(animation_);
            // Rendu des personnages (mesh.frag) : peau, cheveux (sourcils, cils), yeux, vêtements, chaussures.
            const std::string_view s(slot);
            const bool accessory = s.starts_with("acc_");
            parts_[slot]->setSurfaceKind(s == "body" ? 40 : s == "hair" || s == "brows" || s == "lashes" || s == "acc_beard" ? 41 : s == "eyes" ? 42
                                         : s == "shoes" ? 44 : accessory ? 45 : 43);
            // Couches (m) : chaque pièce est ajustée seule sur le corps ; là où deux se chevauchent, celle du dessus
            // gagne (sous-vêtements < bas < tenue < haut < cheveux < chapeau). Avance en profondeur seulement.
            // Barbe et collier sur le haut, lunettes devant les cheveux ; bracelets, bagues et chevillères restent sous les
            // manches et les pantalons (sur la peau).
            parts_[slot]->setDepthLayer(s == "bottom" ? 0.007f : s == "outfit" ? 0.009f : s == "top" ? 0.024f
                                        : s == "acc_beard" ? 0.025f : s == "acc_necklace" ? 0.026f : s == "hair" ? 0.027f : s == "hat" ? 0.030f
                                        : s == "acc_glasses" ? 0.031f : 0.0f);
            loaded_[slot] = it->second;
            reloaded = true;
        }
    }
    lap(0);
    // Couleur choisie de chaque vêtement (créateur : palette) : une teinte sur tout le modèle ; aucune : couleur d'origine.
    // Cheveux, sourcils et barbe : la couleur des cheveux (palette naturelle du créateur).
    for (const char* slot : {"top", "bottom", "outfit", "shoes", "hat", "hair", "brows", "acc_beard"}) {
        const auto part = parts_.find(slot);
        if (part == parts_.end()) continue;
        glm::vec3 tint{1.0f};
        const char* key = std::string_view(slot) == "brows" || std::string_view(slot) == "acc_beard" ? "hair" : slot;
        if (const auto c = look.colors.find(key); c != look.colors.end() && c->second.size() == 7 && c->second[0] == '#') {
            // Couleur choisie (sRGB, comme à l'écran) -> lumière linéaire, celle du shader (sinon les teintes foncées
            // ressortaient grises).
            const auto hex = [&](size_t i) {
                return std::pow(static_cast<float>(std::stoi(c->second.substr(i, 2), nullptr, 16)) / 255.0f, 2.2f);
            };
            tint = {hex(1), hex(3), hex(5)};
        }
        part->second->setTint(tint);
    }
    if (reloaded) {
        // Vêtements : capsules des cuisses et des mollets (rayons mesurés sur CE corps) ; le bas d'une veste ou d'un
        // manteau ne traverse plus les jambes quand il s'assoit (shaders mesh.vert / outline.vert pushOutOfBody).
        std::vector<SkinnedModel::BodyCapsule> capsules;
        static const bool disabled = std::getenv("VIVANCE_SANS_CAPSULES") != nullptr;   // comparaison avant / après
        if (const auto body = parts_.find("body"); body != parts_.end() && !disabled) {
            for (const auto& [from, to] : {std::pair{"thigh_l", "calf_l"}, std::pair{"thigh_r", "calf_r"},
                                           std::pair{"calf_l", "foot_l"}, std::pair{"calf_r", "foot_r"}}) {
                if (const auto r = body->second->boneRadius(from, to)) {
                    const std::string side = std::string(from).substr(std::string(from).size() - 2);   // « _l » / « _r »
                    capsules.push_back({from, to, *r, 0.02f,
                                        {"thigh" + side, "calf" + side, "upperarm_l", "lowerarm_l",
                                         "hand_l", "upperarm_r", "lowerarm_r", "hand_r"}});
                }
            }
        }
        for (const char* slot : {"outfit", "top", "bottom"}) {
            if (const auto part = parts_.find(slot); part != parts_.end()) part->second->setBodyCapsules(capsules);
        }
        appliedSkin_.clear();
        appliedEyes_.clear();
        appliedHidden_.clear();
        appliedTopCut_.clear();
    }
    if (const auto body = parts_.find("body"); body != parts_.end() && body->second->hasVertexTags()) {
        std::string key = "|";  // jamais vide : distingue « rien de porté » de « pas encore appliqué »
        std::vector<uint32_t> hidden;
        for (const char* slot : kClothing) {
            const auto it = wanted.find(slot);
            if (it == wanted.end()) continue;
            const std::string id = it->second.stem().string().substr(std::string(slot).size() + 1);
            key += std::string(slot) + ":" + id + ";";
            const auto& list = catalog_.hiddenBodyVertices(slot, id);
            hidden.insert(hidden.end(), list.begin(), list.end());
        }
        if (key != appliedHidden_) {
            body->second->hideTaggedVertices(hidden);
            appliedHidden_ = key;
        }
    }

    lap(1);
    // Haut par-dessus le bas : la taille du pantalon (ceinture, passants) ne ressort plus à travers le haut.
    {
        const auto top = parts_.find("top");
        const auto bottom = parts_.find("bottom");
        const std::string key = (top != parts_.end() ? top->second->file().string() : std::string()) + "|" +
                                (bottom != parts_.end() ? bottom->second->file().string() : std::string());
        if (bottom != parts_.end() && key != appliedTopCut_) {
            if (top != parts_.end()) {
                bottom->second->hideWhere(TopHem(*top->second).covers());
            } else {
                bottom->second->hideWhere(nullptr);
            }
        }
        appliedTopCut_ = key;
    }

    lap(2);
    // Peau (matériaux « .body » du corps livré avec la tenue) et couleur des yeux.
    const char* skinPart = parts_.contains("body") ? "body" : "outfit";
    if (const Swatch* skin = catalog_.skin(look.skin); skin && parts_.contains(skinPart)) {
        // Tatouages : peau composée propre à ce personnage (seulement aux âges qui peuvent en porter).
        const bool inked = !look.tattoos.empty() && catalog_.tattoos().allowed(look.age);
        const std::string key = look.skin + "|" + (inked ? look.sex + "|" + signature(look.tattoos) : std::string());
        if (appliedSkin_ != key) {
            parts_[skinPart]->overrideTexture(".body", inked ? tattooedSkin(*skin, look, key) : texture(skin->texture));
            appliedSkin_ = key;
        }
    }
    if (const Swatch* eye = catalog_.eye(look.eyes); eye && appliedEyes_ != look.eyes && parts_.contains("eyes")) {
        parts_["eyes"]->overrideTexture("", texture(eye->texture));
        appliedEyes_ = look.eyes;
    }

    lap(3);
    // Curseurs : formes « down » / « up » sur toutes les pièces, ou échelle (taille).
    scale_ = 1.0f;
    for (const Slider& slider : catalog_.sliders()) {
        const auto it = look.sliders.find(slider.id);
        const float value = it != look.sliders.end() ? it->second : 0.0f;
        if (slider.down.empty() && slider.up.empty()) {
            // Taille bornée par tranche d'âge (cm) ; à défaut, ancienne échelle relative du catalogue.
            const auto bounded = catalog_.heightScale(look.sex, look.age, value);
            scale_ = bounded ? *bounded : slider.scaleMin + (slider.scaleMax - slider.scaleMin) * (value + 1.0f) * 0.5f;
            continue;
        }
        for (auto& [slot, part] : parts_) {
            part->setMorphWeight(slider.down, std::max(0.0f, -value));
            part->setMorphWeight(slider.up, std::max(0.0f, value));
        }
    }
    lap(4);
    if (const double total = std::chrono::duration<double, std::milli>(Clock::now() - start).count(); total > 50.0) {
        AFL_INFO("Personnage assemblé en {:.0f} ms (pièces {:.0f}, peau cachée {:.0f}, haut sur le bas {:.0f}, textures {:.0f}, formes {:.0f})",
                 total, ms[0], ms[1], ms[2], ms[3], ms[4]);
    }
}

void CharacterAssembly::addAnimationLibrary(std::filesystem::path file) {
    const auto start = std::chrono::steady_clock::now();
    struct Report {
        std::chrono::steady_clock::time_point start;
        std::string name;   // copie : le chemin est déplacé à la fin
        ~Report() {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            if (ms > 30.0) AFL_INFO("Animations {} ajoutées au personnage en {:.0f} ms", name, ms);
        }
    } report{start, file.filename().string()};
    for (auto& [slot, part] : parts_) {
        part->addAnimationLibrary(file);
        part->playAnimation(animation_);
    }
    for (auto& [path, part] : spare_) part->addAnimationLibrary(file);
    animationLibraries_.push_back(std::move(file));
}

bool CharacterAssembly::partsHave(const std::string& name) const {
    for (const auto& [slot, part] : parts_) {
        if (part->hasAnimation(name)) return true;
    }
    return false;
}

std::vector<std::string> CharacterAssembly::variantsOf(const std::string& name) const {
    // Variantes réservées à son sexe (« Walk_M », « Walk_M_2 »...) en priorité, sinon variantes communes
    // (« Walk », « Walk_2 »...).
    std::vector<std::string> choices;
    const auto collect = [&](const std::string& first) {
        if (!partsHave(first)) return;
        choices.push_back(first);
        for (int n = 2; partsHave(first + "_" + std::to_string(n)); ++n) choices.push_back(first + "_" + std::to_string(n));
    };
    collect(name + "_" + sex_);
    if (choices.empty()) collect(name);
    return choices;
}

std::string CharacterAssembly::variant(const std::string& name) const {
    // Variante tirée au dernier play() de ce geste ; avant le premier : celle de la clé du personnage.
    if (const auto it = chosen_.find(name); it != chosen_.end() && partsHave(it->second)) return it->second;
    std::vector<std::string> choices;
    const auto collect = [&](const std::string& first) {
        if (!partsHave(first)) return;
        choices.push_back(first);
        for (int n = 2; partsHave(first + "_" + std::to_string(n)); ++n) choices.push_back(first + "_" + std::to_string(n));
    };
    collect(name + "_" + sex_);
    if (choices.empty()) collect(name);
    if (choices.size() <= 1) return choices.empty() ? name : choices.front();
    // FNV-1a de la clé du personnage et du nom du geste (stable sur toutes les machines) : un même personnage ne
    // prend pas la même position de variante pour tous les gestes.
    uint32_t h = 2166136261u;
    for (const char c : variantKey_ + "|" + name) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    return choices[h % choices.size()];
}

bool CharacterAssembly::has(const std::string& name) const { return partsHave(name); }

std::optional<glm::vec3> CharacterAssembly::joint(const std::string& name) const {
    if (const auto body = parts_.find("body"); body != parts_.end()) {
        if (auto p = body->second->nodePosition(name)) return p;
    }
    for (const auto& [slot, part] : parts_) {
        if (auto p = part->nodePosition(name)) return p;
    }
    return std::nullopt;
}

std::optional<glm::mat4> CharacterAssembly::palmFrame(char side) const {
    if (const auto body = parts_.find("body"); body != parts_.end()) {
        if (auto f = body->second->palmFrame(side)) return f;
    }
    for (const auto& [slot, part] : parts_) {
        if (auto f = part->palmFrame(side)) return f;
    }
    return std::nullopt;
}

std::optional<glm::vec3> CharacterAssembly::jointAt(const std::string& animation, float timeSeconds,
                                                    const std::string& joint) const {
    const std::string actual = variant(animation);
    // Toutes les pièces partagent le squelette : le corps en priorité, sinon la première qui a l'animation.
    if (const auto body = parts_.find("body"); body != parts_.end()) {
        if (auto p = body->second->nodePositionAt(actual, timeSeconds, joint)) return p;
    }
    for (const auto& [slot, part] : parts_) {
        if (auto p = part->nodePositionAt(actual, timeSeconds, joint)) return p;
    }
    return std::nullopt;
}

float CharacterAssembly::duration(const std::string& name) const {
    const std::string actual = variant(name);
    for (const auto& [slot, part] : parts_) {
        if (const float d = part->animationDuration(actual); d > 0.0f) return d;
    }
    return 0.0f;
}

bool CharacterAssembly::play(const std::string& name, float fadeSeconds, bool loop) {
    if (name == animation_) return true;
    // Nouveau tirage de variante à chaque reprise du geste (FNV-1a de la clé, du geste et du nombre de tirages :
    // stable sur toutes les machines, différent d'une fois à l'autre).
    if (const auto choices = variantsOf(name); choices.size() > 1) {
        uint32_t h = 2166136261u;
        for (const char c : variantKey_ + "|" + name + "|" + std::to_string(plays_++)) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
        chosen_[name] = choices[h % choices.size()];
    }
    const std::string actual = variant(name);
    if (!partsHave(actual)) return false;
    animation_ = name;
    for (auto& [slot, part] : parts_) part->playAnimation(actual, fadeSeconds, loop);
    return true;
}

void CharacterAssembly::updateFace() {
    // Temps réel (les clignements ne suivent ni la vitesse du jeu ni la cadence des animations).
    static const auto start = std::chrono::steady_clock::now();
    const float now = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    const float dt = face_.lastSeconds < 0.0f ? 0.0f : std::clamp(now - face_.lastSeconds, 0.0f, 0.1f);
    face_.lastSeconds = now;
    if (face_.seed == 0) face_.seed = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this) >> 4) | 1u;
    auto random = [&] {  // xorshift : chaque personnage cligne à son rythme
        face_.seed ^= face_.seed << 13;
        face_.seed ^= face_.seed >> 17;
        face_.seed ^= face_.seed << 5;
        return static_cast<float>(face_.seed & 0xFFFFFF) / 16777216.0f;
    };
    // Clignement : toutes les 2 à 6 s, parfois double ; fermeture et ouverture en 0,16 s.
    constexpr float kBlink = 0.16f;
    face_.nextBlink -= dt;
    if (face_.blinkAge < 0.0f && face_.nextBlink <= 0.0f) {
        face_.blinkAge = 0.0f;
        face_.doubleBlink = random() < 0.15f;
        face_.nextBlink = 2.0f + 4.0f * random();
    }
    float blink = 0.0f;
    if (face_.blinkAge >= 0.0f) {
        face_.blinkAge += dt;
        const float total = face_.doubleBlink ? kBlink * 2.2f : kBlink;
        const float t = std::fmod(face_.blinkAge, kBlink * 1.1f) / kBlink;
        blink = t < 1.0f ? std::sin(3.14159265f * t) : 0.0f;
        if (face_.blinkAge >= total) face_.blinkAge = -1.0f;
    }
    // Transitions douces vers l'expression demandée (une émotion ne s'affiche pas d'un coup).
    const float k = 1.0f - std::exp(-dt * 3.5f);
    face_.smile += (expression_.smile - face_.smile) * k;
    face_.sad += (expression_.sad - face_.sad) * k;
    face_.angry += (expression_.angry - face_.angry) * k;
    face_.surprise += (expression_.surprise - face_.surprise) * k;
    face_.droop += (expression_.droop - face_.droop) * k;
    // Parole : la bouche s'ouvre et se ferme par syllabes irrégulières.
    const float speech = expression_.talking ? 0.1f + 0.32f * std::max(0.0f, std::sin(now * 11.0f) * std::sin(now * 4.3f + 1.0f)) : 0.0f;
    face_.mouth += (speech - face_.mouth) * (1.0f - std::exp(-dt * 18.0f));
    const float eyes = expression_.asleep ? 1.0f : std::clamp(face_.droop + blink * (1.0f - face_.droop), 0.0f, 1.0f);
    for (auto& [slot, part] : parts_) {
        part->setMorphWeight("expr_blink", eyes);
        part->setMorphWeight("expr_smile", face_.smile);
        part->setMorphWeight("expr_sad", face_.sad);
        part->setMorphWeight("expr_angry", face_.angry);
        part->setMorphWeight("expr_surprise", face_.surprise);
        part->setMorphWeight("expr_mouth_open", face_.mouth);
    }
}

void CharacterAssembly::setFootGround(const std::function<float(const glm::vec3&)>& groundY, const glm::mat4& toWorld) {
    for (auto& [slot, part] : parts_) part->setFootGround(groundY, toWorld);
}

void CharacterAssembly::setLife(bool breathing, bool idleStanding, const glm::vec3& lookTarget, float lookWeight) {
    for (auto& [slot, part] : parts_) part->setLife(breathing, idleStanding, lookTarget, lookWeight);
}

void CharacterAssembly::update(float timeSeconds) {
    updateFace();
    // La pose (animation, couche de vie, pieds au sol, bras guidés, doigts refermés) est calculée une seule fois, sur le
    // corps ; les autres pièces (même squelette) la reprennent telle quelle. Avant : chaque pièce la recalculait, soit une
    // dizaine de fois le même travail par personnage à chaque image.
    const auto leadIt = parts_.contains("body") ? parts_.find("body") : parts_.begin();
    if (leadIt == parts_.end()) return;
    SkinnedModel& lead = *leadIt->second;
    lead.setGrip('l', grips_[0].first, grips_[0].second);
    lead.setGrip('r', grips_[1].first, grips_[1].second);
    lead.setGripContacts('l', contacts_[0]);
    lead.setGripContacts('r', contacts_[1]);
    lead.setReach('l', reaches_[0].target, reaches_[0].weight, reaches_[0].pole, reaches_[0].palm);
    lead.setReach('r', reaches_[1].target, reaches_[1].weight, reaches_[1].pole, reaches_[1].palm);
    lead.update(timeSeconds);
    for (auto& [slot, part] : parts_) {
        if (part.get() != &lead) part->followPose(lead);
    }
}

void CharacterAssembly::draw(VkCommandBuffer cmd, const glm::mat4& transform, SceneRenderer::Phase phase, bool highlight) const {
    for (const auto& [slot, part] : parts_) {
        part->draw(cmd, transform, phase, highlight);
    }
}

} // namespace afl::game::cas
