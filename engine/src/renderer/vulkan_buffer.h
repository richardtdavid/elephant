#pragma once

#include "defines.h"

#include <vulkan/vulkan.h>

typedef struct vulkan_buffer {
    VkBuffer handle;
    VkDeviceMemory memory;
    VkDeviceSize size;
} vulkan_buffer;

b8 vulkan_buffer_create(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memory_properties,
    vulkan_buffer* out_buffer
);

b8 vulkan_buffer_upload(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool command_pool,
    VkQueue transfer_queue,
    const void* data,
    VkDeviceSize size,
    VkBufferUsageFlags destination_usage,
    vulkan_buffer* out_buffer
);

void vulkan_buffer_destroy(VkDevice device, vulkan_buffer* buffer);
