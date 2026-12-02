#include "afl/rhi/Swapchain.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/rhi/Device.hpp"

#include <algorithm>

namespace afl {
namespace {

VkSurfaceFormatKHR chooseFormat(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());
    // Format sRGB : les shaders écrivent des couleurs linéaires, le GPU applique le gamma.
    for (const auto& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return f;
        }
    }
    AFL_WARN("Aucun format sRGB disponible pour l'écran : les couleurs seront approximatives");
    return formats.front();
}

} // namespace

Swapchain::Swapchain(const Device& device, VkExtent2D desiredExtent) : device_(device) {
    create(desiredExtent, VK_NULL_HANDLE);
}

Swapchain::~Swapchain() {
    destroyResources();
    if (swapchain_) {
        vkDestroySwapchainKHR(device_.handle(), swapchain_, nullptr);
    }
}

void Swapchain::recreate(VkExtent2D desiredExtent) {
    device_.waitIdle();
    destroyResources();
    VkSwapchainKHR previous = swapchain_;
    create(desiredExtent, previous);
    vkDestroySwapchainKHR(device_.handle(), previous, nullptr);
}

void Swapchain::create(VkExtent2D desiredExtent, VkSwapchainKHR previous) {
    VkSurfaceCapabilitiesKHR caps;
    AFL_VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.physical(), device_.surface(), &caps));
    const VkSurfaceFormatKHR surfaceFormat = chooseFormat(device_.physical(), device_.surface());

    if (caps.currentExtent.width != UINT32_MAX) {
        extent_ = caps.currentExtent;
    } else {
        extent_.width = std::clamp(desiredExtent.width, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent_.height = std::clamp(desiredExtent.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0) {
        imageCount = std::min(imageCount, caps.maxImageCount);
    }

    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = device_.surface();
    info.minImageCount = imageCount;
    info.imageFormat = surfaceFormat.format;
    info.imageColorSpace = surfaceFormat.colorSpace;
    info.imageExtent = extent_;
    info.imageArrayLayers = 1;
    // TRANSFER_SRC : l'image de la scène est recopiée pour les effets qui la relisent (mosaïque de pudeur).
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;  // synchronisation verticale, toujours disponible
    if (!vsync_) {
        uint32_t modeCount = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(device_.physical(), device_.surface(), &modeCount, nullptr);
        std::vector<VkPresentModeKHR> modes(modeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device_.physical(), device_.surface(), &modeCount, modes.data());
        for (const VkPresentModeKHR wanted : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) {
            if (std::ranges::find(modes, wanted) != modes.end()) {
                info.presentMode = wanted;
                break;
            }
        }
    }
    info.clipped = VK_TRUE;
    info.oldSwapchain = previous;
    AFL_VK(vkCreateSwapchainKHR(device_.handle(), &info, nullptr, &swapchain_));
    format_ = surfaceFormat.format;

    uint32_t count = 0;
    vkGetSwapchainImagesKHR(device_.handle(), swapchain_, &count, nullptr);
    images_.resize(count);
    vkGetSwapchainImagesKHR(device_.handle(), swapchain_, &count, images_.data());

    views_.resize(count);
    renderFinished_.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = images_[i];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format_;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        AFL_VK(vkCreateImageView(device_.handle(), &view, nullptr, &views_[i]));
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        AFL_VK(vkCreateSemaphore(device_.handle(), &sem, nullptr, &renderFinished_[i]));
    }
    AFL_INFO("Swapchain {}x{} ({} images)", extent_.width, extent_.height, count);
}

void Swapchain::destroyResources() {
    for (VkImageView view : views_) {
        vkDestroyImageView(device_.handle(), view, nullptr);
    }
    for (VkSemaphore sem : renderFinished_) {
        vkDestroySemaphore(device_.handle(), sem, nullptr);
    }
    views_.clear();
    renderFinished_.clear();
    images_.clear();
}

} // namespace afl
