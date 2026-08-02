#include "resources/image_asset.h"
#include "platform/platform.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_MSC_VER)
#include <process.h>
#else
#include <unistd.h>
#endif

static char fixture_path[64];

static const u8 png_rgba_2x1[] = {
    0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU,
    0x00U, 0x00U, 0x00U, 0x0DU, 0x49U, 0x48U, 0x44U, 0x52U,
    0x00U, 0x00U, 0x00U, 0x02U, 0x00U, 0x00U, 0x00U, 0x01U,
    0x08U, 0x06U, 0x00U, 0x00U, 0x00U, 0xF4U, 0x22U, 0x7FU,
    0x8AU, 0x00U, 0x00U, 0x00U, 0x11U, 0x49U, 0x44U, 0x41U,
    0x54U, 0x78U, 0x9CU, 0x63U, 0xF8U, 0xCFU, 0xC0U, 0xF0U,
    0x9FU, 0xA1U, 0xE1U, 0xBFU, 0x03U, 0x00U, 0x10U, 0xBAU,
    0x03U, 0xBEU, 0x47U, 0x96U, 0x20U, 0xA0U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x49U, 0x45U, 0x4EU, 0x44U, 0xAEU, 0x42U,
    0x60U, 0x82U
};

static const u8 jpeg_gray_2x1[] = {
    0xFFU, 0xD8U, 0xFFU, 0xE0U, 0x00U, 0x10U, 0x4AU, 0x46U,
    0x49U, 0x46U, 0x00U, 0x01U, 0x01U, 0x00U, 0x00U, 0x01U,
    0x00U, 0x01U, 0x00U, 0x00U, 0xFFU, 0xDBU, 0x00U, 0x43U,
    0x00U, 0x08U, 0x06U, 0x06U, 0x07U, 0x06U, 0x05U, 0x08U,
    0x07U, 0x07U, 0x07U, 0x09U, 0x09U, 0x08U, 0x0AU, 0x0CU,
    0x14U, 0x0DU, 0x0CU, 0x0BU, 0x0BU, 0x0CU, 0x19U, 0x12U,
    0x13U, 0x0FU, 0x14U, 0x1DU, 0x1AU, 0x1FU, 0x1EU, 0x1DU,
    0x1AU, 0x1CU, 0x1CU, 0x20U, 0x24U, 0x2EU, 0x27U, 0x20U,
    0x22U, 0x2CU, 0x23U, 0x1CU, 0x1CU, 0x28U, 0x37U, 0x29U,
    0x2CU, 0x30U, 0x31U, 0x34U, 0x34U, 0x34U, 0x1FU, 0x27U,
    0x39U, 0x3DU, 0x38U, 0x32U, 0x3CU, 0x2EU, 0x33U, 0x34U,
    0x32U, 0xFFU, 0xC0U, 0x00U, 0x0BU, 0x08U, 0x00U, 0x01U,
    0x00U, 0x02U, 0x01U, 0x01U, 0x11U, 0x00U, 0xFFU, 0xC4U,
    0x00U, 0x14U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x07U, 0xFFU, 0xC4U, 0x00U, 0x14U,
    0x10U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0xFFU, 0xDAU, 0x00U, 0x08U, 0x01U, 0x01U,
    0x00U, 0x00U, 0x3FU, 0x00U, 0x29U, 0x7FU, 0xFFU, 0xD9U
};

typedef struct mock_state {
    u32 allocation_calls;
    u32 free_calls;
    u32 live_allocations;
    b8 fail_allocation;
} mock_state;

static mock_state mock;

static unsigned long test_process_id(void) {
#if defined(_MSC_VER)
    return (unsigned long)_getpid();
#else
    return (unsigned long)getpid();
#endif
}

