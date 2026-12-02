#pragma once

#include <array>
#include <filesystem>
#include <memory>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <RmlUi/Core/RenderInterface.h>
#include <volk.h>

#include "afl/rhi/Gpu.hpp"

namespace afl {

class Renderer;

// Rendu Vulkan de l'interface RmlUi : géométrie, textures (images, polices), dégradés CSS,
// transformations et découpes rectangulaires. Les ressources libérées passent par la
// destruction différée du Renderer : jamais détruites pendant que le GPU les lit.
class UiRenderer final : public Rml::RenderInterface {
public:
    UiRenderer(Renderer& renderer, const std::filesystem::path& shaderDir);
    ~UiRenderer() override;

    // À appeler au début de chaque frame, avant Rml::Context::Render().
    void beginFrame(VkCommandBuffer cmd, VkExtent2D extent);

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;
    void SetTransform(const Rml::Matrix4f* transform) override;

    Rml::CompiledShaderHandle CompileShader(const Rml::String& name, const Rml::Dictionary& parameters) override;
    void RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                      Rml::Vector2f translation, Rml::TextureHandle texture) override;
    void ReleaseShader(Rml::CompiledShaderHandle shader) override;

private:
    static constexpr int kMaxStops = 16;
    static constexpr VkDeviceSize kUniformRingSize = 2 * 1024 * 1024;

    struct DrawUniforms {
        glm::mat4 transform;
        glm::vec4 translationMode;
        glm::vec4 gradientPV;
        std::array<glm::vec4, kMaxStops> stopColors;
        std::array<glm::vec4, kMaxStops / 4> stopPositions;
        glm::ivec4 gradientFunction;
    };
    struct Geometry {
        Buffer vertices;
        Buffer indices;
        uint32_t indexCount = 0;
    };
    struct TextureEntry {
        std::unique_ptr<Texture> texture;
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
    };
    struct Gradient {
        int function = 0;
        bool repeating = false;
        glm::vec2 p{0.0f};
        glm::vec2 v{0.0f};
        int stopCount = 0;
        std::array<glm::vec4, kMaxStops> colors{};
        std::array<float, kMaxStops> positions{};
    };

    void createPipeline(const std::filesystem::path& shaderDir);
    TextureEntry* createTexture(uint32_t width, uint32_t height, const Rml::byte* rgbaPremultiplied);
    void draw(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation, Rml::TextureHandle texture,
              const Gradient* gradient);
    void applyScissor();

    Renderer& renderer_;
    VkDevice device_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout uniformLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout textureLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::array<Buffer, 2> uniformRings_;
    std::array<VkDescriptorSet, 2> uniformSets_{};
    VkDeviceSize uniformStride_ = 0;
    VkDeviceSize uniformOffset_ = 0;
    TextureEntry* white_ = nullptr;

    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    glm::mat4 projection_{1.0f};
    glm::mat4 transform_{1.0f};
    bool scissorEnabled_ = false;
    VkRect2D scissor_{};
};

} // namespace afl
