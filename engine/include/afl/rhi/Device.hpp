#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <volk.h>
#include <vk_mem_alloc.h>

namespace afl {

class Window;

// Instance Vulkan 1.3, surface de la fenêtre, GPU choisi et file graphique (qui sait aussi présenter).
class Device {
public:
    Device(const Window& window, bool requestValidation);
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    VkInstance instance() const { return instance_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkPhysicalDevice physical() const { return physical_; }
    VkDevice handle() const { return device_; }
    VkQueue queue() const { return queue_; }
    uint32_t queueFamily() const { return queueFamily_; }
    const std::string& gpuName() const { return gpuName_; }
    VmaAllocator allocator() const { return allocator_; }
    const VkPhysicalDeviceLimits& limits() const { return limits_; }
    bool anisotropy() const { return anisotropy_; }

    void waitIdle() const;
    // Enregistre et exécute des commandes tout de suite (envois vers le GPU), puis attend leur fin. Dans un lot
    // d'envois (UploadBatch) : enregistrées à la suite, exécutées et attendues une seule fois à la fin du lot (chaque
    // attente coûte jusqu'à une image entière quand le GPU dessine : un personnage en demandait une trentaine).
    void immediateSubmit(const std::function<void(VkCommandBuffer)>& record) const;
    // Copie des données à envoyer dans le tampon de transfert permanent (réservé une fois, agrandi si besoin, réutilisé
    // après chaque attente) : réserver un tampon par envoi coûtait jusqu'à 600 ms sur une puce intégrée. À utiliser
    // juste avant immediateSubmit, qui y lit.
    struct Staged {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
    };
    Staged stage(std::span<const std::byte> data) const;
    void beginUploadBatch() const;
    void endUploadBatch() const;

private:
    void createInstance(const Window& window, bool requestValidation);
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createAllocator();

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    std::string gpuName_;
    VkPhysicalDeviceLimits limits_{};
    bool anisotropy_ = false;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkCommandPool uploadPool_ = VK_NULL_HANDLE;
    VkFence uploadFence_ = VK_NULL_HANDLE;
    // Lot d'envois en cours (fil principal seulement) : profondeur d'imbrication, commandes, objets à garder.
    mutable int batchDepth_ = 0;
    mutable VkCommandBuffer batch_ = VK_NULL_HANDLE;
    // Tampon de transfert : rempli à la suite, remis à zéro quand le GPU a fini les envois qui le lisent.
    mutable VkBuffer staging_ = VK_NULL_HANDLE;
    mutable VmaAllocation stagingAllocation_ = VK_NULL_HANDLE;
    mutable std::byte* stagingMapped_ = nullptr;
    mutable VkDeviceSize stagingSize_ = 0;
    mutable VkDeviceSize stagingUsed_ = 0;
    void submitBatch() const;   // envoie et attend le lot en cours (s'il y en a un), tampon de transfert libéré
};

// Lot d'envois vers le GPU le temps d'une portée (création d'un personnage, d'un modèle) : une seule attente.
class UploadBatch {
public:
    explicit UploadBatch(const Device& device) : device_(device) { device_.beginUploadBatch(); }
    ~UploadBatch() { device_.endUploadBatch(); }
    UploadBatch(const UploadBatch&) = delete;
    UploadBatch& operator=(const UploadBatch&) = delete;

private:
    const Device& device_;
};

} // namespace afl
