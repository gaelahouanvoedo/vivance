#pragma once

#include <array>
#include <filesystem>
#include <vector>

#include <glm/vec4.hpp>
#include <volk.h>

namespace afl {

class Device;

// Mosaïque de pudeur (douche, bain, toilettes) : dans des rectangles de l'écran, l'image de la scène est
// réaffichée en gros pixels. Elle relit une copie de la scène (Renderer::snapshotColor) : les blocs suivent l'image
// réelle du personnage, quelles que soient sa pose et la caméra. À dessiner après la scène, avant l'interface.
class MosaicPass {
public:
    MosaicPass(const Device& device, VkFormat colorFormat, const std::filesystem::path& shaderDir, uint32_t framesInFlight);
    ~MosaicPass();
    MosaicPass(const MosaicPass&) = delete;
    MosaicPass& operator=(const MosaicPass&) = delete;

    // rects : (x0, y0, x1, y1) en pixels ; scene : copie de la scène (lisible par les shaders) ; frame : créneau de
    // la frame en vol (un jeu de descripteurs par créneau). blockPixels : taille des blocs à l'écran.
    void record(VkCommandBuffer cmd, uint32_t frame, VkImageView scene, VkExtent2D extent,
                const std::vector<glm::vec4>& rects, float blockPixels) const;

private:
    struct alignas(16) Constants {
        glm::vec4 rect;
        glm::vec4 params;
    };

    const Device& device_;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> sets_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

} // namespace afl
