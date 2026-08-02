#include "resources/gltf_asset.h"
#include "resources/image_asset.h"

#include "core/logger.h"
#include "platform/platform.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(EPHPLATFORM_WINDOWS)
#include <direct.h>
#include <process.h>
#include <wchar.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define MAX_LIVE_ALLOCATIONS 256U

typedef struct mock_state {
    u32 allocation_calls;
    u32 successful_allocations;
    u32 free_calls;
    u32 fail_on_call;
    u32 log_calls;
    u32 live_count;
    void* live[MAX_LIVE_ALLOCATIONS];
    b8 invalid_free;
    b8 tracking_overflow;
} mock_state;

static mock_state mock;
static char gltf_path[128];
static char glb_path[128];
static char buffer_path[128];
static char missing_buffer_path[128];
static char nested_directory_path[128];
static char nested_buffer_path[128];

static int check(b8 condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

#define CHECK_OR_CLEANUP(condition, message)                                                     \
    do {                                                                                         \
        if (check((b8)(condition), (message))) goto cleanup;                                     \
    } while (0)

static unsigned long test_process_id(void) {
#if defined(EPHPLATFORM_WINDOWS)
    return (unsigned long)_getpid();
#else
    return (unsigned long)getpid();
#endif
}

#if defined(EPHPLATFORM_WINDOWS)
static b8 fixture_wide_path(const char* path, wchar_t* wide_path, int capacity) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide_path, capacity) > 0;
}
#endif

static FILE* fixture_open_write(const char* path) {
#if defined(EPHPLATFORM_WINDOWS)
    wchar_t wide_path[128];
    FILE* file = 0;

    if (!fixture_wide_path(path, wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])))) {
        return 0;
    }
#if defined(_MSC_VER)
    if (_wfopen_s(&file, wide_path, L"wb") != 0) {
        return 0;
    }
    return file;
#else
    return _wfopen(wide_path, L"wb");
#endif
#else
    return fopen(path, "wb");
#endif
}

static int fixture_remove(const char* path) {
#if defined(EPHPLATFORM_WINDOWS)
    wchar_t wide_path[128];

    if (!fixture_wide_path(path, wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])))) {
        return -1;
    }
    return _wremove(wide_path);
#else
    return remove(path);
#endif
}

static int fixture_make_directory(const char* path) {
#if defined(EPHPLATFORM_WINDOWS)
    wchar_t wide_path[128];

    if (!fixture_wide_path(path, wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])))) {
        return -1;
    }
    return _wmkdir(wide_path);
#else
    return mkdir(path, 0700);
#endif
}

static int fixture_remove_directory(const char* path) {
#if defined(EPHPLATFORM_WINDOWS)
    wchar_t wide_path[128];

    if (!fixture_wide_path(path, wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])))) {
        return -1;
    }
    return _wrmdir(wide_path);
#else
    return rmdir(path);
#endif
}

static b8 write_bytes(const char* path, const void* contents, size_t size) {
    FILE* file = fixture_open_write(path);
    size_t bytes_written;
    int close_result;

    if (!file) {
        return FALSE;
    }
    bytes_written = fwrite(contents, 1U, size, file);
    close_result = fclose(file);
    return bytes_written == size && close_result == 0;
}

static b8 write_text(const char* path, const char* contents) {
    return write_bytes(path, contents, strlen(contents));
}

static b8 make_gltf(char* json, size_t capacity, const char* external_path) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":4}],"
        "\"nodes\":[{}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}",
        external_path
    );
    return length > 0 && (size_t)length < capacity;
}

static b8 make_sized_gltf(
    char* json,
    size_t capacity,
    const char* uri,
    u32 byte_length
) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":%u}]}",
        uri,
        byte_length
    );
    return length > 0 && (size_t)length < capacity;
}

static b8 make_extraction_gltf(char* json, size_t capacity, const char* external_path) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":72}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":12},"
        "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":12},"
        "{\"buffer\":0,\"byteOffset\":60,\"byteLength\":6},"
        "{\"buffer\":0,\"byteOffset\":68,\"byteLength\":4}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5123,\"normalized\":true,"
        "\"count\":3,\"type\":\"VEC2\"},"
        "{\"bufferView\":2,\"componentType\":5121,\"normalized\":true,"
        "\"count\":3,\"type\":\"VEC4\"},"
        "{\"bufferView\":3,\"componentType\":5123,\"count\":3,"
        "\"type\":\"SCALAR\"}],"
        "\"images\":[{\"uri\":\"texture_external.png\"},"
        "{\"uri\":\"data:image/png;base64,AA==\"},"
        "{\"bufferView\":4,\"mimeType\":\"image/png\"},"
        "{\"uri\":\"data:image/png;\"},{\"uri\":\"data:image/png,\"}],"
        "\"textures\":[{\"source\":0}],"
        "\"materials\":[{\"pbrMetallicRoughness\":{"
        "\"baseColorFactor\":[0.125,0.25,0.5,0.75],"
        "\"baseColorTexture\":{\"index\":0,\"texCoord\":0}}}],"
        "\"meshes\":[{\"primitives\":["
        "{\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":1,\"COLOR_0\":2},"
        "\"indices\":3,\"material\":0,\"mode\":4},"
        "{\"attributes\":{\"POSITION\":0},\"mode\":4}]}]}",
        external_path
    );
    return length > 0 && (size_t)length < capacity;
}

static b8 make_sparse_normal_gltf(char* json, size_t capacity, const char* external_path) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":72}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":60,\"byteLength\":1},"
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":12}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\","
        "\"sparse\":{\"count\":1,"
        "\"indices\":{\"bufferView\":1,\"componentType\":5121},"
        "\"values\":{\"bufferView\":2}}}],"
        "\"meshes\":[{\"primitives\":[{"
        "\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"mode\":4}]}]}",
        external_path
    );
    return length > 0 && (size_t)length < capacity;
}

static b8 make_interleaved_gltf(
    char* json,
    size_t capacity,
    const char* external_path,
    u32 view_offset,
    u32 position_offset
) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":64}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":%u,"
        "\"byteLength\":60,\"byteStride\":20}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"byteOffset\":%u,\"componentType\":5126,"
        "\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":0,\"byteOffset\":12,\"componentType\":5126,"
        "\"count\":3,\"type\":\"VEC2\"}],"
        "\"meshes\":[{\"primitives\":[{"
        "\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":1},\"mode\":4}]}]}",
        external_path,
        view_offset,
        position_offset
    );
    return length > 0 && (size_t)length < capacity;
}

static b8 make_rejected_materials_gltf(
    char* json,
    size_t capacity,
    const char* external_path
) {
    int length = snprintf(
        json,
        capacity,
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"extensionsUsed\":[\"KHR_texture_transform\"],"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":4}],"
        "\"images\":[{\"uri\":\"texture_external.png\"}],"
        "\"textures\":[{\"source\":0}],"
        "\"materials\":["
        "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,\"texCoord\":1}}},"
        "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
        "\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0,0]}}}}}]}",
        external_path
    );
    return length > 0 && (size_t)length < capacity;
}

static void write_u16_le(u8* destination, u16 value) {
    destination[0] = (u8)(value & 0xFFU);
    destination[1] = (u8)((value >> 8U) & 0xFFU);
}

static void write_u32_le(u8* destination, u32 value) {
    destination[0] = (u8)(value & 0xFFU);
    destination[1] = (u8)((value >> 8U) & 0xFFU);
    destination[2] = (u8)((value >> 16U) & 0xFFU);
    destination[3] = (u8)((value >> 24U) & 0xFFU);
}

static void write_f32_le(u8* destination, f32 value) {
    u32 bits;
    memcpy(&bits, &value, sizeof(bits));
    write_u32_le(destination, bits);
}

