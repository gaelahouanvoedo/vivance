#include "afl/rhi/Device.hpp"
#include "afl/core/Error.hpp"
#include "afl/core/Log.hpp"
#include "afl/platform/Window.hpp"

#include <algorithm>
#include <cstring>
#include <optional>
#include <vector>

namespace afl {
namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

VKAPI_ATTR VkBool32 VKAPI_CALL onDebugMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                              VkDebugUtilsMessageTypeFlagsEXT,
                                              const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        AFL_ERROR("[vulkan] {}", data->pMessage);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        AFL_WARN("[vulkan] {}", data->pMessage);
    }
    return VK_FALSE;
}

bool hasInstanceLayer(const char* name) {
    uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    for (const auto& layer : layers) {
        if (std::strcmp(layer.layerName, name) == 0) {
            return true;
        }
    }
    return false;
}

bool hasDeviceExtension(VkPhysicalDevice gpu, const char* name) {
    uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> extensions(count);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, extensions.data());
    for (const auto& ext : extensions) {
        if (std::strcmp(ext.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

std::optional<uint32_t> findGraphicsPresentQueue(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
    for (uint32_t i = 0; i < count; ++i) {
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &present);
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
            return i;
        }
    }
    return std::nullopt;
}

} // namespace

Device::Device(const Window& window, bool requestValidation) {
    AFL_VK(volkInitialize());
    if (volkGetInstanceVersion() < VK_API_VERSION_1_3) {
        fail("Le pilote graphique ne prend pas en charge Vulkan 1.3 : mets à jour le pilote de la carte graphique.");
    }
    createInstance(window, requestValidation);
    surface_ = window.createSurface(instance_);
    pickPhysicalDevice();
    createLogicalDevice();
    createAllocator();
}

Device::~Device() {
    if (device_) {
        vkDeviceWaitIdle(device_);
        if (staging_) vmaDestroyBuffer(allocator_, staging_, stagingAllocation_);
        vkDestroyFence(device_, uploadFence_, nullptr);
        vkDestroyCommandPool(device_, uploadPool_, nullptr);
        vmaDestroyAllocator(allocator_);
        vkDestroyDevice(device_, nullptr);
    }
    if (surface_) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    if (messenger_) {
        vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
    }
    if (instance_) {
        vkDestroyInstance(instance_, nullptr);
    }
}

void Device::createInstance(const Window& window, bool requestValidation) {
    auto extensions = window.requiredInstanceExtensions();
    std::vector<const char*> layers;
    const bool validation = requestValidation && hasInstanceLayer(kValidationLayer);
    if (validation) {
        layers.push_back(kValidationLayer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else if (requestValidation) {
        AFL_WARN("Couche de validation Vulkan absente (SDK non installé) : validation désactivée");
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "AfriLife";
    app.applicationVersion = VK_MAKE_VERSION(0, 4, 0);
    app.pEngineName = "AfriLife Engine";
    app.engineVersion = VK_MAKE_VERSION(0, 4, 0);
    app.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.enabledLayerCount = static_cast<uint32_t>(layers.size());
    info.ppEnabledLayerNames = layers.data();
    AFL_VK(vkCreateInstance(&info, nullptr, &instance_));
    volkLoadInstanceOnly(instance_);

    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT messenger{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                    VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        messenger.pfnUserCallback = onDebugMessage;
        AFL_VK(vkCreateDebugUtilsMessengerEXT(instance_, &messenger, nullptr, &messenger_));
        AFL_INFO("Validation Vulkan activée");
    }
}

void Device::pickPhysicalDevice() {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance_, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices(instance_, &count, gpus.data());

    int bestScore = -1;
    for (VkPhysicalDevice gpu : gpus) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpu, &props);
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &f13;
        vkGetPhysicalDeviceFeatures2(gpu, &features);
        auto queue = findGraphicsPresentQueue(gpu, surface_);

        const bool suitable = props.apiVersion >= VK_API_VERSION_1_3 && queue &&
                              hasDeviceExtension(gpu, VK_KHR_SWAPCHAIN_EXTENSION_NAME) &&
                              f13.dynamicRendering && f13.synchronization2;
        if (!suitable) {
            AFL_INFO("GPU ignoré : {}", props.deviceName);
            continue;
        }
        int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 100;
        if (score > bestScore) {
            bestScore = score;
            physical_ = gpu;
            queueFamily_ = *queue;
            gpuName_ = props.deviceName;
            limits_ = props.limits;
        }
    }
    if (!physical_) {
        fail("Aucune carte graphique compatible Vulkan 1.3 (rendu dynamique + synchronization2)");
    }
    AFL_INFO("GPU : {}", gpuName_);
}

void Device::createLogicalDevice() {
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = queueFamily_;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &f13;
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(physical_, &supported);
    anisotropy_ = supported.samplerAnisotropy == VK_TRUE;
    features.features.samplerAnisotropy = supported.samplerAnisotropy;

    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.pNext = &features;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queueInfo;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = extensions;
    AFL_VK(vkCreateDevice(physical_, &info, nullptr, &device_));
    volkLoadDevice(device_);
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);
}

