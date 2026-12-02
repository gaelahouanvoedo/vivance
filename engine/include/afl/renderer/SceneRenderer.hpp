#pragma once

#include <functional>
#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <volk.h>

#include "afl/rhi/Gpu.hpp"
#include "afl/scene/Frustum.hpp"

namespace afl {

class Renderer;

// Caméra et lumières d'une frame (bloc uniforme partagé par tous les shaders de scène).
struct SceneUniforms {
    glm::mat4 viewProj{1.0f};
    glm::vec4 cameraPosition{0.0f};
    glm::vec4 keyDirection{0.0f, -1.0f, 0.0f, 0.0f};
    glm::vec4 keyColor{1.0f};
    glm::vec4 fillDirection{0.0f, -1.0f, 0.0f, 0.0f};
    glm::vec4 fillColor{0.0f};
    glm::vec4 ambient{0.2f};
    glm::vec4 rimColor{0.0f};
    // Décor « éclairé » (murs, sols, terrain : ColorMesh dessinés avec lit) : lumière du jour (1 : plein jour).
    glm::vec4 decorLight{1.0f};
    // Lumières ponctuelles (lampes, plafonniers) : x = nombre ; position (xyz) et portée (w, m) ; couleur × intensité.
    // lightCount.y : horloge de l'animation du décor (secondes, bouclée toutes les heures : feuillages au vent) ;
    // lightCount.z : humidité du terrain (0 sec, 1 détrempé) ; lightCount.w : pluie en ce moment (0 à 1).
    static constexpr int kMaxLights = 16;
    glm::vec4 lightCount{0.0f};
    glm::vec4 lightPosition[kMaxLights]{};
    glm::vec4 lightColor[kMaxLights]{};
    // Ombres portées en cascade (SceneRenderer::renderShadows) : matrice monde -> carte d'ombre de chaque cascade ;
    // shadowSplits xyz : distance à la caméra où chaque cascade s'arrête, w : force des ombres (0 : aucune) ;
    // shadowTexel xyz : taille d'un texel de chaque cascade dans le monde (décalage le long de la normale).
    static constexpr int kCascades = 3;
    glm::mat4 shadowMatrix[kCascades]{glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};
    glm::vec4 shadowSplits{0.0f};
    glm::vec4 shadowTexel{0.0f};
    // Brouillard de distance : rgb couleur (celle de l'horizon), w densité (0 : aucun).
    glm::vec4 fog{0.0f};
    // Lumière du ciel (hémisphère) : skyLight rgb = ce que voient les faces tournées vers le ciel, w = force ;
    // groundLight rgb = lumière renvoyée par le sol (pelouse, sable...) sur les faces tournées vers le bas et le bas
    // des murs, w = hauteur (m) sur laquelle ce rebond s'atténue. w = 0 : éclairage du studio, sans teinte.
    glm::vec4 skyLight{0.0f};
    glm::vec4 groundLight{0.0f};
    // Ombres des lampes (la nuit) : jusqu'à kPointLights lampes, 6 faces chacune (+X, -X, +Y, -Y, +Z, -Z) ;
    // pointShadowLights[k] : xyz position, w = indice de la lampe dans lightPosition (-1 : pas d'ombre).
    static constexpr int kPointLights = 2;
    static constexpr int kPointFaces = kPointLights * 6;
    glm::mat4 pointShadowMatrix[kPointFaces]{};
    glm::vec4 pointShadowLights[kPointLights]{glm::vec4(0.0f, 0.0f, 0.0f, -1.0f), glm::vec4(0.0f, 0.0f, 0.0f, -1.0f)};
    // Personnage suivi (xyz : sa tête, w : rayon, m ; 0 : aucun) : le décor qui le cache entre la caméra et lui est
    // estompé en trame (mesh.frag, color.frag), comme dans Les Sims.
    glm::vec4 focus{0.0f};
    // Lumière du ciel (terrain, ville) : éclairement diffus venu de tout le ciel et du sol, en harmoniques sphériques
    // d'ordre 2 (9 coefficients rgb, déjà divisés par pi : couleur reçue = albedo × somme). skyIrradiance[0].w = 1 quand
    // elle est fournie (sinon : lumière du studio, menus et créateur).
    glm::vec4 skyIrradiance[9]{};
};

// Pipelines et ressources partagées du rendu 3D : personnages (skinning, opaque/transparent)
// et décor à couleurs par sommet. Les objets (SkinnedModel, ColorMesh) enregistrent leurs dessins ici.
class SceneRenderer {
public:
    struct MeshPush {
        glm::mat4 model;
        glm::vec4 baseColor;
        glm::vec4 params;  // x : seuil alpha, y : skinning, z : nb formes, w : nb sommets
        // Surfaces animées du décor. Végétation (matériaux « PLANTE_ » découpés) : x = 1 (normale non retournée sur
        // la face arrière : le volume de la couronne, transparence gardée dans les mipmaps), y = amplitude du vent
        // (m). z = genre de surface (eau « EAU_… » : 1 piscine, 2 mer, 3 eau naturelle ; « SOL_ » / « ROCHE_ » : 11 sable,
        // 12 sable mouillé, 13 roche, 14 roche moussue), w = profondeur de l'eau (m).
        glm::vec4 surface{0.0f};
        // x : éclat d'un abat-jour allumé (matériaux « LAMPE_… », lampe du terrain), 0 : éteint.
        glm::vec4 glow{0.0f};
    };
    static_assert(sizeof(MeshPush) <= 128, "constantes de poussée : 128 octets garantis");
    struct ColorPush {
        glm::mat4 model;
        glm::vec4 tint;
        glm::vec4 params{0.0f};  // x : 1 = décor éclairé (jour, nuit, lampes), 0 = couleur telle quelle (écran, lueurs) ;
                                 // y : genre de surface détaillé par color.frag (shaders/surface.glsl), 0 = aucun
    };
    enum class Phase { Opaque, Transparent, Outline };
    static constexpr int kShadowSlots = SceneUniforms::kCascades + SceneUniforms::kPointFaces;

