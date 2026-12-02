#include "afl/renderer/SceneRenderer.hpp"

#include <algorithm>
#include <filesystem>
#include <vector>

#include <stb_image.h>
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/rhi/PipelineBuilder.hpp"
#include "afl/scene/Vertex.hpp"

namespace afl {
namespace {

VkPipelineLayout makePipelineLayout(VkDevice device, std::initializer_list<VkDescriptorSetLayout> sets,
                                    uint32_t pushSize) {
    VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, pushSize};
    VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount = static_cast<uint32_t>(sets.size());
    info.pSetLayouts = sets.begin();
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &push;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    AFL_VK(vkCreatePipelineLayout(device, &info, nullptr, &layout));
    return layout;
}

} // namespace

SceneRenderer::SceneRenderer(Renderer& renderer, const std::filesystem::path& shaderDir,
                             const std::filesystem::path& surfaceDir)
    : renderer_(renderer), device_(renderer.device().handle()) {
    const auto allStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    {   // Ensemble 0 : uniformes de la scène, cartes d'ombre (comparaison), bibliothèque de matières (couleur, relief).
        const VkDescriptorSetLayoutBinding bindings[5] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, allStages, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 5;
        info.pBindings = bindings;
        AFL_VK(vkCreateDescriptorSetLayout(device_, &info, nullptr, &sceneLayout_));
    }
    {
        VkDescriptorSetLayoutBinding bindings[3];
        for (uint32_t b = 0; b < 3; ++b) {
            bindings[b] = {b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        }
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 3;
        info.pBindings = bindings;
        AFL_VK(vkCreateDescriptorSetLayout(device_, &info, nullptr, &jointsLayout_));
    }
    {   // Ensemble 2 : matériau (couleur de base, carte de relief).
        const VkDescriptorSetLayoutBinding bindings[2] = {
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 2;
        info.pBindings = bindings;
        AFL_VK(vkCreateDescriptorSetLayout(device_, &info, nullptr, &materialLayout_));
    }
    meshLayout_ = makePipelineLayout(device_, {sceneLayout_, jointsLayout_, materialLayout_}, sizeof(MeshPush));
    colorLayout_ = makePipelineLayout(device_, {sceneLayout_}, sizeof(ColorPush));

    addPool();

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = VK_LOD_CLAMP_NONE;
    sampler.mipLodBias = -0.5f;  // textures un peu plus nettes (visages vus de loin)
    if (renderer.device().anisotropy()) {
        sampler.anisotropyEnable = VK_TRUE;
        sampler.maxAnisotropy = std::min(8.0f, renderer.device().limits().maxSamplerAnisotropy);
    }
    AFL_VK(vkCreateSampler(device_, &sampler, nullptr, &sampler_));

    loadSurfaceLibrary(surfaceDir);
    createShadowResources();
    for (size_t i = 0; i < sceneBuffers_.size(); ++i) {
        sceneBuffers_[i] = Buffer(renderer.device(), sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        sceneSets_[i] = allocate(sceneLayout_);
        writeSceneSet(sceneSets_[i], sceneBuffers_[i].handle(), shadowArrayView_, pointArrayView_);
        for (int c = 0; c < kShadowSlots; ++c) {
            shadowBuffers_[i][static_cast<size_t>(c)] =
                Buffer(renderer.device(), sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
            shadowSets_[i][static_cast<size_t>(c)] = allocate(sceneLayout_);
            writeSceneSet(shadowSets_[i][static_cast<size_t>(c)], shadowBuffers_[i][static_cast<size_t>(c)].handle(),
                          dummyShadowView_, dummyShadowView_);
        }
    }
    const std::byte white[4] = {std::byte{255}, std::byte{255}, std::byte{255}, std::byte{255}};
    white_ = std::make_unique<Texture>(renderer.device(), 1, 1, VK_FORMAT_R8G8B8A8_UNORM, white);
    const std::byte flat[4] = {std::byte{128}, std::byte{128}, std::byte{255}, std::byte{255}};
    flatNormal_ = std::make_unique<Texture>(renderer.device(), 1, 1, VK_FORMAT_R8G8B8A8_UNORM, flat);

    const VkFormat color = Renderer::sceneFormat();  // la scène se dessine en HDR (post-traitement ensuite)
    const VkFormat depth = Renderer::depthFormat();
    auto mesh = [&] {
        PipelineBuilder builder(device_, meshLayout_);
        builder.shaders(shaderDir / "mesh.vert.spv", shaderDir / "mesh.frag.spv")
            .vertexBinding(sizeof(SkinnedVertex))
            .vertexAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinnedVertex, position))
            .vertexAttribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SkinnedVertex, normal))
            .vertexAttribute(2, VK_FORMAT_R32G32_SFLOAT, offsetof(SkinnedVertex, uv))
            .vertexAttribute(3, VK_FORMAT_R16G16B16A16_UINT, offsetof(SkinnedVertex, joints))
            .vertexAttribute(4, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SkinnedVertex, weights))
            .formats(color, depth);
        return builder;
    };
    meshOpaque_ = mesh().depth(true, true).build();
    meshBlend_ = mesh().depth(true, false).alphaBlend(false).build();
    meshOutline_ = mesh().shaders(shaderDir / "outline.vert.spv", shaderDir / "outline.frag.spv")
                       .depth(true, true).cull(VK_CULL_MODE_FRONT_BIT).build();

    auto colorMesh = [&] {
        PipelineBuilder builder(device_, colorLayout_);
        builder.shaders(shaderDir / "color.vert.spv", shaderDir / "color.frag.spv")
            .vertexBinding(sizeof(ColorVertex))
            .vertexAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ColorVertex, position))
            .vertexAttribute(1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ColorVertex, color))
            .formats(color, depth);
        return builder;
    };
    colorOpaque_ = colorMesh().depth(true, true).build();
    colorBlend_ = colorMesh().depth(true, false).alphaBlend(false).build();
    // Ombres : profondeur seule, décalage contre l'« acné », sans élimination des faces (feuilles, voiles).
    meshShadow_ = mesh().shaders(shaderDir / "mesh.vert.spv", shaderDir / "shadow.frag.spv")
                      .formats(VK_FORMAT_UNDEFINED, depth).depth(true, true).depthBias(1.25f, 1.75f).build();
    colorShadow_ = colorMesh().shaders(shaderDir / "color.vert.spv", shaderDir / "shadow_color.frag.spv")
                       .formats(VK_FORMAT_UNDEFINED, depth).depth(true, true).depthBias(1.25f, 1.75f).build();
}

