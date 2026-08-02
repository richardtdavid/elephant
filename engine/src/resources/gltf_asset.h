#pragma once

#include "defines.h"
#include "resources/mesh_asset.h"

typedef enum gltf_asset_file_type {
    GLTF_ASSET_FILE_TYPE_INVALID = 0,
    GLTF_ASSET_FILE_TYPE_GLTF = 1,
    GLTF_ASSET_FILE_TYPE_GLB = 2
} gltf_asset_file_type;

typedef struct gltf_asset {
    void* internal_data;
    gltf_asset_file_type file_type;
    u32 buffer_count;
    u32 mesh_count;
    u32 material_count;
    u32 image_count;
    u32 node_count;
    u32 scene_count;
} gltf_asset;

typedef struct gltf_asset_material_info {
    f32 base_color_factor[4];
    // MESH_ASSET_INDEX_NONE when no base-color texture is present.
    u32 base_color_image_index;
    u32 base_color_texcoord;
} gltf_asset_material_info;

typedef enum gltf_asset_image_source_type {
    GLTF_ASSET_IMAGE_SOURCE_TYPE_INVALID = 0,
    GLTF_ASSET_IMAGE_SOURCE_TYPE_EXTERNAL_URI = 1,
    GLTF_ASSET_IMAGE_SOURCE_TYPE_DATA_URI = 2,
    GLTF_ASSET_IMAGE_SOURCE_TYPE_BUFFER_VIEW = 3
} gltf_asset_image_source_type;

typedef struct gltf_asset_image_source {
    gltf_asset_image_source_type type;
    const char* uri;
    const char* mime_type;
    const u8* data;
    u64 size;
} gltf_asset_image_source;

// out_asset must not own internal_data. Failed loads leave it unchanged.
EPHAPI b8 gltf_asset_load(const char* path, gltf_asset* out_asset);
EPHAPI const u8* gltf_asset_buffer_data(const gltf_asset* asset, u32 index, u64* out_size);
EPHAPI u32 gltf_asset_mesh_primitive_count(const gltf_asset* asset, u32 mesh_index);
// out_mesh must not own memory. Failed extraction leaves it unchanged.
EPHAPI b8 gltf_asset_extract_mesh_primitive(
    const gltf_asset* asset,
    u32 mesh_index,
    u32 primitive_index,
    mesh_asset* out_mesh
);
EPHAPI b8 gltf_asset_get_material_info(
    const gltf_asset* asset,
    u32 material_index,
    gltf_asset_material_info* out_info
);
// Returned pointers are borrowed and remain valid until asset destruction.
EPHAPI b8 gltf_asset_get_image_source(
    const gltf_asset* asset,
    u32 image_index,
    gltf_asset_image_source* out_source
);
EPHAPI void gltf_asset_destroy(gltf_asset* asset);
