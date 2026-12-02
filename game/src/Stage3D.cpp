#include "Stage3D.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/common.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/matrix.hpp>

#include "cas/CharacterAssembly.hpp"
#include "afl/core/Log.hpp"
#include "afl/data/Theme.hpp"
#include "afl/renderer/OffscreenTarget.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/scene/ColorMesh.hpp"
#include "afl/scene/SkinnedModel.hpp"
#include "world/NeighborhoodView.hpp"
#include "build/LotView.hpp"

namespace afl::game {
namespace {

constexpr float kStageRadius = 1.5f;
constexpr float kCameraDistance = 6.6f;
constexpr float kCameraHeight = 1.35f;
constexpr float kLookAtHeight = 0.92f;
// Force de la lumière du ciel (harmoniques sphériques, terrain et ville) : rapport soleil / ciel d'un plein jour.
constexpr float kSkyLightStrength = 0.5f;
constexpr float kVerticalFov = 22.0f;  // degrés : cadrage portrait du personnage

} // namespace

Stage3D::Stage3D(SceneRenderer& scene, const Theme& theme, const std::filesystem::path& heroModel) : scene_(scene) {
    const auto c = [&](const char* name, float alpha = 1.0f) { return theme.color4(name, alpha); };

    ColorMeshBuilder opaque;
    opaque.wall(kStageRadius, 0.0f, kStageTop, c("stage_edge"), c("stage_side"));
    opaque.ring(0.0f, kStageRadius - 0.08f, kStageTop, c("stage_top"), c("stage_edge"));
    opaque.ring(kStageRadius - 0.08f, kStageRadius, kStageTop + 0.0005f, c("yellow"), c("yellow"));
    opaque.ring(1.30f, 1.315f, kStageTop + 0.0008f, c("red"), c("red"));
    opaque.ring(1.25f, 1.265f, kStageTop + 0.0008f, c("green"), c("green"));
    opaque_ = std::make_unique<ColorMesh>(scene, opaque);

    ColorMeshBuilder transparent;
    transparent.ring(0.0f, 3.8f, 0.005f, c("glow", 0.22f), c("glow", 0.0f));
    transparent.ring(kStageRadius, kStageRadius + 0.9f, 0.01f, c("glow", 0.35f), c("glow", 0.0f));
    transparent.verticalRing({0.0f, 1.45f, -3.2f}, 1.28f, 1.30f, c("yellow", 0.85f));
    transparent.verticalRing({0.0f, 1.45f, -3.2f}, 1.41f, 1.42f, c("glow", 0.45f));
    transparent_ = std::make_unique<ColorMesh>(scene, transparent);

    // Estrade du créateur : claire et douce, liseré lavande.
    ColorMeshBuilder cozy;
    cozy.wall(kStageRadius, 0.0f, kStageTop, c("cozy_stage_edge"), c("cozy_stage_side"));
    cozy.ring(0.0f, kStageRadius - 0.06f, kStageTop, c("cozy_stage_top"), c("cozy_stage_edge"));
    cozy.ring(kStageRadius - 0.06f, kStageRadius, kStageTop + 0.0005f, c("cozy_rim"), c("cozy_rim"));
    cozy.ring(1.25f, 1.262f, kStageTop + 0.0008f, c("cozy_line"), c("cozy_line"));
    cozyOpaque_ = std::make_unique<ColorMesh>(scene, cozy);
    ColorMeshBuilder cozyGlow;
    cozyGlow.ring(0.0f, 3.6f, 0.005f, c("cozy_glow", 0.10f), c("cozy_glow", 0.0f));
    cozyGlow.ring(kStageRadius, kStageRadius + 0.7f, 0.01f, c("cozy_glow", 0.22f), c("cozy_glow", 0.0f));
    cozyTransparent_ = std::make_unique<ColorMesh>(scene, cozyGlow);

    hero_ = std::make_unique<SkinnedModel>(scene, heroModel);
    // Personnage du menu (un seul modèle) : même rendu que les personnages assemblés, d'après le nom de chaque
    // matériau (peau, cheveux, sourcils, cils, yeux, chaussures ; le reste : vêtements).
    hero_->setMaterialSurfaceKinds([](const std::string& name) {
        auto has = [&](std::string_view part) { return name.find(part) != std::string::npos; };
        if (name.ends_with(".body")) return 40;
        if (has("eyebrow") || has("eyelash") || has("hair") || has("bob") || has("afro") || has("braid")) return 41;
        if (has("low-poly") || has("eyes")) return 42;
        if (has("shoe") || has("boot") || has("sandal")) return 44;
        return 43;
    });
    // Décor du créateur, produit par tools/blender/build_dressing_room.py ; sans lui, fond uni du studio.
    if (const auto room = heroModel.parent_path() / "dressing_room.glb"; std::filesystem::exists(room)) {
        room_ = std::make_unique<SkinnedModel>(scene, room);
    }

    uniforms_.keyDirection = glm::vec4(glm::normalize(glm::vec3(-2.0f, -3.0f, -4.0f)), 0.0f);
    uniforms_.keyColor = glm::vec4(1.08f, 0.98f, 0.88f, 1.0f);
    uniforms_.fillDirection = glm::vec4(glm::normalize(glm::vec3(3.0f, -1.0f, -2.0f)), 0.0f);
    uniforms_.fillColor = glm::vec4(0.11f, 0.105f, 0.10f, 1.0f);
    uniforms_.ambient = glm::vec4(0.125f, 0.12f, 0.115f, 1.0f);
    uniforms_.rimColor = glm::vec4(0.55f, 0.45f, 0.40f, 1.0f);
}

Stage3D::~Stage3D() = default;

void Stage3D::computeShadows(const glm::vec3& eye, float fovDegrees, float aspect) {
    // Tranches de la vue (distance à la caméra) couvertes par chaque cascade, selon le cadrage.
    std::array<float, SceneUniforms::kCascades + 1> splits{};
    switch (framing_) {
    case Framing::Lot: splits = {0.5f, 9.0f, 30.0f, 95.0f}; break;
    case Framing::Neighborhood: splits = {20.0f, 380.0f, 520.0f, 820.0f}; break;
    default: splits = {0.1f, 3.5f, 8.0f, 20.0f}; break;  // menu, créateur : le personnage sur l'estrade
    }
    const glm::vec3 forward = glm::normalize(cameraForward_);
    const glm::vec3 right = glm::normalize(cameraRight_);
    const glm::vec3 up = glm::normalize(cameraUp_);
    const float tanY = std::tan(glm::radians(fovDegrees) * 0.5f);
    const float tanX = tanY * aspect;
    const glm::vec3 toLight = -glm::normalize(glm::vec3(uniforms_.keyDirection));
    const glm::vec3 lightUp = std::abs(toLight.y) > 0.95f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    for (int c = 0; c < SceneUniforms::kCascades; ++c) {
        // Sphère englobant la tranche : sa taille ne change pas quand la caméra tourne (ombres stables).
        glm::vec3 corners[8];
        int k = 0;
        for (const float d : {splits[static_cast<size_t>(c)], splits[static_cast<size_t>(c + 1)]}) {
            for (const float sx : {-1.0f, 1.0f}) {
                for (const float sy : {-1.0f, 1.0f}) corners[k++] = eye + forward * d + right * (sx * d * tanX) + up * (sy * d * tanY);
            }
        }
        glm::vec3 center(0.0f);
        for (const glm::vec3& p : corners) center += p / 8.0f;
        float radius = 0.0f;
        for (const glm::vec3& p : corners) radius = std::max(radius, glm::length(p - center));
        radius = std::ceil(radius * 4.0f) / 4.0f;
        // Recul vers la lumière : les grands objets (tour, arbres) hors de la tranche projettent quand même leur ombre.
        const float reach = radius + 120.0f;
        glm::mat4 view = glm::lookAt(center + toLight * reach, center, lightUp);
        // Alignement sur les texels : la carte ne « glisse » pas d'un texel à l'autre quand la caméra bouge.
        const float texel = 2.0f * radius / static_cast<float>(scene_.shadowSize());
        glm::vec4 origin = view * glm::vec4(center, 1.0f);
        const glm::vec2 snapped = glm::floor(glm::vec2(origin) / texel) * texel;
        view = glm::translate(glm::mat4(1.0f), glm::vec3(snapped - glm::vec2(origin), 0.0f)) * view;
        const glm::mat4 projection = glm::ortho(-radius, radius, -radius, radius, 0.0f, reach + radius);
        lightViewProj_[static_cast<size_t>(c)] = projection * view;
        uniforms_.shadowMatrix[c] = lightViewProj_[static_cast<size_t>(c)];
        uniforms_.shadowTexel[c] = texel;
    }
    uniforms_.shadowSplits = glm::vec4(splits[1], splits[2], splits[3], graphics_.shadows ? 1.0f : 0.0f);  // 0 : ombres coupées
}

PostPass::Settings Stage3D::postSettings() const {
    PostPass::Settings s;
    s.nearPlane = nearPlane_;
    s.farPlane = farPlane_;
    s.projX = projX_;
    s.projY = projY_;
    const bool city = framing_ == Framing::Lot || framing_ == Framing::Neighborhood;
    // Occlusion : rayon adapté à l'échelle (ville vue de haut : plus large) ; halo : soleil, lampes, reflets.
    // (Un rayon plus large au terrain a été essayé : il dessinait des stries verticales sur les grands murs vus en biais.)
    s.aoStrength = graphics_.ambientOcclusion ? 0.8f : 0.0f;  // franche : coins, pied des murs, dessous des objets (relief)
    s.aoRadius = framing_ == Framing::Neighborhood ? 2.5f : 0.45f;
    // Terrain : rayon presque constant (au plus ~0,6 m) ; trop grand au loin, il tachait les façades de bandes sombres.
    s.aoGrowth = framing_ == Framing::Neighborhood ? 4.0f : 1.4f;
    // Ombres de contact : au terrain, au créateur et au menu (pas la ville vue de haut), soleil (ou lune) levé.
    const glm::vec3 toSun = -glm::normalize(glm::vec3(uniforms_.keyDirection));
    if (graphics_.shadows && graphics_.ambientOcclusion && framing_ != Framing::Neighborhood && toSun.y > 0.05f) {
        const glm::vec3 r = glm::normalize(cameraRight_), u = glm::normalize(cameraUp_), f = glm::normalize(cameraForward_);
        s.sunView = glm::normalize(glm::vec3(glm::dot(toSun, r), glm::dot(toSun, u), -glm::dot(toSun, f)));
        s.contactShadow = 0.55f;
    }
    s.bloom = 0.0f;  // aucun effet de couleur (choix du joueur) : pas de halo
    s.bloomThreshold = city ? 0.95f : 1.0f;
    s.autoExposure = false;  // exposition fixe : l'image telle que la scène est éclairée
    // Terrain et ville : soleil physique + lumière du ciel (phase 1 du plan) : exposition ramenée pour que la somme d'un
    // plein jour tienne sans tout blanchir.
    s.exposure = city ? 0.72f : 1.0f;
    s.taa = graphics_.taa;
    // Flou de mouvement : quand la caméra bouge (pas au menu ni au créateur, où elle tourne doucement autour du personnage).
    s.motionBlur = graphics_.motionBlur && city ? 0.5f : 0.0f;
    s.taaReset = historyReset_;
    s.reproject = reproject_;
    // Terrain (phase 2 du plan) : léger flou au loin, la zone regardée nette sur une large profondeur (effet de
    // maquette discret, profondeur de la scène).
    if (graphics_.depthOfField && framing_ == Framing::Lot) {
        s.dofFocus = focusDistance3D_;
        s.dofRange = focusDistance3D_ * (photoMode_ ? 0.3f : 0.55f);
        s.dofStrength = photoMode_ ? 0.8f : 0.4f;  // mode photo : arrière-plan plus flou (portrait)
    }
    // Créateur et menu : le personnage net, la loge floue derrière lui (comme une photo de portrait).
    if (graphics_.depthOfField && (framing_ == Framing::Creator || framing_ == Framing::Menu)) {
        s.dofFocus = focusDistance3D_;
        s.dofRange = 0.6f + focusDistance3D_ * 0.08f;
        s.dofStrength = 0.85f;
    }

    return s;
}

std::optional<SkyPass::State> Stage3D::sky() const {
    if (!sky_ || (framing_ != Framing::Lot && framing_ != Framing::Neighborhood)) return std::nullopt;
    SkyPass::State state = *sky_;
    state.right = glm::vec4(cameraRight_, time_);
    state.up = glm::vec4(cameraUp_, sky_->up.w);
    state.forward = glm::vec4(cameraForward_, sky_->forward.w);
    return state;
}

void Stage3D::update(float timeSeconds, VkExtent2D extent) {
    // Transition douce vers le cadrage demandé (plan large <-> gros plan sur le visage).
    const float dt = std::clamp(timeSeconds - time_, 0.0f, 0.1f);
    const float blend = 1.0f - std::exp(-dt * 7.0f);
    focusHeight_ += (targetFocusHeight_ - focusHeight_) * blend;
    focusDistance_ += (targetFocusDistance_ - focusDistance_) * blend;
    time_ = timeSeconds;
    glm::vec3 eye;
    glm::vec3 target;
    float fov = kVerticalFov;
    if (framing_ == Framing::Lot && lotCamera_ == LotCamera::Follow) {
        // Derrière l'épaule : la caméra tourne autour de la tête du personnage, recule jusqu'au premier mur au plus,
        // et suit ses déplacements en douceur.
        const float distance = std::min(followDistance_, std::max(0.6f, followMax_));
        const glm::vec3 look = followPoint_ + glm::vec3(0.0f, 0.1f, 0.0f);
        const glm::vec3 wanted = look + glm::vec3(std::sin(lotYaw_) * std::cos(followPitch_), std::sin(followPitch_),
                                                  std::cos(lotYaw_) * std::cos(followPitch_)) * distance;
        const float follow = followReady_ ? 1.0f - std::exp(-dt * 9.0f) : 1.0f;
        followEye_ += (wanted - followEye_) * follow;
        followLook_ += (look - followLook_) * follow;
        followReady_ = true;
        eye = followEye_;
        target = followLook_;
        fov = 52.0f;
    } else if (framing_ == Framing::Lot) {
        // Terrain : vue plongeante qui tourne autour du centre (clic droit glissé) et se rapproche (molette).
        // Isométrique : inclinaison fixe et quarts de tour amortis.
        if (lotCamera_ == LotCamera::Iso) {
            float delta = std::remainder(isoYaw_ - lotYaw_, glm::two_pi<float>());
            lotYaw_ += delta * (1.0f - std::exp(-dt * 10.0f));
        }
        const float kPitch = lotCamera_ == LotCamera::Iso ? kIsoPitch : lotPitch_;
        const float distance = lotSize_ * 2.1f * lotZoom_;
        lotHeight_ += (lotHeightGoal_ - lotHeight_) * (1.0f - std::exp(-dt * 8.0f));  // changement d'étage en douceur
        if (rideFocus_) {  // en voiture : la vue suit la voiture, sans limite autour du terrain
            lotPan_ += (*rideFocus_ - lotCenter_ - lotPan_) * (1.0f - std::exp(-dt * 6.0f));
        } else if (lotFollow_) {  // caméra verrouillée sur le personnage choisi : elle le suit en douceur
            const float limit = lotPanLimit();
            const glm::vec2 wanted = glm::clamp(lotFollowPoint_ - lotCenter_, glm::vec2(-limit), glm::vec2(limit));
            lotPan_ += (wanted - lotPan_) * (1.0f - std::exp(-dt * 6.0f));
        } else if (glide_) {  // glissement vers un personnage : environ une demi-seconde
            const float step = 1.0f - std::exp(-dt * 7.0f);
            lotPan_ += (glide_->pan - lotPan_) * step;
            if (glm::distance(lotPan_, glide_->pan) < 0.01f) glide_.reset();
        }
        target = {lotCenter_.x + lotPan_.x, lotHeight_, lotCenter_.y + lotPan_.y};
        eye = target + glm::vec3(std::sin(lotYaw_) * std::cos(kPitch), std::sin(kPitch), std::cos(lotYaw_) * std::cos(kPitch)) * distance;
        fov = 34.0f;
        followReady_ = false;
    } else if (framing_ == Framing::Neighborhood) {
        // Plan isométrique fixe : plongée à 50°, quart de tour léger pour donner du relief aux maisons.
        const auto camera = neighborhood_ ? neighborhood_->neighborhood().camera : world::Neighborhood::Camera{};
        const float pitch = glm::radians(camera.pitch);
        const float yaw = glm::radians(camera.yaw);
        target = {camera.target.x, 0.0f, camera.target.y};
        eye = target + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * camera.distance;
        fov = 34.0f;
    } else if (framing_ == Framing::Menu) {
        // Le personnage pose (figé) ; la caméra tourne doucement autour de lui.
        const float sway = glm::radians(std::sin(timeSeconds * 0.15f) * 12.0f);
        // Une famille entière : la caméra recule pour cadrer tout le monde.
        const float people = static_cast<float>(std::max<size_t>(group_.size(), 1));
        const float distance = kCameraDistance * (1.0f + 0.16f * (people - 1.0f));
        eye = {std::sin(sway) * distance, kCameraHeight, std::cos(sway) * distance};
        target = {0.0f, kLookAtHeight, 0.0f};
    } else {
        // Créateur : caméra fixe plus proche, décalée pour laisser la place aux panneaux de droite.
        const float offset = 0.12f * focusDistance_ / 6.2f;  // personnage au centre de l'écran, panneaux autour
        eye = {offset, focusHeight_ + 0.25f * focusDistance_ / 6.2f, focusDistance_};
        target = {offset, focusHeight_, 0.0f};
    }
    const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(std::max(extent.height, 1u));
    fov = std::clamp(fov * fovScale_, 10.0f, 80.0f);
    // Plan proche adapté au cadrage : vue de la ville de loin, précision de profondeur suffisante pour
    // les sols superposés (sable, routes, trottoirs à quelques centimètres les uns des autres).
    const float nearPlane = framing_ == Framing::Neighborhood ? 20.0f : framing_ == Framing::Lot ? 0.5f : 0.1f;
    glm::mat4 projection = glm::perspective(glm::radians(fov), aspect, nearPlane, 1200.0f);
    projection[1][1] *= -1.0f;  // Vulkan : l'axe Y de l'écran pointe vers le bas
    // Reprojection de l'historique sans le décalage : l'image cumulée représente l'image nette, non décalée ; y
    // inclure le décalage la ferait rééchantillonner d'une fraction de pixel à chaque image (flou cumulé).
    const glm::mat4 steadyViewProj = projection * view;
    reproject_ = previousViewProj_ * glm::inverse(steadyViewProj);
    previousViewProj_ = steadyViewProj;
    // Anti-crénelage temporel : décalage d'une fraction de pixel à chaque image (suite de Halton 2, 3 sur 8 images).
    {
        auto halton = [](uint32_t index, uint32_t base) {
            float f = 1.0f, r = 0.0f;
            for (uint32_t i = index; i > 0; i /= base) {
                f /= static_cast<float>(base);
                r += f * static_cast<float>(i % base);
            }
            return r;
        };
        const VkExtent2D pixels = renderExtent_.width > 0 ? renderExtent_ : extent;  // pixels de la scène calculée
        const uint32_t k = (jitterFrame_++ % 8u) + 1u;
        const float amount = graphics_.taa ? 1.0f : 0.0f;  // FXAA : image fixe, sans décalage
        projection[2][0] += amount * (halton(k, 2) - 0.5f) * 2.0f / static_cast<float>(std::max(pixels.width, 1u));
        projection[2][1] += amount * (halton(k, 3) - 0.5f) * 2.0f / static_cast<float>(std::max(pixels.height, 1u));
    }
    uniforms_.viewProj = projection * view;
    historyReset_ = framing_ != lastFraming_;  // nouveau cadrage : on repart sans historique
    lastFraming_ = framing_;
    focusDistance3D_ = glm::length(target - eye);
    nearPlane_ = nearPlane;
    farPlane_ = 1200.0f;
    projX_ = projection[0][0];
    projY_ = projection[1][1];
    {   // Repère de la caméra pour le ciel : chaque pixel retrouve la direction qu'il regarde.
        const glm::vec3 forward = glm::normalize(target - eye);
        const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
        const float tanY = std::tan(glm::radians(fov) * 0.5f);
        cameraForward_ = forward;
        cameraRight_ = right * tanY * aspect;
        cameraUp_ = glm::cross(right, forward) * tanY;
    }
    // Luminosité : intensité des lumières de la scène (personnages et décor éclairés).
    // La météo ne colore que le terrain (vie, construction) : menus et créateur gardent la lumière du studio.
    const bool weathered = framing_ == Framing::Lot;
    const glm::vec3 sun = weathered ? atmosphere_.sun : glm::vec3(1.0f);
    const glm::vec3 sky = weathered ? atmosphere_.ambient : glm::vec3(1.0f);
    // Lumière principale : course du soleil (et de la lune la nuit) sur le terrain, direction fixe du studio ailleurs.
    uniforms_.keyDirection = weathered && glm::length(atmosphere_.lightDirection) > 0.01f
                                 ? glm::vec4(-glm::normalize(atmosphere_.lightDirection), 0.0f)
                                 : glm::vec4(glm::normalize(glm::vec3(-2.0f, -3.0f, -4.0f)), 0.0f);
    uniforms_.keyColor = glm::vec4(glm::vec3(1.08f, 0.98f, 0.88f) * sun * brightness_, 1.0f);
    uniforms_.fillColor = glm::vec4(glm::vec3(0.11f, 0.105f, 0.10f) * sky * brightness_, 1.0f);
    uniforms_.ambient = glm::vec4(glm::vec3(0.125f, 0.12f, 0.115f) * sky * brightness_, 1.0f);
    uniforms_.decorLight = glm::vec4((weathered ? atmosphere_.decor : glm::vec3(1.0f)) * brightness_, 1.0f);
    // Lampes : les plus proches du point regardé si elles sont trop nombreuses (la caméra est souvent haute et loin :
    // les plus proches d'elle seraient hors de l'image).
    std::vector<PointLight> lights = weathered ? pointLights_ : std::vector<PointLight>{};
    if (lights.size() > static_cast<size_t>(SceneUniforms::kMaxLights)) {
        std::ranges::sort(lights, {}, [&](const PointLight& l) { return glm::distance(l.position, target); });
        lights.resize(SceneUniforms::kMaxLights);
    }
    // Horloge du décor animé (feuillages au vent) : secondes depuis le lancement, bouclées toutes les heures.
    static const auto start = std::chrono::steady_clock::now();
    const float clock = std::fmod(std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count(), 3600.0f);
    uniforms_.lightCount = glm::vec4(static_cast<float>(lights.size()), clock, weathered ? atmosphere_.wetness : 0.0f,
                                     weathered ? atmosphere_.rain : 0.0f);
    for (size_t i = 0; i < lights.size(); ++i) {
        uniforms_.lightPosition[i] = glm::vec4(lights[i].position, lights[i].radius);
        uniforms_.lightColor[i] = glm::vec4(lights[i].color * brightness_, 1.0f);
    }
    viewProj_ = uniforms_.viewProj;
    extent_ = extent;
    uniforms_.cameraPosition = glm::vec4(eye, 1.0f);
    computeShadows(eye, fov, aspect);
    computeLightAndLamps();
    // Brouillard de distance (ville) : la couleur de l'horizon du ciel gagne au loin.
    if (sky_ && (framing_ == Framing::Lot || framing_ == Framing::Neighborhood)) {
        // Léger (retour du joueur : un voile épais rendait l'image plate, « dessinée ») : ~5 % à 150 m sur un terrain.
        const float density = framing_ == Framing::Neighborhood ? 0.0007f : 0.0013f;
        glm::vec3 color = glm::vec3(sky_->horizon) * 0.95f + glm::vec3(sky_->top) * 0.05f;
        // Brume du matin : air laiteux, plus épais ; harmattan : poussière ocre en suspension.
        const float bright = std::max(glm::dot(color, glm::vec3(0.3333f)), 0.05f);
        color = glm::mix(color, glm::vec3(bright * 1.08f), atmosphere_.mist * 0.7f);
        color = glm::mix(color, glm::vec3(0.86f, 0.70f, 0.50f) * bright * 1.1f, atmosphere_.dust * 0.35f);
        const float thick = 1.0f + atmosphere_.mist * 2.0f + atmosphere_.dust * 0.6f;
        uniforms_.fog = glm::vec4(color, density * thick);
    } else {
        uniforms_.fog = glm::vec4(0.0f);
    }
    if (room_ && (framing_ == Framing::Creator || framing_ == Framing::Menu)) room_->update(0.0f);
    if (character_) {
        character_->update(0.0f);  // créateur : pose fixe, le personnage ne bouge pas sur l'estrade
    } else if (!group_.empty()) {
        for (cas::CharacterAssembly* member : group_) member->update(0.0f);  // poses figées
    } else {
        hero_->update(0.0f);  // pose figée, comme dans le créateur
    }
}

void Stage3D::requestPortrait(std::filesystem::path file, float eyeHeight, float frameHeight) {
    portraitRequest_ = PortraitRequest{std::move(file), eyeHeight, frameHeight};
}

std::optional<std::filesystem::path> Stage3D::takeFinishedPortrait() {
    return std::exchange(portraitDone_, std::nullopt);
}

void Stage3D::renderPendingPortrait() {
    if (!portraitRequest_ || !character_) return;
    const PortraitRequest request = *std::exchange(portraitRequest_, std::nullopt);
    constexpr uint32_t kSize = 256;
    Renderer& renderer = scene_.renderer();
    if (!portraitTarget_) {
        portraitTarget_ = std::make_unique<OffscreenTarget>(renderer.device(), renderer.colorFormat(),
                                                            Renderer::depthFormat(), kSize, kSize);
    }
    // Trois quarts, légèrement en plongée : le visage se lit bien sur une petite vignette.
    // Presque de face (léger quart) pour que les franges ne masquent pas le visage ; marge au-dessus du crâne.
    const float yaw = glm::radians(10.0f);
    const float frame = request.frameHeight * 1.15f;
    const float distance = frame * 0.5f / std::tan(glm::radians(kVerticalFov * 0.5f));
    const glm::vec3 target{0.0f, request.eyeHeight - frame * 0.10f, 0.0f};
    const glm::vec3 eye = target + glm::vec3(std::sin(yaw) * distance, frame * 0.04f, std::cos(yaw) * distance);
    glm::mat4 projection = glm::perspective(glm::radians(kVerticalFov), 1.0f, 0.05f, 20.0f);
    projection[1][1] *= -1.0f;
    SceneUniforms uniforms = uniforms_;
    uniforms.viewProj = projection * glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    uniforms.cameraPosition = glm::vec4(eye, 1.0f);
    const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, Stage3D::kStageTop, 0.0f)),
                                       glm::vec3(character_->scale()));
    try {
        const auto rgba = portraitTarget_->render(
            [&](VkCommandBuffer cmd) {
                // Les uniformes de la frame sont réécrits ensuite par la passe principale :
                // le rendu hors écran est terminé (soumission bloquante) avant qu'elle ne s'exécute.
                scene_.beginFrame(cmd, uniforms);
                for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline,
                                         SceneRenderer::Phase::Transparent}) {
                    scene_.bindMesh(cmd, phase);
                    character_->draw(cmd, model, phase);
                }
            },
            VkClearColorValue{{0.0f, 0.0f, 0.0f, 0.0f}});
        OffscreenTarget::writePng(request.file, rgba, kSize, kSize);
        portraitDone_ = request.file;
    } catch (const std::exception& e) {
        AFL_WARN("Portrait impossible ({}) : {}", request.file.string(), e.what());
    }
}

