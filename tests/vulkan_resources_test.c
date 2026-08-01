#include "core/logger.h"
#include "renderer/vulkan_material.h"
#include "renderer/vulkan_mesh.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MOCK_HANDLE(type, value) ((type)(uintptr_t)(value))

enum mock_handle_value {
    HANDLE_PHYSICAL_DEVICE = 1,
    HANDLE_DEVICE = 2,
    HANDLE_COMMAND_POOL = 3,
    HANDLE_QUEUE = 4,
    HANDLE_SET_LAYOUT = 5,
    HANDLE_COMMAND_BUFFER = 6,
    HANDLE_PIPELINE_LAYOUT = 7,
    HANDLE_VERTEX_BUFFER = 101,
    HANDLE_VERTEX_MEMORY = 102,
    HANDLE_INDEX_BUFFER = 103,
    HANDLE_INDEX_MEMORY = 104,
    HANDLE_IMAGE = 201,
    HANDLE_IMAGE_MEMORY = 202,
    HANDLE_IMAGE_VIEW = 203,
    HANDLE_SAMPLER = 204,
    HANDLE_DESCRIPTOR_POOL = 301,
    HANDLE_DESCRIPTOR_SET = 302
};

typedef enum cleanup_kind {
    CLEANUP_BUFFER,
    CLEANUP_TEXTURE,
    CLEANUP_DESCRIPTOR_POOL,
    CLEANUP_DESCRIPTOR_LAYOUT
} cleanup_kind;

typedef struct cleanup_event {
    cleanup_kind kind;
    uintptr_t handle;
} cleanup_event;

typedef struct upload_call {
    VkPhysicalDevice physical_device;
    VkDevice device;
    VkCommandPool command_pool;
    VkQueue queue;
    const void* data;
    VkDeviceSize size;
    VkBufferUsageFlags usage;
} upload_call;

typedef struct mock_state {
    b8 upload_results[2];
    b8 texture_result;
    VkResult layout_result;
    VkResult pool_result;
    VkResult allocation_result;
    const vulkan_mesh* watched_mesh;
    vulkan_mesh expected_mesh;
    const vulkan_material* watched_material;
    vulkan_material expected_material;
    const VkDescriptorSetLayout* watched_layout;
    VkDescriptorSetLayout expected_layout;
    b8 output_changed_early;

    upload_call uploads[2];
    u32 upload_count;
    u32 texture_create_count;
    VkPhysicalDevice texture_physical_device;
    VkDevice texture_device;
    VkCommandPool texture_command_pool;
    VkQueue texture_queue;
    u32 texture_width;
    u32 texture_height;
    const u8* texture_pixels;

    u32 layout_create_count;
    VkDevice layout_device;
    VkDescriptorSetLayoutCreateInfo layout_info;
    VkDescriptorSetLayoutBinding layout_binding;
    b8 layout_allocator_was_null;
    u32 pool_create_count;
    VkDevice pool_device;
    VkDescriptorPoolCreateInfo pool_info;
    VkDescriptorPoolSize pool_size;
    b8 pool_allocator_was_null;
    u32 allocation_count;
    VkDevice allocation_device;
    VkDescriptorSetAllocateInfo allocation_info;
    VkDescriptorSetLayout allocation_layout;
    u32 update_count;
    VkDevice update_device;
    u32 update_write_count;
    u32 update_copy_count;
    VkWriteDescriptorSet descriptor_write;
    VkDescriptorImageInfo image_info;

    u32 bind_vertex_count;
    VkCommandBuffer vertex_command_buffer;
    u32 vertex_first_binding;
    u32 vertex_binding_count;
    VkBuffer bound_vertex_buffer;
    VkDeviceSize vertex_offset;
    u32 bind_index_count;
    VkCommandBuffer index_command_buffer;
    VkBuffer bound_index_buffer;
    VkDeviceSize index_offset;
    VkIndexType bound_index_type;
    u32 draw_count;
    VkCommandBuffer draw_command_buffer;
    u32 draw_index_count;
    u32 draw_instance_count;
    u32 draw_first_index;
    i32 draw_vertex_offset;
    u32 draw_first_instance;

    u32 bind_descriptor_count;
    VkCommandBuffer descriptor_command_buffer;
    VkPipelineBindPoint descriptor_bind_point;
    VkPipelineLayout descriptor_pipeline_layout;
    u32 descriptor_first_set;
    u32 descriptor_set_count;
    VkDescriptorSet bound_descriptor_set;
    u32 dynamic_offset_count;

    cleanup_event cleanup[4];
    u32 cleanup_count;
} mock_state;

static mock_state mock;