static int check(b8 condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

static FILE* open_fixture(const char* mode) {
#if defined(_MSC_VER)
    FILE* file = 0;
    if (fopen_s(&file, fixture_path, mode) != 0) {
        return 0;
    }
    return file;
#else
    return fopen(fixture_path, mode);
#endif
}

static b8 write_binary_fixture(const u8* contents, size_t size) {
    FILE* file = open_fixture("wb");
    size_t bytes_written;
    int close_result;

    if (!file) {
        return FALSE;
    }
    bytes_written = fwrite(contents, 1U, size, file);
    close_result = fclose(file);
    return bytes_written == size && close_result == 0;
}

static b8 write_fixture(const char* contents) {
    return write_binary_fixture((const u8*)contents, strlen(contents));
}

static void reset_mock(void) {
    memset(&mock, 0, sizeof(mock));
}

void* platform_allocate(u64 size, b8 aligned) {
    void* block;
    (void)aligned;
    ++mock.allocation_calls;
    if (mock.fail_allocation) {
        return 0;
    }
    block = malloc((size_t)size);
    if (block) {
        ++mock.live_allocations;
    }
    return block;
}

void platform_free(void* block, b8 aligned) {
    (void)aligned;
    if (!block) {
        return;
    }
    ++mock.free_calls;
    --mock.live_allocations;
    free(block);
}

static b8 images_equal(const image_asset* left, const image_asset* right) {
    return left->width == right->width && left->height == right->height &&
           left->pixels == right->pixels;
}

static int expect_load_failure(const char* contents, const char* message) {
    image_asset image = {17U, 19U, (u8*)(uintptr_t)1U};
    const image_asset sentinel = image;

    reset_mock();
    if (check(write_fixture(contents), "fixture creation should succeed")) return 1;
    if (check(!image_asset_load_ppm(fixture_path, &image), message)) return 1;
    if (check(images_equal(&image, &sentinel), "failed load should preserve output")) return 1;
    if (check(mock.live_allocations == 0, "failed load should release pixel allocation")) return 1;
    if (check(remove(fixture_path) == 0, "failed load should close and remove fixture")) return 1;
    return 0;
}

static int expect_memory_load_failure(
    const u8* encoded_data,
    u64 encoded_size,
    const char* message
) {
    image_asset image = {0};
    const image_asset empty = image;

    reset_mock();
    if (check(!image_asset_load_memory(encoded_data, encoded_size, &image), message)) return 1;
    if (check(images_equal(&image, &empty),
              "failed memory load should preserve empty output")) return 1;
    if (check(mock.live_allocations == 0U,
              "failed memory load should not leak platform allocations")) return 1;
    return 0;
}

static int test_memory_png_load(void) {
    static const u8 expected_pixels[] = {
        255U, 0U, 0U, 255U,
        0U, 128U, 255U, 64U
    };
    image_asset image = {0};

    reset_mock();
    if (check(image_asset_load_memory(png_rgba_2x1, sizeof(png_rgba_2x1), &image),
              "memory loader should decode PNG")) return 1;
    if (check(image.width == 2U && image.height == 1U,
              "memory PNG should expose dimensions")) return 1;
    if (check(image.pixels && memcmp(image.pixels, expected_pixels, sizeof(expected_pixels)) == 0,
              "memory PNG should expose exact RGBA8 pixels")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 0U &&
              mock.live_allocations == 1U,
              "memory load should retain one owned allocation")) return 1;

    image_asset_destroy(&image);
    if (check(image.width == 0U && image.height == 0U && !image.pixels,
              "memory image destroy should clear output")) return 1;
    if (check(mock.free_calls == 1U && mock.live_allocations == 0U,
              "memory image destroy should release output")) return 1;
    return 0;
}

static int test_memory_jpeg_load(void) {
    static const u8 expected_pixels[] = {
        42U, 42U, 42U, 255U,
        42U, 42U, 42U, 255U
    };
    image_asset image = {0};

    reset_mock();
    if (check(image_asset_load_memory(jpeg_gray_2x1, sizeof(jpeg_gray_2x1), &image),
              "memory loader should decode JPEG")) return 1;
    if (check(image.width == 2U && image.height == 1U,
              "memory JPEG should expose dimensions")) return 1;
    if (check(image.pixels && memcmp(image.pixels, expected_pixels, sizeof(expected_pixels)) == 0,
              "memory JPEG should expose RGBA8 pixels")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 0U &&
              mock.live_allocations == 1U,
              "memory JPEG should retain one owned allocation")) return 1;

    image_asset_destroy(&image);
    if (check(image.width == 0U && image.height == 0U && !image.pixels,
              "memory JPEG destroy should clear output")) return 1;
    if (check(mock.free_calls == 1U && mock.live_allocations == 0U,
              "memory JPEG destroy should release output")) return 1;
    return 0;
}

