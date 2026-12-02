#pragma once

#include <filesystem>

#include <glm/vec4.hpp>
#include <volk.h>

namespace afl {

class Device;
class Theme;

// Fond du studio : ciel dégradé, sol et halo lumineux, dessinés en un triangle plein écran.
// Toutes les couleurs viennent du tuning (theme.xml).
class BackdropPass {
public:
    BackdropPass(const Device& device, VkFormat colorFormat, const std::filesystem::path& shaderDir,
                 const Theme& theme);
    ~BackdropPass();
    BackdropPass(const BackdropPass&) = delete;
    BackdropPass& operator=(const BackdropPass&) = delete;

    void record(VkCommandBuffer cmd, VkExtent2D extent, float timeSeconds) const;
    // Ambiance « cosy » (créateur : crème et lavande) ou ambiance du menu.
    void setCozy(bool cozy) { cozy_ = cozy; }

private:
    struct alignas(16) Constants {
        glm::vec4 skyTop, skyMid, skyBottom, floorCenter, floorEdge, glow;
        glm::vec4 params;  // x : horizon (0 = haut), y : ratio largeur/hauteur, z : temps
    };

    const Device& device_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    Constants constants_{};
    Constants cozyConstants_{};
    bool cozy_ = false;
};

} // namespace afl