static b8 buffers_equal(const vulkan_buffer* left, const vulkan_buffer* right) {
    return left->handle == right->handle && left->memory == right->memory &&
           left->size == right->size;
}

static b8 textures_equal(const vulkan_texture* left, const vulkan_texture* right) {
    return left->image.handle == right->image.handle &&
           left->image.memory == right->image.memory && left->image.view == right->image.view &&
           left->image.format == right->image.format && left->image.width == right->image.width &&
           left->image.height == right->image.height && left->sampler == right->sampler;
}

static b8 meshes_equal(const vulkan_mesh* left, const vulkan_mesh* right) {
    return buffers_equal(&left->vertex_buffer, &right->vertex_buffer) &&
           buffers_equal(&left->index_buffer, &right->index_buffer) &&
           left->index_count == right->index_count && left->index_type == right->index_type;
}

static b8 materials_equal(const vulkan_material* left, const vulkan_material* right) {
    return textures_equal(&left->color_texture, &right->color_texture) &&
           left->descriptor_pool == right->descriptor_pool &&
           left->descriptor_set == right->descriptor_set;
}

static void record_call(void) {
    if (mock.watched_mesh && !meshes_equal(mock.watched_mesh, &mock.expected_mesh)) {
        mock.output_changed_early = TRUE;
    }
    if (mock.watched_material &&
        !materials_equal(mock.watched_material, &mock.expected_material)) {
        mock.output_changed_early = TRUE;
    }
    if (mock.watched_layout && *mock.watched_layout != mock.expected_layout) {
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
    mock.upload_results[0] = TRUE;
    mock.upload_results[1] = TRUE;
    mock.texture_result = TRUE;
    mock.layout_result = VK_SUCCESS;
    mock.pool_result = VK_SUCCESS;
    mock.allocation_result = VK_SUCCESS;
}

static int check(int condition, const char* message) {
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

#define CHECK(condition, message)                                                                \
    do {                                                                                         \
        if (check((condition), (message))) return 1;                                              \
    } while (0)

void log_output(log_level level, const char* message, ...) {
    (void)level;
    (void)message;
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
    u32 index;
    record_call();
    index = mock.upload_count;
    if (index < 2) {
        mock.uploads[index].physical_device = physical_device;
        mock.uploads[index].device = device;
        mock.uploads[index].command_pool = command_pool;
        mock.uploads[index].queue = transfer_queue;
        mock.uploads[index].data = data;
        mock.uploads[index].size = size;
        mock.uploads[index].usage = destination_usage;
    }
    ++mock.upload_count;
    if (index >= 2 || !mock.upload_results[index]) return FALSE;
    if (index == 0) {
        out_buffer->handle = MOCK_HANDLE(VkBuffer, HANDLE_VERTEX_BUFFER);
        out_buffer->memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_VERTEX_MEMORY);
    } else {
        out_buffer->handle = MOCK_HANDLE(VkBuffer, HANDLE_INDEX_BUFFER);
        out_buffer->memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_INDEX_MEMORY);
    }
    out_buffer->size = size;
    return TRUE;
}

void vulkan_buffer_destroy(VkDevice device, vulkan_buffer* buffer) {
    (void)device;
    record_call();
    record_cleanup(CLEANUP_BUFFER, (uintptr_t)buffer->handle);
    memset(buffer, 0, sizeof(*buffer));
}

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
    record_call();
    ++mock.texture_create_count;
    mock.texture_physical_device = physical_device;
    mock.texture_device = device;
    mock.texture_command_pool = command_pool;
    mock.texture_queue = queue;
    mock.texture_width = width;
    mock.texture_height = height;
    mock.texture_pixels = pixels;
    if (!mock.texture_result) return FALSE;
    memset(out_texture, 0, sizeof(*out_texture));
    out_texture->image.handle = MOCK_HANDLE(VkImage, HANDLE_IMAGE);
    out_texture->image.memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_IMAGE_MEMORY);
    out_texture->image.view = MOCK_HANDLE(VkImageView, HANDLE_IMAGE_VIEW);
    out_texture->image.format = VK_FORMAT_R8G8B8A8_SRGB;
    out_texture->image.width = width;
    out_texture->image.height = height;
    out_texture->sampler = MOCK_HANDLE(VkSampler, HANDLE_SAMPLER);
    return TRUE;
}