bool Stage3D::renderHeadshot(cas::CharacterAssembly& character, const std::filesystem::path& file, glm::vec3 head) {
    constexpr uint32_t kSize = 256;
    Renderer& renderer = scene_.renderer();
    if (!portraitTarget_) {
        portraitTarget_ = std::make_unique<OffscreenTarget>(renderer.device(), renderer.colorFormat(),
                                                            Renderer::depthFormat(), kSize, kSize);
    }
    // Même cadrage que les membres de la famille (yeux un peu au-dessus de l'articulation de la tête, cadre selon la
    // taille, déduite de la hauteur de la tête debout) ; la tête est ramenée au centre (assis, penché...).
    const float eyeY = head.y + 0.09f;
    const float frame = (0.17f + 0.15f * std::max(eyeY, 0.6f) / 0.93f) * 1.15f;
    const float yaw = glm::radians(10.0f);
    const float distance = frame * 0.5f / std::tan(glm::radians(kVerticalFov * 0.5f));
    const glm::vec3 target{0.0f, kStageTop + eyeY - frame * 0.10f, 0.0f};
    const glm::vec3 eye = target + glm::vec3(std::sin(yaw) * distance, frame * 0.04f, std::cos(yaw) * distance);
    glm::mat4 projection = glm::perspective(glm::radians(kVerticalFov), 1.0f, 0.05f, 20.0f);
    projection[1][1] *= -1.0f;
    SceneUniforms uniforms = uniforms_;
    uniforms.viewProj = projection * glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    uniforms.cameraPosition = glm::vec4(eye, 1.0f);
    const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(-head.x, kStageTop, -head.z)),
                                       glm::vec3(character.scale()));
    try {
        const auto rgba = portraitTarget_->render(
            [&](VkCommandBuffer cmd) {
                scene_.beginFrame(cmd, uniforms);
                for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline,
                                         SceneRenderer::Phase::Transparent}) {
                    scene_.bindMesh(cmd, phase);
                    character.draw(cmd, model, phase);
                }
            },
            VkClearColorValue{{0.0f, 0.0f, 0.0f, 0.0f}});
        OffscreenTarget::writePng(file, rgba, kSize, kSize);
        return true;
    } catch (const std::exception& e) {
        AFL_WARN("Portrait impossible ({}) : {}", file.string(), e.what());
        return false;
    }
}

