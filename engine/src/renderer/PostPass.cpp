#include "afl/renderer/PostPass.hpp"

#include <algorithm>

#include "afl/core/Error.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/rhi/PipelineBuilder.hpp"

namespace afl {
namespace {

constexpr int kBindings = 5;  // le plus d'images lues par une passe (composition)
constexpr VkFormat kBloomFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kAoFormat = VK_FORMAT_R8_UNORM;
constexpr VkFormat kLdrFormat = VK_FORMAT_R8G8B8A8_UNORM;  // valeurs encodées gamma (l'anti-crénelage travaille dessus)

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                  VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

PostPass::PostPass(Renderer& renderer, const std::filesystem::path& shaderDir)
    : renderer_(renderer), device_(renderer.device().handle()) {
    VkDescriptorSetLayoutBinding bindings[kBindings];
    for (uint32_t i = 0; i < kBindings; ++i) {
        bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    }
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount = kBindings;
    setInfo.pBindings = bindings;
    AFL_VK(vkCreateDescriptorSetLayout(device_, &setInfo, nullptr, &setLayout_));
    VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &setLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &range;
    AFL_VK(vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &layout_));

    pool_ = createPool();

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    AFL_VK(vkCreateSampler(device_, &sampler, nullptr, &linear_));
    sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
    AFL_VK(vkCreateSampler(device_, &sampler, nullptr, &nearest_));

    auto fullscreen = [&](const char* frag, VkFormat color, VkFormat depth) {
        PipelineBuilder builder(device_, layout_);
        builder.shaders(shaderDir / "fullscreen.vert.spv", shaderDir / frag).formats(color, depth);
        return builder.build();
    };
    aoPipeline_ = fullscreen("post_ao.frag.spv", kAoFormat, VK_FORMAT_UNDEFINED);
    downPipeline_ = fullscreen("post_down.frag.spv", kBloomFormat, VK_FORMAT_UNDEFINED);
    upPipeline_ = fullscreen("post_up.frag.spv", kBloomFormat, VK_FORMAT_UNDEFINED);
    compositePipeline_ = fullscreen("post_composite.frag.spv", kLdrFormat, VK_FORMAT_UNDEFINED);
    // Passe principale : l'écran et sa profondeur (celle de l'interface).
    fxaaPipeline_ = fullscreen("post_fxaa.frag.spv", renderer.colorFormat(), Renderer::depthFormat());
    taaPipeline_ = fullscreen("post_taa.frag.spv", kBloomFormat, VK_FORMAT_UNDEFINED);
}

PostPass::~PostPass() {
    renderer_.device().waitIdle();
    destroyTargets(false);
    for (VkPipeline p : {aoPipeline_, downPipeline_, upPipeline_, compositePipeline_, fxaaPipeline_, taaPipeline_}) {
        vkDestroyPipeline(device_, p, nullptr);
    }
    vkDestroySampler(device_, linear_, nullptr);
    vkDestroySampler(device_, nearest_, nullptr);
    vkDestroyPipelineLayout(device_, layout_, nullptr);
    vkDestroyDescriptorSetLayout(device_, setLayout_, nullptr);
}

VkDescriptorPool PostPass::createPool() const {
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32 * kBindings};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = 32;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &size;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    AFL_VK(vkCreateDescriptorPool(device_, &poolInfo, nullptr, &pool));
    return pool;
}

PostPass::Target PostPass::makeTarget(VkFormat format, VkExtent2D extent) {
    Target t;
    t.extent = {std::max(1u, extent.width), std::max(1u, extent.height)};
    t.format = format;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {t.extent.width, t.extent.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    AFL_VK(vmaCreateImage(renderer_.device().allocator(), &info, &alloc, &t.image, &t.allocation, nullptr));
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = t.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device_, &view, nullptr, &t.view));
    return t;
}

