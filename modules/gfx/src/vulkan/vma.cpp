// VMA implementation unit. Vulkan functions come from volk at runtime and are
// handed to vmaCreateAllocator via VmaVulkanFunctions
// (vkGetInstanceProcAddr / vkGetDeviceProcAddr).

#include <vulkan/vulkan.h>

#include <volk.h>

#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include <vk_mem_alloc.h>