bool Stage3D::renderObject(SkinnedModel& object, const std::filesystem::path& file, const std::vector<SkinnedModel*>& extras) {
    constexpr uint32_t kSize = 256;
    Renderer& renderer = scene_.renderer();
    if (!portraitTarget_) {
        portraitTarget_ = std::make_unique<OffscreenTarget>(renderer.device(), renderer.colorFormat(),
                                                            Renderer::depthFormat(), kSize, kSize);
    }
    // Boîte englobante ramenée au centre de l'image ; recul pour que la sphère qui l'entoure tienne dans le cadre.
    const glm::vec3 lo = object.boundsMin();
    const glm::vec3 hi = object.boundsMax();
    const glm::vec3 center = (lo + hi) * 0.5f;
    const float radius = std::max(0.05f, glm::length(hi - lo) * 0.5f);
    const float distance = radius / std::sin(glm::radians(kVerticalFov * 0.5f)) * 1.02f;
    const float yaw = glm::radians(32.0f);
    const float pitch = glm::radians(24.0f);
    const glm::vec3 target{0.0f, kStageTop + (center.y - lo.y), 0.0f};
    const glm::vec3 eye = target + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * distance;
    glm::mat4 projection = glm::perspective(glm::radians(kVerticalFov), 1.0f, 0.05f, distance + radius * 2.0f + 1.0f);
    projection[1][1] *= -1.0f;
    SceneUniforms uniforms = uniforms_;
    uniforms.viewProj = projection * glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    uniforms.cameraPosition = glm::vec4(eye, 1.0f);
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(-center.x, kStageTop - lo.y, -center.z));
    try {
        const auto rgba = portraitTarget_->render(
            [&](VkCommandBuffer cmd) {
                scene_.beginFrame(cmd, uniforms);
                for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Transparent}) {
                    scene_.bindMesh(cmd, phase);
                    object.draw(cmd, model, phase);
                    for (SkinnedModel* extra : extras) extra->draw(cmd, model, phase);
                }
            },
            VkClearColorValue{{0.0f, 0.0f, 0.0f, 0.0f}});
        OffscreenTarget::writePng(file, rgba, kSize, kSize);
        return true;
    } catch (const std::exception& e) {
        AFL_WARN("Vignette impossible ({}) : {}", file.string(), e.what());
        return false;
    }
}

