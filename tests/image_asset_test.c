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

static b8 write_fixture(const char* contents) {
    FILE* file = open_fixture("wb");
    int write_result;
    int close_result;

    if (!file) {
        return FALSE;
    }
    write_result = fputs(contents, file);
    close_result = fclose(file);
    return write_result >= 0 && close_result == 0;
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
    char* asset_path = platform_path_join(executable_directory, "assets/textures/checker.ppm");
    if (check(asset_path != 0, "deployed asset path allocation should succeed")) return 1;
    platform_free(executable_directory, FALSE);

    if (check(image_asset_load_ppm(asset_path, &image),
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
    if (test_valid_pixels_and_comments()) return 1;
    if (test_invalid_headers_and_truncation()) return 1;
    if (test_bad_dimensions_and_samples()) return 1;
    if (test_output_preservation_and_cleanup()) return 1;
    if (test_deployed_asset()) return 1;
    return 0;
}
