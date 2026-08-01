#include "renderer/vulkan_texture.h"

#include "core/logger.h"
#include "renderer/vulkan_buffer.h"

#include <stdint.h>
#include <string.h>

b8 vulkan_texture_create_rgba8(
    VkPhysicalDevice physical_device,
    VkDevice device,
    VkCommandPool command_pool,
    VkQueue queue,
    u32 width,
    u32 height,
    const u8* pixels,
    vulkan_texture* out_texture
) {
    if (!physical_device || !device || !command_pool || !queue || width == 0 || height == 0 ||
        !pixels || !out_texture) {
        EPHERROR("Invalid Vulkan RGBA8 texture creation arguments.");
        return FALSE;
    }

    const VkDeviceSize maximum_size = ~(VkDeviceSize)0;
    if ((VkDeviceSize)width > maximum_size / (VkDeviceSize)height) {
        EPHERROR("Vulkan RGBA8 texture dimensions overflow upload size.");
        return FALSE;
    }
    const VkDeviceSize pixel_count = (VkDeviceSize)width * (VkDeviceSize)height;
    if (pixel_count > maximum_size / 4U) {
        EPHERROR("Vulkan RGBA8 texture dimensions overflow upload size.");
        return FALSE;
    }
    const VkDeviceSize upload_size = pixel_count * 4U;
    size_t host_upload_size = (size_t)upload_size;
    if ((VkDeviceSize)host_upload_size != upload_size) {
        EPHERROR("Vulkan RGBA8 texture upload exceeds host addressable size.");
        return FALSE;
    }

    vulkan_buffer staging = {0};
    vulkan_texture texture = {0};
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    b8 command_buffer_allocated = FALSE;

    if (!vulkan_buffer_create(
            physical_device,
            device,
            upload_size,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging
        )) {
        EPHERROR("Vulkan texture staging buffer creation failed.");
        goto failure;
    }

    void* mapped_memory = 0;
    VkResult result = vkMapMemory(device, staging.memory, 0, upload_size, 0, &mapped_memory);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture staging memory mapping failed (%d).", (i32)result);
        goto failure;
    }
    memcpy(mapped_memory, pixels, host_upload_size);
    vkUnmapMemory(device, staging.memory);

    if (!vulkan_image_create_2d(
            physical_device,
            device,
            width,
            height,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            &texture.image
        )) {
        EPHERROR("Vulkan texture image creation failed.");
        goto failure;
    }

    const VkSamplerCreateInfo sampler_create_info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .mipLodBias = 0.0f,
        .anisotropyEnable = VK_FALSE,
        .maxAnisotropy = 1.0f,
        .compareEnable = VK_FALSE,
        .compareOp = VK_COMPARE_OP_ALWAYS,
        .minLod = 0.0f,
        .maxLod = 0.0f,
        .borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
        .unnormalizedCoordinates = VK_FALSE
    };
    VkSampler sampler = VK_NULL_HANDLE;
    result = vkCreateSampler(device, &sampler_create_info, 0, &sampler);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture sampler creation failed (%d).", (i32)result);
        goto failure;
    }
    texture.sampler = sampler;

    const VkCommandBufferAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
    };
    result = vkAllocateCommandBuffers(device, &allocation_info, &command_buffer);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture upload command allocation failed (%d).", (i32)result);
        goto failure;
    }
    command_buffer_allocated = TRUE;

    const VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    result = vkBeginCommandBuffer(command_buffer, &begin_info);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture upload command begin failed (%d).", (i32)result);
        goto failure;
    }

    const VkImageMemoryBarrier transfer_barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = 0,
        .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = texture.image.handle,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1
        }
    };
    vkCmdPipelineBarrier(
        command_buffer,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0,
        0,
        0,
        0,
        1,
        &transfer_barrier
    );

    const VkBufferImageCopy copy_region = {
        .bufferOffset = 0,
        .bufferRowLength = 0,
        .bufferImageHeight = 0,
        .imageSubresource = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .mipLevel = 0,
            .baseArrayLayer = 0,
            .layerCount = 1
        },
        .imageOffset = {0, 0, 0},
        .imageExtent = {width, height, 1}
    };
    vkCmdCopyBufferToImage(
        command_buffer,
        staging.handle,
        texture.image.handle,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &copy_region
    );

    const VkImageMemoryBarrier shader_barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = texture.image.handle,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1
        }
    };
    vkCmdPipelineBarrier(
        command_buffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,
        0,
        0,
        0,
        0,
        1,
        &shader_barrier
    );

    result = vkEndCommandBuffer(command_buffer);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture upload command end failed (%d).", (i32)result);
        goto failure;
    }

    const VkSubmitInfo submit_info = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &command_buffer
    };
    result = vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture upload submission failed (%d).", (i32)result);
        goto failure;
    }
    result = vkQueueWaitIdle(queue);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture upload wait failed (%d).", (i32)result);
        goto failure;
    }

    vkFreeCommandBuffers(device, command_pool, 1, &command_buffer);
    vulkan_buffer_destroy(device, &staging);
    *out_texture = texture;
    return TRUE;

failure:
    if (command_buffer_allocated) {
        vkFreeCommandBuffers(device, command_pool, 1, &command_buffer);
    }
    if (texture.sampler) {
        vkDestroySampler(device, texture.sampler, 0);
    }
    vulkan_image_destroy(device, &texture.image);
    vulkan_buffer_destroy(device, &staging);
    return FALSE;
}

void vulkan_texture_destroy(VkDevice device, vulkan_texture* texture) {
    if (!device || !texture) {
        return;
    }

    if (texture->sampler) {
        vkDestroySampler(device, texture->sampler, 0);
    }
    vulkan_image_destroy(device, &texture->image);
    texture->sampler = VK_NULL_HANDLE;
}
