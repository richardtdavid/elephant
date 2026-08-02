#include "resources/image_asset.h"

#include "platform/platform.h"
#include "resources/resource_file.h"
#include "resources/stb_image_bridge.h"
#include "stb_image.h"

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

enum { IMAGE_ASSET_MAX_DIMENSION = 16384U };
static const u64 image_asset_max_bytes = 64U * 1024U * 1024U;

typedef struct ppm_cursor {
    const u8* data;
    u64 size;
    u64 offset;
} ppm_cursor;

static b8 ppm_read_token(ppm_cursor* cursor, char* token, size_t capacity) {
    size_t length = 0;
    b8 too_long = FALSE;
    u8 character;

    for (;;) {
        if (cursor->offset == cursor->size) {
            return FALSE;
        }
        character = cursor->data[cursor->offset++];
        if (character == '#') {
            while (cursor->offset < cursor->size &&
                   cursor->data[cursor->offset++] != '\n') {
            }
        } else if (!isspace((unsigned char)character)) {
            break;
        }
    }

    while (!isspace((unsigned char)character) && character != '#') {
        if (character == '\0') {
            too_long = TRUE;
        } else if (length + 1U < capacity) {
            token[length++] = (char)character;
        } else {
            too_long = TRUE;
        }

        if (cursor->offset == cursor->size) {
            token[length] = '\0';
            return !too_long;
        }
        character = cursor->data[cursor->offset++];
    }

    if (character == '#') {
        while (cursor->offset < cursor->size && cursor->data[cursor->offset++] != '\n') {
        }
    }
    token[length] = '\0';
    return !too_long;
}

static b8 ppm_parse_u64(const char* token, u64* out_value) {
    u64 value = 0;

    if (!token[0]) {
        return FALSE;
    }

    for (size_t index = 0; token[index]; ++index) {
        u64 digit;
        if (token[index] < '0' || token[index] > '9') {
            return FALSE;
        }
        digit = (u64)(token[index] - '0');
        if (value > (UINT64_MAX - digit) / 10U) {
            return FALSE;
        }
        value = value * 10U + digit;
    }

    *out_value = value;
    return TRUE;
}

static b8 ppm_read_u64(ppm_cursor* cursor, u64* out_value) {
    char token[32];
    return ppm_read_token(cursor, token, sizeof(token)) && ppm_parse_u64(token, out_value);
}

static b8 ppm_has_only_trailing_space(ppm_cursor* cursor) {
    while (cursor->offset < cursor->size) {
        u8 character = cursor->data[cursor->offset++];
        if (isspace((unsigned char)character)) {
            continue;
        }
        if (character != '#') {
            return FALSE;
        }
        while (cursor->offset < cursor->size && cursor->data[cursor->offset++] != '\n') {
        }
    }
    return TRUE;
}

static b8 image_asset_measure(
    u64 width,
    u64 height,
    u64* out_pixel_count,
    u64* out_data_size
) {
    u64 pixel_count;
    u64 data_size;

    if (width == 0 || height == 0 || width > UINT32_MAX || height > UINT32_MAX ||
        width > IMAGE_ASSET_MAX_DIMENSION || height > IMAGE_ASSET_MAX_DIMENSION ||
        width > UINT64_MAX / height) {
        return FALSE;
    }
    pixel_count = width * height;
    if (pixel_count > UINT64_MAX / 4U) {
        return FALSE;
    }
    data_size = pixel_count * 4U;
    if (data_size > (u64)SIZE_MAX || data_size > image_asset_max_bytes) {
        return FALSE;
    }

    *out_pixel_count = pixel_count;
    *out_data_size = data_size;
    return TRUE;
}

