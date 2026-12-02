#include "afl/rhi/Gpu.hpp"

#include <memory>
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/rhi/Device.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>

namespace afl {

// ------------------------------------------------------------------ Buffer
Buffer::Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage, bool hostMapped)
    : allocator_(device.allocator()), size_(size) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    // Un maillage vide (rien à dessiner sur ce terrain) demande 0 octet : Vulkan refuse une taille nulle, on réserve le
    // minimum plutôt que d'arrêter le jeu.
    info.size = std::max<VkDeviceSize>(size, 16);
    info.usage = usage;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    if (hostMapped) {
        // Tampon de relecture (destination de copie) : lu par le CPU, accès aléatoire et mémoire en cache.
        const bool readback = (usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT) != 0;
        alloc.flags = (readback ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                                : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT) |
                      VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    VmaAllocationInfo result{};
    AFL_VK(vmaCreateBuffer(allocator_, &info, &alloc, &buffer_, &allocation_, &result));
    mapped_ = static_cast<std::byte*>(result.pMappedData);
}

Buffer::~Buffer() { release(); }

Buffer::Buffer(Buffer&& other) noexcept { *this = std::move(other); }

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this != &other) {
        release();
        allocator_ = std::exchange(other.allocator_, VK_NULL_HANDLE);
        buffer_ = std::exchange(other.buffer_, VK_NULL_HANDLE);
        allocation_ = std::exchange(other.allocation_, VK_NULL_HANDLE);
        size_ = std::exchange(other.size_, 0);
        mapped_ = std::exchange(other.mapped_, nullptr);
    }
    return *this;
}

void Buffer::release() {
    if (buffer_) {
        vmaDestroyBuffer(allocator_, buffer_, allocation_);
        buffer_ = VK_NULL_HANDLE;
    }
}

void Buffer::invalidate() {
    if (allocation_) vmaInvalidateAllocation(allocator_, allocation_, 0, VK_WHOLE_SIZE);
}

void Buffer::write(const void* data, VkDeviceSize size, VkDeviceSize offset) {
    if (!mapped_ || offset + size > size_) {
        fail("Écriture hors limites ou dans un tampon non mappé");
    }
    std::memcpy(mapped_ + offset, data, static_cast<size_t>(size));
}

Buffer uploadBuffer(const Device& device, std::span<const std::byte> data, VkBufferUsageFlags usage) {
    Buffer target(device, data.size(), usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    const Device::Staged staged = device.stage(data);
    device.immediateSubmit([&](VkCommandBuffer cmd) {
        VkBufferCopy region{staged.offset, 0, data.size()};
        vkCmdCopyBuffer(cmd, staged.buffer, target.handle(), 1, &region);
    });
    return target;
}

// ------------------------------------------------------------------ Texture
namespace {

void imageBarrier(VkCommandBuffer cmd, VkImage image, uint32_t mip, uint32_t levels, VkImageLayout from,
                  VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                  VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = srcStage;
    barrier.srcAccessMask = srcAccess;
    barrier.dstStageMask = dstStage;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, levels, 0, VK_REMAINING_ARRAY_LAYERS};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

Texture::Texture(const Device& device, uint32_t width, uint32_t height, VkFormat format,
                 std::span<const std::byte> pixels, bool mipmaps, uint32_t layers)
    : device_(device), width_(width), height_(height), layers_(std::max(layers, 1u)) {
    if (mipmaps) {
        mipLevels_ = 1;
        for (uint32_t size = std::max(width, height); size > 1; size /= 2) {
            ++mipLevels_;
        }
    }
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = mipLevels_;
    info.arrayLayers = layers_;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    AFL_VK(vmaCreateImage(device.allocator(), &info, &alloc, &image_, &allocation_, nullptr));

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image_;
    view.viewType = layers_ > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mipLevels_, 0, layers_};
    AFL_VK(vkCreateImageView(device.handle(), &view, nullptr, &view_));

    const Device::Staged staged = device.stage(pixels);
    device.immediateSubmit([&](VkCommandBuffer cmd) {
        imageBarrier(cmd, image_, 0, mipLevels_, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.bufferOffset = staged.offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers_};
        region.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(cmd, staged.buffer, image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        // Chaque niveau est une réduction du précédent (filtre linéaire).
        auto w = static_cast<int32_t>(width);
        auto h = static_cast<int32_t>(height);
        for (uint32_t mip = 1; mip < mipLevels_; ++mip) {
            imageBarrier(cmd, image_, mip - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                         VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                         VK_ACCESS_2_TRANSFER_READ_BIT);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip - 1, 0, layers_};
            blit.srcOffsets[1] = {w, h, 1};
            w = std::max(w / 2, 1);
            h = std::max(h / 2, 1);
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, layers_};
            blit.dstOffsets[1] = {w, h, 1};
            vkCmdBlitImage(cmd, image_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image_,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        }
        if (mipLevels_ > 1) {
            imageBarrier(cmd, image_, 0, mipLevels_ - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                         VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                         VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        imageBarrier(cmd, image_, mipLevels_ - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    });
}

Texture::~Texture() {
    vkDestroyImageView(device_.handle(), view_, nullptr);
    vmaDestroyImage(device_.allocator(), image_, allocation_);
}

} // namespace afl
