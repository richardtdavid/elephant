#include "renderer/vulkan_buffer.h"

#include "core/logger.h"

#include <stdint.h>
#include <string.h>

static b8 find_memory_type(
    VkPhysicalDevice physical_device,
    u32 type_filter,
    VkMemoryPropertyFlags required_properties,
    u32* memory_type_index
) {
    VkPhysicalDeviceMemoryProperties memory_properties;
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);

    for (u32 i = 0; i < memory_properties.memoryTypeCount; ++i) {
        if ((type_filter & (1U << i)) &&
            (memory_properties.memoryTypes[i].propertyFlags & required_properties) ==
                required_properties) {
            *memory_type_index = i;
            return TRUE;
        }
    }

    EPHERROR("No Vulkan memory type satisfies properties 0x%x.", required_properties);
    return FALSE;
}

b8 vulkan_buffer_create(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memory_properties,
    vulkan_buffer* out_buffer
) {
    if (!physical_device || !device || size == 0 || !out_buffer) {
        return FALSE;
    }

    VkBufferCreateInfo buffer_create_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkBuffer handle = VK_NULL_HANDLE;
    VkResult result = vkCreateBuffer(device, &buffer_create_info, 0, &handle);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan buffer creation failed (%d).", (i32)result);
        return FALSE;
    }

    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, handle, &requirements);
    u32 memory_type_index = 0;
    if (!find_memory_type(
            physical_device,
            requirements.memoryTypeBits,
            memory_properties,
            &memory_type_index
        )) {
        vkDestroyBuffer(device, handle, 0);
        return FALSE;
    }

    VkMemoryAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = memory_type_index
    };
    VkDeviceMemory memory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocation_info, 0, &memory);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan buffer memory allocation failed (%d).", (i32)result);
        vkDestroyBuffer(device, handle, 0);
        return FALSE;
    }

    result = vkBindBufferMemory(device, handle, memory, 0);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan buffer memory binding failed (%d).", (i32)result);
        vkFreeMemory(device, memory, 0);
        vkDestroyBuffer(device, handle, 0);
        return FALSE;
    }

    out_buffer->handle = handle;
    out_buffer->memory = memory;
    out_buffer->size = size;
    return TRUE;
}

void vulkan_buffer_destroy(VkDevice device, vulkan_buffer* buffer) {
    if (!device || !buffer) {
        return;
    }
    if (buffer->handle) {
        vkDestroyBuffer(device, buffer->handle, 0);
    }
    if (buffer->memory) {
        vkFreeMemory(device, buffer->memory, 0);
    }
    buffer->handle = VK_NULL_HANDLE;
    buffer->memory = VK_NULL_HANDLE;
    buffer->size = 0;
}

b8 vulkan_buffer_upload(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool command_pool,
    VkQueue transfer_queue,
    const void* data,
    VkDeviceSize size,
    VkBufferUsageFlags destination_usage,
    vulkan_buffer* out_buffer
) {
    if (!command_pool || !transfer_queue || !data || size == 0 || size > SIZE_MAX || !out_buffer) {
        return FALSE;
    }

    vulkan_buffer staging = {0};
    if (!vulkan_buffer_create(
            physical_device,
            device,
            size,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging
        )) {
        return FALSE;
    }

    void* mapped_memory = 0;
    VkResult result = vkMapMemory(device, staging.memory, 0, size, 0, &mapped_memory);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan staging memory mapping failed (%d).", (i32)result);
        vulkan_buffer_destroy(device, &staging);
        return FALSE;
    }
    memcpy(mapped_memory, data, (size_t)size);
    vkUnmapMemory(device, staging.memory);

    vulkan_buffer destination = {0};
    if (!vulkan_buffer_create(
            physical_device,
            device,
            size,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT | destination_usage,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &destination
        )) {
        vulkan_buffer_destroy(device, &staging);
        return FALSE;
    }

    VkCommandBufferAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
    };
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(device, &allocation_info, &command_buffer);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan transfer command allocation failed (%d).", (i32)result);
        vulkan_buffer_destroy(device, &destination);
        vulkan_buffer_destroy(device, &staging);
        return FALSE;
    }

    VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    result = vkBeginCommandBuffer(command_buffer, &begin_info);
    if (result == VK_SUCCESS) {
        VkBufferCopy copy_region = {.size = size};
        vkCmdCopyBuffer(command_buffer, staging.handle, destination.handle, 1, &copy_region);

        VkAccessFlags destination_access = 0;
        if (destination_usage & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) {
            destination_access |= VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        }
        if (destination_usage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) {
            destination_access |= VK_ACCESS_INDEX_READ_BIT;
        }
        VkPipelineStageFlags destination_stage = VK_PIPELINE_STAGE_VERTEX_INPUT_BIT;
        if (destination_access == 0) {
            destination_access = VK_ACCESS_MEMORY_READ_BIT;
            destination_stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        }
        VkBufferMemoryBarrier memory_barrier = {
            .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = destination_access,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .buffer = destination.handle,
            .offset = 0,
            .size = size
        };
        vkCmdPipelineBarrier(
            command_buffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            destination_stage,
            0,
            0,
            0,
            1,
            &memory_barrier,
            0,
            0
        );
        result = vkEndCommandBuffer(command_buffer);
    }
    if (result == VK_SUCCESS) {
        VkSubmitInfo submit_info = {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = 1,
            .pCommandBuffers = &command_buffer
        };
        result = vkQueueSubmit(transfer_queue, 1, &submit_info, VK_NULL_HANDLE);
    }
    if (result == VK_SUCCESS) {
        result = vkQueueWaitIdle(transfer_queue);
    }

    vkFreeCommandBuffers(device, command_pool, 1, &command_buffer);
    vulkan_buffer_destroy(device, &staging);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan staged buffer upload failed (%d).", (i32)result);
        vulkan_buffer_destroy(device, &destination);
        return FALSE;
    }

    *out_buffer = destination;
    return TRUE;
}