static b8 make_extraction_buffer(u8* buffer, size_t capacity) {
    static const f32 positions[] = {
        1.0f, 2.0f, 3.0f,
        -1.0f, 0.5f, 4.0f,
        2.5f, -2.0f, 0.0f
    };
    static const u16 texcoords[] = {0U, 65535U, 32768U, 16384U, 65535U, 0U};
    static const u8 colors[] = {
        255U, 0U, 128U, 255U,
        0U, 255U, 64U, 128U,
        10U, 20U, 30U, 40U
    };
    static const u16 indices[] = {0U, 1U, 2U};
    static const u8 image_bytes[] = {0xDEU, 0xADU, 0xBEU, 0xEFU};
    u32 index;

    if (!buffer || capacity < 72U) {
        return FALSE;
    }
    memset(buffer, 0, 72U);
    for (index = 0; index < (u32)(sizeof(positions) / sizeof(positions[0])); ++index) {
        write_f32_le(buffer + (size_t)index * 4U, positions[index]);
    }
    for (index = 0; index < (u32)(sizeof(texcoords) / sizeof(texcoords[0])); ++index) {
        write_u16_le(buffer + 36U + (size_t)index * 2U, texcoords[index]);
    }
    memcpy(buffer + 48U, colors, sizeof(colors));
    for (index = 0; index < (u32)(sizeof(indices) / sizeof(indices[0])); ++index) {
        write_u16_le(buffer + 60U + (size_t)index * 2U, indices[index]);
    }
    memcpy(buffer + 68U, image_bytes, sizeof(image_bytes));
    return TRUE;
}

static b8 make_interleaved_buffer(u8* buffer, size_t capacity) {
    static const f32 vertices[][5] = {
        {1.0f, 2.0f, 3.0f, 0.125f, 0.25f},
        {-1.0f, 0.5f, 4.0f, 0.5f, 0.75f},
        {2.5f, -2.0f, 0.0f, 1.0f, 0.0f}
    };

    if (!buffer || capacity < 64U) {
        return FALSE;
    }
    memset(buffer, 0, 64U);
    for (u32 vertex = 0; vertex < 3U; ++vertex) {
        for (u32 component = 0; component < 5U; ++component) {
            write_f32_le(
                buffer + 4U + (size_t)vertex * 20U + (size_t)component * 4U,
                vertices[vertex][component]
            );
        }
    }
    return TRUE;
}

static b8 make_glb(
    u8* glb,
    size_t capacity,
    const u8* buffer_bytes,
    size_t buffer_size,
    size_t* out_size
) {
    static const char json[] =
        "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":4}],"
        "\"nodes\":[{}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
    size_t json_size = strlen(json);
    size_t json_padded_size = (json_size + 3U) & ~(size_t)3U;
    size_t bin_header_offset = 20U + json_padded_size;
    size_t total_size = bin_header_offset + 8U + buffer_size;

    if (!glb || !buffer_bytes || !out_size || buffer_size != 4U || total_size > capacity ||
        total_size > UINT32_MAX) {
        return FALSE;
    }

    memset(glb, 0, total_size);
    write_u32_le(glb, 0x46546C67U);
    write_u32_le(glb + 4U, 2U);
    write_u32_le(glb + 8U, (u32)total_size);
    write_u32_le(glb + 12U, (u32)json_padded_size);
    write_u32_le(glb + 16U, 0x4E4F534AU);
    memset(glb + 20U, 0x20, json_padded_size);
    memcpy(glb + 20U, json, json_size);
    write_u32_le(glb + bin_header_offset, (u32)buffer_size);
    write_u32_le(glb + bin_header_offset + 4U, 0x004E4942U);
    memcpy(glb + bin_header_offset + 8U, buffer_bytes, buffer_size);
    *out_size = total_size;
    return TRUE;
}

static void reset_mock(void) {
    memset(&mock, 0, sizeof(mock));
}

static b8 pointer_is_live(const void* pointer) {
    u32 index;

    for (index = 0; index < mock.live_count; ++index) {
        if (mock.live[index] == pointer) {
            return TRUE;
        }
    }
    return FALSE;
}

void* platform_allocate(u64 size, b8 aligned) {
    void* block;

    (void)aligned;
    ++mock.allocation_calls;
    if (mock.fail_on_call != 0U && mock.allocation_calls == mock.fail_on_call) {
        return 0;
    }
    if (mock.live_count == MAX_LIVE_ALLOCATIONS) {
        mock.tracking_overflow = TRUE;
        return 0;
    }

    block = malloc((size_t)size);
    if (block) {
        mock.live[mock.live_count++] = block;
        ++mock.successful_allocations;
    }
    return block;
}

void platform_free(void* block, b8 aligned) {
    u32 index;

    (void)aligned;
    if (!block) {
        return;
    }
    for (index = 0; index < mock.live_count; ++index) {
        if (mock.live[index] == block) {
            mock.live[index] = mock.live[--mock.live_count];
            ++mock.free_calls;
            free(block);
            return;
        }
    }
    mock.invalid_free = TRUE;
}

void* platform_zero_memory(void* block, u64 size) {
    return memset(block, 0, (size_t)size);
}

void log_output(log_level level, const char* message, ...) {
    (void)level;
    (void)message;
    ++mock.log_calls;
}

static b8 assets_equal(const gltf_asset* left, const gltf_asset* right) {
    return left->internal_data == right->internal_data && left->file_type == right->file_type &&
           left->buffer_count == right->buffer_count && left->mesh_count == right->mesh_count &&
           left->material_count == right->material_count && left->image_count == right->image_count &&
           left->node_count == right->node_count && left->scene_count == right->scene_count;
}

static b8 asset_is_clear(const gltf_asset* asset) {
    const gltf_asset empty = {0};
    return assets_equal(asset, &empty);
}

static b8 mesh_assets_equal(const mesh_asset* left, const mesh_asset* right) {
    return left->vertices == right->vertices && left->vertex_count == right->vertex_count &&
           left->indices == right->indices && left->index_count == right->index_count &&
           left->material_index == right->material_index &&
           left->source_indexed == right->source_indexed;
}

static b8 mesh_asset_is_clear(const mesh_asset* mesh) {
    return !mesh->vertices && mesh->vertex_count == 0U && !mesh->indices &&
           mesh->index_count == 0U && mesh->material_index == MESH_ASSET_INDEX_NONE &&
           !mesh->source_indexed;
}

static b8 floats_close(f32 left, f32 right) {
    f32 difference = left - right;
    if (difference < 0.0f) {
        difference = -difference;
    }
    return difference <= 0.00002f;
}

