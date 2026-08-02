#include "resources/gltf_asset.h"
#include "resources/image_asset.h"
#include "resources/mesh_asset.h"

int main(void) {
    image_asset image = {0};
    gltf_asset gltf = {0};
    mesh_asset mesh = {0};
    gltf_asset_material_info material = {0};
    gltf_asset_image_source source = {0};
    u64 buffer_size = 1;

    if (image_asset_load(0, &image) || image_asset_load_memory(0, 0, &image) ||
        image_asset_load_ppm(0, &image)) return 1;
    image_asset_destroy(&image);
    if (gltf_asset_load(0, &gltf)) return 1;
    if (gltf_asset_buffer_data(&gltf, 0, &buffer_size) || buffer_size != 0) return 1;
    if (gltf_asset_mesh_primitive_count(&gltf, 0) != 0) return 1;
    if (gltf_asset_extract_mesh_primitive(&gltf, 0, 0, &mesh)) return 1;
    if (gltf_asset_get_material_info(&gltf, 0, &material)) return 1;
    if (gltf_asset_get_image_source(&gltf, 0, &source)) return 1;
    gltf_asset_destroy(&gltf);
    mesh_asset_destroy(&mesh);
    return mesh.material_index == MESH_ASSET_INDEX_NONE ? 0 : 1;
}
