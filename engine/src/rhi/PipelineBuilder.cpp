#include "afl/rhi/PipelineBuilder.hpp"
#include "afl/core/Error.hpp"
#include "afl/rhi/Shader.hpp"

namespace afl {

PipelineBuilder::PipelineBuilder(VkDevice device, VkPipelineLayout layout) : device_(device), layout_(layout) {}

PipelineBuilder& PipelineBuilder::shaders(const std::filesystem::path& vertexSpv, const std::filesystem::path& fragmentSpv) {
    vertexShader_ = vertexSpv;
    fragmentShader_ = fragmentSpv;
    return *this;
}

PipelineBuilder& PipelineBuilder::vertexBinding(uint32_t stride) {
    bindings_.push_back({static_cast<uint32_t>(bindings_.size()), stride, VK_VERTEX_INPUT_RATE_VERTEX});
    return *this;
}

PipelineBuilder& PipelineBuilder::vertexAttribute(uint32_t location, VkFormat format, uint32_t offset) {
    attributes_.push_back({location, static_cast<uint32_t>(bindings_.size() - 1), format, offset});
    return *this;
}

PipelineBuilder& PipelineBuilder::depth(bool test, bool write) {
    depthTest_ = test;
    depthWrite_ = write;
    return *this;
}

PipelineBuilder& PipelineBuilder::alphaBlend(bool premultiplied) {
    blend_ = true;
    premultiplied_ = premultiplied;
    return *this;
}

PipelineBuilder& PipelineBuilder::formats(VkFormat color, VkFormat depthFormat) {
    colorFormat_ = color;
    depthFormat_ = depthFormat;
    return *this;
}

PipelineBuilder& PipelineBuilder::cull(VkCullModeFlags mode) {
    cull_ = mode;
    return *this;
}

PipelineBuilder& PipelineBuilder::depthBias(float constant, float slope) {
    bias_ = true;
    biasConstant_ = constant;
    biasSlope_ = slope;
    return *this;
}

PipelineBuilder& PipelineBuilder::additiveBlend() {
    blend_ = true;
    additive_ = true;
    return *this;
}

VkPipeline PipelineBuilder::build() const {
    ShaderModule vert(device_, vertexShader_);
    ShaderModule frag(device_, fragmentShader_);
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert.handle();
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag.handle();
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings_.size());
    vertexInput.pVertexBindingDescriptions = bindings_.data();
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes_.size());
    vertexInput.pVertexAttributeDescriptions = attributes_.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = cull_;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    if (bias_) {
        raster.depthBiasEnable = VK_TRUE;
        raster.depthBiasConstantFactor = biasConstant_;
        raster.depthBiasSlopeFactor = biasSlope_;
    }
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depthState.depthTestEnable = depthTest_;
    depthState.depthWriteEnable = depthWrite_;
    depthState.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState attachment{};
    attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (blend_) {
        attachment.blendEnable = VK_TRUE;
        attachment.srcColorBlendFactor = premultiplied_ || additive_ ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = additive_ ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp = VK_BLEND_OP_ADD;
        attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    const bool hasColor = colorFormat_ != VK_FORMAT_UNDEFINED;
    blend.attachmentCount = hasColor ? 1 : 0;
    blend.pAttachments = hasColor ? &attachment : nullptr;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;

    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = hasColor ? 1 : 0;
    rendering.pColorAttachmentFormats = hasColor ? &colorFormat_ : nullptr;
    rendering.depthAttachmentFormat = depthFormat_;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vertexInput;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depthState;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = layout_;
    VkPipeline pipeline = VK_NULL_HANDLE;
    AFL_VK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
    return pipeline;
}

} // namespace afl
