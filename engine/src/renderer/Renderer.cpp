#include "afl/renderer/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/platform/Window.hpp"
#include "afl/renderer/OffscreenTarget.hpp"
#include "afl/rhi/Gpu.hpp"

namespace afl {

Renderer::Renderer(Window& window, bool requestValidation)
    : window_(window),
      device_(std::make_unique<Device>(window, requestValidation)),
      swapchain_(std::make_unique<Swapchain>(*device_, window.pixelSize())) {
    createDepthBuffer();
    createTimestamps();
    VkDevice dev = device_->handle();
    for (Frame& frame : frames_) {
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool.queueFamilyIndex = device_->queueFamily();
        AFL_VK(vkCreateCommandPool(dev, &pool, nullptr, &frame.pool));

        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = frame.pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        AFL_VK(vkAllocateCommandBuffers(dev, &alloc, &frame.commands));

        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        AFL_VK(vkCreateSemaphore(dev, &sem, nullptr, &frame.imageAvailable));
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        AFL_VK(vkCreateFence(dev, &fence, nullptr, &frame.inFlight));
    }
}

Renderer::~Renderer() {
    VkDevice dev = device_->handle();
    vkDeviceWaitIdle(dev);
    for (auto& [frame, destroy] : deletions_) {
        destroy();
    }
    deletions_.clear();
    for (Frame& frame : frames_) {
        vkDestroyFence(dev, frame.inFlight, nullptr);
        vkDestroySemaphore(dev, frame.imageAvailable, nullptr);
        vkDestroyCommandPool(dev, frame.pool, nullptr);
    }
    destroyDepthBuffer();
    if (timestamps_) vkDestroyQueryPool(dev, timestamps_, nullptr);
    swapchain_.reset();
    device_.reset();
}

void Renderer::createDepthBuffer() {
    const VkExtent2D extent = swapchain_->extent();
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = depthFormat();
    info.extent = {extent.width, extent.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    AFL_VK(vmaCreateImage(device_->allocator(), &info, &alloc, &depthImage_, &depthAllocation_, nullptr));
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = depthImage_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = depthFormat();
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device_->handle(), &view, nullptr, &depthView_));

    createSceneTargets();

    // Copie de la scène pour les effets qui la relisent : même format et même taille que l'écran.
    VkImageCreateInfo copy = info;
    copy.format = swapchain_->format();
    copy.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    AFL_VK(vmaCreateImage(device_->allocator(), &copy, &alloc, &sceneCopy_, &sceneCopyAllocation_, nullptr));
    VkImageViewCreateInfo copyView{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    copyView.image = sceneCopy_;
    copyView.viewType = VK_IMAGE_VIEW_TYPE_2D;
    copyView.format = copy.format;
    copyView.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device_->handle(), &copyView, nullptr, &sceneCopyView_));
}

void Renderer::destroyDepthBuffer() {
    if (depthView_) {
        vkDestroyImageView(device_->handle(), depthView_, nullptr);
        vmaDestroyImage(device_->allocator(), depthImage_, depthAllocation_);
        depthView_ = VK_NULL_HANDLE;
    }
    destroySceneTargets(false);
    if (sceneCopyView_) {
        vkDestroyImageView(device_->handle(), sceneCopyView_, nullptr);
        vmaDestroyImage(device_->allocator(), sceneCopy_, sceneCopyAllocation_);
        sceneCopyView_ = VK_NULL_HANDLE;
    }
}

VkExtent2D Renderer::scaledExtent(VkExtent2D screen, float scale) {
    scale = std::clamp(scale, 0.25f, 1.0f);
    return {std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(screen.width) * scale))),
            std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(screen.height) * scale)))};
}

void Renderer::setRenderScale(float scale) {
    renderScale_ = std::clamp(scale, 0.25f, 1.0f);
}

void Renderer::createSceneTargets() {
    // Scène 3D en HDR et sa profondeur, lisibles par le post-traitement, à l'échelle de rendu.
    sceneExtent_ = scaledExtent(swapchain_->extent(), renderScale_);
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.extent = {sceneExtent_.width, sceneExtent_.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;

    info.format = sceneFormat();
    info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    AFL_VK(vmaCreateImage(device_->allocator(), &info, &alloc, &sceneColor_, &sceneColorAllocation_, nullptr));
    view.image = sceneColor_;
    view.format = info.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device_->handle(), &view, nullptr, &sceneColorView_));

    info.format = depthFormat();
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    AFL_VK(vmaCreateImage(device_->allocator(), &info, &alloc, &sceneDepth_, &sceneDepthAllocation_, nullptr));
    view.image = sceneDepth_;
    view.format = info.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device_->handle(), &view, nullptr, &sceneDepthView_));
}