void Device::createAllocator() {
    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo info{};
    info.vulkanApiVersion = VK_API_VERSION_1_3;
    info.physicalDevice = physical_;
    info.device = device_;
    info.instance = instance_;
    info.pVulkanFunctions = &functions;
    AFL_VK(vmaCreateAllocator(&info, &allocator_));

    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool.queueFamilyIndex = queueFamily_;
    AFL_VK(vkCreateCommandPool(device_, &pool, nullptr, &uploadPool_));
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    AFL_VK(vkCreateFence(device_, &fence, nullptr, &uploadFence_));
}

Device::Staged Device::stage(std::span<const std::byte> data) const {
    constexpr VkDeviceSize kAlign = 256;   // copies vers les images : décalage multiple de la taille d'un texel
    const VkDeviceSize size = std::max<VkDeviceSize>(data.size(), 16);
    VkDeviceSize offset = (stagingUsed_ + kAlign - 1) / kAlign * kAlign;
    if (offset + size > stagingSize_) {
        // Plus de place : le lot en cours part d'abord (ses données sont lues), puis on repart du début ; trop petit
        // pour ces données : remplacé par un plus grand (64 Mo au départ, doublé).
        submitBatch();
        offset = 0;
        if (size > stagingSize_) {
            if (staging_) vmaDestroyBuffer(allocator_, staging_, stagingAllocation_);
            VkDeviceSize capacity = std::max<VkDeviceSize>(stagingSize_ * 2, VkDeviceSize{64} << 20);
            while (capacity < size) capacity *= 2;
            VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            info.size = capacity;
            info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            VmaAllocationCreateInfo alloc{};
            alloc.usage = VMA_MEMORY_USAGE_AUTO;
            alloc.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            VmaAllocationInfo result{};
            AFL_VK(vmaCreateBuffer(allocator_, &info, &alloc, &staging_, &stagingAllocation_, &result));
            stagingMapped_ = static_cast<std::byte*>(result.pMappedData);
            stagingSize_ = capacity;
        }
    }
    std::memcpy(stagingMapped_ + offset, data.data(), data.size());
    stagingUsed_ = offset + size;
    return {staging_, offset};
}

void Device::beginUploadBatch() const {
    ++batchDepth_;
}

void Device::endUploadBatch() const {
    if (batchDepth_ <= 0 || --batchDepth_ > 0) return;
    submitBatch();
}

void Device::submitBatch() const {
    if (batch_ != VK_NULL_HANDLE) {
        VkCommandBuffer cmd = batch_;
        batch_ = VK_NULL_HANDLE;
        AFL_VK(vkEndCommandBuffer(cmd));
        VkCommandBufferSubmitInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        commands.commandBuffer = cmd;
        VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &commands;
        AFL_VK(vkQueueSubmit2(queue_, 1, &submit, uploadFence_));
        AFL_VK(vkWaitForFences(device_, 1, &uploadFence_, VK_TRUE, UINT64_MAX));
        AFL_VK(vkResetFences(device_, 1, &uploadFence_));
        vkFreeCommandBuffers(device_, uploadPool_, 1, &cmd);
    }
    stagingUsed_ = 0;   // le GPU a fini de lire le tampon de transfert
}

void Device::immediateSubmit(const std::function<void(VkCommandBuffer)>& record) const {
    if (batchDepth_ > 0) {   // lot en cours : à la suite, sans attendre
        if (batch_ == VK_NULL_HANDLE) {
            VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            alloc.commandPool = uploadPool_;
            alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            alloc.commandBufferCount = 1;
            AFL_VK(vkAllocateCommandBuffers(device_, &alloc, &batch_));
            VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            AFL_VK(vkBeginCommandBuffer(batch_, &begin));
        }
        record(batch_);
        // Chaque envoi du lot voit les précédents (un même tampon peut être réécrit, une image relue).
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(batch_, &dep);
        return;
    }
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = uploadPool_;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    AFL_VK(vkAllocateCommandBuffers(device_, &alloc, &cmd));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    AFL_VK(vkBeginCommandBuffer(cmd, &begin));
    record(cmd);
    AFL_VK(vkEndCommandBuffer(cmd));

    VkCommandBufferSubmitInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    commands.commandBuffer = cmd;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &commands;
    AFL_VK(vkQueueSubmit2(queue_, 1, &submit, uploadFence_));
    AFL_VK(vkWaitForFences(device_, 1, &uploadFence_, VK_TRUE, UINT64_MAX));
    AFL_VK(vkResetFences(device_, 1, &uploadFence_));
    vkFreeCommandBuffers(device_, uploadPool_, 1, &cmd);
    stagingUsed_ = 0;
}

void Device::waitIdle() const {
    AFL_VK(vkDeviceWaitIdle(device_));
}

} // namespace afl
