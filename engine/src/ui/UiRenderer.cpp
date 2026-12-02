#include "afl/ui/UiRenderer.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/rhi/Shader.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <RmlUi/Core/DecorationTypes.h>
#include <RmlUi/Core/Dictionary.h>
#include <RmlUi/Core/Vertex.h>
#include <stb_image.h>

namespace afl {
namespace {

VkDeviceSize alignUp(VkDeviceSize value, VkDeviceSize alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

glm::vec4 toVec4(const Rml::ColourbPremultiplied& c) {
    return {c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f, c.alpha / 255.0f};
}

} // namespace

UiRenderer::UiRenderer(Renderer& renderer, const std::filesystem::path& shaderDir)
    : renderer_(renderer), device_(renderer.device().handle()) {
    const Device& device = renderer.device();
    uniformStride_ = alignUp(sizeof(DrawUniforms), device.limits().minUniformBufferOffsetAlignment);

    VkDescriptorSetLayoutBinding uniformBinding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1,
                                                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo uniformInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    uniformInfo.bindingCount = 1;
    uniformInfo.pBindings = &uniformBinding;
    AFL_VK(vkCreateDescriptorSetLayout(device_, &uniformInfo, nullptr, &uniformLayout_));

    VkDescriptorSetLayoutBinding textureBinding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo textureInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    textureInfo.bindingCount = 1;
    textureInfo.pBindings = &textureBinding;
    AFL_VK(vkCreateDescriptorSetLayout(device_, &textureInfo, nullptr, &textureLayout_));

    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 4},
                                          {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 4100;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = sizes;
    AFL_VK(vkCreateDescriptorPool(device_, &poolInfo, nullptr, &pool_));

    for (size_t i = 0; i < uniformRings_.size(); ++i) {
        uniformRings_[i] = Buffer(device, kUniformRingSize, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool_;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &uniformLayout_;
        AFL_VK(vkAllocateDescriptorSets(device_, &alloc, &uniformSets_[i]));
        VkDescriptorBufferInfo bufferInfo{uniformRings_[i].handle(), 0, sizeof(DrawUniforms)};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = uniformSets_[i];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    AFL_VK(vkCreateSampler(device_, &sampler, nullptr, &sampler_));

    createPipeline(shaderDir);
    const Rml::byte whitePixel[4] = {255, 255, 255, 255};
    white_ = createTexture(1, 1, whitePixel);
}

UiRenderer::~UiRenderer() {
    renderer_.flushDeletions();  // textures et géométries libérées par RmlUi utilisent encore notre pool
    delete white_;
    vkDestroySampler(device_, sampler_, nullptr);
    vkDestroyDescriptorPool(device_, pool_, nullptr);
    vkDestroyPipeline(device_, pipeline_, nullptr);
    vkDestroyPipelineLayout(device_, layout_, nullptr);
    vkDestroyDescriptorSetLayout(device_, textureLayout_, nullptr);
    vkDestroyDescriptorSetLayout(device_, uniformLayout_, nullptr);
}

void UiRenderer::createPipeline(const std::filesystem::path& shaderDir) {
    const VkDescriptorSetLayout setLayouts[] = {uniformLayout_, textureLayout_};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = 2;
    layoutInfo.pSetLayouts = setLayouts;
    AFL_VK(vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &layout_));

    ShaderModule vert(device_, shaderDir / "ui.vert.spv");
    ShaderModule frag(device_, shaderDir / "ui.frag.spv");
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert.handle();
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag.handle();
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{0, sizeof(Rml::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(Rml::Vertex, position))},
        {1, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<uint32_t>(offsetof(Rml::Vertex, colour))},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(Rml::Vertex, tex_coord))},
    };
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 3;
    vertexInput.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.blendEnable = VK_TRUE;  // alpha prémultiplié
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAttachment;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;

    const VkFormat colorFormat = renderer_.colorFormat();
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &colorFormat;
    rendering.depthAttachmentFormat = Renderer::depthFormat();
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vertexInput;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pColorBlendState = &blend;
    info.pDepthStencilState = &depth;
    info.pDynamicState = &dynamic;
    info.layout = layout_;
    AFL_VK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_));
}

void UiRenderer::beginFrame(VkCommandBuffer cmd, VkExtent2D extent) {
    cmd_ = cmd;
    extent_ = extent;
    uniformOffset_ = 0;
    // Repère de RmlUi : origine en haut à gauche, en pixels. En Vulkan, y = -1 est le haut de l'écran.
    projection_ = glm::ortho(0.0f, static_cast<float>(extent.width), 0.0f, static_cast<float>(extent.height), -1.0f, 1.0f);
    transform_ = projection_;
    scissorEnabled_ = false;
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    applyScissor();
}