void Renderer::destroySceneTargets(bool deferred) {
    if (!sceneColorView_) return;
    auto destroy = [dev = device_->handle(), allocator = device_->allocator(), colorView = sceneColorView_, color = sceneColor_,
                    colorAlloc = sceneColorAllocation_, depthView = sceneDepthView_, depth = sceneDepth_,
                    depthAlloc = sceneDepthAllocation_] {
        vkDestroyImageView(dev, colorView, nullptr);
        vmaDestroyImage(allocator, color, colorAlloc);
        vkDestroyImageView(dev, depthView, nullptr);
        vmaDestroyImage(allocator, depth, depthAlloc);
    };
    if (deferred) deferDestroy(std::move(destroy));
    else destroy();
    sceneColorView_ = VK_NULL_HANDLE;
    sceneDepthView_ = VK_NULL_HANDLE;
    sceneColor_ = VK_NULL_HANDLE;
    sceneDepth_ = VK_NULL_HANDLE;
}

void Renderer::createTimestamps() {
    // Horodatage : possible si la file le sait (bits valides) et si le pilote donne la durée d'un tic.
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device_->physical(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device_->physical(), &count, families.data());
    const uint32_t bits = device_->queueFamily() < count ? families[device_->queueFamily()].timestampValidBits : 0;
    if (bits == 0 || device_->limits().timestampPeriod <= 0.0f) {
        AFL_INFO("Horodatage GPU indisponible : résolution dynamique d'après la durée des frames");
        return;
    }
    timestampPeriodNs_ = device_->limits().timestampPeriod;
    timestampMask_ = bits >= 64 ? ~0ull : ((1ull << bits) - 1ull);
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = kGpuMarks * kFramesInFlight;
    AFL_VK(vkCreateQueryPool(device_->handle(), &info, nullptr, &timestamps_));
}

void Renderer::gpuMark(const char* name) {
    if (!timestamps_ || markCount_[frameIndex_] + 1 >= kGpuMarks) return;
    const uint32_t i = markCount_[frameIndex_]++;
    markNames_[frameIndex_][i] = name;
    vkCmdWriteTimestamp2(frames_[frameIndex_].commands, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, timestamps_, kGpuMarks * frameIndex_ + i);
}

void Renderer::setVsync(bool enabled) {
    if (swapchain_->vsync() == enabled) return;
    swapchain_->setVsync(enabled);
    device_->waitIdle();
    recreateSwapchain();
}

void Renderer::recreateSwapchain() {
    const VkExtent2D size = window_.pixelSize();
    if (size.width == 0 || size.height == 0) {
        return;  // fenêtre réduite : on attend qu'elle réapparaisse
    }
    swapchain_->recreate(size);
    destroyDepthBuffer();
    createDepthBuffer();
}

