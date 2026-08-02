#pragma once

#include "defines.h"

typedef struct image_asset {
    u32 width;
    u32 height;
    u8* pixels;
} image_asset;

// out_image must not own pixels. Failed loads leave it unchanged.
EPHAPI b8 image_asset_load(const char* path, image_asset* out_image);
EPHAPI b8 image_asset_load_memory(
    const u8* encoded_data,
    u64 encoded_size,
    image_asset* out_image
);
EPHAPI b8 image_asset_load_ppm(const char* path, image_asset* out_image);
EPHAPI void image_asset_destroy(image_asset* image);
