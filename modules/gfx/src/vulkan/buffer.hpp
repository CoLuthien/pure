#pragma once

#include "vk.hpp"

#include <algorithm>

namespace pure::gfx::vulkan
{
// Host-visible, persistently mapped buffer that grows on demand.
struct host_buffer
{
    VkBuffer      buffer     = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    void*         mapped     = nullptr;
    VkDeviceSize  capacity   = 0; // bytes

    void reserve(VmaAllocator allocator, VkDeviceSize bytes, VkBufferUsageFlags usage)
    {
        if (bytes <= capacity) return;
        VkDeviceSize const new_capacity = std::max<VkDeviceSize>({bytes, capacity * 2, 4096});
        destroy(allocator);

        VkBufferCreateInfo buffer_info{};
        buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer_info.size  = new_capacity;
        buffer_info.usage = usage;

        VmaAllocationCreateInfo alloc_info{};
        alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
        alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                           VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo info{};
        check(vmaCreateBuffer(allocator, &buffer_info, &alloc_info, &buffer, &allocation, &info),
              "vmaCreateBuffer");
        mapped   = info.pMappedData;
        capacity = new_capacity;
    }

    void flush(VmaAllocator allocator) const
    {
        vmaFlushAllocation(allocator, allocation, 0, VK_WHOLE_SIZE);
    }

    void destroy(VmaAllocator allocator)
    {
        if (buffer) vmaDestroyBuffer(allocator, buffer, allocation);
        buffer     = VK_NULL_HANDLE;
        allocation = nullptr;
        mapped     = nullptr;
        capacity   = 0;
    }
};
} // namespace pure::gfx::vulkan
