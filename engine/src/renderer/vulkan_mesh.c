#include "renderer/vulkan_mesh.h"

#include "core/logger.h"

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
) {
    if (physical_device == VK_NULL_HANDLE || device == VK_NULL_HANDLE ||
        graphics_command_pool == VK_NULL_HANDLE || graphics_queue == VK_NULL_HANDLE || !vertex_data ||
        vertex_size == 0 || !index_data || index_count == 0 || !out_mesh) {
        EPHERROR("Invalid Vulkan mesh creation arguments.");
        return FALSE;
    }

    VkDeviceSize index_element_size = 0;
    if (index_type == VK_INDEX_TYPE_UINT16) {
        index_element_size = 2;
    } else if (index_type == VK_INDEX_TYPE_UINT32) {
        index_element_size = 4;
    } else {
        EPHERROR("Unsupported Vulkan mesh index type (%d).", (i32)index_type);
        return FALSE;
    }

    const VkDeviceSize index_size = (VkDeviceSize)index_count * index_element_size;
    if (index_size / index_element_size != (VkDeviceSize)index_count) {
        EPHERROR("Vulkan mesh index data size overflow.");
        return FALSE;
    }

    vulkan_mesh mesh = {0};
    if (!vulkan_buffer_upload(
            physical_device,
            device,
            graphics_command_pool,
            graphics_queue,
            vertex_data,
            vertex_size,
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            &mesh.vertex_buffer
        )) {
        EPHERROR("Vulkan mesh vertex buffer upload failed.");
        return FALSE;
    }

    if (!vulkan_buffer_upload(
            physical_device,
            device,
            graphics_command_pool,
            graphics_queue,
            index_data,
            index_size,
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            &mesh.index_buffer
        )) {
        EPHERROR("Vulkan mesh index buffer upload failed.");
        vulkan_buffer_destroy(device, &mesh.vertex_buffer);
        return FALSE;
    }

    mesh.index_count = index_count;
    mesh.index_type = index_type;
    *out_mesh = mesh;
    return TRUE;
}

void vulkan_mesh_draw(VkCommandBuffer command_buffer, const vulkan_mesh* mesh) {
    if (command_buffer == VK_NULL_HANDLE || !mesh || mesh->vertex_buffer.handle == VK_NULL_HANDLE ||
        mesh->index_buffer.handle == VK_NULL_HANDLE || mesh->index_count == 0) {
        return;
    }

    VkDeviceSize index_element_size = 0;
    if (mesh->index_type == VK_INDEX_TYPE_UINT16) {
        index_element_size = 2;
    } else if (mesh->index_type == VK_INDEX_TYPE_UINT32) {
        index_element_size = 4;
    } else {
        return;
    }
    if ((VkDeviceSize)mesh->index_count > mesh->index_buffer.size / index_element_size) {
        return;
    }

    const VkBuffer vertex_buffer = mesh->vertex_buffer.handle;
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &vertex_buffer, &offset);
    vkCmdBindIndexBuffer(command_buffer, mesh->index_buffer.handle, 0, mesh->index_type);
    vkCmdDrawIndexed(command_buffer, mesh->index_count, 1, 0, 0, 0);
}

void vulkan_mesh_destroy(VkDevice device, vulkan_mesh* mesh) {
    if (device == VK_NULL_HANDLE || !mesh) {
        return;
    }

    vulkan_buffer_destroy(device, &mesh->index_buffer);
    vulkan_buffer_destroy(device, &mesh->vertex_buffer);
    mesh->index_count = 0;
    mesh->index_type = (VkIndexType)0;
}