static int test_memory_load_failures(void) {
    static const u8 malformed_image[] = {
        0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU,
        0x6EU, 0x6FU, 0x74U
    };
    static const u8 malformed_jpeg[] = {
        0xFFU, 0xD8U, 0xFFU, 0xDBU, 0x00U, 0x01U, 0xFFU, 0xD9U
    };
    image_asset image = {0};
    const image_asset empty = image;

    if (expect_memory_load_failure(malformed_image, sizeof(malformed_image),
                                    "memory loader should reject malformed bytes")) return 1;
    if (expect_memory_load_failure(jpeg_gray_2x1, sizeof(jpeg_gray_2x1) / 2U,
                                   "memory loader should reject truncated JPEG")) return 1;
    if (expect_memory_load_failure(malformed_jpeg, sizeof(malformed_jpeg),
                                   "memory loader should reject malformed JPEG")) return 1;
    if (expect_memory_load_failure(0, sizeof(png_rgba_2x1),
                                   "memory loader should reject null data")) return 1;
    if (expect_memory_load_failure(png_rgba_2x1, 0,
                                   "memory loader should reject empty data")) return 1;
    if (expect_memory_load_failure(png_rgba_2x1, 64ULL * 1024ULL * 1024ULL + 1ULL,
                                   "memory loader should reject oversized data")) return 1;

    reset_mock();
    if (check(!image_asset_load_memory(png_rgba_2x1, sizeof(png_rgba_2x1), 0),
              "memory loader should reject null output")) return 1;
    if (check(mock.allocation_calls == 0U && mock.live_allocations == 0U,
              "null memory output should not allocate")) return 1;

    reset_mock();
    mock.fail_allocation = TRUE;
    if (check(!image_asset_load_memory(png_rgba_2x1, sizeof(png_rgba_2x1), &image),
              "memory loader should report output allocation failure")) return 1;
    if (check(images_equal(&image, &empty),
              "memory allocation failure should preserve empty output")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 0U &&
              mock.live_allocations == 0U,
              "memory allocation failure should not free or leak")) return 1;
    return 0;
}

static int test_generic_png_load(void) {
    static const u8 expected_pixels[] = {
        255U, 0U, 0U, 255U,
        0U, 128U, 255U, 64U
    };
    image_asset image = {0};

    reset_mock();
    if (check(write_binary_fixture(png_rgba_2x1, sizeof(png_rgba_2x1)),
              "PNG fixture creation should succeed")) return 1;
    if (check(image_asset_load(fixture_path, &image), "generic loader should load PNG")) return 1;
    if (check(remove(fixture_path) == 0, "generic load should close PNG fixture")) return 1;
    if (check(image.width == 2U && image.height == 1U,
              "generic PNG should expose dimensions")) return 1;
    if (check(image.pixels && memcmp(image.pixels, expected_pixels, sizeof(expected_pixels)) == 0,
              "generic PNG should expose exact RGBA8 pixels")) return 1;
    if (check(mock.allocation_calls == 2U && mock.free_calls == 1U &&
              mock.live_allocations == 1U,
              "generic load should retain only its platform-owned output")) return 1;

    image_asset_destroy(&image);
    if (check(image.width == 0U && image.height == 0U && !image.pixels,
              "generic image destroy should clear output")) return 1;
    if (check(mock.free_calls == 2U && mock.live_allocations == 0U,
              "generic image destroy should release output")) return 1;
    return 0;
}