void Stage3D::renderPoster(cas::CharacterAssembly& character, const std::filesystem::path& file, uint32_t width,
                           uint32_t height, float heightM, float elevationDeg) {
    Renderer& renderer = scene_.renderer();
    OffscreenTarget target(renderer.device(), renderer.colorFormat(), Renderer::depthFormat(), width, height);
    // En pied, presque de face (léger quart), un peu en contre-plongée : le personnage remplit l'affiche.
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const float frame = heightM * 1.12f;
    const float distance = frame * 0.5f / std::tan(glm::radians(kVerticalFov * 0.5f));
    const float yaw = glm::radians(14.0f);
    const glm::vec3 look{0.0f, kStageTop + heightM * 0.5f, 0.0f};
    const float pitch = glm::radians(elevationDeg);
    const glm::vec3 eye = look + glm::vec3(std::sin(yaw) * std::cos(pitch) * distance,
                                           -heightM * 0.04f + std::sin(pitch) * distance, std::cos(yaw) * std::cos(pitch) * distance);
    glm::mat4 projection = glm::perspective(glm::radians(kVerticalFov), aspect, 0.05f, 30.0f);
    projection[1][1] *= -1.0f;
    SceneUniforms uniforms = uniforms_;
    uniforms.viewProj = projection * glm::lookAt(eye, look, glm::vec3(0.0f, 1.0f, 0.0f));
    uniforms.cameraPosition = glm::vec4(eye, 1.0f);
    const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, kStageTop, 0.0f)), glm::vec3(character.scale()));
    const auto rgba = target.render(
        [&](VkCommandBuffer cmd) {
            scene_.beginFrame(cmd, uniforms);
            for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline, SceneRenderer::Phase::Transparent}) {
                scene_.bindMesh(cmd, phase);
                character.draw(cmd, model, phase);
            }
        },
        VkClearColorValue{{0.0f, 0.0f, 0.0f, 0.0f}});
    OffscreenTarget::writePng(file, rgba, width, height);
}