b8 image_asset_load_memory(const u8* encoded_data, u64 encoded_size, image_asset* out_image) {
    u64 pixel_count;
    u64 pixel_data_size;
    int encoded_length;
    int info_width = 0;
    int info_height = 0;
    int channels_in_file = 0;
    int decoded_width = 0;
    int decoded_height = 0;
    unsigned char* decoded_pixels = 0;
    u8* pixels = 0;
    b8 budget_active = FALSE;
    b8 valid = FALSE;

    if (!encoded_data || encoded_size == 0 || encoded_size > image_asset_max_bytes ||
        encoded_size > (u64)INT_MAX || !out_image) {
        return FALSE;
    }
    encoded_length = (int)encoded_size;

    if (!stb_image_budget_begin((size_t)image_asset_max_bytes)) {
        goto cleanup;
    }
    budget_active = TRUE;

    if (stbi_is_hdr_from_memory(encoded_data, encoded_length) ||
        stbi_is_16_bit_from_memory(encoded_data, encoded_length) ||
        !stbi_info_from_memory(
            encoded_data,
            encoded_length,
            &info_width,
            &info_height,
            &channels_in_file
        ) ||
        !image_asset_measure(
            (u64)info_width,
            (u64)info_height,
            &pixel_count,
            &pixel_data_size
        )) {
        goto cleanup;
    }

    decoded_pixels = stbi_load_from_memory(
        encoded_data,
        encoded_length,
        &decoded_width,
        &decoded_height,
        &channels_in_file,
        STBI_rgb_alpha
    );
    if (!decoded_pixels || decoded_width != info_width || decoded_height != info_height ||
        !image_asset_measure(
            (u64)decoded_width,
            (u64)decoded_height,
            &pixel_count,
            &pixel_data_size
        )) {
        goto cleanup;
    }

    pixels = platform_allocate(pixel_data_size, FALSE);
    if (!pixels) {
        goto cleanup;
    }
    memcpy(pixels, decoded_pixels, (size_t)pixel_data_size);
    valid = TRUE;

cleanup:
    if (budget_active) {
        stbi_image_free(decoded_pixels);
        if (!stb_image_budget_end()) {
            valid = FALSE;
        }
    }
    if (!valid) {
        if (pixels) {
            platform_free(pixels, FALSE);
        }
        return FALSE;
    }

    {
        image_asset loaded_image;
        loaded_image.width = (u32)decoded_width;
        loaded_image.height = (u32)decoded_height;
        loaded_image.pixels = pixels;
        *out_image = loaded_image;
    }
    return TRUE;
}

b8 image_asset_load(const char* path, image_asset* out_image) {
    resource_file file = {0};
    b8 valid;

    if (!path || !out_image || !resource_file_read(path, image_asset_max_bytes, &file)) {
        return FALSE;
    }
    valid = image_asset_load_memory(file.data, file.size, out_image);
    resource_file_destroy(&file);
    return valid;
}

b8 image_asset_load_ppm(const char* path, image_asset* out_image) {
    resource_file file = {0};
    ppm_cursor cursor;
    char magic[8];
    u64 width_value;
    u64 height_value;
    u64 maximum_value;
    u64 pixel_count;
    u64 pixel_data_size;
    u8* pixels;
    b8 valid = TRUE;

    if (!path || !out_image || !resource_file_read(path, image_asset_max_bytes, &file)) {
        return FALSE;
    }
    cursor.data = file.data;
    cursor.size = file.size;
    cursor.offset = 0;

    if (!ppm_read_token(&cursor, magic, sizeof(magic)) || strcmp(magic, "P3") != 0 ||
        !ppm_read_u64(&cursor, &width_value) || !ppm_read_u64(&cursor, &height_value) ||
        !ppm_read_u64(&cursor, &maximum_value) || maximum_value != 255U ||
        !image_asset_measure(width_value, height_value, &pixel_count, &pixel_data_size)) {
        resource_file_destroy(&file);
        return FALSE;
    }
    if (pixel_data_size > file.size) {
        resource_file_destroy(&file);
        return FALSE;
    }
    pixels = file.data;

    for (u64 pixel_index = 0; pixel_index < pixel_count && valid; ++pixel_index) {
        u64 offset = pixel_index * 4U;
        for (u32 channel = 0; channel < 3U; ++channel) {
            u64 sample;
            if (!ppm_read_u64(&cursor, &sample) || sample > 255U) {
                valid = FALSE;
                break;
            }
            pixels[offset + channel] = (u8)sample;
        }
        if (valid) {
            pixels[offset + 3U] = 255U;
        }
    }

    if (valid) {
        valid = ppm_has_only_trailing_space(&cursor);
    }
    if (!valid) {
        resource_file_destroy(&file);
        return FALSE;
    }

    file.data = 0;
    file.size = 0;

    {
        image_asset loaded_image;
        loaded_image.width = (u32)width_value;
        loaded_image.height = (u32)height_value;
        loaded_image.pixels = pixels;
        *out_image = loaded_image;
    }
    return TRUE;
}

void image_asset_destroy(image_asset* image) {
    if (!image) {
        return;
    }
    if (image->pixels) {
        platform_free(image->pixels, FALSE);
    }
    image->width = 0;
    image->height = 0;
    image->pixels = 0;
}