static b8 mesh_vertices_match(
    const mesh_asset* mesh,
    const f32 expected[][9],
    u32 expected_count
) {
    if (!mesh || !mesh->vertices || mesh->vertex_count != expected_count) {
        return FALSE;
    }
    for (u32 vertex = 0; vertex < expected_count; ++vertex) {
        for (u32 component = 0; component < 3U; ++component) {
            if (!floats_close(mesh->vertices[vertex].position[component],
                              expected[vertex][component])) {
                return FALSE;
            }
        }
        for (u32 component = 0; component < 4U; ++component) {
            if (!floats_close(mesh->vertices[vertex].color[component],
                              expected[vertex][component + 3U])) {
                return FALSE;
            }
        }
        for (u32 component = 0; component < 2U; ++component) {
            if (!floats_close(mesh->vertices[vertex].texture_coordinates[component],
                              expected[vertex][component + 7U])) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

static int test_valid_gltf(void) {
    static const u8 buffer_bytes[] = {0x00U, 0x7FU, 0x80U, 0xFFU};
    char json[512];
    gltf_asset asset = {0};
    const gltf_asset empty = {0};
    const u8* loaded_buffer;
    u64 loaded_size;

    reset_mock();
    CHECK_OR_CLEANUP(make_gltf(json, sizeof(json), buffer_path),
                     "valid glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json), "valid UTF-8 glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)),
                     "external binary fixture write should succeed");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset), "minimal glTF should load");
    CHECK_OR_CLEANUP(asset.file_type == GLTF_ASSET_FILE_TYPE_GLTF,
                     "loaded asset should report glTF file type");
    CHECK_OR_CLEANUP(asset.buffer_count == 1U && asset.mesh_count == 0U &&
                         asset.material_count == 0U && asset.image_count == 0U &&
                         asset.node_count == 1U && asset.scene_count == 1U,
                     "loaded asset should expose exact top-level counts");
    CHECK_OR_CLEANUP(asset.internal_data != 0 && pointer_is_live(asset.internal_data),
                     "output should own an opaque internal allocation");

    loaded_size = 99U;
    CHECK_OR_CLEANUP(gltf_asset_buffer_data(0, 0U, &loaded_size) == 0 && loaded_size == 0U,
                     "null asset accessor should return null and zero size");
    loaded_size = 99U;
    CHECK_OR_CLEANUP(gltf_asset_buffer_data(&empty, 0U, &loaded_size) == 0 && loaded_size == 0U,
                     "empty asset accessor should return null and zero size");
    loaded_size = 99U;
    CHECK_OR_CLEANUP(gltf_asset_buffer_data(&asset, asset.buffer_count, &loaded_size) == 0 &&
                         loaded_size == 0U,
                     "out-of-range accessor should return null and zero size");
    asset.buffer_count = UINT32_MAX;
    loaded_size = 99U;
    loaded_buffer = gltf_asset_buffer_data(&asset, 1U, &loaded_size);
    asset.buffer_count = 1U;
    CHECK_OR_CLEANUP(loaded_buffer == 0 && loaded_size == 0U,
                     "mutated public buffer count should not expose internal out-of-range data");
    CHECK_OR_CLEANUP(gltf_asset_buffer_data(0, 0U, 0) == 0,
                     "accessor should accept null size output on invalid input");

    loaded_buffer = gltf_asset_buffer_data(&asset, 0U, &loaded_size);
    CHECK_OR_CLEANUP(loaded_buffer != 0 && loaded_size == sizeof(buffer_bytes),
                     "external buffer accessor should expose declared size");
    CHECK_OR_CLEANUP(memcmp(loaded_buffer, buffer_bytes, sizeof(buffer_bytes)) == 0,
                     "external buffer should preserve binary bytes");
    CHECK_OR_CLEANUP(gltf_asset_buffer_data(&asset, 0U, 0) == loaded_buffer,
                     "valid accessor should accept null size output");
    CHECK_OR_CLEANUP(fixture_remove(gltf_path) == 0 && fixture_remove(buffer_path) == 0,
                     "loaded fixtures should close and remove");

    gltf_asset_destroy(&asset);
    if (check(asset_is_clear(&asset), "destroy should clear every asset field")) return 1;
    if (check(mock.live_count == 0U && mock.free_calls == mock.successful_allocations,
              "destroy should release every successful allocation")) return 1;
    if (check(!mock.invalid_free && !mock.tracking_overflow,
              "destroy should free only tracked allocations")) return 1;
    gltf_asset_destroy(&asset);
    gltf_asset_destroy(0);
    return check(mock.live_count == 0U, "empty and null destroy should remain leak-free");

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_extraction_material_and_image_apis(void) {
    static const f32 indexed_vertices[][9] = {
        {1.0f, 2.0f, 3.0f, 1.0f, 0.0f, 0.5019608f, 1.0f, 0.0f, 1.0f},
        {-1.0f, 0.5f, 4.0f, 0.0f, 1.0f, 0.2509804f, 0.5019608f, 0.5000076f, 0.2500038f},
        {2.5f, -2.0f, 0.0f, 0.0392157f, 0.0784314f, 0.1176471f, 0.1568628f, 1.0f, 0.0f}
    };
    static const f32 unindexed_vertices[][9] = {
        {1.0f, 2.0f, 3.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
        {-1.0f, 0.5f, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
        {2.5f, -2.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}
    };
    static const u8 image_bytes[] = {0xDEU, 0xADU, 0xBEU, 0xEFU};
    u8 buffer[72];
    char json[2048];
    gltf_asset asset = {0};
    mesh_asset indexed_mesh = {0};
    mesh_asset unindexed_mesh = {0};
    mesh_asset failed_mesh = {0};
    const mesh_asset original_failed_mesh = failed_mesh;
    mesh_asset owned_mesh = {
        (mesh_asset_vertex*)(uintptr_t)1U,
        7U,
        (u32*)(uintptr_t)1U,
        11U,
        13U,
        TRUE
    };
    const mesh_asset original_owned_mesh = owned_mesh;
    gltf_asset_material_info material = {0};
    gltf_asset_material_info failed_material = {{9.0f, 8.0f, 7.0f, 6.0f}, 5U, 4U};
    const gltf_asset_material_info original_failed_material = failed_material;
    gltf_asset_image_source images[3] = {{0}};
    gltf_asset_image_source failed_image = {
        GLTF_ASSET_IMAGE_SOURCE_TYPE_DATA_URI,
        (const char*)(uintptr_t)1U,
        (const char*)(uintptr_t)2U,
        (const u8*)(uintptr_t)3U,
        17U
    };
    const gltf_asset_image_source original_failed_image = failed_image;
    void* opaque_internal;
    u32 allocation_calls_before;
    u32 successful_allocations_before;
    u32 free_calls_before;
    u32 live_before;

    reset_mock();
    CHECK_OR_CLEANUP(make_extraction_buffer(buffer, sizeof(buffer)),
                     "extraction binary fixture creation should succeed");
    CHECK_OR_CLEANUP(make_extraction_gltf(json, sizeof(json), buffer_path),
                     "extraction glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "extraction glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, buffer, sizeof(buffer)),
                     "extraction binary fixture write should succeed");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                     "extraction glTF fixture should load");
    CHECK_OR_CLEANUP(asset.file_type == GLTF_ASSET_FILE_TYPE_GLTF &&
                         asset.buffer_count == 1U && asset.mesh_count == 1U &&
                         asset.material_count == 1U && asset.image_count == 5U &&
                         asset.node_count == 0U && asset.scene_count == 0U,
                     "extraction fixture should expose public metadata");
    CHECK_OR_CLEANUP(asset.internal_data != 0 && pointer_is_live(asset.internal_data),
                     "extraction fixture should own opaque internal data");
    opaque_internal = asset.internal_data;
    CHECK_OR_CLEANUP(fixture_remove(gltf_path) == 0 && fixture_remove(buffer_path) == 0,
                     "loaded extraction fixtures should close and remove");

    allocation_calls_before = mock.allocation_calls;
    live_before = mock.live_count;
    CHECK_OR_CLEANUP(gltf_asset_mesh_primitive_count(&asset, 0U) == 2U,
                     "mesh should expose two primitives");
    CHECK_OR_CLEANUP(gltf_asset_mesh_primitive_count(0, 0U) == 0U &&
                         gltf_asset_mesh_primitive_count(&asset, 1U) == 0U,
                     "primitive count should reject null and invalid mesh indices");
    CHECK_OR_CLEANUP(!gltf_asset_extract_mesh_primitive(0, 0U, 0U, &failed_mesh) &&
                         !gltf_asset_extract_mesh_primitive(&asset, 1U, 0U, &failed_mesh) &&
                         !gltf_asset_extract_mesh_primitive(&asset, 0U, 2U, &failed_mesh) &&
                         !gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, 0) &&
                         !gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &owned_mesh),
                     "mesh extraction should reject invalid arguments and owned output");
    CHECK_OR_CLEANUP(mesh_assets_equal(&failed_mesh, &original_failed_mesh) &&
                         mesh_assets_equal(&owned_mesh, &original_owned_mesh),
                     "failed mesh extraction should preserve outputs");
    CHECK_OR_CLEANUP(mock.allocation_calls == allocation_calls_before &&
                         mock.live_count == live_before,
                     "failed mesh extraction should not allocate");

    CHECK_OR_CLEANUP(gltf_asset_get_material_info(&asset, 0U, &material),
                     "material info should resolve");
    CHECK_OR_CLEANUP(floats_close(material.base_color_factor[0], 0.125f) &&
                         floats_close(material.base_color_factor[1], 0.25f) &&
                         floats_close(material.base_color_factor[2], 0.5f) &&
                         floats_close(material.base_color_factor[3], 0.75f) &&
                         material.base_color_image_index == 0U &&
                         material.base_color_texcoord == 0U,
                     "material should expose base color factor, image, and texcoord");
    CHECK_OR_CLEANUP(!gltf_asset_get_material_info(
                         &asset,
                         asset.material_count,
                         &failed_material
                     ) &&
                         !gltf_asset_get_material_info(&asset, 0U, 0),
                     "material lookup should reject out-of-range and null output");
    CHECK_OR_CLEANUP(
        floats_close(failed_material.base_color_factor[0],
                     original_failed_material.base_color_factor[0]) &&
            floats_close(failed_material.base_color_factor[1],
                         original_failed_material.base_color_factor[1]) &&
            floats_close(failed_material.base_color_factor[2],
                         original_failed_material.base_color_factor[2]) &&
            floats_close(failed_material.base_color_factor[3],
                         original_failed_material.base_color_factor[3]) &&
            failed_material.base_color_image_index ==
                original_failed_material.base_color_image_index &&
            failed_material.base_color_texcoord == original_failed_material.base_color_texcoord,
        "failed material lookup should preserve output"
    );

    CHECK_OR_CLEANUP(gltf_asset_get_image_source(&asset, 0U, &images[0]) &&
                         gltf_asset_get_image_source(&asset, 1U, &images[1]) &&
                         gltf_asset_get_image_source(&asset, 2U, &images[2]),
                     "all image sources should resolve");
    CHECK_OR_CLEANUP(images[0].type == GLTF_ASSET_IMAGE_SOURCE_TYPE_EXTERNAL_URI &&
                         images[0].uri && strcmp(images[0].uri, "texture_external.png") == 0 &&
                         !images[0].data && images[0].size == 0U,
                     "external image should expose borrowed URI fields");
    CHECK_OR_CLEANUP(images[1].type == GLTF_ASSET_IMAGE_SOURCE_TYPE_DATA_URI && images[1].uri &&
                         strcmp(images[1].uri, "data:image/png;base64,AA==") == 0 &&
                         !images[1].data && images[1].size == 0U,
                     "data image should expose borrowed URI fields");
    CHECK_OR_CLEANUP(images[2].type == GLTF_ASSET_IMAGE_SOURCE_TYPE_BUFFER_VIEW &&
                         !images[2].uri && images[2].mime_type &&
                         strcmp(images[2].mime_type, "image/png") == 0 && images[2].data &&
                         images[2].size == sizeof(image_bytes) &&
                         memcmp(images[2].data, image_bytes, sizeof(image_bytes)) == 0,
                     "buffer-view image should expose borrowed MIME and exact bytes");
    CHECK_OR_CLEANUP(!gltf_asset_get_image_source(&asset, 3U, &failed_image) &&
                         !gltf_asset_get_image_source(&asset, 4U, &failed_image),
                     "malformed and empty image data URIs should be rejected");
    CHECK_OR_CLEANUP(!gltf_asset_get_image_source(&asset, asset.image_count, &failed_image) &&
                         !gltf_asset_get_image_source(&asset, 0U, 0),
                     "image lookup should reject out-of-range and null output");
    CHECK_OR_CLEANUP(failed_image.type == original_failed_image.type &&
                         failed_image.uri == original_failed_image.uri &&
                         failed_image.mime_type == original_failed_image.mime_type &&
                         failed_image.data == original_failed_image.data &&
                         failed_image.size == original_failed_image.size,
                     "failed image lookup should preserve output");
    CHECK_OR_CLEANUP(mock.allocation_calls == allocation_calls_before &&
                         mock.live_count == live_before,
                     "material and borrowed image lookups should not allocate");

    free_calls_before = mock.free_calls;
    allocation_calls_before = mock.allocation_calls;
    successful_allocations_before = mock.successful_allocations;
    mock.fail_on_call = mock.allocation_calls + 1U;
    CHECK_OR_CLEANUP(!gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &failed_mesh),
                     "vertex allocation failure should fail extraction");
    mock.fail_on_call = 0U;
    CHECK_OR_CLEANUP(mesh_assets_equal(&failed_mesh, &original_failed_mesh) &&
                         mock.allocation_calls == allocation_calls_before + 1U &&
                         mock.successful_allocations == successful_allocations_before &&
                         mock.live_count == live_before && mock.free_calls == free_calls_before &&
                         asset.internal_data == opaque_internal && pointer_is_live(opaque_internal) &&
                         gltf_asset_mesh_primitive_count(&asset, 0U) == 2U,
                     "vertex allocation failure should preserve mesh and glTF ownership");

    allocation_calls_before = mock.allocation_calls;
    successful_allocations_before = mock.successful_allocations;
    free_calls_before = mock.free_calls;
    mock.fail_on_call = mock.allocation_calls + 2U;
    CHECK_OR_CLEANUP(!gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &failed_mesh),
                     "index allocation failure should fail extraction");
    mock.fail_on_call = 0U;
    CHECK_OR_CLEANUP(mesh_assets_equal(&failed_mesh, &original_failed_mesh) &&
                         mock.allocation_calls == allocation_calls_before + 2U &&
                         mock.successful_allocations == successful_allocations_before + 1U &&
                         mock.live_count == live_before && mock.free_calls == free_calls_before + 1U &&
                         asset.internal_data == opaque_internal && pointer_is_live(opaque_internal) &&
                         gltf_asset_mesh_primitive_count(&asset, 0U) == 2U,
                     "index allocation failure should release vertices and preserve glTF");

    allocation_calls_before = mock.allocation_calls;
    free_calls_before = mock.free_calls;
    CHECK_OR_CLEANUP(gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &indexed_mesh),
                     "indexed primitive extraction should succeed");
    CHECK_OR_CLEANUP(mock.allocation_calls == allocation_calls_before + 2U &&
                         mock.live_count == live_before + 2U,
                     "indexed mesh should add exactly two live allocations");
    CHECK_OR_CLEANUP(mesh_vertices_match(&indexed_mesh, indexed_vertices, 3U),
                     "indexed mesh should decode positions, UVs, and RGB values");
    CHECK_OR_CLEANUP(indexed_mesh.index_count == 3U && indexed_mesh.indices &&
                         indexed_mesh.indices[0] == 0U && indexed_mesh.indices[1] == 2U &&
                         indexed_mesh.indices[2] == 1U && indexed_mesh.material_index == 0U &&
                         indexed_mesh.source_indexed,
                     "indexed mesh should expose u32 indices, material, and source flag");
    mesh_asset_destroy(&indexed_mesh);
    CHECK_OR_CLEANUP(mesh_asset_is_clear(&indexed_mesh),
                     "indexed mesh destroy should clear output");
    CHECK_OR_CLEANUP(mock.live_count == live_before && mock.free_calls == free_calls_before + 2U &&
                         asset.internal_data == opaque_internal && pointer_is_live(opaque_internal),
                     "indexed mesh destroy should release only mesh allocations");

    allocation_calls_before = mock.allocation_calls;
    free_calls_before = mock.free_calls;
    CHECK_OR_CLEANUP(gltf_asset_extract_mesh_primitive(&asset, 0U, 1U, &unindexed_mesh),
                     "unindexed primitive extraction should succeed");
    CHECK_OR_CLEANUP(mock.allocation_calls == allocation_calls_before + 2U &&
                         mock.live_count == live_before + 2U,
                     "unindexed mesh should add exactly two live allocations");
    CHECK_OR_CLEANUP(mesh_vertices_match(&unindexed_mesh, unindexed_vertices, 3U),
                     "unindexed mesh should preserve positions and synthesize vertex defaults");
    CHECK_OR_CLEANUP(unindexed_mesh.index_count == 3U && unindexed_mesh.indices &&
                         unindexed_mesh.indices[0] == 0U && unindexed_mesh.indices[1] == 2U &&
                         unindexed_mesh.indices[2] == 1U &&
                         unindexed_mesh.material_index == MESH_ASSET_INDEX_NONE &&
                         !unindexed_mesh.source_indexed,
                     "unindexed mesh should synthesize indices and default material state");
    mesh_asset_destroy(&unindexed_mesh);
    CHECK_OR_CLEANUP(mesh_asset_is_clear(&unindexed_mesh),
                     "unindexed mesh destroy should clear output");
    CHECK_OR_CLEANUP(mock.live_count == live_before && mock.free_calls == free_calls_before + 2U &&
                         asset.internal_data == opaque_internal && pointer_is_live(opaque_internal),
                     "unindexed mesh destroy should release only mesh allocations");

    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(asset_is_clear(&asset), "extraction glTF destroy should clear every field");
    CHECK_OR_CLEANUP(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                         !mock.invalid_free && !mock.tracking_overflow,
                     "extraction glTF destroy should release every remaining allocation");
    return 0;