VkDescriptorSet PostPass::makeSet(std::initializer_list<std::pair<VkImageView, VkSampler>> images) {
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &setLayout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    AFL_VK(vkAllocateDescriptorSets(device_, &alloc, &set));
    // Toutes les liaisons sont écrites (les passes qui en lisent moins reçoivent la première image en double).
    VkDescriptorImageInfo infos[kBindings];
    VkWriteDescriptorSet writes[kBindings];
    const auto first = *images.begin();
    for (uint32_t i = 0; i < kBindings; ++i) {
        const auto& [view, sampler] = i < images.size() ? *(images.begin() + i) : first;
        infos[i] = {sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &infos[i];
    }
    vkUpdateDescriptorSets(device_, kBindings, writes, 0, nullptr);
    return set;
}

void PostPass::destroyTargets(bool deferred) {
    std::vector<Target> old;
    auto take = [&](Target& t) {
        if (t.view) old.push_back(t);
        t = Target{};
    };
    take(ao_);
    take(ldr_);
    for (Target& t : down_) take(t);
    for (Target& t : up_) take(t);
    for (Target& t : history_) take(t);
    auto destroy = [device = device_, allocator = renderer_.device().allocator(), old = std::move(old), pool = pool_] {
        for (const Target& t : old) {
            vkDestroyImageView(device, t.view, nullptr);
            vmaDestroyImage(allocator, t.image, t.allocation);
        }
        vkDestroyDescriptorPool(device, pool, nullptr);
    };
    pool_ = VK_NULL_HANDLE;
    if (deferred) renderer_.deferDestroy(std::move(destroy));
    else destroy();
}

void PostPass::ensureTargets() {
    const VkExtent2D extent = renderer_.sceneExtent();
    if (extent.width == extent_.width && extent.height == extent_.height && sceneColor_ == renderer_.sceneColorView() &&
        sceneDepth_ == renderer_.sceneDepthView() && ldr_.view) {
        return;
    }
    // Scène recréée (taille de l'écran, échelle de rendu, résolution dynamique) : nouvelles images et nouveaux
    // ensembles ; les anciens sont détruits quand le GPU a fini les frames qui les lisent (aucune attente).
    destroyTargets(true);
    pool_ = createPool();
    historyFresh_ = true;
    extent_ = extent;
    sceneColor_ = renderer_.sceneColorView();
    sceneDepth_ = renderer_.sceneDepthView();
    ao_ = makeTarget(kAoFormat, {extent.width / 2, extent.height / 2});
    for (int i = 0; i < kBloomLevels; ++i) {
        down_[static_cast<size_t>(i)] = makeTarget(kBloomFormat, {extent.width >> (i + 1), extent.height >> (i + 1)});
    }
    for (int i = 0; i < kBloomLevels - 1; ++i) up_[static_cast<size_t>(i)] = makeTarget(kBloomFormat, down_[static_cast<size_t>(i)].extent);
    ldr_ = makeTarget(kLdrFormat, extent);
    for (Target& t : history_) t = makeTarget(kBloomFormat, extent);

    aoSet_ = makeSet({{sceneDepth_, nearest_}});
    downSets_[0] = makeSet({{sceneColor_, linear_}});
    for (int i = 1; i < kBloomLevels; ++i) downSets_[static_cast<size_t>(i)] = makeSet({{down_[static_cast<size_t>(i - 1)].view, linear_}});
    // Agrandissement i : le niveau agrandi juste en dessous (le plus petit : la réduction elle-même) + la réduction i.
    for (int i = kBloomLevels - 2; i >= 0; --i) {
        const VkImageView smaller = i == kBloomLevels - 2 ? down_[kBloomLevels - 1].view : up_[static_cast<size_t>(i + 1)].view;
        upSets_[static_cast<size_t>(i)] = makeSet({{smaller, linear_}, {down_[static_cast<size_t>(i)].view, linear_}});
    }
    compositeSet_ = makeSet({{sceneColor_, nearest_}, {up_[0].view, linear_}, {ao_.view, linear_}, {sceneDepth_, nearest_},
                             {down_[kBloomLevels - 1].view, linear_}});
    fxaaSet_ = makeSet({{ldr_.view, linear_}});
    for (int i = 0; i < 2; ++i) {
        const VkImageView written = history_[static_cast<size_t>(i)].view;
        const VkImageView previous = history_[static_cast<size_t>(1 - i)].view;
        taaSets_[static_cast<size_t>(i)] = makeSet({{sceneColor_, nearest_}, {previous, linear_}, {sceneDepth_, nearest_}});
        taaDownSets_[static_cast<size_t>(i)] = makeSet({{written, linear_}});
        taaCompositeSets_[static_cast<size_t>(i)] = makeSet({{written, nearest_}, {up_[0].view, linear_}, {ao_.view, linear_},
                                                             {sceneDepth_, nearest_}, {down_[kBloomLevels - 1].view, linear_}});
    }
    historyIndex_ = 0;
}

void PostPass::pass(VkCommandBuffer cmd, const Target& target, VkPipeline pipeline, VkDescriptorSet set, const Push& push) {
    imageBarrier(cmd, target.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = {{0, 0}, target.extent};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &info);
    const VkViewport viewport{0.0f, 0.0f, static_cast<float>(target.extent.width), static_cast<float>(target.extent.height), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, target.extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    imageBarrier(cmd, target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void PostPass::prepare(VkCommandBuffer cmd, const Settings& s) {
    ensureTargets();
    const glm::vec4 proj{s.projX, s.projY, s.nearPlane, s.farPlane};
    // 0. Anti-crénelage temporel : la scène de cette image cumulée avec l'historique recalé (HDR).
    // Historique tout neuf (images recréées) ou anti-crénelage qui reprend : on repart de l'image actuelle.
    const bool reset = s.taaReset || historyFresh_ || !taaActive_;
    historyFresh_ = false;
    taaActive_ = s.taa;
    VkDescriptorSet downFirst = downSets_[0];
    VkDescriptorSet composite = compositeSet_;
    if (s.taa) {
        historyIndex_ = 1 - historyIndex_;
        const size_t w = static_cast<size_t>(historyIndex_);
        Push p{{1.0f / static_cast<float>(extent_.width), 1.0f / static_cast<float>(extent_.height), 0.9f, reset ? 1.0f : 0.0f}};
        p.m = s.reproject;
        pass(cmd, history_[w], taaPipeline_, taaSets_[w], p);
        downFirst = taaDownSets_[w];
        composite = taaCompositeSets_[w];
    }
    // 1. Occlusion ambiante (demi-résolution) ; coupée dans les options : la passe n'est pas faite du tout.
    if (s.aoStrength > 0.0f) {
        pass(cmd, ao_, aoPipeline_, aoSet_,
             {proj, {s.aoRadius, s.aoStrength, 1.0f / static_cast<float>(extent_.width), 1.0f / static_cast<float>(extent_.height)},
              {s.aoGrowth, 0.0f, 0.0f, 0.0f}, glm::vec4(s.sunView, s.contactShadow)});
    }
    // 2. Halo : réductions successives (moyennes, sans seuil : la plus petite donne aussi la luminosité moyenne)...
    for (int i = 0; i < kBloomLevels; ++i) {
        const VkExtent2D src = i == 0 ? extent_ : down_[static_cast<size_t>(i - 1)].extent;
        pass(cmd, down_[static_cast<size_t>(i)], downPipeline_, i == 0 ? downFirst : downSets_[static_cast<size_t>(i)],
             {{1.0f / static_cast<float>(src.width), 1.0f / static_cast<float>(src.height), 0.0f, 0.0f}});
    }
    // ... puis agrandissements : seuil doux sur chaque niveau, cumulé du plus petit au plus grand.
    for (int i = kBloomLevels - 2; i >= 0; --i) {
        const VkExtent2D smaller = down_[static_cast<size_t>(i + 1)].extent;
        pass(cmd, up_[static_cast<size_t>(i)], upPipeline_, upSets_[static_cast<size_t>(i)],
             {{1.0f / static_cast<float>(smaller.width), 1.0f / static_cast<float>(smaller.height), s.bloomThreshold,
               i == kBloomLevels - 2 ? 1.0f : 0.0f}});
    }
    // 3. Composition -> image 8 bits (encodée gamma) : flou de mouvement, occlusion, halo, profondeur de champ,
    //    exposition, étalonnage. Pas de flou de mouvement sur une nouvelle vue (la caméra a sauté, elle n'a pas bougé).
    Push p{{s.bloom, s.exposure, s.autoExposure ? 1.0f : 0.0f, s.aoStrength > 0.0f ? 1.0f : 0.0f},
           {1.0f / static_cast<float>(ao_.extent.width), 1.0f / static_cast<float>(ao_.extent.height), s.nearPlane, s.farPlane},
           {s.dofFocus, std::max(s.dofRange, 0.01f), s.dofStrength, s.taaReset ? 0.0f : s.motionBlur}};
    p.m = s.reproject;
    pass(cmd, ldr_, compositePipeline_, composite, p);
}

void PostPass::present(VkCommandBuffer cmd) {
    if (!fxaaSet_) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, fxaaPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &fxaaSet_, 0, nullptr);
    // Avec l'anti-crénelage temporel, l'image est déjà lisse : le FXAA se contente de la recopier.
    const Push push{{1.0f / static_cast<float>(extent_.width), 1.0f / static_cast<float>(extent_.height), taaActive_ ? 1.0f : 0.0f,
                     0.0f}};
    vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

} // namespace afl