// ------------------------------------------------------------------ géométrie
Rml::CompiledGeometryHandle UiRenderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                         Rml::Span<const int> indices) {
    const Device& device = renderer_.device();
    auto* geometry = new Geometry{
        Buffer(device, vertices.size() * sizeof(Rml::Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true),
        Buffer(device, indices.size() * sizeof(int), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, true),
        static_cast<uint32_t>(indices.size())};
    geometry->vertices.write(vertices.data(), vertices.size() * sizeof(Rml::Vertex));
    geometry->indices.write(indices.data(), indices.size() * sizeof(int));
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry);
}

void UiRenderer::RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                                Rml::TextureHandle texture) {
    draw(geometry, translation, texture, nullptr);
}

void UiRenderer::ReleaseGeometry(Rml::CompiledGeometryHandle geometry) {
    auto* g = reinterpret_cast<Geometry*>(geometry);
    renderer_.deferDestroy([g] { delete g; });
}

void UiRenderer::draw(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture,
                      const Gradient* gradient) {
    const auto* geometry = reinterpret_cast<const Geometry*>(handle);
    if (!geometry || geometry->indexCount == 0) {
        return;
    }
    if (uniformOffset_ + uniformStride_ > kUniformRingSize) {
        AFL_WARN("Trop d'éléments d'interface dans la frame : dessin ignoré");
        return;
    }
    DrawUniforms uniforms{};
    uniforms.transform = transform_;
    uniforms.translationMode = {translation.x, translation.y, gradient ? 1.0f : 0.0f,
                                gradient ? static_cast<float>(gradient->stopCount) : 0.0f};
    if (gradient) {
        uniforms.gradientPV = {gradient->p, gradient->v};
        uniforms.stopColors = gradient->colors;
        for (int i = 0; i < kMaxStops; ++i) {
            uniforms.stopPositions[static_cast<size_t>(i / 4)][i % 4] = gradient->positions[static_cast<size_t>(i)];
        }
        uniforms.gradientFunction = {gradient->function, gradient->repeating ? 1 : 0, 0, 0};
    }
    Buffer& ring = uniformRings_[renderer_.frameIndex()];
    ring.write(&uniforms, sizeof(uniforms), uniformOffset_);
    const auto dynamicOffset = static_cast<uint32_t>(uniformOffset_);
    uniformOffset_ += uniformStride_;

    const auto* entry = texture ? reinterpret_cast<const TextureEntry*>(texture) : white_;
    const VkDescriptorSet sets[] = {uniformSets_[renderer_.frameIndex()], entry->descriptor};
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 2, sets, 1, &dynamicOffset);
    const VkBuffer vertexBuffer = geometry->vertices.handle();
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd_, 0, 1, &vertexBuffer, &zero);
    vkCmdBindIndexBuffer(cmd_, geometry->indices.handle(), 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd_, geometry->indexCount, 1, 0, 0, 0);
}

// ------------------------------------------------------------------ textures
UiRenderer::TextureEntry* UiRenderer::createTexture(uint32_t width, uint32_t height, const Rml::byte* pixels) {
    auto* entry = new TextureEntry;
    const auto bytes = std::span(reinterpret_cast<const std::byte*>(pixels), size_t{width} * height * 4);
    entry->texture = std::make_unique<Texture>(renderer_.device(), width, height, VK_FORMAT_R8G8B8A8_UNORM, bytes);

    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &textureLayout_;
    AFL_VK(vkAllocateDescriptorSets(device_, &alloc, &entry->descriptor));
    VkDescriptorImageInfo image{sampler_, entry->texture->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = entry->descriptor;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    return entry;
}

Rml::TextureHandle UiRenderer::LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) {
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(source.c_str(), &width, &height, &channels, 4);
    if (!pixels) {
        AFL_WARN("Image d'interface introuvable ou illisible : {}", source);
        return 0;
    }
    const size_t count = size_t(width) * size_t(height);
    for (size_t i = 0; i < count; ++i) {  // RmlUi attend de l'alpha prémultiplié
        stbi_uc* p = pixels + i * 4;
        for (int c = 0; c < 3; ++c) {
            p[c] = static_cast<stbi_uc>(p[c] * p[3] / 255);
        }
    }
    auto* entry = createTexture(static_cast<uint32_t>(width), static_cast<uint32_t>(height), pixels);
    stbi_image_free(pixels);
    dimensions = {width, height};
    return reinterpret_cast<Rml::TextureHandle>(entry);
}