cleanup:
    mesh_asset_destroy(&indexed_mesh);
    mesh_asset_destroy(&unindexed_mesh);
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_sparse_unrelated_normal_extraction(void) {
    static const f32 expected_vertices[][9] = {
        {1.0f, 2.0f, 3.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
        {-1.0f, 0.5f, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f},
        {2.5f, -2.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}
    };
    u8 buffer[72];
    char json[1024];
    gltf_asset asset = {0};
    mesh_asset mesh = {0};

    reset_mock();
    CHECK_OR_CLEANUP(make_extraction_buffer(buffer, sizeof(buffer)),
                     "sparse-normal binary fixture creation should succeed");
    CHECK_OR_CLEANUP(make_sparse_normal_gltf(json, sizeof(json), buffer_path),
                     "sparse-normal glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json) &&
                         write_bytes(buffer_path, buffer, sizeof(buffer)),
                     "sparse-normal fixtures should write successfully");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                     "glTF with unrelated sparse NORMAL should load");
    CHECK_OR_CLEANUP(gltf_asset_mesh_primitive_count(&asset, 0U) == 1U,
                     "sparse-normal mesh should expose one primitive");
    CHECK_OR_CLEANUP(gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &mesh),
                     "unrelated sparse NORMAL should not block extraction");
    CHECK_OR_CLEANUP(mesh_vertices_match(&mesh, expected_vertices, 3U) &&
                         mesh.index_count == 3U && mesh.indices && mesh.indices[0] == 0U &&
                         mesh.indices[1] == 2U && mesh.indices[2] == 1U &&
                         !mesh.source_indexed,
                     "sparse-normal extraction should preserve supported data and winding");
    mesh_asset_destroy(&mesh);
    CHECK_OR_CLEANUP(mesh_asset_is_clear(&mesh) && asset.internal_data &&
                         pointer_is_live(asset.internal_data),
                     "sparse-normal mesh destroy should preserve glTF ownership");
    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(asset_is_clear(&asset) && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free,
                     "sparse-normal fixture should release every allocation");
    return 0;

