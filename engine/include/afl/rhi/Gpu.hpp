#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include <volk.h>
#include <vk_mem_alloc.h>

namespace afl {

class Device;

// Tampon GPU (VMA). « Mappé » = écrit directement par le CPU (géométrie d'interface, uniforms).
class Buffer {
public:
    Buffer() = default;
    Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage, bool hostMapped);
    ~Buffer();
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    VkBuffer handle() const { return buffer_; }
    VkDeviceSize size() const { return size_; }
    std::byte* mapped() const { return mapped_; }
    void write(const void* data, VkDeviceSize size, VkDeviceSize offset = 0);
    // Rend visibles au CPU les écritures du GPU (tampons de relecture).
    void invalidate();

private:
    void release();

    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkDeviceSize size_ = 0;
    std::byte* mapped_ = nullptr;
};

// Tampon en mémoire GPU rapide, rempli une fois via un tampon intermédiaire (sommets, indices).
Buffer uploadBuffer(const Device& device, std::span<const std::byte> data, VkBufferUsageFlags usage);

// Texture 2D RGBA8 échantillonnable. Avec mipmaps : chaîne complète générée sur le GPU
// (indispensable pour éviter le scintillement des textures vues de loin). layers > 1 : tableau de textures
// (sampler2DArray), pixels = les couches à la suite, toutes de la même taille.
class Texture {
public:
    Texture(const Device& device, uint32_t width, uint32_t height, VkFormat format,
            std::span<const std::byte> pixels, bool mipmaps = false, uint32_t layers = 1);
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    VkImageView view() const { return view_; }
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    uint32_t mipLevels() const { return mipLevels_; }
    uint32_t layers() const { return layers_; }

private:
    const Device& device_;
    VkImage image_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t mipLevels_ = 1;
    uint32_t layers_ = 1;
};

} // namespace afl
