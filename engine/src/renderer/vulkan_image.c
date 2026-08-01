#include "renderer/vulkan_image.h"

#include "core/logger.h"

static b8 find_memory_type(
    VkPhysicalDevice physical_device,
    u32 type_filter,
    VkMemoryPropertyFlags required_properties,
    u32* out_memory_type_index
) {
    VkPhysicalDeviceMemoryProperties memory_properties;
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);

    for (u32 i = 0; i < memory_properties.memoryTypeCount; ++i) {
        const u32 type_bit = 1U << i;
        const VkMemoryPropertyFlags available_properties =
            memory_properties.memoryTypes[i].propertyFlags;
        if ((type_filter & type_bit) != 0 &&
            (available_properties & required_properties) == required_properties) {
            *out_memory_type_index = i;
            return TRUE;
        }
    }

    EPHERROR(
        "No Vulkan image memory type satisfies type bits 0x%x and properties 0x%x.",
        type_filter,
        required_properties
    );
    return FALSE;
}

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
) {
    if (!physical_device || !device || width == 0 || height == 0 ||
        format == VK_FORMAT_UNDEFINED || usage == 0 || aspect_flags == 0 || !out_image) {
        EPHERROR("Invalid Vulkan 2D image creation arguments.");
        return FALSE;
    }

    const VkImageCreateInfo image_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {width, height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = tiling,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
    };
    VkImage handle = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(device, &image_create_info, 0, &handle);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan image creation failed (%d).", (i32)result);
        return FALSE;
    }

    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device, handle, &requirements);

    u32 memory_type_index = 0;
    if (!find_memory_type(
            physical_device,
            requirements.memoryTypeBits,
            memory_properties,
            &memory_type_index
        )) {
        vkDestroyImage(device, handle, 0);
        return FALSE;
    }

    const VkMemoryAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = memory_type_index
    };
    VkDeviceMemory memory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocation_info, 0, &memory);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan image memory allocation failed (%d).", (i32)result);
        vkDestroyImage(device, handle, 0);
        return FALSE;
    }

    result = vkBindImageMemory(device, handle, memory, 0);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan image memory binding failed (%d).", (i32)result);
        vkFreeMemory(device, memory, 0);
        vkDestroyImage(device, handle, 0);
        return FALSE;
    }

    const VkImageViewCreateInfo view_create_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = handle,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .components = {
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY
        },
        .subresourceRange = {
            .aspectMask = aspect_flags,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1
        }
    };
    VkImageView view = VK_NULL_HANDLE;
    result = vkCreateImageView(device, &view_create_info, 0, &view);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan image view creation failed (%d).", (i32)result);
        vkDestroyImage(device, handle, 0);
        vkFreeMemory(device, memory, 0);
        return FALSE;
    }

    const vulkan_image image = {
        .handle = handle,
        .memory = memory,
        .view = view,
        .format = format,
        .width = width,
        .height = height
    };
    *out_image = image;
    return TRUE;
}

void vulkan_image_destroy(VkDevice device, vulkan_image* image) {
    if (!device || !image) {
        return;
    }

    if (image->view) {
        vkDestroyImageView(device, image->view, 0);
    }
    if (image->handle) {
        vkDestroyImage(device, image->handle, 0);
    }
    if (image->memory) {
        vkFreeMemory(device, image->memory, 0);
    }

    image->handle = VK_NULL_HANDLE;
    image->memory = VK_NULL_HANDLE;
    image->view = VK_NULL_HANDLE;
    image->format = VK_FORMAT_UNDEFINED;
    image->width = 0;
    image->height = 0;
}