void SceneRenderer::writeSceneSet(VkDescriptorSet set, VkBuffer buffer, VkImageView shadow, VkImageView pointShadow) {
    VkDescriptorBufferInfo info{buffer, 0, sizeof(SceneUniforms)};
    const VkDescriptorImageInfo images[4] = {{shadowSampler_, shadow, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                             {shadowSampler_, pointShadow, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                             {sampler_, surfaceAlbedo_->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                             {sampler_, surfaceNormal_->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet writes[5]{};
    for (auto& w : writes) w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &info;
    for (uint32_t b = 1; b < 5; ++b) {
        writes[b].dstSet = set;
        writes[b].dstBinding = b;
        writes[b].descriptorCount = 1;
        writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[b].pImageInfo = &images[b - 1];
    }
    vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
}

void SceneRenderer::loadSurfaceLibrary(const std::filesystem::path& dir) {
    // Couches dans l'ordre des numéros de fichier (<nn>_<nom>_albedo.png) : le même que shaders/surface_library.glsl.
    std::vector<std::filesystem::path> albedos;
    std::error_code ec;
    if (!dir.empty()) {
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.path().filename().string().ends_with("_albedo.png")) albedos.push_back(entry.path());
        }
    }
    std::sort(albedos.begin(), albedos.end());
    std::vector<std::byte> albedoPixels;
    std::vector<std::byte> normalPixels;
    int size = 0;
    auto append = [&](const std::filesystem::path& file, std::vector<std::byte>& out) {
        int w = 0;
        int h = 0;
        int channels = 0;
        stbi_uc* pixels = stbi_load(file.string().c_str(), &w, &h, &channels, 4);
        const bool ok = pixels && w == h && (size == 0 || w == size);
        if (ok) {
            size = w;
            const auto* bytes = reinterpret_cast<const std::byte*>(pixels);
            out.insert(out.end(), bytes, bytes + size_t(w) * size_t(h) * 4);
        }
        if (pixels) stbi_image_free(pixels);
        return ok;
    };
    bool complete = true;
    for (const auto& albedo : albedos) {
        std::string normal = albedo.string();
        normal.replace(normal.size() - 10, 10, "normal.png");  // "albedo.png" -> "normal.png"
        if (!append(albedo, albedoPixels) || !append(normal, normalPixels)) {
            AFL_ERROR("Matière du décor illisible ou de taille différente : {}", albedo.string());
            complete = false;
            break;
        }
    }
    auto layers = static_cast<uint32_t>(albedos.size());
    if (!complete || layers < 2) {
        // Bibliothèque absente ou abîmée : deux couches neutres (gris moyen, relief plat) gardent un tableau de
        // textures valide ; le décor n'a alors que ses détails procéduraux.
        AFL_WARN("Bibliothèque de matières indisponible ({}) : relancer tools/library/fetch_surfaces.py", dir.string());
        albedoPixels.clear();
        normalPixels.clear();
        size = 1;
        for (int i = 0; i < 2; ++i) {
            for (int c : {128, 128, 128, 255}) albedoPixels.push_back(static_cast<std::byte>(c));
            for (int c : {128, 128, 255, 255}) normalPixels.push_back(static_cast<std::byte>(c));
        }
        layers = 2;
    }
    const auto side = static_cast<uint32_t>(size);
    surfaceAlbedo_ = std::make_unique<Texture>(renderer_.device(), side, side, VK_FORMAT_R8G8B8A8_UNORM, albedoPixels,
                                               true, layers);
    surfaceNormal_ = std::make_unique<Texture>(renderer_.device(), side, side, VK_FORMAT_R8G8B8A8_UNORM, normalPixels,
                                               true, layers);
    AFL_INFO("Bibliothèque de matières : {} couches de {} px", layers, side);
}

void SceneRenderer::setShadowQuality(uint32_t cascadeSize, uint32_t lampSize) {
    cascadeSize = std::clamp(cascadeSize, 256u, 8192u);
    if (cascadeSize == shadowSize_ && lampSize == pointShadowSize_) return;
    // Changement d'option (rare) : on attend que le GPU ait fini de lire les cartes avant de les remplacer.
    renderer_.device().waitIdle();
    destroyShadowMaps();
    shadowSize_ = cascadeSize;
    pointShadowSize_ = lampSize;
    createShadowMaps(false);
    for (size_t i = 0; i < sceneBuffers_.size(); ++i) {
        writeSceneSet(sceneSets_[i], sceneBuffers_[i].handle(), shadowArrayView_, pointArrayView_);
    }
}

void SceneRenderer::destroyShadowMaps() {
    vkDestroyImageView(device_, shadowArrayView_, nullptr);
    for (VkImageView& v : shadowLayerViews_) vkDestroyImageView(device_, std::exchange(v, VK_NULL_HANDLE), nullptr);
    vkDestroyImageView(device_, pointArrayView_, nullptr);
    for (VkImageView& v : pointLayerViews_) vkDestroyImageView(device_, std::exchange(v, VK_NULL_HANDLE), nullptr);
    vmaDestroyImage(renderer_.device().allocator(), pointImage_, pointAllocation_);
    vmaDestroyImage(renderer_.device().allocator(), shadowImage_, shadowAllocation_);
    shadowArrayView_ = pointArrayView_ = VK_NULL_HANDLE;
    shadowImage_ = pointImage_ = VK_NULL_HANDLE;
}

void SceneRenderer::createShadowResources() {
    createShadowMaps(true);
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;  // comparaison filtrée : bords d'ombre adoucis
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sampler.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    AFL_VK(vkCreateSampler(device_, &sampler, nullptr, &shadowSampler_));
}

void SceneRenderer::createShadowMaps(bool withDummy) {
    Device& device = renderer_.device();
    auto makeDepthArray = [&](uint32_t size, uint32_t layers, VkImage& image, VmaAllocation& allocation) {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = Renderer::depthFormat();
        info.extent = {size, size, 1};
        info.mipLevels = 1;
        info.arrayLayers = layers;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        AFL_VK(vmaCreateImage(device.allocator(), &info, &alloc, &image, &allocation, nullptr));
    };
    auto makeView = [&](VkImage image, VkImageViewType type, uint32_t layer, uint32_t count) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = image;
        view.viewType = type;
        view.format = Renderer::depthFormat();
        view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, layer, count};
        VkImageView out = VK_NULL_HANDLE;
        AFL_VK(vkCreateImageView(device_, &view, nullptr, &out));
        return out;
    };
    makeDepthArray(shadowSize_, SceneUniforms::kCascades, shadowImage_, shadowAllocation_);
    shadowArrayView_ = makeView(shadowImage_, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, SceneUniforms::kCascades);
    for (int c = 0; c < SceneUniforms::kCascades; ++c) {
        shadowLayerViews_[static_cast<size_t>(c)] = makeView(shadowImage_, VK_IMAGE_VIEW_TYPE_2D, static_cast<uint32_t>(c), 1);
    }
    // Ombres des lampes coupées : une carte d'un texel (toujours lisible par les shaders, jamais dessinée).
    makeDepthArray(std::max(pointShadowSize_, 1u), SceneUniforms::kPointFaces, pointImage_, pointAllocation_);
    pointArrayView_ = makeView(pointImage_, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, SceneUniforms::kPointFaces);
    for (int f = 0; f < SceneUniforms::kPointFaces; ++f) {
        pointLayerViews_[static_cast<size_t>(f)] = makeView(pointImage_, VK_IMAGE_VIEW_TYPE_2D, static_cast<uint32_t>(f), 1);
    }
    if (withDummy) {
        makeDepthArray(1, SceneUniforms::kCascades, dummyShadow_, dummyAllocation_);
        dummyShadowView_ = makeView(dummyShadow_, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, SceneUniforms::kCascades);
    }
    // Les cartes sont lisibles dès le départ (vides : « pas d'ombre » tant qu'aucune n'est dessinée).
    std::vector<VkImage> fresh{shadowImage_, pointImage_};
    if (withDummy) fresh.push_back(dummyShadow_);
    device.immediateSubmit([&](VkCommandBuffer cmd) {
        for (VkImage image : fresh) {
            VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            b.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            b.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
            b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = image;
            b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.imageMemoryBarrierCount = 1;
            dep.pImageMemoryBarriers = &b;
            vkCmdPipelineBarrier2(cmd, &dep);
            const VkClearDepthStencilValue far{1.0f, 0};
            vkCmdClearDepthStencilImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far, 1, &b.subresourceRange);
            b.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
            b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            vkCmdPipelineBarrier2(cmd, &dep);
        }
    });
}

