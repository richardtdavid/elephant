#include "resources/mesh_asset.h"

#include "platform/platform.h"

void mesh_asset_destroy(mesh_asset* mesh) {
    if (!mesh) {
        return;
    }
    if (mesh->vertices) {
        platform_free(mesh->vertices, FALSE);
    }
    if (mesh->indices) {
        platform_free(mesh->indices, FALSE);
    }

    mesh->vertices = 0;
    mesh->vertex_count = 0;
    mesh->indices = 0;
    mesh->index_count = 0;
    mesh->material_index = MESH_ASSET_INDEX_NONE;
    mesh->source_indexed = FALSE;
}
