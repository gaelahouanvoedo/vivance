// Implémentation de Vulkan Memory Allocator (une seule unité de compilation).
// Les fonctions Vulkan sont chargées dynamiquement par volk : VMA les récupère via vkGet*ProcAddr.
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#define VMA_IMPLEMENTATION
#include <volk.h>
#include <vk_mem_alloc.h>