Rml::TextureHandle UiRenderer::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions) {
    auto* entry = createTexture(static_cast<uint32_t>(dimensions.x), static_cast<uint32_t>(dimensions.y), source.data());
    return reinterpret_cast<Rml::TextureHandle>(entry);
}

void UiRenderer::ReleaseTexture(Rml::TextureHandle texture) {
    auto* entry = reinterpret_cast<TextureEntry*>(texture);
    VkDevice device = device_;
    VkDescriptorPool pool = pool_;
    renderer_.deferDestroy([entry, device, pool] {
        vkFreeDescriptorSets(device, pool, 1, &entry->descriptor);
        delete entry;
    });
}

// ------------------------------------------------------------------ découpe et transformations
void UiRenderer::EnableScissorRegion(bool enable) {
    scissorEnabled_ = enable;
    applyScissor();
}

void UiRenderer::SetScissorRegion(Rml::Rectanglei region) {
    const int x = std::max(region.Left(), 0);
    const int y = std::max(region.Top(), 0);
    scissor_.offset = {x, y};
    scissor_.extent = {static_cast<uint32_t>(std::max(region.Right() - x, 0)),
                       static_cast<uint32_t>(std::max(region.Bottom() - y, 0))};
    applyScissor();
}

void UiRenderer::applyScissor() {
    const VkRect2D full{{0, 0}, extent_};
    vkCmdSetScissor(cmd_, 0, 1, scissorEnabled_ ? &scissor_ : &full);
    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent_.width), static_cast<float>(extent_.height), 0.0f, 1.0f};
    vkCmdSetViewport(cmd_, 0, 1, &viewport);
}

void UiRenderer::SetTransform(const Rml::Matrix4f* transform) {
    transform_ = transform ? projection_ * glm::make_mat4(transform->data()) : projection_;
}

// ------------------------------------------------------------------ dégradés CSS
Rml::CompiledShaderHandle UiRenderer::CompileShader(const Rml::String& name, const Rml::Dictionary& parameters) {
    auto gradient = std::make_unique<Gradient>();
    gradient->repeating = Rml::Get(parameters, "repeating", false);
    if (name == "linear-gradient") {
        gradient->function = 0;
        gradient->p = {Rml::Get(parameters, "p0", Rml::Vector2f(0.f)).x, Rml::Get(parameters, "p0", Rml::Vector2f(0.f)).y};
        const auto p1 = Rml::Get(parameters, "p1", Rml::Vector2f(0.f));
        gradient->v = glm::vec2(p1.x, p1.y) - gradient->p;
    } else if (name == "radial-gradient") {
        gradient->function = 1;
        const auto center = Rml::Get(parameters, "center", Rml::Vector2f(0.f));
        const auto radius = Rml::Get(parameters, "radius", Rml::Vector2f(1.f));
        gradient->p = {center.x, center.y};
        gradient->v = {1.0f / radius.x, 1.0f / radius.y};
    } else if (name == "conic-gradient") {
        gradient->function = 2;
        const auto center = Rml::Get(parameters, "center", Rml::Vector2f(0.f));
        const float angle = Rml::Get(parameters, "angle", 0.f);
        gradient->p = {center.x, center.y};
        gradient->v = {std::cos(angle), std::sin(angle)};
    } else {
        AFL_WARN("Effet d'interface non pris en charge : {}", name);
        return 0;
    }
    auto it = parameters.find("color_stop_list");
    if (it == parameters.end() || it->second.GetType() != Rml::Variant::COLORSTOPLIST) {
        return 0;
    }
    const auto& stops = it->second.GetReference<Rml::ColorStopList>();
    gradient->stopCount = std::min(static_cast<int>(stops.size()), kMaxStops);
    for (int i = 0; i < gradient->stopCount; ++i) {
        const auto& stop = stops[static_cast<size_t>(i)];
        gradient->colors[static_cast<size_t>(i)] = toVec4(stop.color);
        gradient->positions[static_cast<size_t>(i)] = stop.position.number;
    }
    return reinterpret_cast<Rml::CompiledShaderHandle>(gradient.release());
}

void UiRenderer::RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                              Rml::Vector2f translation, Rml::TextureHandle texture) {
    draw(geometry, translation, texture, reinterpret_cast<const Gradient*>(shader));
}

void UiRenderer::ReleaseShader(Rml::CompiledShaderHandle shader) {
    delete reinterpret_cast<Gradient*>(shader);
}

} // namespace afl