void Stage3D::renderCloseup(cas::CharacterAssembly& character, const std::vector<std::pair<const SkinnedModel*, glm::mat4>>& objects,
                            const std::filesystem::path& file, glm::vec3 focus, float frame, float yawDeg, float pitchDeg, uint32_t size) {
    Renderer& renderer = scene_.renderer();
    OffscreenTarget target(renderer.device(), renderer.colorFormat(), Renderer::depthFormat(), size, size);
    const glm::mat4 feet = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, kStageTop, 0.0f));  // repère du personnage (m)
    const glm::vec3 look = glm::vec3(feet * glm::vec4(focus, 1.0f));
    const float distance = frame * 0.5f / std::tan(glm::radians(kVerticalFov * 0.5f));
    const float yaw = glm::radians(yawDeg);
    const float pitch = glm::radians(pitchDeg);
    const glm::vec3 eye = look + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * distance;
    glm::mat4 projection = glm::perspective(glm::radians(kVerticalFov), 1.0f, 0.02f, 20.0f);
    projection[1][1] *= -1.0f;
    SceneUniforms uniforms = uniforms_;
    uniforms.viewProj = projection * glm::lookAt(eye, look, glm::vec3(0.0f, 1.0f, 0.0f));
    uniforms.cameraPosition = glm::vec4(eye, 1.0f);
    const glm::mat4 body = glm::scale(feet, glm::vec3(character.scale()));
    const auto rgba = target.render(
        [&](VkCommandBuffer cmd) {
            scene_.beginFrame(cmd, uniforms);
            for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline, SceneRenderer::Phase::Transparent}) {
                scene_.bindMesh(cmd, phase);
                character.draw(cmd, body, phase);
                for (const auto& [model, transform] : objects) {
                    if (model) model->draw(cmd, feet * transform, phase);
                }
            }
        },
        VkClearColorValue{{0.93f, 0.9f, 0.86f, 1.0f}});
    OffscreenTarget::writePng(file, rgba, size, size);
}