cleanup:
    mesh_asset_destroy(&mesh);
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_interleaved_extraction(void) {
    static const f32 expected_vertices[][9] = {
        {1.0f, 2.0f, 3.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.125f, 0.25f},
        {-1.0f, 0.5f, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.75f},
        {2.5f, -2.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f}
    };
    u8 buffer[64];
    char json[1024];
    gltf_asset asset = {0};
    mesh_asset mesh = {0};

    reset_mock();
    CHECK_OR_CLEANUP(make_interleaved_buffer(buffer, sizeof(buffer)),
                     "interleaved binary fixture creation should succeed");
    CHECK_OR_CLEANUP(make_interleaved_gltf(json, sizeof(json), buffer_path, 4U, 0U),
                     "interleaved glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json) &&
                         write_bytes(buffer_path, buffer, sizeof(buffer)),
                     "interleaved fixtures should write successfully");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                     "aligned interleaved glTF should load");
    CHECK_OR_CLEANUP(asset.mesh_count == 1U &&
                         gltf_asset_mesh_primitive_count(&asset, 0U) == 1U,
                     "interleaved glTF should expose one primitive");
    CHECK_OR_CLEANUP(gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &mesh),
                     "interleaved primitive extraction should succeed");
    CHECK_OR_CLEANUP(mesh_vertices_match(&mesh, expected_vertices, 3U),
                     "interleaved extraction should decode exact positions and UVs");
    CHECK_OR_CLEANUP(mesh.index_count == 3U && mesh.indices && mesh.indices[0] == 0U &&
                         mesh.indices[1] == 2U && mesh.indices[2] == 1U &&
                         !mesh.source_indexed,
                     "interleaved extraction should synthesize rewound triangle indices");
    mesh_asset_destroy(&mesh);
    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(mesh_asset_is_clear(&mesh) && asset_is_clear(&asset) &&
                         mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free &&
                         !mock.tracking_overflow,
                     "interleaved fixture should release every allocation");
    return 0;

cleanup:
    mesh_asset_destroy(&mesh);
    gltf_asset_destroy(&asset);
    return 1;
}

static int expect_misaligned_interleaved_rejection(u32 view_offset, u32 position_offset) {
    u8 buffer[64];
    char json[1024];
    gltf_asset asset = {0};
    const gltf_asset original = asset;
    int result = 1;

    reset_mock();
    if (check(make_interleaved_buffer(buffer, sizeof(buffer)),
              "misaligned binary fixture creation should succeed")) goto cleanup;
    if (check(make_interleaved_gltf(
                  json,
                  sizeof(json),
                  buffer_path,
                  view_offset,
                  position_offset
              ),
              "misaligned glTF JSON creation should succeed")) goto cleanup;
    if (check(write_text(gltf_path, json) &&
                  write_bytes(buffer_path, buffer, sizeof(buffer)),
              "misaligned fixtures should write successfully")) goto cleanup;
    if (check(!gltf_asset_load(gltf_path, &asset),
              "unaligned buffer view or accessor should reject load")) goto cleanup;
    if (check(assets_equal(&asset, &original),
              "misaligned load should preserve empty output")) goto cleanup;
    if (check(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                  !mock.invalid_free && !mock.tracking_overflow,
              "misaligned load should release every allocation")) goto cleanup;
    result = 0;

cleanup:
    gltf_asset_destroy(&asset);
    return result;
}

static int test_misaligned_interleaved_rejection(void) {
    if (expect_misaligned_interleaved_rejection(2U, 0U)) return 1;
    return expect_misaligned_interleaved_rejection(4U, 2U);
}

