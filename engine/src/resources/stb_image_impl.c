#include "resources/stb_image_bridge.h"

#include <stdint.h>
#include <stdlib.h>

#define STBI_MALLOC(size) stb_image_malloc(size)
#define STBI_REALLOC_SIZED(block, old_size, new_size) \
    stb_image_realloc_sized(block, old_size, new_size)
#define STBI_FREE(block) stb_image_free(block)

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 16384

typedef union stb_image_allocation_header {
    size_t size;
    void* pointer_alignment;
    long double scalar_alignment;
} stb_image_allocation_header;

typedef struct stb_image_budget_state {
    size_t budget;
    size_t live_bytes;
    int active;
} stb_image_budget_state;

#if defined(_MSC_VER)
static __declspec(thread) stb_image_budget_state stb_image_budget;
#else
static _Thread_local stb_image_budget_state stb_image_budget;
#endif

int stb_image_budget_begin(size_t budget) {
    if (stb_image_budget.active) {
        return 0;
    }
    stb_image_budget.budget = budget;
    stb_image_budget.live_bytes = 0U;
    stb_image_budget.active = 1;
    return 1;
}

int stb_image_budget_end(void) {
    if (!stb_image_budget.active) {
        return 0;
    }
    int clean = stb_image_budget.live_bytes == 0U;
    stb_image_budget.budget = 0U;
    stb_image_budget.live_bytes = 0U;
    stb_image_budget.active = 0;
    return clean;
}

static void* stb_image_malloc(size_t size) {
    stb_image_allocation_header* header;

    if (!stb_image_budget.active || stb_image_budget.live_bytes > stb_image_budget.budget ||
        size > stb_image_budget.budget - stb_image_budget.live_bytes ||
        size > SIZE_MAX - sizeof(*header)) {
        return 0;
    }
    header = malloc(sizeof(*header) + size);
    if (!header) {
        return 0;
    }
    header->size = size;
    stb_image_budget.live_bytes += size;
    return header + 1;
}

static void* stb_image_realloc_sized(void* block, size_t old_size, size_t new_size) {
    stb_image_allocation_header* old_header;
    stb_image_allocation_header* new_header;
    size_t old_tracked_size;
    size_t other_live_bytes;

    (void)old_size;
    if (!block) {
        return stb_image_malloc(new_size);
    }
    if (!stb_image_budget.active || new_size > SIZE_MAX - sizeof(*new_header)) {
        return 0;
    }

    old_header = (stb_image_allocation_header*)block - 1;
    old_tracked_size = old_header->size;
    if (old_tracked_size > stb_image_budget.live_bytes) {
        return 0;
    }
    other_live_bytes = stb_image_budget.live_bytes - old_tracked_size;
    if (other_live_bytes > stb_image_budget.budget ||
        new_size > stb_image_budget.budget - other_live_bytes) {
        return 0;
    }

    new_header = realloc(old_header, sizeof(*new_header) + new_size);
    if (!new_header) {
        return 0;
    }
    new_header->size = new_size;
    stb_image_budget.live_bytes = other_live_bytes + new_size;
    return new_header + 1;
}

static void stb_image_free(void* block) {
    stb_image_allocation_header* header;

    if (!block) {
        return;
    }
    header = (stb_image_allocation_header*)block - 1;
    if (stb_image_budget.active && header->size <= stb_image_budget.live_bytes) {
        stb_image_budget.live_bytes -= header->size;
    }
    free(header);
}

#define STB_IMAGE_IMPLEMENTATION

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wconversion"
#pragma clang diagnostic ignored "-Wsign-conversion"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#endif

#include "stb_image.h"

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