    // surfaceDir : bibliothèque de matières du décor (tools/library/fetch_surfaces.py -> assets/surfaces :
    // <nn>_<nom>_albedo.png + <nn>_<nom>_normal.png), liée à tous les shaders de la scène (ensemble 0, bindings 3 et 4).
    SceneRenderer(Renderer& renderer, const std::filesystem::path& shaderDir, const std::filesystem::path& surfaceDir = {});
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    // Écrit la caméra et les lumières de la frame ; à appeler dans la passe principale.
    void beginFrame(VkCommandBuffer cmd, const SceneUniforms& uniforms);

    void bindMesh(VkCommandBuffer cmd, Phase phase) const;
    void bindColor(VkCommandBuffer cmd, Phase phase) const;
    // Cartes d'ombre, avant la passe de la scène et hors de toute passe : pour chaque cascade, la scène est redessinée
    // depuis la lumière (draw) avec les pipelines de profondeur seule ; seule la phase opaque est dessinée (les
    // feuillages découpés gardent leur découpe), les autres phases sont ignorées (skipping()).
    void renderShadows(VkCommandBuffer cmd, const SceneUniforms& base,
                       const std::array<glm::mat4, SceneUniforms::kCascades>& lightViewProj, const std::function<void()>& draw);
    // Ombres des lampes : les 6 faces de chaque lampe (count lampes) ; draw ne dessine que le terrain autour.
    void renderPointShadows(VkCommandBuffer cmd, const SceneUniforms& base,
                            const std::array<glm::mat4, SceneUniforms::kPointFaces>& faceViewProj, int count,
                            const std::function<void()>& draw);
    // Qualité des ombres (options) : côté de chaque cascade et de chaque face d'ombre de lampe, en texels ;
    // lampSize = 0 : pas d'ombres de lampes. Recrée les cartes si besoin (attend le GPU : changement d'option).
    void setShadowQuality(uint32_t cascadeSize, uint32_t lampSize);
    uint32_t shadowSize() const { return shadowSize_; }
    bool lampShadows() const { return pointShadowSize_ > 0; }
    bool skipping() const { return skip_; }
    bool shadowPass() const { return shadowCascade_ >= 0; }
    // Élimination hors champ : volume de la vue en cours (posé par l'appelant pour la passe de la scène, par
    // renderShadows / renderPointShadows pour chaque cascade ou face). Sans volume (photos, menus) : tout est visible.
    void setViewFrustum(std::optional<Frustum> frustum) { frustum_ = frustum; }
    bool visible(const glm::vec3& min, const glm::vec3& max, const glm::mat4& model) const {
        return !frustum_ || frustum_->intersects(min, max, model);
    }
    VkPipelineLayout meshLayout() const { return meshLayout_; }
    VkPipelineLayout colorLayout() const { return colorLayout_; }

