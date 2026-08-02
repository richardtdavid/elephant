#pragma once

#include "defines.h"

#include <stdint.h>

#define MESH_ASSET_INDEX_NONE UINT32_MAX

typedef struct mesh_asset_vertex {
    f32 position[3];
    f32 color[4];
    f32 texture_coordinates[2];
} mesh_asset_vertex;

typedef struct mesh_asset {
    mesh_asset_vertex* vertices;
    u32 vertex_count;
    u32* indices;
    u32 index_count;
    u32 material_index;
    b8 source_indexed;
} mesh_asset;

EPHAPI void mesh_asset_destroy(mesh_asset* mesh);