void vulkan_texture_destroy(VkDevice device, vulkan_texture* texture) {
    (void)device;
    record_call();
    record_cleanup(CLEANUP_TEXTURE, (uintptr_t)texture->image.handle);
    memset(texture, 0, sizeof(*texture));
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorSetLayout(
    VkDevice device,
    const VkDescriptorSetLayoutCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkDescriptorSetLayout* set_layout
) {
    record_call();
    ++mock.layout_create_count;
    mock.layout_device = device;
    mock.layout_info = *create_info;
    mock.layout_allocator_was_null = allocator == 0;
    if (create_info->bindingCount > 0 && create_info->pBindings) {
        mock.layout_binding = create_info->pBindings[0];
    }
    if (mock.layout_result == VK_SUCCESS) {
        *set_layout = MOCK_HANDLE(VkDescriptorSetLayout, HANDLE_SET_LAYOUT);
    }
    return mock.layout_result;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorSetLayout(
    VkDevice device,
    VkDescriptorSetLayout set_layout,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_DESCRIPTOR_LAYOUT, (uintptr_t)set_layout);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorPool(
    VkDevice device,
    const VkDescriptorPoolCreateInfo* create_info,
    const VkAllocationCallbacks* allocator,
    VkDescriptorPool* descriptor_pool
) {
    record_call();
    ++mock.pool_create_count;
    mock.pool_device = device;
    mock.pool_info = *create_info;
    mock.pool_allocator_was_null = allocator == 0;
    if (create_info->poolSizeCount > 0 && create_info->pPoolSizes) {
        mock.pool_size = create_info->pPoolSizes[0];
    }
    if (mock.pool_result == VK_SUCCESS) {
        *descriptor_pool = MOCK_HANDLE(VkDescriptorPool, HANDLE_DESCRIPTOR_POOL);
    }
    return mock.pool_result;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorPool(
    VkDevice device,
    VkDescriptorPool descriptor_pool,
    const VkAllocationCallbacks* allocator
) {
    (void)device;
    (void)allocator;
    record_call();
    record_cleanup(CLEANUP_DESCRIPTOR_POOL, (uintptr_t)descriptor_pool);
}

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateDescriptorSets(
    VkDevice device,
    const VkDescriptorSetAllocateInfo* allocate_info,
    VkDescriptorSet* descriptor_sets
) {
    record_call();
    ++mock.allocation_count;
    mock.allocation_device = device;
    mock.allocation_info = *allocate_info;
    if (allocate_info->descriptorSetCount > 0 && allocate_info->pSetLayouts) {
        mock.allocation_layout = allocate_info->pSetLayouts[0];
    }
    if (mock.allocation_result == VK_SUCCESS) {
        *descriptor_sets = MOCK_HANDLE(VkDescriptorSet, HANDLE_DESCRIPTOR_SET);
    }
    return mock.allocation_result;
}

VKAPI_ATTR void VKAPI_CALL vkUpdateDescriptorSets(
    VkDevice device,
    uint32_t descriptor_write_count,
    const VkWriteDescriptorSet* descriptor_writes,
    uint32_t descriptor_copy_count,
    const VkCopyDescriptorSet* descriptor_copies
) {
    (void)descriptor_copies;
    record_call();
    ++mock.update_count;
    mock.update_device = device;
    mock.update_write_count = descriptor_write_count;
    mock.update_copy_count = descriptor_copy_count;
    if (descriptor_write_count > 0 && descriptor_writes) {
        mock.descriptor_write = descriptor_writes[0];
        if (descriptor_writes[0].pImageInfo) mock.image_info = descriptor_writes[0].pImageInfo[0];
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindVertexBuffers(
    VkCommandBuffer command_buffer,
    uint32_t first_binding,
    uint32_t binding_count,
    const VkBuffer* buffers,
    const VkDeviceSize* offsets
) {
    record_call();
    ++mock.bind_vertex_count;
    mock.vertex_command_buffer = command_buffer;
    mock.vertex_first_binding = first_binding;
    mock.vertex_binding_count = binding_count;
    if (binding_count > 0) {
        mock.bound_vertex_buffer = buffers[0];
        mock.vertex_offset = offsets[0];
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindIndexBuffer(
    VkCommandBuffer command_buffer,
    VkBuffer buffer,
    VkDeviceSize offset,
    VkIndexType index_type
) {
    record_call();
    ++mock.bind_index_count;
    mock.index_command_buffer = command_buffer;
    mock.bound_index_buffer = buffer;
    mock.index_offset = offset;
    mock.bound_index_type = index_type;
}

VKAPI_ATTR void VKAPI_CALL vkCmdDrawIndexed(
    VkCommandBuffer command_buffer,
    uint32_t index_count,
    uint32_t instance_count,
    uint32_t first_index,
    int32_t vertex_offset,
    uint32_t first_instance
) {
    record_call();
    ++mock.draw_count;
    mock.draw_command_buffer = command_buffer;
    mock.draw_index_count = index_count;
    mock.draw_instance_count = instance_count;
    mock.draw_first_index = first_index;
    mock.draw_vertex_offset = vertex_offset;
    mock.draw_first_instance = first_instance;
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindDescriptorSets(
    VkCommandBuffer command_buffer,
    VkPipelineBindPoint pipeline_bind_point,
    VkPipelineLayout layout,
    uint32_t first_set,
    uint32_t descriptor_set_count,
    const VkDescriptorSet* descriptor_sets,
    uint32_t dynamic_offset_count,
    const uint32_t* dynamic_offsets
) {
    (void)dynamic_offsets;
    record_call();
    ++mock.bind_descriptor_count;
    mock.descriptor_command_buffer = command_buffer;
    mock.descriptor_bind_point = pipeline_bind_point;
    mock.descriptor_pipeline_layout = layout;
    mock.descriptor_first_set = first_set;
    mock.descriptor_set_count = descriptor_set_count;
    if (descriptor_set_count > 0) mock.bound_descriptor_set = descriptor_sets[0];
    mock.dynamic_offset_count = dynamic_offset_count;
}

static int test_mesh_invalid_inputs(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 vertices[12] = {0};
    const u16 indices[3] = {0};
    vulkan_mesh mesh = {0};
    const vulkan_mesh empty = {0};

    reset_mock();
    CHECK(!vulkan_mesh_create(0, device, command_pool, queue, vertices, sizeof(vertices), indices,
                              3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null physical device should fail");
    CHECK(!vulkan_mesh_create(physical_device, 0, command_pool, queue, vertices,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null device should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, 0, queue, vertices, sizeof(vertices),
                              indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null command pool should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, 0, vertices,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null queue should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, 0,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null vertices should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices, 0, indices,
                              3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh zero vertex size should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), 0, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh null indices should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), indices, 0, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh zero index count should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, 0),
          "mesh null output should fail");
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), indices, 3, (VkIndexType)99, &mesh),
          "mesh unsupported index type should fail");
    CHECK(mock.upload_count == 0, "invalid meshes must not upload buffers");
    CHECK(meshes_equal(&mesh, &empty), "invalid meshes must preserve empty output");
    return 0;
}

static int test_mesh_success(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 vertices[12] = {0};
    const u16 indices[3] = {0, 1, 2};
    vulkan_mesh mesh = {0};

    reset_mock();
    mock.watched_mesh = &mesh;
    mock.expected_mesh = mesh;
    CHECK(vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                             sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh creation should succeed");
    CHECK(!mock.output_changed_early, "mesh must publish only after both uploads");
    CHECK(mock.upload_count == 2, "mesh should upload two buffers");
    CHECK(mock.uploads[0].physical_device == physical_device && mock.uploads[0].device == device &&
              mock.uploads[0].command_pool == command_pool && mock.uploads[0].queue == queue &&
              mock.uploads[0].data == vertices && mock.uploads[0].size == sizeof(vertices) &&
              mock.uploads[0].usage == VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
          "mesh should upload vertex data first with vertex usage");
    CHECK(mock.uploads[1].physical_device == physical_device && mock.uploads[1].device == device &&
              mock.uploads[1].command_pool == command_pool && mock.uploads[1].queue == queue &&
              mock.uploads[1].data == indices && mock.uploads[1].size == sizeof(indices) &&
              mock.uploads[1].usage == VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
          "mesh should upload index data second with index usage");
    CHECK(mesh.vertex_buffer.handle == MOCK_HANDLE(VkBuffer, HANDLE_VERTEX_BUFFER) &&
              mesh.index_buffer.handle == MOCK_HANDLE(VkBuffer, HANDLE_INDEX_BUFFER) &&
              mesh.index_count == 3 && mesh.index_type == VK_INDEX_TYPE_UINT16,
          "mesh success should publish buffers and index metadata");
    return 0;
}

static int test_mesh_vertex_failure(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 vertices[8] = {0};
    const u16 indices[3] = {0, 1, 2};
    vulkan_mesh mesh = {0};
    const vulkan_mesh empty = {0};

    reset_mock();
    mock.upload_results[0] = FALSE;
    mock.watched_mesh = &mesh;
    mock.expected_mesh = mesh;
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT16, &mesh),
          "mesh vertex upload failure should propagate");
    CHECK(meshes_equal(&mesh, &empty) && !mock.output_changed_early,
          "mesh vertex failure must preserve empty output");
    CHECK(mock.upload_count == 1, "mesh vertex failure must skip index upload");
    CHECK(mock.cleanup_count == 0, "mesh vertex failure must not destroy unowned buffers");
    return 0;
}

static int test_mesh_index_failure(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const u8 vertices[8] = {0};
    const u32 indices[3] = {0, 1, 2};
    vulkan_mesh mesh = {0};
    const vulkan_mesh empty = {0};

    reset_mock();
    mock.upload_results[1] = FALSE;
    mock.watched_mesh = &mesh;
    mock.expected_mesh = mesh;
    CHECK(!vulkan_mesh_create(physical_device, device, command_pool, queue, vertices,
                              sizeof(vertices), indices, 3, VK_INDEX_TYPE_UINT32, &mesh),
          "mesh index upload failure should propagate");
    CHECK(meshes_equal(&mesh, &empty) && !mock.output_changed_early,
          "mesh index failure must preserve empty output");
    CHECK(mock.upload_count == 2 && mock.uploads[1].size == sizeof(indices),
          "mesh index failure should occur on second upload");
    CHECK(mock.cleanup_count == 1, "mesh index failure should destroy one buffer");
    CHECK(check_cleanup(0, CLEANUP_BUFFER, HANDLE_VERTEX_BUFFER,
                        "mesh index failure should destroy vertex buffer") == 0,
          "mesh index failure cleanup should match");
    return 0;
}

static int test_mesh_draw_and_destroy(void) {
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandBuffer command_buffer = MOCK_HANDLE(VkCommandBuffer, HANDLE_COMMAND_BUFFER);
    vulkan_mesh mesh;
    memset(&mesh, 0, sizeof(mesh));
    mesh.vertex_buffer.handle = MOCK_HANDLE(VkBuffer, HANDLE_VERTEX_BUFFER);
    mesh.vertex_buffer.memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_VERTEX_MEMORY);
    mesh.vertex_buffer.size = 64;
    mesh.index_buffer.handle = MOCK_HANDLE(VkBuffer, HANDLE_INDEX_BUFFER);
    mesh.index_buffer.memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_INDEX_MEMORY);
    mesh.index_buffer.size = 12;
    mesh.index_count = 3;
    mesh.index_type = VK_INDEX_TYPE_UINT16;

    reset_mock();
    vulkan_mesh_draw(command_buffer, &mesh);
    CHECK(mock.bind_vertex_count == 1 && mock.vertex_command_buffer == command_buffer &&
              mock.vertex_first_binding == 0 && mock.vertex_binding_count == 1 &&
              mock.bound_vertex_buffer == MOCK_HANDLE(VkBuffer, HANDLE_VERTEX_BUFFER) &&
              mock.vertex_offset == 0,
          "mesh draw should bind vertex buffer at offset zero");
    CHECK(mock.bind_index_count == 1 && mock.index_command_buffer == command_buffer &&
              mock.bound_index_buffer == MOCK_HANDLE(VkBuffer, HANDLE_INDEX_BUFFER) &&
              mock.index_offset == 0 && mock.bound_index_type == VK_INDEX_TYPE_UINT16,
          "mesh draw should bind UINT16 index buffer");
    CHECK(mock.draw_count == 1 && mock.draw_command_buffer == command_buffer &&
               mock.draw_index_count == 3 && mock.draw_instance_count == 1 &&
               mock.draw_first_index == 0 && mock.draw_vertex_offset == 0 &&
               mock.draw_first_instance == 0,
           "mesh draw should issue one indexed draw");

    reset_mock();
    mesh.index_count = 7;
    vulkan_mesh_draw(command_buffer, &mesh);
    CHECK(mock.bind_vertex_count == 0 && mock.bind_index_count == 0 && mock.draw_count == 0,
          "mesh draw should reject index metadata beyond the buffer size");

    reset_mock();
    mesh.index_buffer.size = 20;
    mesh.index_count = 5;
    mesh.index_type = VK_INDEX_TYPE_UINT32;
    vulkan_mesh_draw(command_buffer, &mesh);
    CHECK(mock.bind_index_count == 1 && mock.bound_index_type == VK_INDEX_TYPE_UINT32 &&
              mock.draw_count == 1 && mock.draw_index_count == 5,
          "mesh draw should retain UINT32 index support");

    reset_mock();
    vulkan_mesh_destroy(device, &mesh);
    CHECK(mock.cleanup_count == 2, "mesh destroy should destroy two buffers");
    CHECK(check_cleanup(0, CLEANUP_BUFFER, HANDLE_INDEX_BUFFER,
                        "mesh destroy should release index buffer first") == 0,
          "mesh first destroy event should match");
    CHECK(check_cleanup(1, CLEANUP_BUFFER, HANDLE_VERTEX_BUFFER,
                        "mesh destroy should release vertex buffer second") == 0,
          "mesh second destroy event should match");
    CHECK(mesh.vertex_buffer.handle == VK_NULL_HANDLE &&
              mesh.vertex_buffer.memory == VK_NULL_HANDLE && mesh.vertex_buffer.size == 0 &&
              mesh.index_buffer.handle == VK_NULL_HANDLE && mesh.index_buffer.memory == VK_NULL_HANDLE &&
              mesh.index_buffer.size == 0 && mesh.index_count == 0 && mesh.index_type == (VkIndexType)0,
          "mesh destroy should clear buffers and metadata");
    return 0;
}

static int test_material_descriptor_layout(void) {
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;

    reset_mock();
    CHECK(!vulkan_material_descriptor_layout_create(VK_NULL_HANDLE, &layout),
          "layout null device should fail");
    CHECK(!vulkan_material_descriptor_layout_create(device, 0),
          "layout null output should fail");
    CHECK(mock.layout_create_count == 0 && layout == VK_NULL_HANDLE,
          "invalid layout arguments must not call Vulkan or change output");

    mock.watched_layout = &layout;
    mock.expected_layout = layout;
    CHECK(vulkan_material_descriptor_layout_create(device, &layout),
          "canonical material layout creation should succeed");
    CHECK(!mock.output_changed_early &&
              layout == MOCK_HANDLE(VkDescriptorSetLayout, HANDLE_SET_LAYOUT),
          "layout should publish only after Vulkan creation succeeds");
    CHECK(mock.layout_create_count == 1 && mock.layout_device == device &&
              mock.layout_info.sType == VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO &&
              mock.layout_info.pNext == 0 && mock.layout_info.flags == 0 &&
              mock.layout_info.bindingCount == 1 && mock.layout_info.pBindings != 0 &&
              mock.layout_allocator_was_null && mock.layout_binding.binding == 0 &&
              mock.layout_binding.descriptorType ==
                  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER &&
              mock.layout_binding.descriptorCount == 1 &&
              mock.layout_binding.stageFlags == VK_SHADER_STAGE_FRAGMENT_BIT &&
              mock.layout_binding.pImmutableSamplers == 0,
          "canonical material layout binding fields should be exact");

    mock.watched_layout = 0;
    vulkan_material_descriptor_layout_destroy(device, &layout);
    CHECK(mock.cleanup_count == 1, "layout destroy should issue one Vulkan destroy");
    CHECK(check_cleanup(0, CLEANUP_DESCRIPTOR_LAYOUT, HANDLE_SET_LAYOUT,
                        "layout destroy should release created layout") == 0,
          "layout destroy event should match");
    CHECK(layout == VK_NULL_HANDLE, "layout destroy should clear handle");

    reset_mock();
    layout = VK_NULL_HANDLE;
    mock.layout_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    mock.watched_layout = &layout;
    mock.expected_layout = layout;
    CHECK(!vulkan_material_descriptor_layout_create(device, &layout),
          "layout Vulkan failure should propagate");
    CHECK(layout == VK_NULL_HANDLE && !mock.output_changed_early && mock.cleanup_count == 0,
          "layout failure should preserve empty output and own nothing");
    return 0;
}

static int test_material_invalid_inputs(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const VkDescriptorSetLayout set_layout = MOCK_HANDLE(VkDescriptorSetLayout, HANDLE_SET_LAYOUT);
    const u8 pixels[4] = {0};
    vulkan_material material = {0};
    const vulkan_material empty = {0};

    reset_mock();
    CHECK(!vulkan_material_create_rgba8(0, device, command_pool, queue, set_layout, 1, 1,
                                        pixels, &material),
          "material null physical device should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, 0, command_pool, queue, set_layout, 1, 1,
                                        pixels, &material),
          "material null device should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, 0, queue, set_layout, 1, 1,
                                        pixels, &material),
          "material null command pool should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, 0, set_layout, 1, 1,
                                        pixels, &material),
          "material null queue should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, 0, 1, 1,
                                        pixels, &material),
          "material null layout should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout, 0,
                                        1, pixels, &material),
          "material zero width should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout, 1,
                                        0, pixels, &material),
          "material zero height should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout, 1,
                                        1, 0, &material),
          "material null pixels should fail");
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout, 1,
                                        1, pixels, 0),
          "material null output should fail");
    CHECK(mock.texture_create_count == 0 && mock.layout_create_count == 0 &&
              mock.pool_create_count == 0 && mock.allocation_count == 0 &&
              mock.update_count == 0 && mock.cleanup_count == 0,
          "invalid materials must not call texture or descriptor APIs");
    CHECK(materials_equal(&material, &empty), "invalid materials must preserve empty output");
    return 0;
}