static int test_rejected_material_texture_features(void) {
    static const u8 buffer_bytes[] = {1U, 2U, 3U, 4U};
    char json[1024];
    gltf_asset asset = {0};
    gltf_asset_material_info texcoord_info = {{9.0f, 8.0f, 7.0f, 6.0f}, 5U, 4U};
    gltf_asset_material_info transform_info = {{3.0f, 2.0f, 1.0f, 0.0f}, 7U, 8U};
    const gltf_asset_material_info original_texcoord_info = texcoord_info;
    const gltf_asset_material_info original_transform_info = transform_info;
    u32 allocation_calls_before;
    u32 live_before;

    reset_mock();
    CHECK_OR_CLEANUP(make_rejected_materials_gltf(json, sizeof(json), buffer_path),
                     "rejected-material glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json) &&
                         write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)),
                     "rejected-material fixtures should write successfully");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                     "rejected-material glTF fixture should load");
    CHECK_OR_CLEANUP(asset.material_count == 2U,
                     "rejected-material fixture should expose two materials");

    allocation_calls_before = mock.allocation_calls;
    live_before = mock.live_count;
    CHECK_OR_CLEANUP(!gltf_asset_get_material_info(&asset, 0U, &texcoord_info),
                     "base-color texcoord 1 should be rejected");
    CHECK_OR_CLEANUP(!gltf_asset_get_material_info(&asset, 1U, &transform_info),
                     "KHR_texture_transform base color should be rejected");
    CHECK_OR_CLEANUP(
        floats_close(texcoord_info.base_color_factor[0],
                     original_texcoord_info.base_color_factor[0]) &&
            floats_close(texcoord_info.base_color_factor[1],
                         original_texcoord_info.base_color_factor[1]) &&
            floats_close(texcoord_info.base_color_factor[2],
                         original_texcoord_info.base_color_factor[2]) &&
            floats_close(texcoord_info.base_color_factor[3],
                         original_texcoord_info.base_color_factor[3]) &&
            texcoord_info.base_color_image_index ==
                original_texcoord_info.base_color_image_index &&
            texcoord_info.base_color_texcoord == original_texcoord_info.base_color_texcoord &&
            floats_close(transform_info.base_color_factor[0],
                         original_transform_info.base_color_factor[0]) &&
            floats_close(transform_info.base_color_factor[1],
                         original_transform_info.base_color_factor[1]) &&
            floats_close(transform_info.base_color_factor[2],
                         original_transform_info.base_color_factor[2]) &&
            floats_close(transform_info.base_color_factor[3],
                         original_transform_info.base_color_factor[3]) &&
            transform_info.base_color_image_index ==
                original_transform_info.base_color_image_index &&
            transform_info.base_color_texcoord == original_transform_info.base_color_texcoord,
        "rejected material queries should preserve outputs"
    );
    CHECK_OR_CLEANUP(mock.allocation_calls == allocation_calls_before &&
                         mock.live_count == live_before,
                     "rejected material queries should not allocate");

    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(asset_is_clear(&asset) && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free,
                     "rejected-material fixture should release every allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_invalid_json(void) {
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    CHECK_OR_CLEANUP(write_text(gltf_path, "{not valid JSON"),
                     "invalid JSON fixture write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset), "invalid JSON should fail");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "invalid JSON should leave zero output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls > 0U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free,
                     "invalid JSON should release every allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_zero_length_buffer(void) {
    static const u8 backing_buffer[] = {1U, 2U, 3U, 4U};
    char json[512];
    int json_length;
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    json_length = snprintf(
        json,
        sizeof(json),
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":0}]}",
        buffer_path
    );
    CHECK_OR_CLEANUP(json_length > 0 && (size_t)json_length < sizeof(json),
                     "zero-length buffer glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "zero-length buffer glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, backing_buffer, sizeof(backing_buffer)),
                     "zero-length buffer backing fixture write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset),
                     "zero-length buffer should reject before loading its URI");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "zero-length buffer should leave empty output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls > 0U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free &&
                         !mock.tracking_overflow,
                     "zero-length buffer should release every tracked allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_unloaded_buffer_without_uri(void) {
    static const char json[] =
        "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":4}]}";
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "URI-less buffer glTF fixture write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset),
                     "positive buffer without URI should reject as unloaded");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "unloaded buffer should leave empty output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls > 0U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free &&
                         !mock.tracking_overflow,
                     "unloaded buffer should release every tracked allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_sparse_accessor_count_overflow(void) {
    static const u8 buffer_bytes[24] = {0};
    char json[1024];
    int json_length;
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    json_length = snprintf(
        json,
        sizeof(json),
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":24}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":16},"
        "{\"buffer\":0,\"byteOffset\":16,\"byteLength\":4},"
        "{\"buffer\":0,\"byteOffset\":20,\"byteLength\":4}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,"
        "\"type\":\"SCALAR\",\"sparse\":{\"count\":4611686018427387904,"
        "\"indices\":{\"bufferView\":1,\"componentType\":5125},"
        "\"values\":{\"bufferView\":2}}}]}",
        buffer_path
    );
    CHECK_OR_CLEANUP(json_length > 0 && (size_t)json_length < sizeof(json),
                     "sparse-overflow glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "sparse-overflow glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)),
                     "sparse-overflow external buffer write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset),
                     "oversized sparse accessor count should reject without crashing");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "sparse accessor rejection should preserve empty output");
    CHECK_OR_CLEANUP(mock.allocation_calls > 0U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free &&
                         !mock.tracking_overflow,
                     "sparse accessor rejection should release every tracked allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_external_buffer_prefix(void) {
    static const u8 backing_buffer[] = {1U, 2U, 3U, 4U, 5U};
    char json[512];
    gltf_asset asset = {0};
    const u8* loaded_buffer;
    u64 loaded_size = 0U;

    reset_mock();
    CHECK_OR_CLEANUP(make_gltf(json, sizeof(json), buffer_path),
                     "prefix-buffer glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "prefix-buffer glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, backing_buffer, sizeof(backing_buffer)),
                     "external buffer with trailing bytes should write successfully");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                     "external buffer larger than byteLength should load its declared prefix");
    CHECK_OR_CLEANUP(asset.file_type == GLTF_ASSET_FILE_TYPE_GLTF && asset.buffer_count == 1U &&
                         asset.mesh_count == 0U && asset.material_count == 0U &&
                         asset.image_count == 0U && asset.node_count == 1U &&
                         asset.scene_count == 1U,
                     "prefix-buffer asset should expose public metadata");
    CHECK_OR_CLEANUP(asset.internal_data != 0 && pointer_is_live(asset.internal_data),
                     "prefix-buffer asset should own an opaque internal allocation");
    loaded_buffer = gltf_asset_buffer_data(&asset, 0U, &loaded_size);
    CHECK_OR_CLEANUP(loaded_buffer != 0 && loaded_size == 4U &&
                         memcmp(loaded_buffer, backing_buffer, 4U) == 0,
                     "external buffer should retain only its declared byteLength prefix");
    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(asset_is_clear(&asset), "prefix-buffer destroy should clear every field");
    CHECK_OR_CLEANUP(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                         !mock.invalid_free && !mock.tracking_overflow,
                     "external buffer prefix should release every allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int expect_buffer_uri_rejection(
    const char* uri,
    u32 byte_length,
    const char* message
) {
    char json[512];
    gltf_asset asset = {0};
    const gltf_asset original = asset;
    int result = 1;

    reset_mock();
    if (check(make_sized_gltf(json, sizeof(json), uri, byte_length),
              "rejected buffer URI JSON creation should succeed")) goto cleanup;
    if (check(write_text(gltf_path, json),
              "rejected buffer URI fixture write should succeed")) goto cleanup;
    if (check(!gltf_asset_load(gltf_path, &asset), message)) goto cleanup;
    if (check(assets_equal(&asset, &original),
              "rejected buffer URI should preserve empty output")) goto cleanup;
    if (check(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                  !mock.invalid_free && !mock.tracking_overflow,
              "rejected buffer URI should release every allocation")) goto cleanup;
    result = 0;

cleanup:
    gltf_asset_destroy(&asset);
    (void)fixture_remove(gltf_path);
    return result;
}

static int test_unsafe_external_buffer_uris(void) {
    static const u8 buffer_bytes[] = {1U, 2U, 3U, 4U};
    static const struct {
        const char* uri;
        const char* message;
    } cases[] = {
        {"../escape.bin", "raw parent traversal should reject"},
        {"nested/../escape.bin", "nested raw parent traversal should reject"},
        {"./escape.bin", "raw dot segment should reject"},
        {"nested//escape.bin", "empty path segment should reject"},
        {"%2e%2e/escape.bin", "percent-encoded parent traversal should reject"},
        {".%2e/escape.bin", "mixed encoded parent traversal should reject"},
        {"nested%2Fescape.bin", "percent-encoded separator should reject"},
        {"nested/%00escape.bin", "percent-encoded NUL should reject"},
        {"nested/%5cescape.bin", "percent-encoded backslash should reject"},
        {"C%3A/escape.bin", "percent-encoded colon should reject"},
        {"%2Fescape.bin", "percent-encoded leading separator should reject"},
        {"/escape.bin", "absolute POSIX path should reject"},
        {"C:/escape.bin", "Windows drive path should reject"},
        {"https://example.com/escape.bin", "URI scheme colon should reject"},
        {"\\\\server\\\\escape.bin", "raw backslash path should reject"}
    };
    char raw_traversal[384];
    char encoded_traversal[384];
    char encoded_separator[384];
    int raw_length;
    int encoded_length;
    int separator_length;
    int result = 1;

    (void)fixture_remove(nested_buffer_path);
    (void)fixture_remove_directory(nested_directory_path);
    if (check(fixture_make_directory(nested_directory_path) == 0 &&
                  write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)) &&
                  write_bytes(nested_buffer_path, buffer_bytes, sizeof(buffer_bytes)),
              "unsafe URI backing fixtures should write successfully")) goto cleanup;
    raw_length = snprintf(
        raw_traversal,
        sizeof(raw_traversal),
        "%s/../%s",
        nested_directory_path,
        buffer_path
    );
    encoded_length = snprintf(
        encoded_traversal,
        sizeof(encoded_traversal),
        "%s/%%2e%%2e/%s",
        nested_directory_path,
        buffer_path
    );
    separator_length = snprintf(
        encoded_separator,
        sizeof(encoded_separator),
        "%s%%2Fbuffer.bin",
        nested_directory_path
    );
    if (check(raw_length > 0 && (size_t)raw_length < sizeof(raw_traversal) &&
                  encoded_length > 0 &&
                  (size_t)encoded_length < sizeof(encoded_traversal) &&
                  separator_length > 0 &&
                  (size_t)separator_length < sizeof(encoded_separator),
              "unsafe URI fixture paths should fit")) goto cleanup;
    if (expect_buffer_uri_rejection(
            raw_traversal,
            4U,
            "backed raw parent traversal should reject"
        )) goto cleanup;
    if (expect_buffer_uri_rejection(
            encoded_traversal,
            4U,
            "backed percent-encoded parent traversal should reject"
        )) goto cleanup;
    if (expect_buffer_uri_rejection(
            encoded_separator,
            4U,
            "backed percent-encoded separator should reject"
        )) goto cleanup;

    for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        if (expect_buffer_uri_rejection(cases[index].uri, 4U, cases[index].message)) {
            goto cleanup;
        }
    }
    result = 0;

cleanup:
    (void)fixture_remove(buffer_path);
    (void)fixture_remove(nested_buffer_path);
    (void)fixture_remove_directory(nested_directory_path);
    return result;
}