void SceneRenderer::renderShadows(VkCommandBuffer cmd, const SceneUniforms& base,
                                  const std::array<glm::mat4, SceneUniforms::kCascades>& lightViewProj,
                                  const std::function<void()>& draw) {
    renderDepthViews(cmd, shadowImage_, shadowLayerViews_.data(), SceneUniforms::kCascades, shadowSize_, 0, base,
                     lightViewProj.data(), draw);
}

void SceneRenderer::renderPointShadows(VkCommandBuffer cmd, const SceneUniforms& base,
                                       const std::array<glm::mat4, SceneUniforms::kPointFaces>& faceViewProj, int count,
                                       const std::function<void()>& draw) {
    if (count <= 0 || pointShadowSize_ == 0) return;
    renderDepthViews(cmd, pointImage_, pointLayerViews_.data(), std::min(count, SceneUniforms::kPointLights) * 6,
                     pointShadowSize_, SceneUniforms::kCascades, base, faceViewProj.data(), draw);
}

void SceneRenderer::renderDepthViews(VkCommandBuffer cmd, VkImage image, const VkImageView* layerViews, int layerCount,
                                     uint32_t size, int slot0, const SceneUniforms& base, const glm::mat4* viewProj,
                                     const std::function<void()>& draw) {
    const uint32_t frame = renderer_.frameIndex();
    auto layers = [&](VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                      VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
        VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        b.srcStageMask = srcStage;
        b.srcAccessMask = srcAccess;
        b.dstStageMask = dstStage;
        b.dstAccessMask = dstAccess;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
    };
    constexpr VkPipelineStageFlags2 depthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    // Les couches non redessinées gardent leur contenu : la transition part de l'état lisible (pas « indéfini »).
    layers(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
           VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, depthStages,
           VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    const std::optional<Frustum> previous = frustum_;
    for (int c = 0; c < layerCount; ++c) {
        const int slot = slot0 + c;
        SceneUniforms uniforms = base;
        uniforms.viewProj = viewProj[c];
        shadowBuffers_[frame][static_cast<size_t>(slot)].write(&uniforms, sizeof(uniforms));
        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depth.imageView = layerViews[c];
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea = {{0, 0}, {size, size}};
        info.layerCount = 1;
        info.pDepthAttachment = &depth;
        vkCmdBeginRendering(cmd, &info);
        const VkViewport viewport{0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
        const VkRect2D scissor{{0, 0}, {size, size}};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        shadowCascade_ = slot;
        skip_ = false;
        frustum_ = Frustum(viewProj[c], false);   // ce qui est hors de cette carte n'y projette rien
        draw();
        vkCmdEndRendering(cmd);
    }
    shadowCascade_ = -1;
    skip_ = false;
    frustum_ = previous;
    layers(VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, depthStages,
           VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
           VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

SceneRenderer::~SceneRenderer() {
    renderer_.flushDeletions();
    white_.reset();
    flatNormal_.reset();
    surfaceAlbedo_.reset();
    surfaceNormal_.reset();
    fileTextures_.clear();
    for (VkPipeline p : {meshOpaque_, meshBlend_, meshOutline_, colorOpaque_, colorBlend_, meshShadow_, colorShadow_}) {
        vkDestroyPipeline(device_, p, nullptr);
    }
    vkDestroySampler(device_, shadowSampler_, nullptr);
    destroyShadowMaps();
    vkDestroyImageView(device_, dummyShadowView_, nullptr);
    vmaDestroyImage(renderer_.device().allocator(), dummyShadow_, dummyAllocation_);
    vkDestroyPipelineLayout(device_, meshLayout_, nullptr);
    vkDestroyPipelineLayout(device_, colorLayout_, nullptr);
    vkDestroySampler(device_, sampler_, nullptr);
    for (VkDescriptorPool p : pools_) vkDestroyDescriptorPool(device_, p, nullptr);
    for (VkDescriptorSetLayout l : {sceneLayout_, jointsLayout_, materialLayout_}) {
        vkDestroyDescriptorSetLayout(device_, l, nullptr);
    }
}

void SceneRenderer::beginFrame(VkCommandBuffer cmd, const SceneUniforms& uniforms) {
    const uint32_t frame = renderer_.frameIndex();
    sceneBuffers_[frame].write(&uniforms, sizeof(uniforms));
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 1, &sceneSets_[frame], 0, nullptr);
}

void SceneRenderer::bindMesh(VkCommandBuffer cmd, Phase phase) const {
    if (shadowCascade_ >= 0) {  // carte d'ombre : phase opaque seulement
        skip_ = phase != Phase::Opaque;
        if (skip_) return;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshShadow_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 1,
                                &shadowSets_[renderer_.frameIndex()][static_cast<size_t>(shadowCascade_)], 0, nullptr);
        return;
    }
    const VkPipeline pipeline = phase == Phase::Opaque ? meshOpaque_ : phase == Phase::Outline ? meshOutline_ : meshBlend_;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 1,
                            &sceneSets_[renderer_.frameIndex()], 0, nullptr);
}

void SceneRenderer::bindColor(VkCommandBuffer cmd, Phase phase) const {
    if (shadowCascade_ >= 0) {
        skip_ = phase != Phase::Opaque;
        if (skip_) return;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, colorShadow_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, colorLayout_, 0, 1,
                                &shadowSets_[renderer_.frameIndex()][static_cast<size_t>(shadowCascade_)], 0, nullptr);
        return;
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, phase == Phase::Opaque ? colorOpaque_ : colorBlend_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, colorLayout_, 0, 1,
                            &sceneSets_[renderer_.frameIndex()], 0, nullptr);
}

