#pragma once

#include <array>
#include <filesystem>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <vk_mem_alloc.h>
#include <volk.h>

namespace afl {

class Renderer;

// Post-traitement de la scène 3D (dessinée en HDR par Renderer::beginScenePass) :
//   1. occlusion ambiante (demi-résolution, depuis la profondeur de la scène) ;
//   2. halo lumineux (« bloom ») : chaîne de réductions puis d'agrandissements, seuil doux ;
//   3. composition : occlusion, halo, exposition (automatique en ville), épaule des hautes lumières qui garde les
//      tons pastel intacts -> image 8 bits ;
//   4. anti-crénelage (FXAA) vers l'écran, dans la passe principale (l'interface se dessine ensuite, nette).
// Les images intermédiaires suivent la taille de la scène (écran × échelle de rendu, recréées quand elle change) ;
// l'étape 4 agrandit l'image à la taille de l'écran (filtre linéaire, puis netteté adaptative).
class PostPass {
public:
    struct Settings {
        float nearPlane = 0.1f;
        float farPlane = 1200.0f;
        float projX = 1.0f;          // projection[0][0]
        float projY = -1.0f;         // projection[1][1] (négatif : axe Y de Vulkan)
        float aoStrength = 0.0f;     // 0 : pas d'occlusion ambiante
        float aoRadius = 0.5f;       // m (à 6 m de la caméra ; grandit avec la distance)
        float aoGrowth = 4.0f;       // grossissement maximal du rayon au loin (terrain : faible, sinon des taches)
        // Ombres de contact (avec l'occlusion) : direction vers le soleil dans le repère de la caméra et force (0 : aucune).
        // Un court rayon vers le soleil dans la profondeur de l'écran : l'ombre fine que la carte d'ombres ne voit pas
        // (pieds posés au sol, pieds de meubles, objets posés sur une table).
        glm::vec3 sunView{0.0f, 1.0f, 0.0f};
        float contactShadow = 0.0f;
        float bloom = 0.0f;          // intensité du halo
        float bloomThreshold = 1.0f; // luminosité à partir de laquelle une zone brille
        bool autoExposure = false;   // exposition selon la luminosité moyenne de l'image (ville)
        float exposure = 1.0f;       // facteur d'exposition de base
        // Anti-crénelage temporel : images successives (caméra décalée d'une fraction de pixel) cumulées ; reproject :
        // écran courant -> écran précédent (matrices de la caméra) ; reset : nouvelle vue (pas d'historique).
        bool taa = false;
        bool taaReset = true;
        glm::mat4 reproject{1.0f};
        // Profondeur de champ (créateur, menu) : net autour de dofFocus (m), flou au-delà de dofRange ; 0 : aucune.
        float dofFocus = 0.0f;
        float dofRange = 1.0f;
        float dofStrength = 0.0f;
        // Flou de mouvement de la caméra (0 : aucun ; 1 : obturateur ouvert une demi-image), d'après reproject et la
        // profondeur : ce qui défile vite à l'écran quand la caméra tourne ou avance s'étire dans le sens du mouvement.
        float motionBlur = 0.0f;
    };

    PostPass(Renderer& renderer, const std::filesystem::path& shaderDir);
    ~PostPass();
    PostPass(const PostPass&) = delete;
    PostPass& operator=(const PostPass&) = delete;

    // Après Renderer::endScenePass, hors de toute passe : occlusion, halo, composition dans l'image 8 bits.
    void prepare(VkCommandBuffer cmd, const Settings& settings);
    // Dans la passe principale : image finale (anti-crénelage) à l'écran.
    void present(VkCommandBuffer cmd);

private:
    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D extent{};
        VkFormat format = VK_FORMAT_UNDEFINED;
    };
    struct Push {
        glm::vec4 a{0.0f};
        glm::vec4 b{0.0f};
        glm::vec4 c{0.0f};
        glm::vec4 d{0.0f};
        glm::mat4 m{1.0f};  // anti-crénelage temporel : reprojection
    };
    static_assert(sizeof(Push) == 128, "constantes de poussée : 128 octets garantis");
    static constexpr int kBloomLevels = 6;

    void ensureTargets();
    void destroyTargets(bool deferred);  // images et ensembles (réserve comprise) ; deferred : après les frames en vol
    VkDescriptorPool createPool() const;
    Target makeTarget(VkFormat format, VkExtent2D extent);
    VkDescriptorSet makeSet(std::initializer_list<std::pair<VkImageView, VkSampler>> images);
    void pass(VkCommandBuffer cmd, const Target& target, VkPipeline pipeline, VkDescriptorSet set, const Push& push);

    Renderer& renderer_;
    VkDevice device_;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkSampler linear_ = VK_NULL_HANDLE;
    VkSampler nearest_ = VK_NULL_HANDLE;
    VkPipeline aoPipeline_ = VK_NULL_HANDLE;
    VkPipeline downPipeline_ = VK_NULL_HANDLE;
    VkPipeline upPipeline_ = VK_NULL_HANDLE;
    VkPipeline compositePipeline_ = VK_NULL_HANDLE;
    VkPipeline fxaaPipeline_ = VK_NULL_HANDLE;
    VkPipeline taaPipeline_ = VK_NULL_HANDLE;
    std::array<Target, 2> history_{};          // anti-crénelage temporel : image cumulée (une lue, une écrite)
    std::array<VkDescriptorSet, 2> taaSets_{};      // [image écrite] : scène, historique précédent, profondeur
    std::array<VkDescriptorSet, 2> taaDownSets_{};  // [image écrite] : première réduction du halo depuis l'image cumulée
    std::array<VkDescriptorSet, 2> taaCompositeSets_{};
    int historyIndex_ = 0;
    bool taaActive_ = false;
    bool historyFresh_ = true;  // images de l'historique recréées : rien à reprendre

    VkExtent2D extent_{};
    VkImageView sceneColor_ = VK_NULL_HANDLE;  // vues de la scène au moment de la création des ensembles
    VkImageView sceneDepth_ = VK_NULL_HANDLE;
    Target ao_;
    std::array<Target, kBloomLevels> down_{};
    std::array<Target, kBloomLevels - 1> up_{};
    Target ldr_;
    VkDescriptorSet aoSet_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kBloomLevels> downSets_{};
    std::array<VkDescriptorSet, kBloomLevels - 1> upSets_{};
    VkDescriptorSet compositeSet_ = VK_NULL_HANDLE;
    VkDescriptorSet fxaaSet_ = VK_NULL_HANDLE;
};

} // namespace afl
