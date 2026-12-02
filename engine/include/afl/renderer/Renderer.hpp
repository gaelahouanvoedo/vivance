#pragma once

#include <array>
#include <deque>
#include <vector>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <glm/vec4.hpp>
#include <volk.h>

#include "afl/rhi/Device.hpp"
#include "afl/rhi/Swapchain.hpp"

namespace afl {

class Window;

// Boucle de rendu : frames en vol, acquisition/présentation, recréation de la swapchain.
// Usage par frame : beginFrame() -> [cartes d'ombre] -> beginScenePass() -> scène 3D (HDR) -> endScenePass()
// -> [post-traitement : occlusion, halo] -> beginMainPass() -> image finale, mosaïque, interface -> endMainPass()
// -> endFrame().
class Renderer {
public:
    static constexpr uint32_t kFramesInFlight = 2;

    Renderer(Window& window, bool requestValidation);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // false si la frame doit être sautée (fenêtre redimensionnée, swapchain périmée).
    bool beginFrame();
    // Scène 3D : dessinée en HDR (sceneFormat) avec sa profondeur, toutes deux lisibles ensuite par le
    // post-traitement (endScenePass les prépare à la lecture). Sa taille est celle de l'écran × l'échelle de rendu
    // (sceneExtent) : le post-traitement l'agrandit à l'écran, l'interface reste dessinée à pleine résolution.
    void beginScenePass(const glm::vec4& clearColor);
    void endScenePass();
    VkImageView sceneColorView() const { return sceneColorView_; }
    VkImageView sceneDepthView() const { return sceneDepthView_; }
    VkExtent2D sceneExtent() const { return sceneExtent_; }
    // Échelle de rendu de la scène 3D (0,25 à 1) ; prise en compte au début de la frame suivante (les images de la
    // scène sont recréées sans attendre le GPU : les anciennes sont détruites quand il a fini de les lire).
    void setRenderScale(float scale);
    float renderScale() const { return renderScale_; }
    // Taille de la scène pour un écran et une échelle donnés (au moins 1 pixel, rapport largeur / hauteur gardé).
    static VkExtent2D scaledExtent(VkExtent2D screen, float scale);
    // Durée de la dernière frame terminée côté GPU (ms), mesurée par horodatage ; négatif si le GPU ne sait pas
    // horodater (la résolution dynamique se rabat alors sur la durée des frames côté CPU).
    double gpuFrameMs() const { return gpuMs_; }
    // Repère horodaté dans la frame en cours (au plus kGpuMarks - 2 par frame) : la durée GPU depuis le repère précédent
    // (ou le début de la frame) est rangée sous ce nom. gpuSections : celles de la dernière frame terminée.
    void gpuMark(const char* name);
    const std::vector<std::pair<const char*, double>>& gpuSections() const { return gpuSections_; }
    static constexpr uint32_t kGpuMarks = 40;
    static constexpr VkFormat sceneFormat() { return VK_FORMAT_R16G16B16A16_SFLOAT; }
    // Passe de l'écran : image finale (post-traitement), effets plein écran, interface.
    void beginMainPass(const glm::vec4& clearColor);
    void endMainPass();
    // Pendant la passe principale : recopie l'image déjà dessinée dans une texture (prête à être lue par un shader)
    // et reprend la passe là où elle en était (la couleur est conservée, la profondeur ne sert plus). Pour les
    // effets qui relisent la scène (mosaïque de pudeur) ; l'interface se dessine ensuite par-dessus.
    VkImageView snapshotColor();
    // Photo : l'image affichée à la fin de la prochaine image (interface comprise, telle que le joueur la voit) est
    // écrite en PNG dans file (mode photo du jeu).
    void captureNextFrame(std::filesystem::path file) { capture_ = std::move(file); }
    void endFrame();

    VkCommandBuffer commandBuffer() const { return frames_[frameIndex_].commands; }
    VkExtent2D extent() const { return swapchain_->extent(); }
    VkFormat colorFormat() const { return swapchain_->format(); }
    static constexpr VkFormat depthFormat() { return VK_FORMAT_D32_SFLOAT; }
    Device& device() { return *device_; }
    // Synchronisation verticale : recrée la swapchain avec le mode de présentation correspondant.
    void setVsync(bool enabled);
    uint32_t frameIndex() const { return frameIndex_; }

    // Détruit une ressource GPU quand la frame courante est terminée côté GPU (jamais pendant son usage).
    void deferDestroy(std::function<void()> destroy);
    // Attend la fin du GPU et exécute toutes les destructions en attente (arrêt d'un sous-système).
    void flushDeletions();

private:
    std::optional<std::filesystem::path> capture_;
    struct Frame {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkSemaphore imageAvailable = VK_NULL_HANDLE;
        VkFence inFlight = VK_NULL_HANDLE;
    };

    void recreateSwapchain();
    void createDepthBuffer();      // profondeur et copie de l'écran (taille de l'écran)
    void destroyDepthBuffer();
    void createSceneTargets();     // scène HDR et sa profondeur (taille sceneExtent_)
    void destroySceneTargets(bool deferred);
    void createTimestamps();
    void transitionImage(VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                         VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

    Window& window_;
    std::unique_ptr<Device> device_;
    std::unique_ptr<Swapchain> swapchain_;
    std::array<Frame, kFramesInFlight> frames_{};
    VkImage depthImage_ = VK_NULL_HANDLE;
    VmaAllocation depthAllocation_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    VkImage sceneColor_ = VK_NULL_HANDLE;  // scène 3D en HDR (beginScenePass)
    VmaAllocation sceneColorAllocation_ = VK_NULL_HANDLE;
    VkImageView sceneColorView_ = VK_NULL_HANDLE;
    VkImage sceneDepth_ = VK_NULL_HANDLE;  // profondeur de la scène, lue par l'occlusion ambiante
    VmaAllocation sceneDepthAllocation_ = VK_NULL_HANDLE;
    VkImageView sceneDepthView_ = VK_NULL_HANDLE;
    VkImage sceneCopy_ = VK_NULL_HANDLE;  // copie de l'image de la scène (snapshotColor), même format que l'écran
    VmaAllocation sceneCopyAllocation_ = VK_NULL_HANDLE;
    VkImageView sceneCopyView_ = VK_NULL_HANDLE;
    VkExtent2D sceneExtent_{};
    float renderScale_ = 1.0f;
    // Horodatage GPU : deux requêtes par frame en vol (début, fin) ; lues quand la frame est finie.
    VkQueryPool timestamps_ = VK_NULL_HANDLE;
    std::array<bool, kFramesInFlight> timed_{};
    std::array<std::array<const char*, kGpuMarks>, kFramesInFlight> markNames_{};
    std::array<uint32_t, kFramesInFlight> markCount_{};   // requêtes écrites (début compris, fin non comprise)
    std::vector<std::pair<const char*, double>> gpuSections_;
    double timestampPeriodNs_ = 0.0;
    uint64_t timestampMask_ = 0;
    double gpuMs_ = -1.0;
    uint32_t frameIndex_ = 0;
    uint64_t frameNumber_ = 0;  // nombre de frames commencées
    std::deque<std::pair<uint64_t, std::function<void()>>> deletions_;
    uint32_t imageIndex_ = 0;
};

} // namespace afl