    // Matériau : couleur de base (binding 0) et carte de relief en espace tangent (binding 1 ; relief plat par défaut).
    VkDescriptorSet allocateMaterial(VkImageView view, VkImageView normal = VK_NULL_HANDLE);
    // Os (par frame), deltas des formes (fixes) et poids des formes (par frame).
    VkDescriptorSet allocateSkinning(VkBuffer joints, VkBuffer morphDeltas, VkBuffer morphWeights);
    void freeSet(VkDescriptorSet set);
    VkImageView whiteTexture() const { return white_->view(); }
    VkImageView flatNormalTexture() const { return flatNormal_->view(); }
    // Texture lue dans un fichier (PNG, JPEG…), avec mipmaps, chargée une fois et gardée jusqu'à la fin ; srgb : couleur
    // (sinon données linéaires : cartes de relief). VK_NULL_HANDLE si le fichier est illisible.
    VkImageView fileTexture(const std::filesystem::path& file, bool srgb);
    Renderer& renderer() { return renderer_; }

private:
    VkDescriptorSet allocate(VkDescriptorSetLayout layout);
    void createShadowResources();
    void createShadowMaps(bool withDummy);
    void destroyShadowMaps();
    void writeSceneSet(VkDescriptorSet set, VkBuffer buffer, VkImageView shadow, VkImageView pointShadow);
    void loadSurfaceLibrary(const std::filesystem::path& dir);
    uint32_t shadowSize_ = 2048;      // côté de chaque cascade (texels)
    uint32_t pointShadowSize_ = 512;  // côté de chaque face d'ombre de lampe (0 : coupées)

    Renderer& renderer_;
    VkDevice device_;
    VkDescriptorSetLayout sceneLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout jointsLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout materialLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout meshLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout colorLayout_ = VK_NULL_HANDLE;
    VkPipeline meshOpaque_ = VK_NULL_HANDLE;
    VkPipeline meshBlend_ = VK_NULL_HANDLE;
    VkPipeline meshOutline_ = VK_NULL_HANDLE;
    VkPipeline colorOpaque_ = VK_NULL_HANDLE;
    VkPipeline colorBlend_ = VK_NULL_HANDLE;
    // Réserves de descripteurs : une nouvelle est créée quand la dernière est pleine (la ville compte de plus en plus
    // de modèles : lieux, morceaux, animaux) ; chaque ensemble se libère dans la réserve qui l'a fourni.
    std::vector<VkDescriptorPool> pools_;
    std::unordered_map<VkDescriptorSet, VkDescriptorPool> setPool_;
    VkDescriptorPool addPool();
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::array<Buffer, 2> sceneBuffers_;
    std::array<VkDescriptorSet, 2> sceneSets_{};
    // Ombres : carte en 3 couches (une par cascade), lue avec comparaison ; ensembles de la passe d'ombre (leurs
    // uniformes : la caméra de la lumière) avec une carte factice (la vraie est alors cible de dessin).
    VkImage shadowImage_ = VK_NULL_HANDLE;
    VmaAllocation shadowAllocation_ = VK_NULL_HANDLE;
    VkImageView shadowArrayView_ = VK_NULL_HANDLE;
    std::array<VkImageView, SceneUniforms::kCascades> shadowLayerViews_{};
    VkImage dummyShadow_ = VK_NULL_HANDLE;
    VmaAllocation dummyAllocation_ = VK_NULL_HANDLE;
    VkImageView dummyShadowView_ = VK_NULL_HANDLE;
    VkSampler shadowSampler_ = VK_NULL_HANDLE;
    VkImage pointImage_ = VK_NULL_HANDLE;  // ombres des lampes : 12 couches (6 faces × 2 lampes)
    VmaAllocation pointAllocation_ = VK_NULL_HANDLE;
    VkImageView pointArrayView_ = VK_NULL_HANDLE;
    std::array<VkImageView, SceneUniforms::kPointFaces> pointLayerViews_{};
    std::array<std::array<Buffer, kShadowSlots>, 2> shadowBuffers_;
    std::array<std::array<VkDescriptorSet, kShadowSlots>, 2> shadowSets_{};
    // Dessin de cartes d'ombre : l'image, ses couches, sa taille ; slot0 : premier emplacement d'uniformes.
    void renderDepthViews(VkCommandBuffer cmd, VkImage image, const VkImageView* layers, int layerCount, uint32_t size,
                          int slot0, const SceneUniforms& base, const glm::mat4* viewProj, const std::function<void()>& draw);
    VkPipeline meshShadow_ = VK_NULL_HANDLE;
    VkPipeline colorShadow_ = VK_NULL_HANDLE;
    std::optional<Frustum> frustum_;
    int shadowCascade_ = -1;  // emplacement d'ombre en cours de dessin (-1 : passe normale)
    mutable bool skip_ = false;
    std::unique_ptr<Texture> white_;
    std::unique_ptr<Texture> flatNormal_;
    std::unique_ptr<Texture> surfaceAlbedo_;  // couches de détail des matières (gris moyen = aucun effet)
    std::unique_ptr<Texture> surfaceNormal_;  // relief des matières (espace tangent, format OpenGL)
    std::map<std::string, std::unique_ptr<Texture>> fileTextures_;
};

} // namespace afl