void Stage3D::setLotCameraMode(LotCamera mode) {
    if (mode == lotCamera_) return;
    if (mode == LotCamera::Iso) {
        // Quart de tour le plus proche de l'orientation actuelle (45°, 135°...).
        const float quarter = glm::half_pi<float>();
        isoYaw_ = std::round((lotYaw_ - quarter * 0.5f) / quarter) * quarter + quarter * 0.5f;
        isoDrag_ = 0.0f;
    }
    followReady_ = false;  // la caméra qui suit part de sa position voulue, sans glisser depuis la vue d'ensemble
    lotCamera_ = mode;
}

void Stage3D::orbitLot(float radians) {
    glide_.reset();  // le joueur reprend la main
    if (lotCamera_ != LotCamera::Iso) {
        lotYaw_ += radians;
        return;
    }
    // Isométrique : le glissé tourne d'un quart de tour dès qu'il est assez franc.
    isoDrag_ += radians;
    if (std::abs(isoDrag_) > 0.35f) {
        turnIso(isoDrag_ > 0.0f ? 1 : -1);
        isoDrag_ = 0.0f;
    }
}

void Stage3D::turnIso(int quarters) {
    isoYaw_ += static_cast<float>(quarters) * glm::half_pi<float>();
}

void Stage3D::tiltLot(float radians) {
    glide_.reset();
    if (lotCamera_ == LotCamera::Iso) return;  // inclinaison fixe
    if (lotCamera_ == LotCamera::Follow) {
        followPitch_ = std::clamp(followPitch_ + radians, glm::radians(-5.0f), glm::radians(60.0f));
        return;
    }
    lotPitch_ = std::clamp(lotPitch_ + radians, glm::radians(18.0f), glm::radians(85.0f));
}

void Stage3D::glideLotTo(glm::vec2 point) {
    if (lotCamera_ == LotCamera::Follow) return;  // la caméra suit déjà le personnage choisi
    const float limit = lotPanLimit();
    // Seulement centrer : le zoom, l'angle et l'inclinaison restent ceux du joueur.
    glide_ = Glide{glm::clamp(point - lotCenter_, glm::vec2(-limit), glm::vec2(limit))};
}

void Stage3D::panLot(float right, float forward) {
    if (lotCamera_ == LotCamera::Follow) return;  // la caméra suit le personnage
    glide_.reset();  // le joueur reprend la main
    lotFollow_ = false;  // il déplace la caméra : elle ne suit plus le personnage
    // Repère de la caméra projeté au sol : « devant » s'éloigne de la caméra, « droite » à sa droite.
    const glm::vec2 ahead{-std::sin(lotYaw_), -std::cos(lotYaw_)};
    const glm::vec2 side{std::cos(lotYaw_), -std::sin(lotYaw_)};
    const float distance = lotSize_ * 2.1f * lotZoom_;
    lotPan_ += (side * right + ahead * forward) * distance;
    // On reste autour du terrain (un peu de marge pour voir la rue et les voisins).
    const float limit = lotPanLimit();
    lotPan_ = glm::clamp(lotPan_, glm::vec2(-limit), glm::vec2(limit));
}

void Stage3D::zoomLot(float steps) {
    glide_.reset();
    if (lotCamera_ == LotCamera::Follow) {
        followDistance_ = std::clamp(followDistance_ * std::pow(0.88f, steps), 1.2f, 8.0f);
        return;
    }
    lotZoom_ = std::clamp(lotZoom_ * std::pow(0.88f, steps), minLotZoom(), 1.8f);
}

std::pair<glm::vec3, glm::vec3> Stage3D::pickRay(float pixelX, float pixelY) const {
    const glm::vec2 ndc{pixelX / static_cast<float>(extent_.width) * 2.0f - 1.0f,
                        pixelY / static_cast<float>(extent_.height) * 2.0f - 1.0f};
    const glm::mat4 inverse = glm::inverse(viewProj_);
    glm::vec4 nearPoint = inverse * glm::vec4(ndc, 0.0f, 1.0f);
    glm::vec4 farPoint = inverse * glm::vec4(ndc, 1.0f, 1.0f);
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;
    return {glm::vec3(nearPoint), glm::normalize(glm::vec3(farPoint - nearPoint))};
}

std::optional<glm::vec2> Stage3D::pickGround(float pixelX, float pixelY, float height) const {
    const glm::vec2 ndc{pixelX / static_cast<float>(extent_.width) * 2.0f - 1.0f,
                        pixelY / static_cast<float>(extent_.height) * 2.0f - 1.0f};
    const glm::mat4 inverse = glm::inverse(viewProj_);
    glm::vec4 nearPoint = inverse * glm::vec4(ndc, 0.0f, 1.0f);
    glm::vec4 farPoint = inverse * glm::vec4(ndc, 1.0f, 1.0f);
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;
    const glm::vec3 dir = glm::vec3(farPoint - nearPoint);
    if (std::abs(dir.y) < 1e-6f) return std::nullopt;
    const float t = (height - nearPoint.y) / dir.y;  // plan du sol (y = height)
    if (t < 0.0f) return std::nullopt;
    const glm::vec3 hit = glm::vec3(nearPoint) + dir * t;
    return glm::vec2(hit.x, hit.z);
}

std::vector<glm::vec4> Stage3D::censorRects() const {
    std::vector<glm::vec4> out;
    if (framing_ != Framing::Lot) return out;
    // Chaque zone : points du corps (monde) grossis d'un rayon, projetés à l'écran ; leur rectangle englobant.
    constexpr float kRadius = 0.18f;
    for (const auto& points : censors_) {
        glm::vec2 lo(std::numeric_limits<float>::max());
        glm::vec2 hi(std::numeric_limits<float>::lowest());
        bool any = false;
        for (const glm::vec3& p : points) {
            for (const glm::vec3 d : {glm::vec3(kRadius, 0, 0), glm::vec3(-kRadius, 0, 0), glm::vec3(0, kRadius, 0),
                                      glm::vec3(0, -kRadius, 0), glm::vec3(0, 0, kRadius), glm::vec3(0, 0, -kRadius)}) {
                if (const auto s = project(p + d)) {
                    lo = glm::min(lo, *s);
                    hi = glm::max(hi, *s);
                    any = true;
                }
            }
        }
        if (any) out.emplace_back(lo.x, lo.y, hi.x, hi.y);
    }
    return out;
}

std::optional<glm::vec2> Stage3D::project(const glm::vec3& world) const {
    const glm::vec4 clip = viewProj_ * glm::vec4(world, 1.0f);
    if (clip.w <= 0.0f) return std::nullopt;
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    return glm::vec2((ndc.x + 1.0f) * 0.5f * static_cast<float>(extent_.width),
                     (ndc.y + 1.0f) * 0.5f * static_cast<float>(extent_.height));
}