static int test_valid_nested_external_buffer_uri(void) {
    static const u8 buffer_bytes[] = {0x10U, 0x20U, 0x30U, 0x40U};
    char json[512];
    gltf_asset asset = {0};
    const u8* loaded_buffer;
    u64 loaded_size = 0U;

    reset_mock();
    (void)fixture_remove(nested_buffer_path);
    (void)fixture_remove_directory(nested_directory_path);
    CHECK_OR_CLEANUP(fixture_make_directory(nested_directory_path) == 0,
                      "nested fixture directory creation should succeed");
    CHECK_OR_CLEANUP(make_gltf(json, sizeof(json), nested_buffer_path),
                      "nested external buffer JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json) &&
                         write_bytes(nested_buffer_path, buffer_bytes, sizeof(buffer_bytes)),
                      "nested external buffer fixtures should write successfully");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                      "normal nested relative buffer path should load");
    loaded_buffer = gltf_asset_buffer_data(&asset, 0U, &loaded_size);
    CHECK_OR_CLEANUP(loaded_buffer && loaded_size == sizeof(buffer_bytes) &&
                         memcmp(loaded_buffer, buffer_bytes, sizeof(buffer_bytes)) == 0,
                      "nested relative buffer should preserve exact bytes");
    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                         !mock.invalid_free && !mock.tracking_overflow,
                      "nested external buffer should release every allocation");
    CHECK_OR_CLEANUP(fixture_remove(gltf_path) == 0 &&
                         fixture_remove(nested_buffer_path) == 0 &&
                         fixture_remove_directory(nested_directory_path) == 0,
                      "nested external buffer fixtures should remove");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_buffer_data_uri_validation(void) {
    static const struct {
        const char* uri;
        u32 byte_length;
        const char* message;
    } rejected[] = {
        {"data:application/octet-stream;base64,AA!!", 1U,
         "invalid trailing base64 alphabet should reject"},
        {"data:application/octet-stream;base64,AAAA", 4U,
         "base64 shorter than declared buffer size should reject"},
        {"data:application/octet-stream;base64,AAAA", 1U,
         "missing required base64 padding should reject"},
        {"data:application/octet-stream;base64,AB==", 1U,
         "noncanonical two-pad unused bits should reject"},
        {"data:application/octet-stream;base64,AAF=", 2U,
         "noncanonical one-pad unused bits should reject"},
        {"data:application/octet-stream;base64,AAAA=", 3U,
         "unexpected base64 padding should reject"}
    };
    static const char valid_uri[] =
        "data:application/octet-stream;base64,AAECAw==";
    static const u8 expected[] = {0U, 1U, 2U, 3U};
    char json[512];
    gltf_asset asset = {0};
    const u8* loaded_buffer;
    u64 loaded_size = 0U;

    for (size_t index = 0; index < sizeof(rejected) / sizeof(rejected[0]); ++index) {
        if (expect_buffer_uri_rejection(
                rejected[index].uri,
                rejected[index].byte_length,
                rejected[index].message
            )) {
            return 1;
        }
    }

    reset_mock();
    CHECK_OR_CLEANUP(make_sized_gltf(json, sizeof(json), valid_uri, 4U),
                      "canonical data URI JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                      "canonical data URI fixture write should succeed");
    CHECK_OR_CLEANUP(gltf_asset_load(gltf_path, &asset),
                      "canonical exact-length buffer data URI should load");
    loaded_buffer = gltf_asset_buffer_data(&asset, 0U, &loaded_size);
    CHECK_OR_CLEANUP(loaded_buffer && loaded_size == sizeof(expected) &&
                         memcmp(loaded_buffer, expected, sizeof(expected)) == 0,
                      "canonical data URI should decode exact bytes");
    gltf_asset_destroy(&asset);
    CHECK_OR_CLEANUP(mock.live_count == 0U && mock.free_calls == mock.successful_allocations &&
                         !mock.invalid_free && !mock.tracking_overflow,
                      "canonical data URI should release every allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_valid_glb(void) {
    static const u8 buffer_bytes[] = {0x12U, 0x34U, 0xABU, 0xCDU};
    u8 glb[512];
    size_t glb_size = 0U;
    gltf_asset asset = {0};
    const u8* loaded_buffer;
    u64 loaded_size = 0U;

    reset_mock();
    CHECK_OR_CLEANUP(make_glb(
                         glb,
                         sizeof(glb),
                         buffer_bytes,
                         sizeof(buffer_bytes),
                         &glb_size
                     ),
                     "valid GLB fixture creation should succeed");
    CHECK_OR_CLEANUP(write_bytes(glb_path, glb, glb_size),
                     "valid UTF-8 GLB fixture write should succeed");
    CHECK_OR_CLEANUP(gltf_asset_load(glb_path, &asset), "minimal GLB should load");
    CHECK_OR_CLEANUP(asset.file_type == GLTF_ASSET_FILE_TYPE_GLB,
                     "loaded asset should report GLB file type");
    CHECK_OR_CLEANUP(asset.buffer_count == 1U && asset.mesh_count == 0U &&
                         asset.material_count == 0U && asset.image_count == 0U &&
                         asset.node_count == 1U && asset.scene_count == 1U,
                     "loaded GLB should expose exact top-level counts");
    CHECK_OR_CLEANUP(asset.internal_data != 0 && pointer_is_live(asset.internal_data),
                     "GLB output should own an opaque internal allocation");
    loaded_buffer = gltf_asset_buffer_data(&asset, 0U, &loaded_size);
    CHECK_OR_CLEANUP(loaded_buffer != 0 && loaded_size == sizeof(buffer_bytes),
                     "embedded buffer accessor should expose exact BIN size");
    CHECK_OR_CLEANUP(memcmp(loaded_buffer, buffer_bytes, sizeof(buffer_bytes)) == 0,
                     "embedded BIN buffer should preserve exact bytes");
    CHECK_OR_CLEANUP(fixture_remove(glb_path) == 0, "loaded GLB fixture should close and remove");

    gltf_asset_destroy(&asset);
    if (check(asset_is_clear(&asset), "GLB destroy should clear every asset field")) return 1;
    if (check(mock.live_count == 0U && mock.free_calls == mock.successful_allocations,
              "GLB destroy should release every successful allocation")) return 1;
    return check(!mock.invalid_free && !mock.tracking_overflow,
                 "GLB destroy should free only tracked allocations");

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_truncated_glb_bin_chunk(void) {
    static const u8 buffer_bytes[] = {9U, 8U, 7U, 6U};
    u8 glb[512];
    size_t glb_size = 0U;
    size_t truncated_size;
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    CHECK_OR_CLEANUP(make_glb(
                         glb,
                         sizeof(glb),
                         buffer_bytes,
                         sizeof(buffer_bytes),
                         &glb_size
                     ),
                     "truncated GLB fixture creation should succeed");
    truncated_size = glb_size - 2U;
    write_u32_le(glb + 8U, (u32)truncated_size);
    CHECK_OR_CLEANUP(write_bytes(glb_path, glb, truncated_size),
                     "truncated GLB fixture write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(glb_path, &asset),
                     "truncated GLB BIN chunk should fail load");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "truncated GLB should leave empty output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls > 0U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free,
                     "truncated GLB should unwind every allocation");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_missing_external_buffer(void) {
    char json[512];
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    (void)fixture_remove(missing_buffer_path);
    CHECK_OR_CLEANUP(make_gltf(json, sizeof(json), missing_buffer_path),
                     "missing-buffer glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "missing-buffer glTF fixture write should succeed");
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset),
                     "missing external buffer should fail load");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "missing external buffer should leave output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls > 1U && mock.live_count == 0U &&
                         mock.free_calls == mock.successful_allocations && !mock.invalid_free,
                     "missing external buffer should unwind parser and file allocations");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_parser_allocation_failure(void) {
    static const u8 buffer_bytes[] = {1U, 2U, 3U, 4U};
    char json[512];
    gltf_asset asset = {0};
    const gltf_asset original = asset;

    reset_mock();
    CHECK_OR_CLEANUP(make_gltf(json, sizeof(json), buffer_path),
                     "allocation-failure glTF JSON creation should succeed");
    CHECK_OR_CLEANUP(write_text(gltf_path, json),
                     "allocation-failure glTF fixture write should succeed");
    CHECK_OR_CLEANUP(write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)),
                     "allocation-failure buffer fixture write should succeed");
    mock.fail_on_call = 4U;
    CHECK_OR_CLEANUP(!gltf_asset_load(gltf_path, &asset),
                     "parser allocation failure should fail load");
    CHECK_OR_CLEANUP(assets_equal(&asset, &original),
                     "parser allocation failure should leave output unchanged");
    CHECK_OR_CLEANUP(mock.allocation_calls == 4U && mock.successful_allocations == 3U,
                     "failure should occur after wrapper and source-copy allocations");
    CHECK_OR_CLEANUP(mock.free_calls == 3U && mock.live_count == 0U && !mock.invalid_free,
                     "parser allocation failure should release wrapper and source data");
    return 0;

cleanup:
    gltf_asset_destroy(&asset);
    return 1;
}

