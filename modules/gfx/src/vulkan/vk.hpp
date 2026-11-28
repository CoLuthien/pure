#pragma once

// Single include for Vulkan inside gfx.
//
// vulkan.h first (with VK_USE_PLATFORM_*_KHR from pure_platform and
// VK_NO_PROTOTYPES) so platform extension types are declared, then volk for
// the function pointers, then VMA.

#include <vulkan/vulkan.h>

#include <volk.h>

#include <vk_mem_alloc.h>

#include <stdexcept>
#include <string>

namespace pure::gfx::vulkan
{
inline void
check(VkResult result, char const* what)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("pure: ") + what + " failed (VkResult " +
                                 std::to_string(static_cast<int>(result)) + ")");
}

// Layout transition / dependency for a single-mip, single-layer color image.
inline void
image_barrier(VkCommandBuffer       cmd,
              VkImage               image,
              VkImageLayout         from,
              VkImageLayout         to,
              VkPipelineStageFlags2 src_stage,
              VkAccessFlags2        src_access,
              VkPipelineStageFlags2 dst_stage,
              VkAccessFlags2        dst_access)
{
    VkImageMemoryBarrier2 barrier{};
    barrier.sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask     = src_stage;
    barrier.srcAccessMask    = src_access;
    barrier.dstStageMask     = dst_stage;
    barrier.dstAccessMask    = dst_access;
    barrier.oldLayout        = from;
    barrier.newLayout        = to;
    barrier.image            = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    VkDependencyInfo dep{};
    dep.sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers    = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace pure::gfx::vulkan