void Stage3D::draw(VkCommandBuffer cmd) {
    scene_.beginFrame(cmd, uniforms_);
    scene_.setViewFrustum(Frustum(uniforms_.viewProj));   // hors champ : pas dessiné (lieux, décors, personnages)
    drawContent(cmd);
    scene_.setViewFrustum(std::nullopt);
}

void Stage3D::drawShadows(VkCommandBuffer cmd) {
    if (uniforms_.shadowSplits.w <= 0.0f) return;
    inShadow_ = true;
    scene_.renderShadows(cmd, uniforms_, lightViewProj_, [&] { drawContent(cmd); });
    inShadow_ = false;
    if (pointShadowCount_ > 0) {  // lampes : le terrain seulement (la ville est hors de leur portée)
        scene_.renderPointShadows(cmd, uniforms_, pointViewProj_, pointShadowCount_, [&] {
            lotOnly_ = true;
            drawContent(cmd);
            lotOnly_ = false;
        });
    }
}

namespace {

// Lumière du ciel en harmoniques sphériques d'ordre 2 : le ciel de l'heure (dégradé horizon -> zénith, halo autour du
// soleil) et le sol (sa couleur, éclairé par le soleil et le ciel) intégrés sur toute la sphère, puis convolués par le
// cosinus et divisés par pi (coefficients prêts : couleur reçue par une face = albedo × somme, shadow.glsl
// skyIrradiance). Directions fixes réparties sur la sphère (spirale de Fibonacci).
void skyHarmonics(const SkyPass::State& sky, const glm::vec3& sunColor, const glm::vec3& groundColor, float strength,
                  glm::vec4 (&out)[9]) {
    constexpr int kSamples = 384;
    const glm::vec3 top(sky.top);
    const glm::vec3 horizon(sky.horizon);
    const glm::vec3 sunDir = glm::length(glm::vec3(sky.sun)) > 0.0f ? glm::normalize(glm::vec3(sky.sun)) : glm::vec3(0, 1, 0);
    const float sunUp = std::max(sunDir.y, 0.0f);
    // Ce que renvoie le sol : sa couleur sous le soleil (selon sa hauteur) et sous le ciel.
    const glm::vec3 skyAverage = glm::mix(horizon, top, 0.5f);
    const glm::vec3 groundRadiance = groundColor * (sunColor * sunUp * 0.35f + skyAverage * 0.5f);
    glm::vec3 c[9]{};
    const float golden = 3.14159265f * (3.0f - std::sqrt(5.0f));
    for (int i = 0; i < kSamples; ++i) {
        const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / kSamples;
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float a = golden * static_cast<float>(i);
        const glm::vec3 d(r * std::cos(a), y, r * std::sin(a));
        glm::vec3 radiance;
        if (d.y >= 0.0f) {
            radiance = glm::mix(horizon, top, std::sqrt(d.y));
            // Halo du soleil : le ciel est plus lumineux de son côté (ombres plus claires face au soleil).
            radiance += horizon * 0.6f * std::pow(std::max(glm::dot(d, sunDir), 0.0f), 6.0f) * (0.3f + 0.7f * sunUp);
        } else {
            radiance = glm::mix(groundRadiance, horizon * 0.5f, std::exp(d.y * 8.0f));  // l'horizon se fond dans le sol
        }
        const float basis[9] = {0.282095f, 0.488603f * d.y, 0.488603f * d.z, 0.488603f * d.x, 1.092548f * d.x * d.y,
                                1.092548f * d.y * d.z, 0.315392f * (3.0f * d.z * d.z - 1.0f), 1.092548f * d.x * d.z,
                                0.546274f * (d.x * d.x - d.y * d.y)};
        // Teinte du ciel adoucie (60 %) : la lumière garde sa direction, sans voile rose au couchant ni bleu la nuit ;
        // plancher neutre : la nuit reste lisible.
        const float luminance = glm::dot(radiance, glm::vec3(0.2126f, 0.7152f, 0.0722f));
        radiance = glm::mix(glm::vec3(luminance), radiance, 0.4f) + glm::vec3(0.035f, 0.034f, 0.032f);
        for (int k = 0; k < 9; ++k) c[k] += radiance * basis[k];
    }
    // Monte-Carlo (4 pi / N), convolution du cosinus divisée par pi : bande 0 × 1, bande 1 × 2/3, bande 2 × 1/4.
    const float weight = 4.0f * 3.14159265f / kSamples * strength;
    const float band[9] = {1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f};
    for (int k = 0; k < 9; ++k) out[k] = glm::vec4(c[k] * weight * band[k], 0.0f);
    out[0].w = 1.0f;  // fournie
}

} // namespace

void Stage3D::computeLightAndLamps() {
    const bool city = sky_ && (framing_ == Framing::Lot || framing_ == Framing::Neighborhood);
    for (auto& k : uniforms_.skyIrradiance) k = glm::vec4(0.0f);
    if (city) {
        // Lumière du ciel : la couleur du ciel de l'heure (entre l'horizon et le zénith), ramenée à une teinte.
        const glm::vec3 skyColor = glm::mix(glm::vec3(sky_->horizon), glm::vec3(sky_->top), 0.6f);
        const float l = std::max(glm::dot(skyColor, glm::vec3(0.3333f)), 0.05f);
        uniforms_.skyLight = glm::vec4(glm::clamp(skyColor / l, glm::vec3(0.6f), glm::vec3(1.5f)), 0.3f);  // lumière du ciel discrète : les blancs restent blancs
        const glm::vec3 ground = glm::length(atmosphere_.groundColor) > 0.0f ? atmosphere_.groundColor
                                                                              : glm::vec3(0.30f, 0.48f, 0.20f);  // pelouse
        uniforms_.groundLight = glm::vec4(ground, 2.5f);
        // Lumière du ciel (phase 1 du plan : docs/plan-beau-jeu.md) : force réglée pour un rapport soleil / ciel de plein
        // jour (ombres lisibles, jamais bouchées) ; la nuit, le ciel sombre éclaire peu et les lampes prennent le relais.
        skyHarmonics(*sky_, glm::vec3(uniforms_.keyColor), ground, kSkyLightStrength * brightness_, uniforms_.skyIrradiance);
    } else {
        uniforms_.skyLight = glm::vec4(0.0f);
        uniforms_.groundLight = glm::vec4(0.0f);
    }
    // Ombres des lampes : sur le terrain, les deux lampes allumées les plus proches de la caméra (déjà triées).
    pointShadowCount_ = 0;
    for (int k = 0; k < SceneUniforms::kPointLights; ++k) uniforms_.pointShadowLights[k] = glm::vec4(0.0f, 0.0f, 0.0f, -1.0f);
    if (framing_ != Framing::Lot || !scene_.lampShadows() || !graphics_.shadows) return;  // options : ombres des lampes coupées
    const int count = std::min(static_cast<int>(uniforms_.lightCount.x), SceneUniforms::kPointLights);
    static const glm::vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const glm::vec3 ups[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    for (int k = 0; k < count; ++k) {
        const glm::vec3 position = glm::vec3(uniforms_.lightPosition[k]);
        const float radius = std::max(uniforms_.lightPosition[k].w, 1.0f);
        const glm::mat4 projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.05f, radius);
        for (int f = 0; f < 6; ++f) {
            const glm::mat4 vp = projection * glm::lookAt(position, position + dirs[f], ups[f]);
            pointViewProj_[static_cast<size_t>(k * 6 + f)] = vp;
            uniforms_.pointShadowMatrix[k * 6 + f] = vp;
        }
        uniforms_.pointShadowLights[k] = glm::vec4(position, static_cast<float>(k));
        ++pointShadowCount_;
    }
}

