#pragma once

#include <vector>

#include <volk.h>

namespace afl {

class Device;

// Images de présentation. Un sémaphore « rendu terminé » par image (et non par frame) :
// c'est la seule façon sûre de les réutiliser avec vkQueuePresentKHR.
class Swapchain {
public:
    Swapchain(const Device& device, VkExtent2D desiredExtent);
    ~Swapchain();
    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    void recreate(VkExtent2D desiredExtent);
    // Synchronisation verticale (FIFO) ou présentation immédiate (MAILBOX si dispo, sinon IMMEDIATE).
    // Prise en compte à la prochaine recréation.
    void setVsync(bool enabled) { vsync_ = enabled; }
    bool vsync() const { return vsync_; }

    VkSwapchainKHR handle() const { return swapchain_; }
    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    VkImage image(uint32_t i) const { return images_[i]; }
    VkImageView view(uint32_t i) const { return views_[i]; }
    VkSemaphore renderFinished(uint32_t i) const { return renderFinished_[i]; }

private:
    void create(VkExtent2D desiredExtent, VkSwapchainKHR previous);
    void destroyResources();

    const Device& device_;
    bool vsync_ = true;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> renderFinished_;
};

} // namespace afl
