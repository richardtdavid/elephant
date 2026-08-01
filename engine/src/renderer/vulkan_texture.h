#pragma once

#include "defines.h"
#include "renderer/vulkan_image.h"

#include <vulkan/vulkan.h>

typedef struct vulkan_texture {
    vulkan_image image;
    VkSampler sampler;
} vulkan_texture;

b8 vulkan_texture_create_rgba8(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool command_pool,
    VkQueue queue,
    u32 width,
    u32 height,
    const u8* pixels,
    vulkan_texture* out_texture
);

void vulkan_texture_destroy(VkDevice device, vulkan_texture* texture);