void Stage3D::drawContent(VkCommandBuffer cmd) {
    const glm::mat4 identity(1.0f);
    if (framing_ == Framing::Lot) {
        auto& r = scene_.renderer();   // durée GPU de chaque partie (bilan « Perf GPU par passe » du journal)
        if (neighborhood_ && !lotOnly_) neighborhood_->draw(cmd);
        r.gpuMark(inShadow_ ? "ombre ville" : "ville");
        if (lot_) lot_->draw(cmd);
        r.gpuMark(inShadow_ ? "ombre terrain" : "terrain");
        if (marker_ && !photoMode_) {  // mode photo : pas d'anneau de sélection sur l'image
            if (!markerMesh_) {
                ColorMeshBuilder ring;  // anneau lavande sous les pieds du personnage choisi
                ring.ring(0.30f, 0.42f, 0.0f, {0.65f, 0.48f, 0.77f, 1.0f}, {0.65f, 0.48f, 0.77f, 1.0f}, 40);
                ring.ring(0.0f, 0.30f, -0.002f, {1.0f, 1.0f, 1.0f, 1.0f}, {0.93f, 0.89f, 0.97f, 1.0f}, 40);
                markerMesh_ = std::make_unique<ColorMesh>(scene_, ring);
            }
            scene_.bindColor(cmd, SceneRenderer::Phase::Opaque);
            markerMesh_->draw(cmd, glm::translate(identity, *marker_));
        }
        if (!actors_.empty()) {
            for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline, SceneRenderer::Phase::Transparent}) {
                scene_.bindMesh(cmd, phase);
                for (const Actor& actor : actors_) {
                    // Boîte large autour d'un personnage (repère du modèle, avant son échelle) : couché, bras levés.
                    if (!scene_.visible(glm::vec3(-1.2f, -0.2f, -1.2f), glm::vec3(1.2f, 2.4f, 1.2f), actor.transform)) continue;
                    actor.body->draw(cmd, actor.transform, phase);
                    // Survolé : contour blanc autour de lui (passe des contours seulement).
                    if (actor.highlight && phase == SceneRenderer::Phase::Outline) actor.body->draw(cmd, actor.transform, phase, true);
                }
            }
        }
        r.gpuMark(inShadow_ ? "ombre personnages" : "personnages");
        if (!props_.empty()) {  // accessoires des actions (écran allumé, assiette, vapeur)
            scene_.bindColor(cmd, SceneRenderer::Phase::Opaque);
            for (const Prop& p : props_) {
                if (p.mesh && p.tint.a >= 1.0f) p.mesh->draw(cmd, p.transform, p.tint);
            }
            scene_.bindColor(cmd, SceneRenderer::Phase::Transparent);
            for (const Prop& p : props_) {
                if (p.mesh && p.tint.a < 1.0f) p.mesh->draw(cmd, p.transform, p.tint);
            }
            // Accessoires modélisés (plats, verres) : même rendu illustré que les meubles.
            for (const auto phase : {SceneRenderer::Phase::Opaque, SceneRenderer::Phase::Outline, SceneRenderer::Phase::Transparent}) {
                scene_.bindMesh(cmd, phase);
                for (const Prop& p : props_) {
                    if (!p.model) continue;
                    // Hors du champ (caméra, carte d'ombre) : pas dessiné (voitures et Cab de toute la ville).
                    const auto& [lo, hi] = p.model->placedBounds();
                    if (scene_.visible(lo, hi, p.transform)) p.model->draw(cmd, p.transform, phase);
                }
            }
        }
        r.gpuMark(inShadow_ ? "ombre objets" : "objets");
        return;
    }
    if (framing_ == Framing::Neighborhood) {
        if (neighborhood_) neighborhood_->draw(cmd);
        return;
    }
    glm::mat4 heroTransform = glm::rotate(glm::translate(identity, glm::vec3(0.0f, kStageTop, 0.0f)), heading_,
                                          glm::vec3(0.0f, 1.0f, 0.0f));
    if (character_) {
        heroTransform = glm::scale(heroTransform, glm::vec3(character_->scale()));
    }
    // Famille du menu : en arc de cercle, chacun tourné vers le centre (les plus grands au milieu).
    auto groupTransform = [&](size_t i) {
        const float n = static_cast<float>(group_.size());
        const float slot = static_cast<float>(i) - (n - 1.0f) * 0.5f;
        const float spacing = 0.85f;
        const glm::vec3 position{slot * spacing, kStageTop, -std::abs(slot) * 0.22f};
        const glm::mat4 placed = glm::rotate(glm::translate(identity, position), -slot * 0.16f, glm::vec3(0.0f, 1.0f, 0.0f));
        return glm::scale(placed, glm::vec3(group_[i]->scale()));
    };
    auto drawHero = [&](SceneRenderer::Phase phase) {
        if (character_) {
            character_->draw(cmd, heroTransform, phase);
        } else if (!group_.empty()) {
            for (size_t i = 0; i < group_.size(); ++i) group_[i]->draw(cmd, groupTransform(i), phase);
        } else {
            hero_->draw(cmd, heroTransform, phase);
        }
    };

    const bool cozy = true;  // estrade pastel du thème (menu et créateur)
    scene_.bindColor(cmd, SceneRenderer::Phase::Opaque);
    (cozy ? cozyOpaque_ : opaque_)->draw(cmd, identity, glm::vec4(1.0f), true);  // éclairée : reçoit les ombres
    const bool room = (framing_ == Framing::Creator || framing_ == Framing::Menu) && room_;  // décor de la loge
    scene_.bindMesh(cmd, SceneRenderer::Phase::Opaque);
    if (room) room_->draw(cmd, identity, SceneRenderer::Phase::Opaque);
    drawHero(SceneRenderer::Phase::Opaque);
    scene_.bindMesh(cmd, SceneRenderer::Phase::Outline);  // trait de contour dessiné
    if (room) room_->draw(cmd, identity, SceneRenderer::Phase::Outline);
    drawHero(SceneRenderer::Phase::Outline);

    const float pulse = 0.8f + 0.2f * std::sin(time_ * 1.2f);
    scene_.bindColor(cmd, SceneRenderer::Phase::Transparent);
    if (cozy) {
        cozyTransparent_->draw(cmd, identity);  // pas de halos dans le créateur : place au personnage
    } else {
        transparent_->draw(cmd, identity, glm::vec4(1.0f, 1.0f, 1.0f, pulse));
    }
    scene_.bindMesh(cmd, SceneRenderer::Phase::Transparent);
    drawHero(SceneRenderer::Phase::Transparent);
}

} // namespace afl::game
