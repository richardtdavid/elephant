#include "platform/platform.h"

#if EPHPLATFORM_WINDOWS

#include "core/logger.h"

#include <Windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct internal_state {
    HINSTANCE instance;
    HWND window;
    u32 width;
    u32 height;
    b8 quit_requested;
    b8 shutting_down;
} internal_state;

static const char* window_class_name = "elephant_window_class";
static f64 clock_frequency;

static LRESULT CALLBACK win32_process_message(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
    internal_state* state = (internal_state*)GetWindowLongPtrA(window, GWLP_USERDATA);

    if (message == WM_NCCREATE) {
        CREATESTRUCTA* create = (CREATESTRUCTA*)l_param;
        state = (internal_state*)create->lpCreateParams;
        SetWindowLongPtrA(window, GWLP_USERDATA, (LONG_PTR)state);
        state->window = window;
    }

    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_CLOSE:
            if (state) {
                state->quit_requested = TRUE;
            }
            return 0;
        case WM_DESTROY:
            if (state) {
                state->window = 0;
                state->quit_requested = TRUE;
            }
            if (!state || !state->shutting_down) {
                PostQuitMessage(0);
            }
            return 0;
        case WM_SIZE:
            if (state) {
                state->width = LOWORD(l_param);
                state->height = HIWORD(l_param);
            }
            return 0;
        default:
            break;
    }

    (void)w_param;
    return DefWindowProcA(window, message, w_param, l_param);
}

b8 platform_startup(
    platform_state* plat_state,
    const char* application_name,
    i32 x,
    i32 y,
    u32 width,
    u32 height
) {
    if (!plat_state || !application_name || width == 0 || height == 0 ||
        width > INT32_MAX || height > INT32_MAX) {
        return FALSE;
    }

    internal_state* state = (internal_state*)calloc(1, sizeof(internal_state));
    if (!state) {
        EPHFATAL("Could not allocate Win32 platform state.");
        return FALSE;
    }
    plat_state->internal_state = state;
    state->instance = GetModuleHandleA(0);
    state->width = (u32)width;
    state->height = (u32)height;

    WNDCLASSA window_class;
    memset(&window_class, 0, sizeof(window_class));
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = win32_process_message;
    window_class.hInstance = state->instance;
    window_class.hIcon = LoadIconA(0, IDI_APPLICATION);
    window_class.hCursor = LoadCursorA(0, IDC_ARROW);
    window_class.lpszClassName = window_class_name;

    if (!RegisterClassA(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        EPHFATAL("Window class registration failed: %lu", GetLastError());
        free(state);
        plat_state->internal_state = 0;
        return FALSE;
    }

    DWORD window_style = WS_OVERLAPPEDWINDOW;
    DWORD window_ex_style = WS_EX_APPWINDOW;
    RECT border_rect = {0, 0, (LONG)width, (LONG)height};
    if (!AdjustWindowRectEx(&border_rect, window_style, FALSE, window_ex_style)) {
        EPHFATAL("Could not calculate Win32 window size.");
        UnregisterClassA(window_class_name, state->instance);
        free(state);
        plat_state->internal_state = 0;
        return FALSE;
    }

    state->window = CreateWindowExA(
        window_ex_style,
        window_class_name,
        application_name,
        window_style,
        x + border_rect.left,
        y + border_rect.top,
        border_rect.right - border_rect.left,
        border_rect.bottom - border_rect.top,
        0,
        0,
        state->instance,
        state
    );
    if (!state->window) {
        EPHFATAL("Window creation failed: %lu", GetLastError());
        UnregisterClassA(window_class_name, state->instance);
        free(state);
        plat_state->internal_state = 0;
        return FALSE;
    }

    ShowWindow(state->window, SW_SHOW);
    UpdateWindow(state->window);

    LARGE_INTEGER frequency;
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart == 0) {
        EPHFATAL("High-resolution timer is unavailable.");
        platform_shutdown(plat_state);
        return FALSE;
    }
    clock_frequency = 1.0 / (f64)frequency.QuadPart;
    return TRUE;
}

void platform_shutdown(platform_state* plat_state) {
    if (!plat_state || !plat_state->internal_state) {
        return;
    }

    internal_state* state = (internal_state*)plat_state->internal_state;
    if (state->window) {
        state->shutting_down = TRUE;
        DestroyWindow(state->window);
    }
    UnregisterClassA(window_class_name, state->instance);
    free(state);
    plat_state->internal_state = 0;
}

platform_message_result platform_pump_messages(platform_state* plat_state) {
    if (!plat_state || !plat_state->internal_state) {
        return PLATFORM_MESSAGE_ERROR;
    }

    internal_state* state = (internal_state*)plat_state->internal_state;
    MSG message;
    while (PeekMessageA(&message, 0, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            state->quit_requested = TRUE;
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    return state->quit_requested ? PLATFORM_MESSAGE_QUIT : PLATFORM_MESSAGE_CONTINUE;
}

b8 platform_get_window_size(platform_state* plat_state, u32* width, u32* height) {
    if (!plat_state || !plat_state->internal_state || !width || !height) {
        return FALSE;
    }
    internal_state* state = (internal_state*)plat_state->internal_state;
    *width = state->width;
    *height = state->height;
    return TRUE;
}

const char* platform_get_vulkan_surface_extension(void) {
    return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
}

b8 platform_create_vulkan_surface(
    platform_state* plat_state,
    VkInstance instance,
    const VkAllocationCallbacks* allocator,
    VkSurfaceKHR* surface
) {
    if (!plat_state || !plat_state->internal_state || !surface) {
        return FALSE;
    }
    internal_state* state = (internal_state*)plat_state->internal_state;
    VkWin32SurfaceCreateInfoKHR create_info = {
        .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
        .hinstance = state->instance,
        .hwnd = state->window
    };
    VkSurfaceKHR created_surface = VK_NULL_HANDLE;
    if (vkCreateWin32SurfaceKHR(instance, &create_info, allocator, &created_surface) != VK_SUCCESS) {
        *surface = VK_NULL_HANDLE;
        return FALSE;
    }
    *surface = created_surface;
    return TRUE;
}

void* platform_allocate(u64 size, b8 aligned) {
    (void)aligned;
    return malloc((size_t)size);
}

void platform_free(void* block, b8 aligned) {
    (void)aligned;
    free(block);
}

void* platform_zero_memory(void* block, u64 size) {
    return memset(block, 0, (size_t)size);
}

void* platform_copy_memory(void* dest, const void* source, u64 size) {
    return memcpy(dest, source, (size_t)size);
}

void* platform_set_memory(void* dest, i32 value, u64 size) {
    return memset(dest, value, (size_t)size);
}

static void console_write(HANDLE handle, const char* message, u8 colour) {
    static const WORD levels[6] = {64, 12, 14, 10, 9, 8};
    u8 safe_colour = colour < 6 ? colour : 3;
    DWORD written = 0;
    SetConsoleTextAttribute(handle, levels[safe_colour]);
    WriteFile(handle, message, (DWORD)strlen(message), &written, 0);
    SetConsoleTextAttribute(handle, 7);
    OutputDebugStringA(message);
}

void platform_console_write(const char* message, u8 colour) {
    console_write(GetStdHandle(STD_OUTPUT_HANDLE), message, colour);
}

void platform_console_write_error(const char* message, u8 colour) {
    console_write(GetStdHandle(STD_ERROR_HANDLE), message, colour);
}

f64 platform_get_absolute_time(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (f64)now.QuadPart * clock_frequency;
}

void platform_sleep(u64 ms) {
    Sleep((DWORD)ms);
}

#endif