VkDescriptorPool SceneRenderer::addPool() {
    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 48},
                                          {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1536},
                                          {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 2568;
    poolInfo.poolSizeCount = 3;
    poolInfo.pPoolSizes = sizes;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    AFL_VK(vkCreateDescriptorPool(device_, &poolInfo, nullptr, &pool));
    pools_.push_back(pool);
    if (pools_.size() > 1) AFL_INFO("Réserve de descripteurs n°{} ouverte", pools_.size());
    return pool;
}

VkDescriptorSet SceneRenderer::allocate(VkDescriptorSetLayout layout) {
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    // Les réserves existantes d'abord (des ensembles ont pu y être libérés), une nouvelle si toutes sont pleines.
    for (VkDescriptorPool pool : pools_) {
        alloc.descriptorPool = pool;
        const VkResult r = vkAllocateDescriptorSets(device_, &alloc, &set);
        if (r == VK_SUCCESS) {
            setPool_[set] = pool;
            return set;
        }
        if (r != VK_ERROR_OUT_OF_POOL_MEMORY && r != VK_ERROR_FRAGMENTED_POOL) AFL_VK(r);
    }
    alloc.descriptorPool = addPool();
    AFL_VK(vkAllocateDescriptorSets(device_, &alloc, &set));
    setPool_[set] = alloc.descriptorPool;
    return set;
}

