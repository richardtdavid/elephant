#pragma once

#include "defines.h"
#include "renderer/vulkan_buffer.h"

#include <vulkan/vulkan.h>

typedef struct vulkan_mesh {
    vulkan_buffer vertex_buffer;
    vulkan_buffer index_buffer;
    u32 index_count;
    VkIndexType index_type;
} vulkan_mesh;

// Command pool and queue must share a graphics-capable family. out_mesh must not own resources.
b8 vulkan_mesh_create(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool graphics_command_pool,
    VkQueue graphics_queue,
    const void* vertex_data,
    VkDeviceSize vertex_size,
    const void* index_data,
    u32 index_count,
    VkIndexType index_type,
    vulkan_mesh* out_mesh
);

void vulkan_mesh_draw(VkCommandBuffer command_buffer, const vulkan_mesh* mesh);
void vulkan_mesh_destroy(VkDevice device, vulkan_mesh* mesh);
