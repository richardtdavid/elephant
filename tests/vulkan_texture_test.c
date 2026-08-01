#include "core/logger.h"
#include "renderer/vulkan_texture.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MOCK_HANDLE(type, value) ((type)(uintptr_t)(value))

enum mock_handle_value {
    HANDLE_PHYSICAL_DEVICE = 1,
    HANDLE_DEVICE = 2,
    HANDLE_COMMAND_POOL = 3,
    HANDLE_QUEUE = 4,
    HANDLE_STAGING_BUFFER = 101,
    HANDLE_STAGING_MEMORY = 201,
    HANDLE_IMAGE_MEMORY = 202,
    HANDLE_IMAGE = 301,
    HANDLE_IMAGE_VIEW = 401,
    HANDLE_SAMPLER = 501,
    HANDLE_COMMAND_BUFFER = 601
};

typedef enum cleanup_kind {
    CLEANUP_SAMPLER,
    CLEANUP_IMAGE_VIEW,
    CLEANUP_IMAGE,
    CLEANUP_BUFFER,
    CLEANUP_MEMORY,
    CLEANUP_COMMAND_BUFFER
} cleanup_kind;

typedef struct cleanup_event {
    cleanup_kind kind;
    uintptr_t handle;
} cleanup_event;

typedef struct mock_state {
    VkResult sampler_result;
    vulkan_texture* watched_output;
    vulkan_texture expected_output;
    b8 output_changed_early;
    u32 vulkan_calls;
    u32 create_buffer_calls;
    u32 create_image_calls;
    u32 create_image_view_calls;
    u32 create_sampler_calls;
    u32 allocate_memory_calls;
    u32 allocate_command_buffer_calls;
    u32 barrier_calls;
    u32 copy_buffer_to_image_calls;
    u32 queue_submit_calls;
    u32 queue_wait_idle_calls;
    VkDeviceSize buffer_size;
    VkExtent3D image_extent;
    VkPipelineStageFlags barrier_source_stages[2];
    VkPipelineStageFlags barrier_destination_stages[2];
    VkImageMemoryBarrier barriers[2];
    VkBufferImageCopy copy_region;
    VkBuffer copy_source;
    VkImage copy_destination;
    VkImageLayout copy_layout;
    u8 mapped_data[16];
    cleanup_event cleanup[16];
    u32 cleanup_count;
} mock_state;

static mock_state mock;

static b8 textures_equal(const vulkan_texture* left, const vulkan_texture* right) {
    return left->image.handle == right->image.handle &&
           left->image.memory == right->image.memory &&
           left->image.view == right->image.view &&
           left->image.format == right->image.format && left->image.width == right->image.width &&
           left->image.height == right->image.height && left->sampler == right->sampler;
}

static void record_call(void) {
    ++mock.vulkan_calls;
    if (mock.watched_output && !textures_equal(mock.watched_output, &mock.expected_output)) {
        mock.output_changed_early = TRUE;
    }
}

static void record_cleanup(cleanup_kind kind, uintptr_t handle) {
    if (mock.cleanup_count < (u32)(sizeof(mock.cleanup) / sizeof(mock.cleanup[0]))) {
        mock.cleanup[mock.cleanup_count].kind = kind;
        mock.cleanup[mock.cleanup_count].handle = handle;
        ++mock.cleanup_count;
    }
}

static void reset_mock(void) {
    memset(&mock, 0, sizeof(mock));
    mock.sampler_result = VK_SUCCESS;
}