static int test_material_success(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const VkDescriptorSetLayout set_layout = MOCK_HANDLE(VkDescriptorSetLayout, HANDLE_SET_LAYOUT);
    const u8 pixels[16] = {0};
    vulkan_material material = {0};

    reset_mock();
    mock.watched_material = &material;
    mock.expected_material = material;
    CHECK(vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout,
                                       2, 2, pixels, &material),
          "material creation should succeed");
    CHECK(!mock.output_changed_early, "material must publish only after descriptor update");
    CHECK(mock.texture_create_count == 1 && mock.texture_physical_device == physical_device &&
              mock.texture_device == device && mock.texture_command_pool == command_pool &&
              mock.texture_queue == queue && mock.texture_width == 2 && mock.texture_height == 2 &&
              mock.texture_pixels == pixels,
          "material should create requested color texture");
    CHECK(mock.pool_create_count == 1 && mock.pool_device == device &&
              mock.pool_info.sType == VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO &&
              mock.pool_info.pNext == 0 && mock.pool_info.flags == 0 && mock.pool_info.maxSets == 1 &&
              mock.pool_info.poolSizeCount == 1 && mock.pool_allocator_was_null &&
              mock.pool_size.type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER &&
              mock.pool_size.descriptorCount == 1,
          "material descriptor pool fields should be exact");
    CHECK(mock.allocation_count == 1 && mock.allocation_device == device &&
              mock.allocation_info.sType == VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO &&
              mock.allocation_info.pNext == 0 &&
              mock.allocation_info.descriptorPool ==
                  MOCK_HANDLE(VkDescriptorPool, HANDLE_DESCRIPTOR_POOL) &&
              mock.allocation_info.descriptorSetCount == 1 && mock.allocation_layout == set_layout,
          "material descriptor allocation fields should be exact");
    CHECK(mock.update_count == 1 && mock.update_device == device && mock.update_write_count == 1 &&
              mock.update_copy_count == 0 &&
              mock.descriptor_write.sType == VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET &&
              mock.descriptor_write.pNext == 0 &&
              mock.descriptor_write.dstSet == MOCK_HANDLE(VkDescriptorSet, HANDLE_DESCRIPTOR_SET) &&
              mock.descriptor_write.dstBinding == 0 && mock.descriptor_write.dstArrayElement == 0 &&
              mock.descriptor_write.descriptorCount == 1 &&
              mock.descriptor_write.descriptorType ==
                  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER &&
              mock.descriptor_write.pImageInfo != 0 && mock.descriptor_write.pBufferInfo == 0 &&
              mock.descriptor_write.pTexelBufferView == 0 &&
              mock.image_info.sampler == MOCK_HANDLE(VkSampler, HANDLE_SAMPLER) &&
              mock.image_info.imageView == MOCK_HANDLE(VkImageView, HANDLE_IMAGE_VIEW) &&
              mock.image_info.imageLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          "material descriptor write fields should be exact");
    CHECK(material.color_texture.image.handle == MOCK_HANDLE(VkImage, HANDLE_IMAGE) &&
              material.color_texture.sampler == MOCK_HANDLE(VkSampler, HANDLE_SAMPLER) &&
              material.descriptor_pool == MOCK_HANDLE(VkDescriptorPool, HANDLE_DESCRIPTOR_POOL) &&
              material.descriptor_set == MOCK_HANDLE(VkDescriptorSet, HANDLE_DESCRIPTOR_SET),
          "material success should publish texture, pool, and set");
    return 0;
}

