#include "renderer/vulkan_material.h"

#include "core/logger.h"

b8 vulkan_material_descriptor_layout_create(
    VkDevice device,
    VkDescriptorSetLayout* out_layout
) {
    if (!device || !out_layout) {
        EPHERROR("Invalid Vulkan material descriptor layout creation arguments.");
        return FALSE;
    }

    const VkDescriptorSetLayoutBinding sampler_binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    };
    const VkDescriptorSetLayoutCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &sampler_binding
    };
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorSetLayout(device, &create_info, 0, &layout);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan material descriptor layout creation failed (%d).", (i32)result);
        return FALSE;
    }

    *out_layout = layout;
    return TRUE;
}

void vulkan_material_descriptor_layout_destroy(
    VkDevice device,
    VkDescriptorSetLayout* layout
) {
    if (!device || !layout) {
        return;
    }
    if (*layout) {
        vkDestroyDescriptorSetLayout(device, *layout, 0);
        *layout = VK_NULL_HANDLE;
    }
}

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
) {
    if (!physical_device || !device || !graphics_command_pool || !graphics_queue ||
        !descriptor_set_layout ||
        width == 0 || height == 0 || !pixels || !out_material) {
        EPHERROR("Invalid Vulkan RGBA8 material creation arguments.");
        return FALSE;
    }

    vulkan_material material = {0};
    if (!vulkan_texture_create_rgba8(
            physical_device,
            device,
            graphics_command_pool,
            graphics_queue,
            width,
            height,
            pixels,
            &material.color_texture
        )) {
        EPHERROR("Vulkan material color texture creation failed.");
        return FALSE;
    }

    const VkDescriptorPoolSize pool_size = {
        .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1
    };
    const VkDescriptorPoolCreateInfo pool_create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size
    };
    VkResult result = vkCreateDescriptorPool(
        device,
        &pool_create_info,
        0,
        &material.descriptor_pool
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan material descriptor pool creation failed (%d).", (i32)result);
        vulkan_texture_destroy(device, &material.color_texture);
        return FALSE;
    }

    const VkDescriptorSetAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = material.descriptor_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &descriptor_set_layout
    };
    result = vkAllocateDescriptorSets(device, &allocation_info, &material.descriptor_set);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan material descriptor set allocation failed (%d).", (i32)result);
        vkDestroyDescriptorPool(device, material.descriptor_pool, 0);
        material.descriptor_pool = VK_NULL_HANDLE;
        vulkan_texture_destroy(device, &material.color_texture);
        return FALSE;
    }

    const VkDescriptorImageInfo image_info = {
        .sampler = material.color_texture.sampler,
        .imageView = material.color_texture.image.view,
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    const VkWriteDescriptorSet descriptor_write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = material.descriptor_set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &image_info
    };
    vkUpdateDescriptorSets(device, 1, &descriptor_write, 0, 0);

    *out_material = material;
    return TRUE;
}

void vulkan_material_bind(
    VkCommandBuffer command_buffer,
    VkPipelineLayout pipeline_layout,
    u32 set_index,
    const vulkan_material* material
) {
    if (!command_buffer || !pipeline_layout || !material || !material->descriptor_pool ||
        !material->descriptor_set) {
        EPHERROR("Invalid Vulkan material binding arguments.");
        return;
    }

    vkCmdBindDescriptorSets(
        command_buffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipeline_layout,
        set_index,
        1,
        &material->descriptor_set,
        0,
        0
    );
}

void vulkan_material_destroy(VkDevice device, vulkan_material* material) {
    if (!device || !material) {
        return;
    }

    if (material->descriptor_pool) {
        vkDestroyDescriptorPool(device, material->descriptor_pool, 0);
    }
    material->descriptor_pool = VK_NULL_HANDLE;
    material->descriptor_set = VK_NULL_HANDLE;
    vulkan_texture_destroy(device, &material->color_texture);
}