static int test_generic_jpeg_load(void) {
    static const u8 expected_pixels[] = {
        42U, 42U, 42U, 255U,
        42U, 42U, 42U, 255U
    };
    image_asset image = {0};

    reset_mock();
    if (check(write_binary_fixture(jpeg_gray_2x1, sizeof(jpeg_gray_2x1)),
              "JPEG fixture creation should succeed")) return 1;
    if (check(image_asset_load(fixture_path, &image), "generic loader should load JPEG")) return 1;
    if (check(remove(fixture_path) == 0, "generic load should close JPEG fixture")) return 1;
    if (check(image.width == 2U && image.height == 1U,
              "generic JPEG should expose dimensions")) return 1;
    if (check(image.pixels && memcmp(image.pixels, expected_pixels, sizeof(expected_pixels)) == 0,
              "generic JPEG should expose RGBA8 pixels")) return 1;
    if (check(mock.allocation_calls == 2U && mock.free_calls == 1U &&
              mock.live_allocations == 1U,
              "generic JPEG should retain only its platform-owned output")) return 1;

    image_asset_destroy(&image);
    if (check(image.width == 0U && image.height == 0U && !image.pixels,
              "generic JPEG destroy should clear output")) return 1;
    if (check(mock.free_calls == 2U && mock.live_allocations == 0U,
              "generic JPEG destroy should release output")) return 1;
    return 0;
}

static int test_generic_malformed_image(void) {
    static const u8 malformed_image[] = {
        0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU,
        0x6EU, 0x6FU, 0x74U, 0x20U, 0x61U, 0x6EU, 0x20U, 0x69U,
        0x6DU, 0x61U, 0x67U, 0x65U
    };
    image_asset image = {0};
    const image_asset empty = image;

    reset_mock();
    if (check(write_binary_fixture(malformed_image, sizeof(malformed_image)),
              "malformed fixture creation should succeed")) return 1;
    if (check(!image_asset_load(fixture_path, &image),
              "generic loader should reject malformed non-image bytes")) return 1;
    if (check(images_equal(&image, &empty),
              "failed generic load should preserve empty output")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 1U &&
              mock.live_allocations == 0U,
              "failed generic load should release its file allocation")) return 1;
    if (check(remove(fixture_path) == 0,
              "failed generic load should close malformed fixture")) return 1;
    return 0;
}

static int test_valid_pixels_and_comments(void) {
    static const u8 expected_pixels[] = {0U, 1U, 2U, 255U, 253U, 254U, 255U, 255U};
    image_asset image = {0};

    reset_mock();
    if (check(write_fixture(
                  "# leading comment\n"
                  "P3 # magic comment\n"
                  "2\t1\n"
                  "# maximum comment\n"
                  "255\n"
                  "0 1 # pixel comment\n"
                  "2 253 254 255 # trailing comment\n"
              ),
              "valid fixture creation should succeed")) return 1;
    if (check(image_asset_load_ppm(fixture_path, &image), "valid P3 image should load")) return 1;
    if (check(image.width == 2U && image.height == 1U, "valid image should expose dimensions")) return 1;
    if (check(image.pixels && memcmp(image.pixels, expected_pixels, sizeof(expected_pixels)) == 0,
              "RGB samples should expand to opaque RGBA8")) return 1;
    if (check(mock.allocation_calls == 1U && mock.live_allocations == 1U,
               "valid load should own one allocation")) return 1;
    if (check(remove(fixture_path) == 0, "successful load should close fixture")) return 1;

    image_asset_destroy(&image);
    if (check(image.width == 0U && image.height == 0U && !image.pixels,
              "destroy should clear image")) return 1;
    if (check(mock.free_calls == 1U && mock.live_allocations == 0U,
               "destroy should release owned pixels")) return 1;
    image_asset_destroy(&image);
    if (check(mock.free_calls == 1U, "destroy should tolerate an empty image")) return 1;
    image_asset_destroy(0);
    return 0;
}

static int test_invalid_headers_and_truncation(void) {
    if (expect_load_failure("P6 1 1 255 0 0 0\n", "non-P3 magic should fail")) return 1;
    if (expect_load_failure("P3 1 1 254 0 0 0\n", "maximum other than 255 should fail")) return 1;
    if (expect_load_failure("P3 1 1 255 10 20\n", "missing RGB sample should fail")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 1U,
              "truncated image should unwind its pixel allocation")) return 1;
    return 0;
}