static int test_material_failures(void) {
    const VkPhysicalDevice physical_device = MOCK_HANDLE(VkPhysicalDevice, HANDLE_PHYSICAL_DEVICE);
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandPool command_pool = MOCK_HANDLE(VkCommandPool, HANDLE_COMMAND_POOL);
    const VkQueue queue = MOCK_HANDLE(VkQueue, HANDLE_QUEUE);
    const VkDescriptorSetLayout set_layout = MOCK_HANDLE(VkDescriptorSetLayout, HANDLE_SET_LAYOUT);
    const u8 pixels[4] = {0};
    vulkan_material material = {0};
    const vulkan_material empty = {0};

    reset_mock();
    mock.texture_result = FALSE;
    mock.watched_material = &material;
    mock.expected_material = material;
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout,
                                        1, 1, pixels, &material),
          "material texture failure should propagate");
    CHECK(materials_equal(&material, &empty) && !mock.output_changed_early,
          "material texture failure should preserve empty output");
    CHECK(mock.pool_create_count == 0 && mock.cleanup_count == 0,
          "material texture failure should create and destroy no descriptors");

    reset_mock();
    material = empty;
    mock.pool_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    mock.watched_material = &material;
    mock.expected_material = material;
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout,
                                        1, 1, pixels, &material),
          "material pool failure should propagate");
    CHECK(materials_equal(&material, &empty) && !mock.output_changed_early,
          "material pool failure should preserve empty output");
    CHECK(mock.allocation_count == 0 && mock.cleanup_count == 1,
          "material pool failure should only destroy texture");
    CHECK(check_cleanup(0, CLEANUP_TEXTURE, HANDLE_IMAGE,
                        "material pool failure should destroy texture") == 0,
          "material pool failure cleanup should match");

    reset_mock();
    material = empty;
    mock.allocation_result = VK_ERROR_OUT_OF_POOL_MEMORY;
    mock.watched_material = &material;
    mock.expected_material = material;
    CHECK(!vulkan_material_create_rgba8(physical_device, device, command_pool, queue, set_layout,
                                        1, 1, pixels, &material),
          "material allocation failure should propagate");
    CHECK(materials_equal(&material, &empty) && !mock.output_changed_early,
          "material allocation failure should preserve empty output");
    CHECK(mock.update_count == 0 && mock.cleanup_count == 2,
          "material allocation failure should unwind pool and texture");
    CHECK(check_cleanup(0, CLEANUP_DESCRIPTOR_POOL, HANDLE_DESCRIPTOR_POOL,
                        "material allocation failure should destroy pool first") == 0,
          "material allocation first cleanup should match");
    CHECK(check_cleanup(1, CLEANUP_TEXTURE, HANDLE_IMAGE,
                        "material allocation failure should destroy texture second") == 0,
          "material allocation second cleanup should match");
    return 0;
}

