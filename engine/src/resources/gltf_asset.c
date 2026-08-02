#include "resources/gltf_asset.h"

#include "cgltf.h"
#include "core/logger.h"
#include "platform/platform.h"
#include "resources/resource_file.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const u64 gltf_asset_max_source_size = 64ULL * 1024ULL * 1024ULL;
static const u64 gltf_asset_max_buffer_bytes = 512ULL * 1024ULL * 1024ULL;
static const u64 gltf_asset_max_mesh_bytes = 512ULL * 1024ULL * 1024ULL;

typedef struct gltf_asset_memory_budget {
    u64 live_bytes;
} gltf_asset_memory_budget;

typedef union gltf_asset_allocation_header {
    void* pointer_alignment;
    long double scalar_alignment;
    u64 size;
} gltf_asset_allocation_header;

typedef struct gltf_asset_internal {
    cgltf_data* data;
    gltf_asset_memory_budget memory;
} gltf_asset_internal;

static const cgltf_data* gltf_asset_data(const gltf_asset* asset) {
    if (!asset || !asset->internal_data) {
        return 0;
    }
    const gltf_asset_internal* internal = asset->internal_data;
    return internal->data;
}

static b8 gltf_asset_buffer_view_bytes(
    const cgltf_data* data,
    const cgltf_buffer_view* view,
    const u8** out_bytes
) {
    if (!data || !view) {
        return FALSE;
    }

    b8 found_view = FALSE;
    for (cgltf_size index = 0; index < data->buffer_views_count; ++index) {
        if (&data->buffer_views[index] == view) {
            found_view = TRUE;
            break;
        }
    }
    if (!found_view || !view->buffer || view->data) {
        return FALSE;
    }

    b8 found_buffer = FALSE;
    for (cgltf_size index = 0; index < data->buffers_count; ++index) {
        if (&data->buffers[index] == view->buffer) {
            found_buffer = TRUE;
            break;
        }
    }
    if (!found_buffer || !view->buffer->data || view->offset > view->buffer->size ||
        view->size > view->buffer->size - view->offset) {
        return FALSE;
    }

    if (out_bytes) {
        *out_bytes = (const u8*)view->buffer->data + view->offset;
    }
    return TRUE;
}

static b8 gltf_asset_view_region_safe(
    const cgltf_buffer_view* view,
    cgltf_size offset,
    cgltf_size stride,
    cgltf_size count,
    cgltf_size element_size,
    cgltf_size alignment
) {
    if (!view || count == 0 || element_size == 0 || alignment == 0 || stride < element_size ||
        view->offset % alignment != 0 || offset % alignment != 0 ||
        stride % alignment != 0 || offset > view->size ||
        element_size > view->size - offset) {
        return FALSE;
    }

    cgltf_size remaining = view->size - offset - element_size;
    return count - 1U <= remaining / stride;
}

