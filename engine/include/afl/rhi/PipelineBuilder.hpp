#pragma once

#include <filesystem>
#include <vector>

#include <volk.h>

namespace afl {

// Construction d'un pipeline graphique (rendu dynamique) avec des valeurs par défaut saines :
// triangles, remplissage, pas d'élimination des faces, un seul attachement couleur.
class PipelineBuilder {
public:
    PipelineBuilder(VkDevice device, VkPipelineLayout layout);

    PipelineBuilder& shaders(const std::filesystem::path& vertexSpv, const std::filesystem::path& fragmentSpv);
    PipelineBuilder& vertexBinding(uint32_t stride);
    PipelineBuilder& vertexAttribute(uint32_t location, VkFormat format, uint32_t offset);
    PipelineBuilder& depth(bool test, bool write);
    PipelineBuilder& alphaBlend(bool premultiplied);
    // color = VK_FORMAT_UNDEFINED : pipeline de profondeur seule (cartes d'ombre, sans attachement couleur) ;
    // depthFormat = VK_FORMAT_UNDEFINED : pas de profondeur (passes plein écran).
    PipelineBuilder& formats(VkFormat color, VkFormat depthFormat);
    PipelineBuilder& cull(VkCullModeFlags mode);
    // Décalage de profondeur (cartes d'ombre : évite l'« acné » des surfaces qui s'ombrent elles-mêmes).
    PipelineBuilder& depthBias(float constant, float slope);
    // Mélange additif (halo lumineux : les niveaux se cumulent).
    PipelineBuilder& additiveBlend();

    VkPipeline build() const;

private:
    VkDevice device_;
    VkPipelineLayout layout_;
    std::filesystem::path vertexShader_;
    std::filesystem::path fragmentShader_;
    std::vector<VkVertexInputBindingDescription> bindings_;
    std::vector<VkVertexInputAttributeDescription> attributes_;
    bool depthTest_ = false;
    bool depthWrite_ = false;
    bool blend_ = false;
    bool premultiplied_ = false;
    VkCullModeFlags cull_ = VK_CULL_MODE_NONE;
    bool additive_ = false;
    bool bias_ = false;
    float biasConstant_ = 0.0f;
    float biasSlope_ = 0.0f;
    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
};

} // namespace afl