static int test_material_bind_and_destroy(void) {
    const VkDevice device = MOCK_HANDLE(VkDevice, HANDLE_DEVICE);
    const VkCommandBuffer command_buffer = MOCK_HANDLE(VkCommandBuffer, HANDLE_COMMAND_BUFFER);
    const VkPipelineLayout pipeline_layout = MOCK_HANDLE(VkPipelineLayout, HANDLE_PIPELINE_LAYOUT);
    vulkan_material material;
    memset(&material, 0, sizeof(material));
    material.color_texture.image.handle = MOCK_HANDLE(VkImage, HANDLE_IMAGE);
    material.color_texture.image.memory = MOCK_HANDLE(VkDeviceMemory, HANDLE_IMAGE_MEMORY);
    material.color_texture.image.view = MOCK_HANDLE(VkImageView, HANDLE_IMAGE_VIEW);
    material.color_texture.sampler = MOCK_HANDLE(VkSampler, HANDLE_SAMPLER);
    material.descriptor_pool = MOCK_HANDLE(VkDescriptorPool, HANDLE_DESCRIPTOR_POOL);
    material.descriptor_set = MOCK_HANDLE(VkDescriptorSet, HANDLE_DESCRIPTOR_SET);

    reset_mock();
    vulkan_material_bind(command_buffer, pipeline_layout, 3, &material);
    CHECK(mock.bind_descriptor_count == 1 && mock.descriptor_command_buffer == command_buffer &&
              mock.descriptor_bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS &&
              mock.descriptor_pipeline_layout == pipeline_layout && mock.descriptor_first_set == 3 &&
              mock.descriptor_set_count == 1 &&
              mock.bound_descriptor_set == MOCK_HANDLE(VkDescriptorSet, HANDLE_DESCRIPTOR_SET) &&
              mock.dynamic_offset_count == 0,
          "material bind should use passed layout and set index");

    vulkan_material_destroy(device, &material);
    CHECK(mock.cleanup_count == 2, "material destroy should destroy pool and texture");
    CHECK(check_cleanup(0, CLEANUP_DESCRIPTOR_POOL, HANDLE_DESCRIPTOR_POOL,
                        "material destroy should release pool first") == 0,
          "material destroy first cleanup should match");
    CHECK(check_cleanup(1, CLEANUP_TEXTURE, HANDLE_IMAGE,
                        "material destroy should release texture second") == 0,
          "material destroy second cleanup should match");
    CHECK(material.descriptor_pool == VK_NULL_HANDLE && material.descriptor_set == VK_NULL_HANDLE &&
              material.color_texture.image.handle == VK_NULL_HANDLE &&
              material.color_texture.image.memory == VK_NULL_HANDLE &&
              material.color_texture.image.view == VK_NULL_HANDLE &&
              material.color_texture.sampler == VK_NULL_HANDLE,
          "material destroy should clear all handles");
    return 0;
}

int main(void) {
    if (test_mesh_invalid_inputs()) return 1;
    if (test_mesh_success()) return 1;
    if (test_mesh_vertex_failure()) return 1;
    if (test_mesh_index_failure()) return 1;
    if (test_mesh_draw_and_destroy()) return 1;
    if (test_material_descriptor_layout()) return 1;
    if (test_material_invalid_inputs()) return 1;
    if (test_material_success()) return 1;
    if (test_material_failures()) return 1;
    if (test_material_bind_and_destroy()) return 1;
    return 0;
}
