#include "afl/renderer/OffscreenTarget.hpp"

#include <stb_image_write.h>

#include "afl/core/Error.hpp"
#include "afl/renderer/Renderer.hpp"
#include "afl/rhi/Device.hpp"

namespace afl {
namespace {

void createImage(Device& device, VkFormat format, uint32_t width, uint32_t height, VkImageUsageFlags usage,
                 VkImageAspectFlags aspect, VkImage& image, VmaAllocation& allocation, VkImageView& view) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    AFL_VK(vmaCreateImage(device.allocator(), &info, &alloc, &image, &allocation, nullptr));

    VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange = {aspect, 0, 1, 0, 1};
    AFL_VK(vkCreateImageView(device.handle(), &viewInfo, nullptr, &view));
}

void barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
             VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
             VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

bool isBgra(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_B8G8R8A8_UNORM;
}

} // namespace

OffscreenTarget::OffscreenTarget(Device& device, VkFormat colorFormat, VkFormat depthFormat, uint32_t width,
                                 uint32_t height)
    : device_(device), colorFormat_(colorFormat), depthFormat_(depthFormat), width_(width), height_(height),
      readback_(device, VkDeviceSize(width) * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true) {
    // La scène se dessine en HDR (format des pipelines) ; l'image 8 bits relue vient d'une copie convertie.
    createImage(device, Renderer::sceneFormat(), width, height,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                hdr_, hdrAllocation_, hdrView_);
    createImage(device, colorFormat, width, height, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT, color_, colorAllocation_, colorView_);
    createImage(device, depthFormat, width, height, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT, depth_, depthAllocation_, depthView_);
}

OffscreenTarget::~OffscreenTarget() {
    device_.waitIdle();
    vkDestroyImageView(device_.handle(), hdrView_, nullptr);
    vmaDestroyImage(device_.allocator(), hdr_, hdrAllocation_);
    vkDestroyImageView(device_.handle(), colorView_, nullptr);
    vkDestroyImageView(device_.handle(), depthView_, nullptr);
    vmaDestroyImage(device_.allocator(), color_, colorAllocation_);
    vmaDestroyImage(device_.allocator(), depth_, depthAllocation_);
}

std::vector<uint8_t> OffscreenTarget::render(const std::function<void(VkCommandBuffer)>& record,
                                             const VkClearColorValue& clear) {
    device_.immediateSubmit([&](VkCommandBuffer cmd) {
        barrier(cmd, hdr_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        barrier(cmd, depth_, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = hdrView_;
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color = clear;
        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depth.imageView = depthView_;
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea = {{0, 0}, {width_, height_}};
        info.layerCount = 1;
        info.colorAttachmentCount = 1;
        info.pColorAttachments = &color;
        info.pDepthAttachment = &depth;
        vkCmdBeginRendering(cmd, &info);
        const VkViewport viewport{0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_), 0.0f, 1.0f};
        const VkRect2D scissor{{0, 0}, {width_, height_}};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        record(cmd);
        vkCmdEndRendering(cmd);

        // HDR -> image 8 bits du format demandé (la copie convertit et encode en sRGB), puis relecture.
        barrier(cmd, hdr_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        barrier(cmd, color_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_BLIT_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(width_), static_cast<int32_t>(height_), 1};
        blit.dstOffsets[1] = blit.srcOffsets[1];
        vkCmdBlitImage(cmd, hdr_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, color_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &blit, VK_FILTER_NEAREST);
        barrier(cmd, color_, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {width_, height_, 1};
        vkCmdCopyImageToBuffer(cmd, color_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback_.handle(), 1, &copy);
    });
    readback_.invalidate();
    std::vector<uint8_t> rgba(size_t(width_) * height_ * 4);
    const auto* src = reinterpret_cast<const uint8_t*>(readback_.mapped());
    const bool bgra = isBgra(colorFormat_);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i + 0] = src[i + (bgra ? 2 : 0)];
        rgba[i + 1] = src[i + 1];
        rgba[i + 2] = src[i + (bgra ? 0 : 2)];
        rgba[i + 3] = src[i + 3];
    }
    return rgba;
}

void OffscreenTarget::writePng(const std::filesystem::path& file, const std::vector<uint8_t>& rgba, uint32_t width,
                               uint32_t height) {
    std::filesystem::create_directories(file.parent_path());
    const auto tmp = std::filesystem::path(file).replace_extension(".tmp.png");
    if (!stbi_write_png(tmp.string().c_str(), static_cast<int>(width), static_cast<int>(height), 4, rgba.data(),
                        static_cast<int>(width * 4))) {
        fail("Écriture de l'image impossible : " + tmp.string());
    }
    std::filesystem::rename(tmp, file);
}

} // namespace afl