static int test_argument_rejection(void) {
    static const u8 buffer_bytes[] = {5U, 6U, 7U, 8U};
    char json[512];
    gltf_asset empty = {0};
    gltf_asset owned = {
        (void*)(uintptr_t)1U,
        GLTF_ASSET_FILE_TYPE_GLB,
        7U,
        11U,
        13U,
        17U,
        19U,
        23U
    };
    const gltf_asset original_owned = owned;

    reset_mock();
    if (check(make_gltf(json, sizeof(json), buffer_path),
              "argument fixture JSON creation should succeed")) return 1;
    if (check(write_text(gltf_path, json) &&
                  write_bytes(buffer_path, buffer_bytes, sizeof(buffer_bytes)),
              "argument fixtures should write successfully")) return 1;
    mock.fail_on_call = 1U;
    if (check(!gltf_asset_load(0, &empty), "null path should reject")) return 1;
    if (check(!gltf_asset_load(gltf_path, 0), "null output should reject")) return 1;
    if (check(!gltf_asset_load(gltf_path, &owned), "already-owned output should reject")) return 1;
    if (check(asset_is_clear(&empty) && assets_equal(&owned, &original_owned),
              "argument rejection should preserve outputs")) return 1;
    if (check(mock.allocation_calls == 0U && mock.log_calls == 0U && mock.live_count == 0U,
              "argument rejection should not read files, allocate, or log")) return 1;

    /* owned contains a deliberate non-owned sentinel and must never be destroyed. */
    return 0;
}

static int test_deployed_scene(void) {
    char* executable_directory = 0;
    char* model_directory = 0;
    char* model_path = 0;
    char* image_path = 0;
    gltf_asset asset = {0};
    mesh_asset mesh = {0};
    image_asset checker = {0};
    gltf_asset_material_info material = {0};
    gltf_asset_image_source image = {0};

    reset_mock();
    executable_directory = platform_get_executable_directory();
    CHECK_OR_CLEANUP(executable_directory != 0,
                     "deployed scene executable directory should resolve");
    model_directory = platform_path_join(executable_directory, "assets/models");
    CHECK_OR_CLEANUP(model_directory != 0, "deployed model directory should allocate");
    model_path = platform_path_join(model_directory, "textured_cube.gltf");
    CHECK_OR_CLEANUP(model_path != 0, "deployed scene path should allocate");
    CHECK_OR_CLEANUP(gltf_asset_load(model_path, &asset),
                     "deployed textured cube should load relative to executable");
    CHECK_OR_CLEANUP(asset.mesh_count == 1U &&
                         gltf_asset_mesh_primitive_count(&asset, 0U) == 1U,
                     "deployed textured cube should expose one mesh primitive");
    CHECK_OR_CLEANUP(gltf_asset_extract_mesh_primitive(&asset, 0U, 0U, &mesh),
                     "deployed textured cube primitive should extract");
    CHECK_OR_CLEANUP(mesh.vertex_count == 24U && mesh.index_count == 36U &&
                         mesh.material_index == 0U,
                     "deployed textured cube should expose expected geometry and material");
    CHECK_OR_CLEANUP(gltf_asset_get_material_info(&asset, 0U, &material) &&
                         material.base_color_image_index == 0U,
                     "deployed material should reference image zero");
    CHECK_OR_CLEANUP(gltf_asset_get_image_source(&asset, 0U, &image) &&
                          image.type == GLTF_ASSET_IMAGE_SOURCE_TYPE_EXTERNAL_URI && image.uri &&
                          strcmp(image.uri, "checker.png") == 0 && !image.data && image.size == 0U,
                     "deployed image should expose checker PNG external URI");
    image_path = platform_path_join(model_directory, image.uri);
    CHECK_OR_CLEANUP(image_path != 0, "deployed checker path should allocate");
    CHECK_OR_CLEANUP(image_asset_load(image_path, &checker),
                     "deployed checker PNG should decode relative to model");
    CHECK_OR_CLEANUP(checker.width == 8U && checker.height == 8U && checker.pixels != 0,
                     "deployed checker PNG should expose expected dimensions and pixels");

    image_asset_destroy(&checker);
    mesh_asset_destroy(&mesh);
    gltf_asset_destroy(&asset);
    platform_free(image_path, FALSE);
    image_path = 0;
    platform_free(model_path, FALSE);
    model_path = 0;
    platform_free(model_directory, FALSE);
    model_directory = 0;
    platform_free(executable_directory, FALSE);
    executable_directory = 0;
    CHECK_OR_CLEANUP(checker.width == 0U && checker.height == 0U && !checker.pixels &&
                          mesh_asset_is_clear(&mesh) && asset_is_clear(&asset) &&
                          mock.live_count == 0U &&
                          mock.free_calls == mock.successful_allocations && !mock.invalid_free &&
                          !mock.tracking_overflow,
                     "deployed scene should release image, mesh, model, and path allocations");
    return 0;

cleanup:
    image_asset_destroy(&checker);
    mesh_asset_destroy(&mesh);
    gltf_asset_destroy(&asset);
    platform_free(image_path, FALSE);
    platform_free(model_path, FALSE);
    platform_free(model_directory, FALSE);
    platform_free(executable_directory, FALSE);
    return 1;
}

static int initialize_paths(void) {
    unsigned long process_id = test_process_id();
    int gltf_length = snprintf(
        gltf_path,
        sizeof(gltf_path),
        "gltf_asset_test_\xE8\xB1\xA1_%lu.gltf",
        process_id
    );
    int buffer_length = snprintf(
        buffer_path,
        sizeof(buffer_path),
        "gltf_asset_test_\xE8\xB1\xA1_%lu.bin",
        process_id
    );
    int glb_length = snprintf(
        glb_path,
        sizeof(glb_path),
        "gltf_asset_test_\xE8\xB1\xA1_%lu.glb",
        process_id
    );
    int missing_length = snprintf(
        missing_buffer_path,
        sizeof(missing_buffer_path),
        "gltf_asset_test_missing_\xE8\xB1\xA1_%lu.bin",
        process_id
    );
    int nested_directory_length = snprintf(
        nested_directory_path,
        sizeof(nested_directory_path),
        "gltf_asset_test_nested_%lu",
        process_id
    );
    int nested_buffer_length = snprintf(
        nested_buffer_path,
        sizeof(nested_buffer_path),
        "gltf_asset_test_nested_%lu/buffer.bin",
        process_id
    );

    return check(
        gltf_length > 0 && (size_t)gltf_length < sizeof(gltf_path) && glb_length > 0 &&
            (size_t)glb_length < sizeof(glb_path) && buffer_length > 0 &&
            (size_t)buffer_length < sizeof(buffer_path) && missing_length > 0 &&
            (size_t)missing_length < sizeof(missing_buffer_path) &&
            nested_directory_length > 0 &&
            (size_t)nested_directory_length < sizeof(nested_directory_path) &&
            nested_buffer_length > 0 &&
            (size_t)nested_buffer_length < sizeof(nested_buffer_path),
        "process-unique UTF-8 fixture paths should fit"
    );
}

int main(void) {
    int result;

    if (initialize_paths()) {
        return 1;
    }

    result = test_valid_gltf();
    if (!result) result = test_extraction_material_and_image_apis();
    if (!result) result = test_sparse_unrelated_normal_extraction();
    if (!result) result = test_interleaved_extraction();
    if (!result) result = test_misaligned_interleaved_rejection();
    if (!result) result = test_rejected_material_texture_features();
    if (!result) result = test_invalid_json();
    if (!result) result = test_zero_length_buffer();
    if (!result) result = test_unloaded_buffer_without_uri();
    if (!result) result = test_sparse_accessor_count_overflow();
    if (!result) result = test_external_buffer_prefix();
    if (!result) result = test_unsafe_external_buffer_uris();
    if (!result) result = test_valid_nested_external_buffer_uri();
    if (!result) result = test_buffer_data_uri_validation();
    if (!result) result = test_valid_glb();
    if (!result) result = test_truncated_glb_bin_chunk();
    if (!result) result = test_missing_external_buffer();
    if (!result) result = test_parser_allocation_failure();
    if (!result) result = test_argument_rejection();
    if (!result) result = test_deployed_scene();

    (void)fixture_remove(gltf_path);
    (void)fixture_remove(glb_path);
    (void)fixture_remove(buffer_path);
    (void)fixture_remove(missing_buffer_path);
    (void)fixture_remove(nested_buffer_path);
    (void)fixture_remove_directory(nested_directory_path);
    return result;
}