static int check(b8 condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

static int check_cleanup(u32 index, cleanup_kind kind, uintptr_t handle, const char* message) {
    return check(
        index < mock.cleanup_count && mock.cleanup[index].kind == kind &&
            mock.cleanup[index].handle == handle,
        message
    );
}

void log_output(log_level level, const char* message, ...) {
    (void)level;
    (void)message;
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(
    VkPhysicalDevice physical_device,
    VkPhysicalDeviceMemoryProperties* properties
) {
    (void)physical_device;
    record_call();
    memset(properties, 0, sizeof(*properties));
    properties->memoryTypeCount = 1;
    properties->memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(
    VkDevice device,
    const VkBufferCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkBuffer* buffer
) {
    (void)device;
    (void)allocator;
    record_call();
    ++mock.create_buffer_calls;
    mock.buffer_size = create_info->size;
    *buffer = MOCK_HANDLE(VkBuffer, HANDLE_STAGING_BUFFER);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkGetBufferMemoryRequirements(
    VkDevice device,
    VkBuffer buffer,
    VkMemoryRequirements* requirements
) {
    (void)device;
    (void)buffer;
    record_call();
    requirements->size = mock.buffer_size;
    requirements->alignment = 4;
    requirements->memoryTypeBits = 1;
}

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateMemory(
    VkDevice device,
    const VkMemoryAllocateInfo* allocate_info,
    const VkAllocationCallbacks* allocator,
    VkDeviceMemory* memory
) {
    (void)device;
    (void)allocate_info;
    (void)allocator;
    record_call();
    ++mock.allocate_memory_calls;
    *memory = mock.allocate_memory_calls == 1
                  ? MOCK_HANDLE(VkDeviceMemory, HANDLE_STAGING_MEMORY)
                  : MOCK_HANDLE(VkDeviceMemory, HANDLE_IMAGE_MEMORY);
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkBindBufferMemory(
    VkDevice device,
    VkBuffer buffer,
    VkDeviceMemory memory,
    VkDeviceSize offset
) {
    (void)device;
    (void)buffer;
    (void)memory;
    (void)offset;
    record_call();
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyBuffer(
    VkDevice device,
    VkBuffer buffer,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_BUFFER, (uintptr_t)buffer);
}

VKAPI_ATTR void VKAPI_CALL vkFreeMemory(
    VkDevice device,
    VkDeviceMemory memory,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_MEMORY, (uintptr_t)memory);
}

VKAPI_ATTR VkResult VKAPI_CALL vkMapMemory(
    VkDevice device,
    VkDeviceMemory memory,
    VkDeviceSize offset,
    VkDeviceSize size,
    VkMemoryMapFlags flags,
    void** data
) {
    (void)device;
    (void)memory;
    (void)offset;
    (void)flags;
    record_call();
    if (size > sizeof(mock.mapped_data)) {
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    *data = mock.mapped_data;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkUnmapMemory(VkDevice device, VkDeviceMemory memory) {
    (void)device;
    (void)memory;
    record_call();
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateImage(
    VkDevice device,
    const VkImageCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkImage* image
) {
    (void)device;
    (void)allocator;
    record_call();
    ++mock.create_image_calls;
    mock.image_extent = create_info->extent;
    *image = MOCK_HANDLE(VkImage, HANDLE_IMAGE);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkGetImageMemoryRequirements(
    VkDevice device,
    VkImage image,
    VkMemoryRequirements* requirements
) {
    (void)device;
    (void)image;
    record_call();
    requirements->size = 16;
    requirements->alignment = 4;
    requirements->memoryTypeBits = 1;
}

VKAPI_ATTR VkResult VKAPI_CALL vkBindImageMemory(
    VkDevice device,
    VkImage image,
    VkDeviceMemory memory,
    VkDeviceSize offset
) {
    (void)device;
    (void)image;
    (void)memory;
    (void)offset;
    record_call();
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateImageView(
    VkDevice device,
    const VkImageViewCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkImageView* view
) {
    (void)device;
    (void)create_info;
    (void)allocator;
    record_call();
    ++mock.create_image_view_calls;
    *view = MOCK_HANDLE(VkImageView, HANDLE_IMAGE_VIEW);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyImageView(
    VkDevice device,
    VkImageView view,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_IMAGE_VIEW, (uintptr_t)view);
}

VKAPI_ATTR void VKAPI_CALL vkDestroyImage(
    VkDevice device,
    VkImage image,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_IMAGE, (uintptr_t)image);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateSampler(
    VkDevice device,
    const VkSamplerCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkSampler* sampler
) {
    (void)device;
    (void)create_info;
    (void)allocator;
    record_call();
    ++mock.create_sampler_calls;
    if (mock.sampler_result == VK_SUCCESS) {
        *sampler = MOCK_HANDLE(VkSampler, HANDLE_SAMPLER);
    }
    return mock.sampler_result;
}

VKAPI_ATTR void VKAPI_CALL vkDestroySampler(
    VkDevice device,
    VkSampler sampler,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_SAMPLER, (uintptr_t)sampler);
}

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateCommandBuffers(
    VkDevice device,
    const VkCommandBufferAllocateInfo* allocate_info,
    VkCommandBuffer* command_buffers
) {
    (void)device;
    (void)allocate_info;
    record_call();
    ++mock.allocate_command_buffer_calls;
    *command_buffers = MOCK_HANDLE(VkCommandBuffer, HANDLE_COMMAND_BUFFER);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkFreeCommandBuffers(
    VkDevice device,
    VkCommandPool command_pool,
    uint32_t command_buffer_count,
    const VkCommandBuffer* command_buffers
) {
    (void)device;
    (void)command_pool;
    record_call();
    if (command_buffer_count > 0) {
        record_cleanup(CLEANUP_COMMAND_BUFFER, (uintptr_t)command_buffers[0]);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(
    VkCommandBuffer command_buffer,
    const VkCommandBufferBeginInfo* begin_info
) {
    (void)command_buffer;
    (void)begin_info;
    record_call();
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(
    VkCommandBuffer command_buffer,
    VkPipelineStageFlags source_stage,
    VkPipelineStageFlags destination_stage,
    VkDependencyFlags dependency_flags,
    uint32_t memory_barrier_count,
    const VkMemoryBarrier* memory_barriers,
    uint32_t buffer_barrier_count,
    const VkBufferMemoryBarrier* buffer_barriers,
    uint32_t image_barrier_count,
    const VkImageMemoryBarrier* image_barriers
) {
    (void)command_buffer;
    (void)dependency_flags;
    (void)memory_barrier_count;
    (void)memory_barriers;
    (void)buffer_barrier_count;
    (void)buffer_barriers;
    record_call();
    if (image_barrier_count == 1 && mock.barrier_calls < 2) {
        mock.barrier_source_stages[mock.barrier_calls] = source_stage;
        mock.barrier_destination_stages[mock.barrier_calls] = destination_stage;
        mock.barriers[mock.barrier_calls] = image_barriers[0];
    }
    ++mock.barrier_calls;
}

VKAPI_ATTR void VKAPI_CALL vkCmdCopyBufferToImage(
    VkCommandBuffer command_buffer,
    VkBuffer source_buffer,
    VkImage destination_image,
    VkImageLayout destination_layout,
    uint32_t region_count,
    const VkBufferImageCopy* regions
) {
    (void)command_buffer;
    record_call();
    ++mock.copy_buffer_to_image_calls;
    mock.copy_source = source_buffer;
    mock.copy_destination = destination_image;
    mock.copy_layout = destination_layout;
    if (region_count > 0) {
        mock.copy_region = regions[0];
    }
}

VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer command_buffer) {
    (void)command_buffer;
    record_call();
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(
    VkQueue queue,
    uint32_t submit_count,
    const VkSubmitInfo* submits,
    VkFence fence
) {
    (void)queue;
    (void)submit_count;
    (void)submits;
    (void)fence;
    record_call();
    ++mock.queue_submit_calls;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkQueueWaitIdle(VkQueue queue) {
    (void)queue;
    record_call();
    ++mock.queue_wait_idle_calls;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkCmdCopyBuffer(
    VkCommandBuffer command_buffer,
    VkBuffer source_buffer,
    VkBuffer destination_buffer,
    uint32_t region_count,
    const VkBufferCopy* regions
) {
    (void)command_buffer;
    (void)source_buffer;
    (void)destination_buffer;
    (void)region_count;
    (void)regions;
    record_call();
}

static int test_invalid_arguments_and_overflow(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 pixels[16] = {0};
    vulkan_texture texture = {0};

    reset_mock();
    if (check(!vulkan_texture_create_rgba8(0, device, command_pool, queue, 2, 2, pixels, &texture),
              "null physical device should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, 0, command_pool, queue, 2, 2, pixels, &texture),
              "null device should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, 0, queue, 2, 2, pixels, &texture),
              "null command pool should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, 0, 2, 2, pixels, &texture),
              "null queue should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue, 0, 2, pixels, &texture),
              "zero width should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue, 2, 0, pixels, &texture),
              "zero height should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue, 2, 2, 0, &texture),
              "null pixels should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue, 2, 2, pixels, 0),
              "null output should fail")) return 1;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue,
                                           UINT32_MAX, UINT32_MAX, pixels, &texture),
              "overflowing upload size should fail")) return 1;
    if (check(mock.vulkan_calls == 0, "invalid inputs must not call Vulkan")) return 1;
    return 0;
}

static int test_successful_upload_and_destroy(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 pixels[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    vulkan_texture texture = {0};

    reset_mock();
    mock.watched_output = &texture;
    mock.expected_output = texture;
    if (check(vulkan_texture_create_rgba8(physical_device, device, command_pool, queue,
                                          2, 2, pixels, &texture),
              "2x2 texture upload should succeed")) return 1;
    if (check(!mock.output_changed_early, "texture must not publish before upload succeeds")) return 1;
    if (check(texture.image.handle == MOCK_HANDLE(VkImage, HANDLE_IMAGE) &&
                  texture.image.memory == MOCK_HANDLE(VkDeviceMemory, HANDLE_IMAGE_MEMORY) &&
                  texture.image.view == MOCK_HANDLE(VkImageView, HANDLE_IMAGE_VIEW) &&
                  texture.sampler == MOCK_HANDLE(VkSampler, HANDLE_SAMPLER),
              "successful upload should publish all texture handles")) return 1;
    if (check(texture.image.width == 2 && texture.image.height == 2,
              "successful upload should publish dimensions")) return 1;
    if (check(mock.buffer_size == 16 && memcmp(mock.mapped_data, pixels, sizeof(pixels)) == 0,
              "upload should copy all RGBA8 bytes to staging memory")) return 1;
    if (check(mock.image_extent.width == 2 && mock.image_extent.height == 2 &&
                  mock.image_extent.depth == 1,
              "upload should create a 2x2 image")) return 1;
    if (check(mock.barrier_calls == 2, "upload should record two image barriers")) return 1;
    if (check(mock.barriers[0].oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  mock.barriers[0].newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                  mock.barrier_source_stages[0] == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT &&
                  mock.barrier_destination_stages[0] == VK_PIPELINE_STAGE_TRANSFER_BIT,
              "first barrier should prepare transfer destination")) return 1;
    if (check(mock.barriers[1].oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                  mock.barriers[1].newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                  mock.barrier_source_stages[1] == VK_PIPELINE_STAGE_TRANSFER_BIT &&
                  mock.barrier_destination_stages[1] == VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
              "second barrier should prepare shader reads")) return 1;
    if (check(mock.copy_buffer_to_image_calls == 1 &&
                  mock.copy_source == MOCK_HANDLE(VkBuffer, HANDLE_STAGING_BUFFER) &&
                  mock.copy_destination == MOCK_HANDLE(VkImage, HANDLE_IMAGE) &&
                  mock.copy_layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                  mock.copy_region.imageExtent.width == 2 && mock.copy_region.imageExtent.height == 2,
              "upload should issue one 2x2 buffer-to-image copy")) return 1;
    if (check(mock.queue_submit_calls == 1 && mock.queue_wait_idle_calls == 1,
              "upload should submit and wait once")) return 1;

    mock.cleanup_count = 0;
    mock.expected_output = texture;
    mock.output_changed_early = FALSE;
    vulkan_texture_destroy(device, &texture);
    if (check(!mock.output_changed_early, "destroy should release handles before clearing output")) return 1;
    if (check(mock.cleanup_count == 4, "destroy should release four texture resources")) return 1;
    if (check_cleanup(0, CLEANUP_SAMPLER, HANDLE_SAMPLER, "destroy should release sampler first")) return 1;
    if (check_cleanup(1, CLEANUP_IMAGE_VIEW, HANDLE_IMAGE_VIEW, "destroy should release image view second")) return 1;
    if (check_cleanup(2, CLEANUP_IMAGE, HANDLE_IMAGE, "destroy should release image third")) return 1;
    if (check_cleanup(3, CLEANUP_MEMORY, HANDLE_IMAGE_MEMORY, "destroy should release image memory last")) return 1;
    if (check(texture.image.handle == VK_NULL_HANDLE && texture.image.memory == VK_NULL_HANDLE &&
                  texture.image.view == VK_NULL_HANDLE && texture.sampler == VK_NULL_HANDLE,
              "destroy should clear texture handles")) return 1;
    return 0;
}

static int test_sampler_failure_preserves_output_and_cleans_up(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 pixels[16] = {0};
    vulkan_texture texture = {
        .image = {
            .handle = MOCK_HANDLE(VkImage, 901),
            .memory = MOCK_HANDLE(VkDeviceMemory, 902),
            .view = MOCK_HANDLE(VkImageView, 903),
            .format = VK_FORMAT_D32_SFLOAT,
            .width = 17,
            .height = 19
        },
        .sampler = MOCK_HANDLE(VkSampler, 904)
    };
    const vulkan_texture sentinel = texture;

    reset_mock();
    mock.sampler_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    mock.watched_output = &texture;
    mock.expected_output = sentinel;
    if (check(!vulkan_texture_create_rgba8(physical_device, device, command_pool, queue,
                                           2, 2, pixels, &texture),
              "sampler creation failure should propagate")) return 1;
    if (check(textures_equal(&texture, &sentinel) && !mock.output_changed_early,
              "sampler failure should leave output sentinel unchanged")) return 1;
    if (check(mock.create_buffer_calls == 1 && mock.create_image_calls == 1 &&
                  mock.create_image_view_calls == 1 && mock.create_sampler_calls == 1,
              "sampler failure should occur after staging and image creation")) return 1;
    if (check(mock.allocate_command_buffer_calls == 0 && mock.barrier_calls == 0 &&
                  mock.copy_buffer_to_image_calls == 0,
              "sampler failure should not begin upload commands")) return 1;
    if (check(mock.cleanup_count == 5, "sampler failure should clean image and staging resources")) return 1;
    if (check_cleanup(0, CLEANUP_IMAGE_VIEW, HANDLE_IMAGE_VIEW, "failure should release image view first")) return 1;
    if (check_cleanup(1, CLEANUP_IMAGE, HANDLE_IMAGE, "failure should release image second")) return 1;
    if (check_cleanup(2, CLEANUP_MEMORY, HANDLE_IMAGE_MEMORY, "failure should release image memory third")) return 1;
    if (check_cleanup(3, CLEANUP_BUFFER, HANDLE_STAGING_BUFFER, "failure should release staging buffer fourth")) return 1;
    if (check_cleanup(4, CLEANUP_MEMORY, HANDLE_STAGING_MEMORY, "failure should release staging memory last")) return 1;
    return 0;
}

int main(void) {
    if (test_invalid_arguments_and_overflow()) return 1;
    if (test_successful_upload_and_destroy()) return 1;
    if (test_sampler_failure_preserves_output_and_cleans_up()) return 1;
    return 0;
}
