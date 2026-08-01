#pragma once
#include "defines.h"
#include <vulkan/vulkan.h>

typedef struct platform_state {
    void* internal_state;
} platform_state;

typedef enum platform_message_result {
    PLATFORM_MESSAGE_ERROR = -1,
    PLATFORM_MESSAGE_QUIT = 0,
    PLATFORM_MESSAGE_CONTINUE = 1
} platform_message_result;

b8 platform_startup(
    platform_state* plat_state,
    const char* application_name,
    i32 x,
    i32 y,
    u32 width,
    u32 height
);

void platform_shutdown(platform_state* plat_state);
platform_message_result platform_pump_messages(platform_state* plat_state);
b8 platform_get_window_size(platform_state* plat_state, u32* width, u32* height);
char* platform_get_executable_directory(void);
char* platform_path_join(const char* directory, const char* relative_path);

const char* platform_get_vulkan_surface_extension(void);
b8 platform_create_vulkan_surface(
    platform_state* plat_state,
    VkInstance instance,
    const VkAllocationCallbacks* allocator,
    VkSurfaceKHR* surface
);

void* platform_allocate(u64 size, b8 aligned);
void platform_free(void* block, b8 aligned);
void* platform_zero_memory(void* block, u64 size);
void* platform_copy_memory(void* dest, const void* source, u64 size);
void* platform_set_memory(void* dest, i32 value, u64 size);

void platform_console_write(const char* message, u8 colour);
void platform_console_write_error(const char* message, u8 colour);

f64 platform_get_absolute_time(void);

// Blocks the main thread
// Should only be used for giving time back to the OS for unused update power.
void platform_sleep(u64 ms);
