#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

#include <volk.h>
#include <vk_mem_alloc.h>

#include "afl/rhi/Gpu.hpp"

namespace afl {

class Device;

// Rendu hors écran (portraits des personnages, vignettes) : image couleur au format de la swapchain
// — les pipelines de scène s'y utilisent tels quels —, tampon de profondeur et relecture CPU.
class OffscreenTarget {
public:
    OffscreenTarget(Device& device, VkFormat colorFormat, VkFormat depthFormat, uint32_t width, uint32_t height);
    ~OffscreenTarget();
    OffscreenTarget(const OffscreenTarget&) = delete;
    OffscreenTarget& operator=(const OffscreenTarget&) = delete;

    // Enregistre et exécute un rendu (bloquant) : record() dessine entre vkCmdBeginRendering et
    // vkCmdEndRendering, avec viewport et scissor déjà réglés. Renvoie l'image en RGBA8 (sRGB),
    // lignes de haut en bas ; fond transparent là où rien n'est dessiné.
    std::vector<uint8_t> render(const std::function<void(VkCommandBuffer)>& record, const VkClearColorValue& clear);

    // Écrit une image RGBA8 en PNG (écriture atomique : fichier temporaire puis renommage).
    static void writePng(const std::filesystem::path& file, const std::vector<uint8_t>& rgba, uint32_t width,
                         uint32_t height);

    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }

private:
    Device& device_;
    VkFormat colorFormat_;
    VkFormat depthFormat_;
    uint32_t width_;
    uint32_t height_;
    VkImage hdr_ = VK_NULL_HANDLE;  // rendu de la scène (format HDR des pipelines), converti ensuite dans color_
    VmaAllocation hdrAllocation_ = VK_NULL_HANDLE;
    VkImageView hdrView_ = VK_NULL_HANDLE;
    VkImage color_ = VK_NULL_HANDLE;
    VmaAllocation colorAllocation_ = VK_NULL_HANDLE;
    VkImageView colorView_ = VK_NULL_HANDLE;
    VkImage depth_ = VK_NULL_HANDLE;
    VmaAllocation depthAllocation_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    Buffer readback_;
};

} // namespace afl