bool Renderer::beginFrame() {
    Frame& frame = frames_[frameIndex_];
    VkDevice dev = device_->handle();
    AFL_VK(vkWaitForFences(dev, 1, &frame.inFlight, VK_TRUE, UINT64_MAX));
    ++frameNumber_;
    // La frame qui utilisait ce créneau est finie, ainsi que toutes les précédentes (file GPU ordonnée).
    const uint64_t completed = frameNumber_ > kFramesInFlight ? frameNumber_ - kFramesInFlight : 0;
    while (!deletions_.empty() && deletions_.front().first <= completed) {
        deletions_.front().second();
        deletions_.pop_front();
    }

    // Durée GPU de la frame qui occupait ce créneau (terminée : sa barrière vient d'être franchie).
    if (timestamps_ && timed_[frameIndex_]) {
        const uint32_t n = markCount_[frameIndex_] + 1;   // repères + fin
        uint64_t ticks[kGpuMarks]{};
        if (vkGetQueryPoolResults(dev, timestamps_, kGpuMarks * frameIndex_, n, sizeof(ticks), ticks, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            const auto ms = [&](uint32_t a, uint32_t b) {
                return static_cast<double>(((ticks[b] & timestampMask_) - (ticks[a] & timestampMask_)) & timestampMask_) * timestampPeriodNs_ * 1e-6;
            };
            gpuMs_ = ms(0, n - 1);
            gpuSections_.clear();
            for (uint32_t i = 1; i < n - 1; ++i) gpuSections_.emplace_back(markNames_[frameIndex_][i], ms(i - 1, i));
            if (n > 2) gpuSections_.emplace_back("fin", ms(n - 2, n - 1));
        }
    }

    if (window_.consumeResized()) {
        recreateSwapchain();
    }
    // Échelle de rendu changée (options, résolution dynamique) : nouvelles images de la scène, les anciennes sont
    // détruites quand le GPU a fini les frames qui les lisent (pas d'attente, pas d'à-coup).
    if (const VkExtent2D wanted = scaledExtent(swapchain_->extent(), renderScale_);
        wanted.width != sceneExtent_.width || wanted.height != sceneExtent_.height) {
        destroySceneTargets(true);
        createSceneTargets();
    }
    const VkResult acquired = vkAcquireNextImageKHR(dev, swapchain_->handle(), UINT64_MAX,
                                                    frame.imageAvailable, VK_NULL_HANDLE, &imageIndex_);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        return false;
    }
    if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
        check(acquired, "vkAcquireNextImageKHR");
    }

    AFL_VK(vkResetFences(dev, 1, &frame.inFlight));
    AFL_VK(vkResetCommandPool(dev, frame.pool, 0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    AFL_VK(vkBeginCommandBuffer(frame.commands, &begin));
    if (timestamps_) {
        vkCmdResetQueryPool(frame.commands, timestamps_, kGpuMarks * frameIndex_, kGpuMarks);
        vkCmdWriteTimestamp2(frame.commands, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, timestamps_, kGpuMarks * frameIndex_);
        markCount_[frameIndex_] = 1;
    }

    transitionImage(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    VkImageMemoryBarrier2 depth{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    depth.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    depth.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    depth.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depth.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.srcQueueFamilyIndex = depth.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depth.image = depthImage_;
    depth.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &depth;
    vkCmdPipelineBarrier2(frame.commands, &dependency);
    return true;
}

namespace {

VkImageMemoryBarrier2 imageBarrier(VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                                   VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
                                   VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    return b;
}

constexpr VkPipelineStageFlags2 kDepthStages =
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

} // namespace

void Renderer::beginScenePass(const glm::vec4& clearColor) {
    VkCommandBuffer cmd = commandBuffer();
    // L'image précédente a été lue par le post-traitement : on repart d'une image vide.
    VkImageMemoryBarrier2 before[2] = {
        imageBarrier(sceneColor_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT),
        imageBarrier(sceneDepth_, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, kDepthStages,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 2;
    dependency.pImageMemoryBarriers = before;
    vkCmdPipelineBarrier2(cmd, &dependency);

    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = sceneColorView_;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{clearColor.r, clearColor.g, clearColor.b, 1.0f}};
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = sceneDepthView_;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = {{0, 0}, sceneExtent_};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    info.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &info);
    const VkExtent2D extent = sceneExtent_;
    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void Renderer::endScenePass() {
    VkCommandBuffer cmd = commandBuffer();
    vkCmdEndRendering(cmd);
    VkImageMemoryBarrier2 after[2] = {
        imageBarrier(sceneColor_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
        imageBarrier(sceneDepth_, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT)};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 2;
    dependency.pImageMemoryBarriers = after;
    vkCmdPipelineBarrier2(cmd, &dependency);
}

void Renderer::beginMainPass(const glm::vec4& clearColor) {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = swapchain_->view(imageIndex_);
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{clearColor.r, clearColor.g, clearColor.b, clearColor.a}};

    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = depthView_;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil = {1.0f, 0};

    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = {{0, 0}, swapchain_->extent()};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    info.pDepthAttachment = &depth;
    VkCommandBuffer cmd = commandBuffer();
    vkCmdBeginRendering(cmd, &info);

    const VkExtent2D extent = swapchain_->extent();
    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void Renderer::endMainPass() {
    vkCmdEndRendering(commandBuffer());
}

VkImageView Renderer::snapshotColor() {
    VkCommandBuffer cmd = commandBuffer();
    vkCmdEndRendering(cmd);
    const auto barrier = [](VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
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
        return b;
    };
    const VkImage screen = swapchain_->image(imageIndex_);
    // Écran : dessin -> source de copie ; copie : (contenu jeté) -> destination.
    VkImageMemoryBarrier2 before[2] = {
        barrier(screen, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT),
        barrier(sceneCopy_, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT)};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 2;
    dependency.pImageMemoryBarriers = before;
    vkCmdPipelineBarrier2(cmd, &dependency);

    const VkExtent2D extent = swapchain_->extent();
    VkImageCopy region{};
    region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.extent = {extent.width, extent.height, 1};
    vkCmdCopyImage(cmd, screen, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sceneCopy_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    // Copie : lisible par les shaders ; écran : de nouveau cible de dessin.
    VkImageMemoryBarrier2 after[2] = {
        barrier(sceneCopy_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
        barrier(screen, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT)};
    dependency.pImageMemoryBarriers = after;
    vkCmdPipelineBarrier2(cmd, &dependency);

    // Reprise de la passe : la couleur déjà dessinée est conservée.
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = swapchain_->view(imageIndex_);
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = depthView_;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;  // la suite (effets, interface) ne teste pas la profondeur
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = {{0, 0}, extent};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    info.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &info);
    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    return sceneCopyView_;
}

void Renderer::endFrame() {
    Frame& frame = frames_[frameIndex_];
    // Photo demandée : l'image finale est copiée dans un tampon lisible avant d'être affichée.
    std::unique_ptr<Buffer> photo;
    const VkExtent2D photoExtent = swapchain_->extent();
    if (capture_) {
        photo = std::make_unique<Buffer>(*device_, VkDeviceSize(photoExtent.width) * photoExtent.height * 4,
                                         VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        transitionImage(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {photoExtent.width, photoExtent.height, 1};
        vkCmdCopyImageToBuffer(frame.commands, swapchain_->image(imageIndex_), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               photo->handle(), 1, &copy);
        transitionImage(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COPY_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
    } else {
        transitionImage(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
    }
    if (timestamps_) {
        vkCmdWriteTimestamp2(frame.commands, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, timestamps_, kGpuMarks * frameIndex_ + markCount_[frameIndex_]);
        timed_[frameIndex_] = true;
    }
    AFL_VK(vkEndCommandBuffer(frame.commands));

    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = frame.imageAvailable;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = swapchain_->renderFinished(imageIndex_);
    signal.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkCommandBufferSubmitInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    commands.commandBuffer = frame.commands;

    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &commands;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    AFL_VK(vkQueueSubmit2(device_->queue(), 1, &submit, frame.inFlight));

    VkSwapchainKHR swapchain = swapchain_->handle();
    VkSemaphore finished = swapchain_->renderFinished(imageIndex_);
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &finished;
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain;
    present.pImageIndices = &imageIndex_;
    const VkResult presented = vkQueuePresentKHR(device_->queue(), &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
        recreateSwapchain();
    } else {
        check(presented, "vkQueuePresentKHR");
    }
    if (photo) {  // photo : attendre la copie, remettre les octets dans l'ordre RGBA, écrire le fichier
        AFL_VK(vkQueueWaitIdle(device_->queue()));
        photo->invalidate();
        std::vector<uint8_t> rgba(size_t(photoExtent.width) * photoExtent.height * 4);
        const auto* src = reinterpret_cast<const uint8_t*>(photo->mapped());
        const VkFormat format = swapchain_->format();
        const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
        for (size_t i = 0; i < rgba.size(); i += 4) {
            rgba[i + 0] = src[i + (bgra ? 2 : 0)];
            rgba[i + 1] = src[i + 1];
            rgba[i + 2] = src[i + (bgra ? 0 : 2)];
            rgba[i + 3] = 255;
        }
        try {
            OffscreenTarget::writePng(*capture_, rgba, photoExtent.width, photoExtent.height);
            AFL_INFO("Photo enregistrée : {}", capture_->string());
        } catch (const std::exception& e) {
            AFL_WARN("Photo non enregistrée ({}) : {}", capture_->string(), e.what());
        }
        capture_.reset();
    }
    frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
}

void Renderer::deferDestroy(std::function<void()> destroy) {
    deletions_.emplace_back(frameNumber_, std::move(destroy));
}

void Renderer::flushDeletions() {
    device_->waitIdle();
    for (auto& [frame, destroy] : deletions_) {
        destroy();
    }
    deletions_.clear();
}

void Renderer::transitionImage(VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                               VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = srcStage;
    barrier.srcAccessMask = srcAccess;
    barrier.dstStageMask = dstStage;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = swapchain_->image(imageIndex_);
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commandBuffer(), &dependency);
}

} // namespace afl