VkDescriptorSet SceneRenderer::allocateMaterial(VkImageView view, VkImageView normal) {
    VkDescriptorSet set = allocate(materialLayout_);
    const VkDescriptorImageInfo images[2] = {
        {sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {sampler_, normal ? normal : flatNormal_->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet writes[2];
    for (uint32_t b = 0; b < 2; ++b) {
        writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[b].dstSet = set;
        writes[b].dstBinding = b;
        writes[b].descriptorCount = 1;
        writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[b].pImageInfo = &images[b];
    }
    vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);
    return set;
}

VkImageView SceneRenderer::fileTexture(const std::filesystem::path& file, bool srgb) {
    const std::string key = file.generic_string() + (srgb ? "#srgb" : "#lin");
    if (const auto it = fileTextures_.find(key); it != fileTextures_.end()) return it->second ? it->second->view() : VK_NULL_HANDLE;
    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(file.string().c_str(), &w, &h, &channels, 4);
    if (!pixels) {
        AFL_WARN("Texture illisible : {}", file.string());
        fileTextures_[key] = nullptr;
        return VK_NULL_HANDLE;
    }
    const auto bytes = std::span(reinterpret_cast<const std::byte*>(pixels), size_t(w) * size_t(h) * 4);
    auto texture = std::make_unique<Texture>(renderer_.device(), static_cast<uint32_t>(w), static_cast<uint32_t>(h),
                                             srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, bytes, true);
    stbi_image_free(pixels);
    const VkImageView view = texture->view();
    fileTextures_[key] = std::move(texture);
    return view;
}

VkDescriptorSet SceneRenderer::allocateSkinning(VkBuffer joints, VkBuffer morphDeltas, VkBuffer morphWeights) {
    VkDescriptorSet set = allocate(jointsLayout_);
    const VkDescriptorBufferInfo infos[3] = {{joints, 0, VK_WHOLE_SIZE},
                                             {morphDeltas, 0, VK_WHOLE_SIZE},
                                             {morphWeights, 0, VK_WHOLE_SIZE}};
    VkWriteDescriptorSet writes[3];
    for (uint32_t b = 0; b < 3; ++b) {
        writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[b].dstSet = set;
        writes[b].dstBinding = b;
        writes[b].descriptorCount = 1;
        writes[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[b].pBufferInfo = &infos[b];
    }
    vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
    return set;
}

void SceneRenderer::freeSet(VkDescriptorSet set) {
    const auto it = setPool_.find(set);
    if (it == setPool_.end()) return;
    vkFreeDescriptorSets(device_, it->second, 1, &set);
    setPool_.erase(it);
}

} // namespace afl