static int test_bad_dimensions_and_samples(void) {
    if (expect_load_failure("P3 0 1 255\n", "zero dimension should fail")) return 1;
    if (expect_load_failure("P3 -1 1 255\n", "signed dimension should fail")) return 1;
    if (expect_load_failure("P3 4294967296 1 255\n", "dimension beyond u32 should fail")) return 1;
    if (expect_load_failure("P3 16385 1 255\n", "dimension above asset limit should fail")) return 1;
    if (expect_load_failure(
            "P3 4294967295 4294967295 255\n",
            "RGBA byte size overflow should fail"
        )) return 1;
    if (expect_load_failure("P3 1 1 255 0 1 256\n", "sample above 255 should fail")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 1U,
              "bad sample should unwind its pixel allocation")) return 1;
    if (expect_load_failure("P3 1 1 255 0 -1 2\n", "signed sample should fail")) return 1;
    return 0;
}

static int test_output_preservation_and_cleanup(void) {
    image_asset image = {23U, 29U, (u8*)(uintptr_t)1U};
    const image_asset sentinel = image;

    reset_mock();
    mock.fail_allocation = TRUE;
    if (check(write_fixture("P3 1 1 255 0 0 0\n"), "allocation fixture creation should succeed")) return 1;
    if (check(!image_asset_load_ppm(fixture_path, &image), "allocation failure should fail load")) return 1;
    if (check(images_equal(&image, &sentinel), "allocation failure should preserve output")) return 1;
    if (check(mock.allocation_calls == 1U && mock.free_calls == 0U && mock.live_allocations == 0U,
              "allocation failure should not free or leak")) return 1;
    if (check(remove(fixture_path) == 0, "allocation failure should close fixture")) return 1;

    if (check(!image_asset_load_ppm(0, &image), "null path should fail")) return 1;
    if (check(!image_asset_load_ppm("missing_image_asset_fixture.ppm", &image),
              "missing file should fail")) return 1;
    if (check(!image_asset_load_ppm(fixture_path, 0), "null output should fail")) return 1;
    if (check(images_equal(&image, &sentinel), "argument failures should preserve output")) return 1;
    return 0;
}

static int test_deployed_asset(void) {
    image_asset image = {0};

    reset_mock();
    char* executable_directory = platform_get_executable_directory();
    if (check(executable_directory != 0, "executable directory should resolve")) return 1;
    char* asset_path = platform_path_join(executable_directory, "assets/textures/checker.png");
    if (check(asset_path != 0, "deployed asset path allocation should succeed")) return 1;
    platform_free(executable_directory, FALSE);

    if (check(image_asset_load(asset_path, &image),
              "deployed checker asset should load relative to executable")) return 1;
    if (check(image.width == 8U && image.height == 8U,
              "deployed checker asset should have expected dimensions")) return 1;
    image_asset_destroy(&image);
    platform_free(asset_path, FALSE);
    if (check(mock.live_allocations == 0U, "deployed asset test should release allocations")) return 1;
    return 0;
}

int main(void) {
    int path_length = snprintf(
        fixture_path,
        sizeof(fixture_path),
        "image_asset_test_fixture_%lu.ppm",
        test_process_id()
    );
    if (check(path_length > 0 && (size_t)path_length < sizeof(fixture_path),
              "fixture path creation should succeed")) return 1;
    if (test_memory_load_failures()) return 1;
    if (test_memory_png_load()) return 1;
    if (test_memory_jpeg_load()) return 1;
    if (test_generic_png_load()) return 1;
    if (test_generic_jpeg_load()) return 1;
    if (test_generic_malformed_image()) return 1;
    if (test_valid_pixels_and_comments()) return 1;
    if (test_invalid_headers_and_truncation()) return 1;
    if (test_bad_dimensions_and_samples()) return 1;
    if (test_output_preservation_and_cleanup()) return 1;
    if (test_deployed_asset()) return 1;
    return 0;
}
