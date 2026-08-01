#pragma once

#include "defines.h"

#include <vulkan/vulkan.h>

typedef struct vulkan_image {
    VkImage handle;
    VkDeviceMemory memory;
    VkImageView view;
    VkFormat format;
    u32 width;
    u32 height;
} vulkan_image;

b8 vulkan_image_create_2d(
    VkPhysicalDevice physical_device,
    VkDevice device,
    u32 width,
    u32 height,
    VkFormat format,
    VkImageTiling tiling,
    VkImageUsageFlags usage,
    VkMemoryPropertyFlags memory_properties,
    VkImageAspectFlags aspect_flags,
    vulkan_image* out_image
);

void vulkan_image_destroy(VkDevice device, vulkan_image* image);
