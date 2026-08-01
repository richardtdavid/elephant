#pragma once

#include "defines.h"
#include "renderer/vulkan_texture.h"

#include <vulkan/vulkan.h>

typedef struct vulkan_material {
    vulkan_texture color_texture;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet descriptor_set;
} vulkan_material;

// out_layout must not own a descriptor layout.
b8 vulkan_material_descriptor_layout_create(
    VkDevice device,
    VkDescriptorSetLayout* out_layout
);
void vulkan_material_descriptor_layout_destroy(
    VkDevice device,
    VkDescriptorSetLayout* layout
);

// Layout must use the canonical material binding above. Output must not own resources.
// Command pool and queue must share a graphics-capable family.
b8 vulkan_material_create_rgba8(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool graphics_command_pool,
    VkQueue graphics_queue,
    VkDescriptorSetLayout descriptor_set_layout,
    u32 width,
    u32 height,
    const u8* pixels,
    vulkan_material* out_material
);

// pipeline_layout must expose the canonical material layout at set_index.
void vulkan_material_bind(
    VkCommandBuffer command_buffer,
    VkPipelineLayout pipeline_layout,
    u32 set_index,
    const vulkan_material* material
);

void vulkan_material_destroy(VkDevice device, vulkan_material* material);