static b8 gltf_asset_loaded_accessors_safe(const cgltf_data* data) {
    if (!data) {
        return FALSE;
    }

    for (cgltf_size index = 0; index < data->buffer_views_count; ++index) {
        if (!gltf_asset_buffer_view_bytes(data, &data->buffer_views[index], 0)) {
            return FALSE;
        }
    }

    for (cgltf_size index = 0; index < data->accessors_count; ++index) {
        const cgltf_accessor* accessor = &data->accessors[index];
        cgltf_size component_size = cgltf_component_size(accessor->component_type);
        cgltf_size element_size = cgltf_calc_size(accessor->type, accessor->component_type);
        if (component_size == 0 || element_size == 0 || accessor->count == 0) {
            return FALSE;
        }

        if (accessor->buffer_view &&
            (!gltf_asset_buffer_view_bytes(data, accessor->buffer_view, 0) ||
             !gltf_asset_view_region_safe(
                 accessor->buffer_view,
                 accessor->offset,
                 accessor->stride,
                 accessor->count,
                 element_size,
                 component_size
             ))) {
            return FALSE;
        }

        if (accessor->is_sparse) {
            const cgltf_accessor_sparse* sparse = &accessor->sparse;
            cgltf_size index_size = cgltf_component_size(sparse->indices_component_type);
            if (sparse->count == 0 || sparse->count > accessor->count ||
                (sparse->indices_component_type != cgltf_component_type_r_8u &&
                 sparse->indices_component_type != cgltf_component_type_r_16u &&
                 sparse->indices_component_type != cgltf_component_type_r_32u) ||
                index_size == 0 ||
                !gltf_asset_buffer_view_bytes(data, sparse->indices_buffer_view, 0) ||
                !gltf_asset_buffer_view_bytes(data, sparse->values_buffer_view, 0) ||
                !gltf_asset_view_region_safe(
                    sparse->indices_buffer_view,
                    sparse->indices_byte_offset,
                    index_size,
                    sparse->count,
                    index_size,
                    index_size
                ) ||
                !gltf_asset_view_region_safe(
                    sparse->values_buffer_view,
                    sparse->values_byte_offset,
                    element_size,
                    sparse->count,
                    element_size,
                    component_size
                )) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

static b8 gltf_asset_accessor_footprint(
    const cgltf_data* data,
    const cgltf_accessor* accessor,
    cgltf_size component_count
) {
    if (!data || !accessor) {
        return FALSE;
    }

    b8 found_accessor = FALSE;
    for (cgltf_size index = 0; index < data->accessors_count; ++index) {
        if (&data->accessors[index] == accessor) {
            found_accessor = TRUE;
            break;
        }
    }
    if (!found_accessor || accessor->is_sparse || !accessor->buffer_view ||
        accessor->count == 0 ||
        !gltf_asset_buffer_view_bytes(data, accessor->buffer_view, 0)) {
        return FALSE;
    }

    cgltf_size component_size = cgltf_component_size(accessor->component_type);
    if (component_size == 0 || component_count == 0 ||
        component_count > (cgltf_size)-1 / component_size) {
        return FALSE;
    }
    cgltf_size element_size = component_count * component_size;
    return gltf_asset_view_region_safe(
        accessor->buffer_view,
        accessor->offset,
        accessor->stride,
        accessor->count,
        element_size,
        component_size
    );
}

static b8 gltf_asset_float_array_is_finite(const cgltf_float* values, cgltf_size count) {
    for (cgltf_size index = 0; index < count; ++index) {
        if (!isfinite(values[index])) {
            return FALSE;
        }
    }
    return TRUE;
}

static b8 gltf_asset_string_starts_with(const char* value, const char* prefix) {
    if (!value || !prefix) {
        return FALSE;
    }
    while (*prefix) {
        if (!*value || *value != *prefix) {
            return FALSE;
        }
        ++value;
        ++prefix;
    }
    return TRUE;
}

static i32 gltf_asset_hex_value(char character) {
    if (character >= '0' && character <= '9') {
        return (i32)(character - '0');
    }
    if (character >= 'A' && character <= 'F') {
        return (i32)(character - 'A') + 10;
    }
    if (character >= 'a' && character <= 'f') {
        return (i32)(character - 'a') + 10;
    }
    return -1;
}

static b8 gltf_asset_external_buffer_uri_safe(const char* uri) {
    const char* cursor = uri;
    u32 segment_length = 0U;
    b8 segment_only_dots = TRUE;

    if (!cursor || !*cursor) {
        return FALSE;
    }

    while (*cursor) {
        char character = *cursor++;
        b8 percent_decoded = FALSE;
        if (character == '%') {
            i32 high = gltf_asset_hex_value(cursor[0]);
            i32 low = high >= 0 && cursor[0] ? gltf_asset_hex_value(cursor[1]) : -1;
            if (low >= 0) {
                character = (char)((high << 4) | low);
                cursor += 2;
                percent_decoded = TRUE;
            }
        }

        if (character == '\0' || character == '\\' || character == ':' ||
            (percent_decoded && character == '/')) {
            return FALSE;
        }
        if (character == '/') {
            if (segment_length == 0U ||
                (segment_only_dots && segment_length <= 2U)) {
                return FALSE;
            }
            segment_length = 0U;
            segment_only_dots = TRUE;
            continue;
        }

        if (segment_length != UINT32_MAX) {
            ++segment_length;
        }
        if (character != '.') {
            segment_only_dots = FALSE;
        }
    }

    return segment_length != 0U &&
           (!segment_only_dots || segment_length > 2U);
}

static i32 gltf_asset_base64_value(char character) {
    if (character >= 'A' && character <= 'Z') {
        return (i32)(character - 'A');
    }
    if (character >= 'a' && character <= 'z') {
        return (i32)(character - 'a') + 26;
    }
    if (character >= '0' && character <= '9') {
        return (i32)(character - '0') + 52;
    }
    if (character == '+') {
        return 62;
    }
    if (character == '/') {
        return 63;
    }
    return -1;
}

static b8 gltf_asset_buffer_data_uri_valid(const char* uri, cgltf_size decoded_size) {
    const char* comma = strchr(uri, ',');
    cgltf_size group_count = decoded_size / 3U;
    cgltf_size remainder = decoded_size % 3U;
    cgltf_size encoded_size;
    cgltf_size alphabet_size;

    if (!comma || comma - uri < 7 || strncmp(comma - 7, ";base64", 7U) != 0) {
        return FALSE;
    }
    if (remainder != 0U) {
        if (group_count == (cgltf_size)-1) {
            return FALSE;
        }
        ++group_count;
    }
    if (group_count > (cgltf_size)-1 / 4U) {
        return FALSE;
    }
    encoded_size = group_count * 4U;
    if (strlen(comma + 1) != (size_t)encoded_size) {
        return FALSE;
    }

    alphabet_size = encoded_size;
    if (remainder == 1U) {
        if (encoded_size < 4U || comma[encoded_size - 1U] != '=' ||
            comma[encoded_size] != '=') {
            return FALSE;
        }
        alphabet_size -= 2U;
    } else if (remainder == 2U) {
        if (encoded_size < 4U || comma[encoded_size] != '=') {
            return FALSE;
        }
        --alphabet_size;
    }

    const char* payload = comma + 1;
    for (cgltf_size index = 0; index < alphabet_size; ++index) {
        if (gltf_asset_base64_value(payload[index]) < 0) {
            return FALSE;
        }
    }
    if (remainder == 1U &&
        (gltf_asset_base64_value(payload[alphabet_size - 1U]) & 15) != 0) {
        return FALSE;
    }
    if (remainder == 2U &&
        (gltf_asset_base64_value(payload[alphabet_size - 1U]) & 3) != 0) {
        return FALSE;
    }
    return TRUE;
}

static b8 gltf_asset_supported_data_uri(const char* uri) {
    static const char png_prefix[] = "data:image/png";
    static const char jpeg_prefix[] = "data:image/jpeg";
    const char* suffix = 0;

    if (gltf_asset_string_starts_with(uri, png_prefix)) {
        suffix = uri + sizeof(png_prefix) - 1U;
    } else if (gltf_asset_string_starts_with(uri, jpeg_prefix)) {
        suffix = uri + sizeof(jpeg_prefix) - 1U;
    }
    if (!suffix || (*suffix != ';' && *suffix != ',')) {
        return FALSE;
    }
    const char* comma = strchr(suffix, ',');
    return comma && comma[1] != '\0';
}

static b8 gltf_asset_supported_image_mime_type(const char* mime_type) {
    return mime_type &&
           (strcmp(mime_type, "image/png") == 0 || strcmp(mime_type, "image/jpeg") == 0);
}

static b8 gltf_asset_attribute_format_valid(
    const cgltf_accessor* accessor,
    cgltf_attribute_type type
) {
    if (!accessor) {
        return FALSE;
    }
    if (type == cgltf_attribute_type_position) {
        return accessor->component_type == cgltf_component_type_r_32f &&
               !accessor->normalized && accessor->type == cgltf_type_vec3;
    }
    if (type == cgltf_attribute_type_texcoord) {
        return accessor->type == cgltf_type_vec2 &&
               ((accessor->component_type == cgltf_component_type_r_32f &&
                 !accessor->normalized) ||
                ((accessor->component_type == cgltf_component_type_r_8u ||
                  accessor->component_type == cgltf_component_type_r_16u) &&
                 accessor->normalized));
    }
    if (type == cgltf_attribute_type_color) {
        return (accessor->type == cgltf_type_vec3 || accessor->type == cgltf_type_vec4) &&
               ((accessor->component_type == cgltf_component_type_r_32f &&
                 !accessor->normalized) ||
                ((accessor->component_type == cgltf_component_type_r_8u ||
                  accessor->component_type == cgltf_component_type_r_16u) &&
                 accessor->normalized));
    }
    return FALSE;
}

static void* gltf_asset_allocate(void* user_data, cgltf_size size) {
    gltf_asset_memory_budget* memory = user_data;
    u64 allocation_size = (u64)size;
    if (!memory || (cgltf_size)allocation_size != size) {
        return 0;
    }
    if (allocation_size == 0) {
        allocation_size = 1;
    }
    if (allocation_size > gltf_asset_max_buffer_bytes - memory->live_bytes ||
        allocation_size > UINT64_MAX - (u64)sizeof(gltf_asset_allocation_header)) {
        return 0;
    }

    gltf_asset_allocation_header* allocation = platform_allocate(
        (u64)sizeof(*allocation) + allocation_size,
        FALSE
    );
    if (!allocation) {
        return 0;
    }
    allocation->size = allocation_size;
    memory->live_bytes += allocation_size;
    return allocation + 1;
}

static void gltf_asset_free(void* user_data, void* data) {
    gltf_asset_memory_budget* memory = user_data;
    if (!data) {
        return;
    }
    gltf_asset_allocation_header* allocation =
        (gltf_asset_allocation_header*)data - 1;
    if (memory && allocation->size <= memory->live_bytes) {
        memory->live_bytes -= allocation->size;
    }
    platform_free(allocation, FALSE);
}

static cgltf_result gltf_asset_file_read(
    const cgltf_memory_options* memory_options,
    const cgltf_file_options* file_options,
    const char* path,
    cgltf_size* size,
    void** data
) {
    cgltf_size requested_size;

    (void)file_options;
    if (!path || !size || !data) {
        return cgltf_result_invalid_options;
    }

    requested_size = *size;
    u64 file_size;
    if (requested_size == 0U) {
        if (!resource_file_measure(path, gltf_asset_max_source_size, &file_size)) {
            return cgltf_result_io_error;
        }
    } else {
        file_size = (u64)requested_size;
        if (file_size > gltf_asset_max_buffer_bytes) {
            return cgltf_result_io_error;
        }
    }

    void* owned_data = memory_options->alloc_func(
        memory_options->user_data,
        (cgltf_size)file_size
    );
    if (!owned_data) {
        return cgltf_result_out_of_memory;
    }
    if (!resource_file_read_into(path, owned_data, file_size)) {
        memory_options->free_func(memory_options->user_data, owned_data);
        return cgltf_result_io_error;
    }
    *size = (cgltf_size)file_size;
    *data = owned_data;
    return cgltf_result_success;
}

static void gltf_asset_file_release(
    const cgltf_memory_options* memory_options,
    const cgltf_file_options* file_options,
    void* data,
    cgltf_size size
) {
    (void)file_options;
    (void)size;
    memory_options->free_func(memory_options->user_data, data);
}

static const char* gltf_asset_result_name(cgltf_result result) {
    switch (result) {
        case cgltf_result_success:
            return "success";
        case cgltf_result_data_too_short:
            return "data too short";
        case cgltf_result_unknown_format:
            return "unknown format";
        case cgltf_result_invalid_json:
            return "invalid JSON";
        case cgltf_result_invalid_gltf:
            return "invalid glTF";
        case cgltf_result_invalid_options:
            return "invalid options";
        case cgltf_result_file_not_found:
            return "file not found";
        case cgltf_result_io_error:
            return "I/O error";
        case cgltf_result_out_of_memory:
            return "out of memory";
        case cgltf_result_legacy_gltf:
            return "legacy glTF";
        case cgltf_result_max_enum:
        default:
            return "unknown result";
    }
}

static void gltf_asset_log_result(const char* operation, const char* path, cgltf_result result) {
    EPHERROR(
        "Could not %s glTF asset '%s' (%s, %d).",
        operation,
        path,
        gltf_asset_result_name(result),
        (i32)result
    );
}

b8 gltf_asset_load(const char* path, gltf_asset* out_asset) {
    cgltf_options options = {0};
    gltf_asset_internal* internal = 0;
    cgltf_data* data = 0;
    cgltf_result result;
    gltf_asset loaded_asset = {0};

    if (!path || !out_asset || out_asset->internal_data) {
        return FALSE;
    }

    internal = platform_allocate(sizeof(*internal), FALSE);
    if (!internal) {
        return FALSE;
    }
    platform_zero_memory(internal, sizeof(*internal));

    options.memory.alloc_func = gltf_asset_allocate;
    options.memory.free_func = gltf_asset_free;
    options.memory.user_data = &internal->memory;
    options.file.read = gltf_asset_file_read;
    options.file.release = gltf_asset_file_release;

    result = cgltf_parse_file(&options, path, &data);
    if (result != cgltf_result_success) {
        gltf_asset_log_result("parse", path, result);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    result = cgltf_validate(data);
    if (result != cgltf_result_success) {
        gltf_asset_log_result("validate", path, result);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    u64 total_buffer_bytes = 0;
    for (cgltf_size index = 0; index < data->buffers_count; ++index) {
        u64 buffer_size = (u64)data->buffers[index].size;
        if (buffer_size == 0) {
            EPHERROR("glTF asset '%s' contains an empty buffer.", path);
            cgltf_free(data);
            platform_free(internal, FALSE);
            return FALSE;
        }
        if (buffer_size > gltf_asset_max_buffer_bytes - total_buffer_bytes) {
            EPHERROR("glTF asset '%s' exceeds the buffer memory budget.", path);
            cgltf_free(data);
            platform_free(internal, FALSE);
            return FALSE;
        }
        total_buffer_bytes += buffer_size;

        const char* uri = data->buffers[index].uri;
        if (uri &&
            ((gltf_asset_string_starts_with(uri, "data:") &&
              !gltf_asset_buffer_data_uri_valid(uri, data->buffers[index].size)) ||
             (!gltf_asset_string_starts_with(uri, "data:") &&
              !gltf_asset_external_buffer_uri_safe(uri)))) {
            EPHERROR("glTF asset '%s' contains an unsafe or malformed buffer URI.", path);
            cgltf_free(data);
            platform_free(internal, FALSE);
            return FALSE;
        }
    }

    result = cgltf_load_buffers(&options, data, path);
    if (result != cgltf_result_success) {
        gltf_asset_log_result("load buffers for", path, result);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }
    for (cgltf_size index = 0; index < data->buffers_count; ++index) {
        if (!data->buffers[index].data) {
            EPHERROR("glTF asset '%s' contains an unloaded buffer.", path);
            cgltf_free(data);
            platform_free(internal, FALSE);
            return FALSE;
        }
    }

    if (!gltf_asset_loaded_accessors_safe(data)) {
        EPHERROR("glTF asset '%s' contains unsafe loaded accessor data.", path);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    result = cgltf_validate(data);
    if (result != cgltf_result_success) {
        gltf_asset_log_result("validate", path, result);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    if (data->buffers_count > UINT32_MAX || data->meshes_count > UINT32_MAX ||
        data->materials_count > UINT32_MAX || data->images_count > UINT32_MAX ||
        data->nodes_count > UINT32_MAX || data->scenes_count > UINT32_MAX) {
        EPHERROR("glTF asset '%s' contains a count exceeding UINT32_MAX.", path);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    if (data->file_type == cgltf_file_type_gltf) {
        loaded_asset.file_type = GLTF_ASSET_FILE_TYPE_GLTF;
    } else if (data->file_type == cgltf_file_type_glb) {
        loaded_asset.file_type = GLTF_ASSET_FILE_TYPE_GLB;
    } else {
        EPHERROR("glTF asset '%s' has an unsupported file type (%d).", path, (i32)data->file_type);
        cgltf_free(data);
        platform_free(internal, FALSE);
        return FALSE;
    }

    internal->data = data;
    loaded_asset.internal_data = internal;
    loaded_asset.buffer_count = (u32)data->buffers_count;
    loaded_asset.mesh_count = (u32)data->meshes_count;
    loaded_asset.material_count = (u32)data->materials_count;
    loaded_asset.image_count = (u32)data->images_count;
    loaded_asset.node_count = (u32)data->nodes_count;
    loaded_asset.scene_count = (u32)data->scenes_count;
    *out_asset = loaded_asset;
    return TRUE;
}

const u8* gltf_asset_buffer_data(const gltf_asset* asset, u32 index, u64* out_size) {
    if (out_size) {
        *out_size = 0;
    }
    const cgltf_data* data = gltf_asset_data(asset);
    if (!data || (cgltf_size)index >= data->buffers_count) {
        return 0;
    }

    const cgltf_buffer* buffer = &data->buffers[index];
    if (!buffer->data) {
        return 0;
    }
    if (out_size) {
        *out_size = (u64)buffer->size;
    }
    return buffer->data;
}

u32 gltf_asset_mesh_primitive_count(const gltf_asset* asset, u32 mesh_index) {
    const cgltf_data* data = gltf_asset_data(asset);
    if (!data || (cgltf_size)mesh_index >= data->meshes_count) {
        return 0;
    }

    cgltf_size count = data->meshes[mesh_index].primitives_count;
    if (count > UINT32_MAX) {
        return 0;
    }
    return (u32)count;
}

b8 gltf_asset_extract_mesh_primitive(
    const gltf_asset* asset,
    u32 mesh_index,
    u32 primitive_index,
    mesh_asset* out_mesh
) {
    const cgltf_data* data = gltf_asset_data(asset);
    const cgltf_accessor* position = 0;
    const cgltf_accessor* texcoord = 0;
    const cgltf_accessor* color = 0;
    mesh_asset_vertex* vertices = 0;
    u32* indices = 0;
    u64 vertex_bytes;
    u64 index_bytes;

    if (!data || !out_mesh || out_mesh->vertices || out_mesh->indices ||
        (cgltf_size)mesh_index >= data->meshes_count) {
        return FALSE;
    }

    const cgltf_mesh* source_mesh = &data->meshes[mesh_index];
    if ((cgltf_size)primitive_index >= source_mesh->primitives_count) {
        return FALSE;
    }
    const cgltf_primitive* primitive = &source_mesh->primitives[primitive_index];
    if (primitive->type != cgltf_primitive_type_triangles) {
        return FALSE;
    }

    for (cgltf_size index = 0; index < primitive->attributes_count; ++index) {
        const cgltf_attribute* attribute = &primitive->attributes[index];
        const cgltf_accessor** selected = 0;
        if (attribute->index == 0 && attribute->type == cgltf_attribute_type_position) {
            selected = &position;
        } else if (attribute->index == 0 && attribute->type == cgltf_attribute_type_texcoord) {
            selected = &texcoord;
        } else if (attribute->index == 0 && attribute->type == cgltf_attribute_type_color) {
            selected = &color;
        }
        if (selected) {
            if (*selected) {
                return FALSE;
            }
            *selected = attribute->data;
            if (!*selected) {
                return FALSE;
            }
        }
    }

    if (!gltf_asset_attribute_format_valid(position, cgltf_attribute_type_position) ||
        position->count > UINT32_MAX ||
        !gltf_asset_accessor_footprint(data, position, 3U)) {
        return FALSE;
    }
    u32 vertex_count = (u32)position->count;
    if (texcoord &&
        (!gltf_asset_attribute_format_valid(texcoord, cgltf_attribute_type_texcoord) ||
         texcoord->count != position->count ||
         !gltf_asset_accessor_footprint(data, texcoord, 2U))) {
        return FALSE;
    }
    cgltf_size color_components = 0;
    if (color) {
        color_components = color->type == cgltf_type_vec4 ? 4U : 3U;
        if (!gltf_asset_attribute_format_valid(color, cgltf_attribute_type_color) ||
            color->count != position->count ||
            !gltf_asset_accessor_footprint(data, color, color_components)) {
            return FALSE;
        }
    }

    const cgltf_accessor* source_indices = primitive->indices;
    u32 index_count;
    if (source_indices) {
        if (source_indices->type != cgltf_type_scalar || source_indices->is_sparse ||
            (source_indices->component_type != cgltf_component_type_r_8u &&
             source_indices->component_type != cgltf_component_type_r_16u &&
             source_indices->component_type != cgltf_component_type_r_32u) ||
            source_indices->count == 0 || source_indices->count > UINT32_MAX ||
            source_indices->count % 3U != 0 ||
            !gltf_asset_accessor_footprint(data, source_indices, 1U)) {
            return FALSE;
        }
        index_count = (u32)source_indices->count;
    } else {
        if (vertex_count % 3U != 0) {
            return FALSE;
        }
        index_count = vertex_count;
    }

    if ((u64)vertex_count > gltf_asset_max_mesh_bytes / (u64)sizeof(*vertices)) {
        return FALSE;
    }
    vertex_bytes = (u64)vertex_count * (u64)sizeof(*vertices);
    if ((u64)index_count > (gltf_asset_max_mesh_bytes - vertex_bytes) / (u64)sizeof(*indices)) {
        return FALSE;
    }
    index_bytes = (u64)index_count * (u64)sizeof(*indices);

    vertices = platform_allocate(vertex_bytes, FALSE);
    if (!vertices) {
        return FALSE;
    }
    indices = platform_allocate(index_bytes, FALSE);
    if (!indices) {
        platform_free(vertices, FALSE);
        return FALSE;
    }

    for (u32 index = 0; index < vertex_count; ++index) {
        cgltf_float decoded[4];
        if (!cgltf_accessor_read_float(position, (cgltf_size)index, decoded, 3U) ||
            !gltf_asset_float_array_is_finite(decoded, 3U)) {
            goto extraction_failed;
        }
        for (u32 component = 0; component < 3U; ++component) {
            vertices[index].position[component] = decoded[component];
        }
        for (u32 component = 0; component < 4U; ++component) {
            vertices[index].color[component] = 1.0f;
        }
        vertices[index].texture_coordinates[0] = 0.0f;
        vertices[index].texture_coordinates[1] = 0.0f;

        if (texcoord) {
            if (!cgltf_accessor_read_float(texcoord, (cgltf_size)index, decoded, 2U) ||
                !gltf_asset_float_array_is_finite(decoded, 2U)) {
                goto extraction_failed;
            }
            vertices[index].texture_coordinates[0] = decoded[0];
            vertices[index].texture_coordinates[1] = decoded[1];
        }
        if (color) {
            if (!cgltf_accessor_read_float(
                    color,
                    (cgltf_size)index,
                    decoded,
                    color_components
                ) ||
                !gltf_asset_float_array_is_finite(decoded, color_components)) {
                goto extraction_failed;
            }
            for (u32 component = 0; component < (u32)color_components; ++component) {
                vertices[index].color[component] = decoded[component];
            }
        }
    }

    for (u32 index = 0; index < index_count; ++index) {
        cgltf_size decoded = source_indices
                                 ? cgltf_accessor_read_index(source_indices, (cgltf_size)index)
                                 : (cgltf_size)index;
        if (decoded >= position->count || decoded > UINT32_MAX) {
            goto extraction_failed;
        }
        indices[index] = (u32)decoded;
    }
    for (u32 triangle = 0; triangle < index_count; triangle += 3U) {
        u32 temporary = indices[triangle + 1U];
        indices[triangle + 1U] = indices[triangle + 2U];
        indices[triangle + 2U] = temporary;
    }

    u32 material_index = MESH_ASSET_INDEX_NONE;
    if (primitive->material) {
        b8 found_material = FALSE;
        for (cgltf_size index = 0; index < data->materials_count; ++index) {
            if (&data->materials[index] == primitive->material) {
                if (index <= UINT32_MAX) {
                    material_index = (u32)index;
                    found_material = TRUE;
                }
                break;
            }
        }
        if (!found_material) {
            goto extraction_failed;
        }
    }

    {
        mesh_asset extracted_mesh;
        extracted_mesh.vertices = vertices;
        extracted_mesh.vertex_count = vertex_count;
        extracted_mesh.indices = indices;
        extracted_mesh.index_count = index_count;
        extracted_mesh.material_index = material_index;
        extracted_mesh.source_indexed = source_indices ? TRUE : FALSE;
        *out_mesh = extracted_mesh;
    }
    return TRUE;

extraction_failed:
    platform_free(indices, FALSE);
    platform_free(vertices, FALSE);
    return FALSE;
}

b8 gltf_asset_get_material_info(
    const gltf_asset* asset,
    u32 material_index,
    gltf_asset_material_info* out_info
) {
    const cgltf_data* data = gltf_asset_data(asset);
    if (!data || !out_info || (cgltf_size)material_index >= data->materials_count) {
        return FALSE;
    }

    const cgltf_material* material = &data->materials[material_index];
    const cgltf_texture_view* base_color = &material->pbr_metallic_roughness.base_color_texture;
    gltf_asset_material_info info;
    for (u32 component = 0; component < 4U; ++component) {
        info.base_color_factor[component] =
            material->pbr_metallic_roughness.base_color_factor[component];
        if (!isfinite(info.base_color_factor[component]) ||
            info.base_color_factor[component] < 0.0f ||
            info.base_color_factor[component] > 1.0f) {
            return FALSE;
        }
    }
    info.base_color_image_index = MESH_ASSET_INDEX_NONE;
    info.base_color_texcoord = 0;

    if (base_color->texture) {
        if (base_color->texcoord != 0 || base_color->has_transform) {
            return FALSE;
        }

        b8 found_texture = FALSE;
        for (cgltf_size index = 0; index < data->textures_count; ++index) {
            if (&data->textures[index] == base_color->texture) {
                found_texture = TRUE;
                break;
            }
        }
        if (!found_texture || !base_color->texture->image) {
            return FALSE;
        }

        b8 found_image = FALSE;
        for (cgltf_size index = 0; index < data->images_count; ++index) {
            if (&data->images[index] == base_color->texture->image) {
                if (index > UINT32_MAX) {
                    return FALSE;
                }
                info.base_color_image_index = (u32)index;
                found_image = TRUE;
                break;
            }
        }
        if (!found_image) {
            return FALSE;
        }

        gltf_asset_image_source image_source;
        if (!gltf_asset_get_image_source(
                asset,
                info.base_color_image_index,
                &image_source
            )) {
            return FALSE;
        }
    }

    *out_info = info;
    return TRUE;
}

b8 gltf_asset_get_image_source(
    const gltf_asset* asset,
    u32 image_index,
    gltf_asset_image_source* out_source
) {
    const cgltf_data* data = gltf_asset_data(asset);
    if (!data || !out_source || (cgltf_size)image_index >= data->images_count) {
        return FALSE;
    }

    const cgltf_image* image = &data->images[image_index];
    if ((!image->uri) == (!image->buffer_view)) {
        return FALSE;
    }

    gltf_asset_image_source source;
    source.type = GLTF_ASSET_IMAGE_SOURCE_TYPE_INVALID;
    source.uri = 0;
    source.mime_type = image->mime_type;
    source.data = 0;
    source.size = 0;

    if (image->uri) {
        if (!image->uri[0]) {
            return FALSE;
        }
        if (gltf_asset_string_starts_with(image->uri, "data:")) {
            if (!gltf_asset_supported_data_uri(image->uri)) {
                return FALSE;
            }
            source.type = GLTF_ASSET_IMAGE_SOURCE_TYPE_DATA_URI;
        } else {
            if (image->mime_type && !gltf_asset_supported_image_mime_type(image->mime_type)) {
                return FALSE;
            }
            source.type = GLTF_ASSET_IMAGE_SOURCE_TYPE_EXTERNAL_URI;
        }
        source.uri = image->uri;
    } else {
        const u8* bytes = 0;
        if (!gltf_asset_buffer_view_bytes(data, image->buffer_view, &bytes) ||
            image->buffer_view->size == 0 ||
            !gltf_asset_supported_image_mime_type(image->mime_type) ||
            (cgltf_size)(u64)image->buffer_view->size != image->buffer_view->size) {
            return FALSE;
        }
        source.type = GLTF_ASSET_IMAGE_SOURCE_TYPE_BUFFER_VIEW;
        source.data = bytes;
        source.size = (u64)image->buffer_view->size;
    }

    *out_source = source;
    return TRUE;
}

void gltf_asset_destroy(gltf_asset* asset) {
    if (!asset) {
        return;
    }

    gltf_asset_internal* internal = asset->internal_data;
    if (internal) {
        cgltf_free(internal->data);
        platform_free(internal, FALSE);
    }
    asset->internal_data = 0;
    asset->file_type = GLTF_ASSET_FILE_TYPE_INVALID;
    asset->buffer_count = 0;
    asset->mesh_count = 0;
    asset->material_count = 0;
    asset->image_count = 0;
    asset->node_count = 0;
    asset->scene_count = 0;
}
