#include "resources/image_asset.h"

#include "platform/platform.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if EPHPLATFORM_WINDOWS
#include <Windows.h>
#include <wchar.h>
#endif

enum { IMAGE_ASSET_MAX_DIMENSION = 16384U };
static const u64 image_asset_max_bytes = 256U * 1024U * 1024U;

static FILE* image_asset_open_file(const char* path) {
#if EPHPLATFORM_WINDOWS
    int wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, 0, 0);
    if (wide_length <= 0 || (size_t)wide_length > SIZE_MAX / sizeof(wchar_t)) {
        return 0;
    }
    wchar_t* wide_path = malloc((size_t)wide_length * sizeof(*wide_path));
    if (!wide_path || MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            path,
            -1,
            wide_path,
            wide_length
        ) != wide_length) {
        free(wide_path);
        return 0;
    }
    FILE* file = 0;
    errno_t open_result = _wfopen_s(&file, wide_path, L"rb");
    free(wide_path);
    if (open_result != 0) return 0;
    return file;
#else
    return fopen(path, "rb");
#endif
}

static b8 ppm_read_token(FILE* file, char* token, size_t capacity) {
    int character;
    size_t length = 0;
    b8 too_long = FALSE;

    do {
        character = fgetc(file);
        if (character == '#') {
            do {
                character = fgetc(file);
            } while (character != '\n' && character != EOF);
        }
    } while (character != EOF && isspace((unsigned char)character));

    if (character == EOF) {
        return FALSE;
    }

    while (character != EOF && !isspace((unsigned char)character) && character != '#') {
        if (character == '\0') {
            too_long = TRUE;
        } else if (length + 1U < capacity) {
            token[length++] = (char)character;
        } else {
            too_long = TRUE;
        }
        character = fgetc(file);
    }

    if (character == '#') {
        do {
            character = fgetc(file);
        } while (character != '\n' && character != EOF);
    }

    token[length] = '\0';
    return !too_long && ferror(file) == 0;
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

static b8 ppm_read_u64(FILE* file, u64* out_value) {
    char token[32];
    return ppm_read_token(file, token, sizeof(token)) && ppm_parse_u64(token, out_value);
}

static b8 ppm_has_only_trailing_space(FILE* file) {
    int character = fgetc(file);

    while (character != EOF) {
        if (isspace((unsigned char)character)) {
            character = fgetc(file);
            continue;
        }
        if (character != '#') {
            return FALSE;
        }
        do {
            character = fgetc(file);
        } while (character != '\n' && character != EOF);
        if (character != EOF) {
            character = fgetc(file);
        }
    }

    return ferror(file) == 0;
}

b8 image_asset_load_ppm(const char* path, image_asset* out_image) {
    char magic[8];
    u64 width_value;
    u64 height_value;
    u64 maximum_value;
    u64 pixel_count;
    u64 pixel_data_size;
    FILE* file;
    u8* pixels;
    b8 valid = TRUE;

    if (!path || !out_image) {
        return FALSE;
    }

    file = image_asset_open_file(path);
    if (!file) {
        return FALSE;
    }

    if (!ppm_read_token(file, magic, sizeof(magic)) || strcmp(magic, "P3") != 0 ||
        !ppm_read_u64(file, &width_value) || !ppm_read_u64(file, &height_value) ||
        !ppm_read_u64(file, &maximum_value) || width_value == 0 || height_value == 0 ||
        width_value > UINT32_MAX || height_value > UINT32_MAX || maximum_value != 255U ||
        width_value > IMAGE_ASSET_MAX_DIMENSION || height_value > IMAGE_ASSET_MAX_DIMENSION ||
        width_value > UINT64_MAX / height_value) {
        (void)fclose(file);
        return FALSE;
    }

    pixel_count = width_value * height_value;
    if (pixel_count > UINT64_MAX / 4U) {
        (void)fclose(file);
        return FALSE;
    }
    pixel_data_size = pixel_count * 4U;
    if (pixel_data_size > (u64)SIZE_MAX || pixel_data_size > image_asset_max_bytes) {
        (void)fclose(file);
        return FALSE;
    }

    pixels = platform_allocate(pixel_data_size, FALSE);
    if (!pixels) {
        (void)fclose(file);
        return FALSE;
    }

    for (u64 pixel_index = 0; pixel_index < pixel_count && valid; ++pixel_index) {
        u64 offset = pixel_index * 4U;
        for (u32 channel = 0; channel < 3U; ++channel) {
            u64 sample;
            if (!ppm_read_u64(file, &sample) || sample > 255U) {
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
        valid = ppm_has_only_trailing_space(file);
    }
    if (fclose(file) != 0) {
        valid = FALSE;
    }
    if (!valid) {
        platform_free(pixels, FALSE);
        return FALSE;
    }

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
