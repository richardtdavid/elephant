#include "platform/platform.h"

#if EPHPLATFORM_WINDOWS

#include "core/input.h"
#include "core/logger.h"

#include <Windows.h>
#include <windowsx.h>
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
    u8 mouse_button_mask;
    i32 mouse_wheel_remainder;
} internal_state;

static const char* window_class_name = "elephant_window_class";
static f64 clock_frequency;

static b8 win32_is_altgr_control(WPARAM w_param, LPARAM l_param) {
    if (w_param != VK_CONTROL || ((UINT_PTR)l_param & ((UINT_PTR)1U << 24U)) != 0) {
        return FALSE;
    }

    MSG next_message;
    if (!PeekMessageA(&next_message, 0, 0, 0, PM_NOREMOVE)) {
        return FALSE;
    }
    b8 is_alt_message = next_message.message == WM_SYSKEYDOWN ||
                        next_message.message == WM_SYSKEYUP;
    b8 is_extended = ((UINT_PTR)next_message.lParam & ((UINT_PTR)1U << 24U)) != 0;
    return is_alt_message && next_message.wParam == VK_MENU && is_extended &&
           next_message.time == (DWORD)GetMessageTime();
}

static key_code win32_translate_key(WPARAM w_param, LPARAM l_param) {
    UINT virtual_key = (UINT)w_param;
    if (virtual_key >= 'A' && virtual_key <= 'Z') {
        return (key_code)(KEY_A + virtual_key - 'A');
    }
    if (virtual_key >= '0' && virtual_key <= '9') {
        return (key_code)(KEY_0 + virtual_key - '0');
    }

    switch (virtual_key) {
        case VK_ESCAPE:
            return KEY_ESCAPE;
        case VK_SPACE:
            return KEY_SPACE;
        case VK_RETURN:
            return KEY_ENTER;
        case VK_TAB:
            return KEY_TAB;
        case VK_BACK:
            return KEY_BACKSPACE;
        case VK_LEFT:
            return KEY_LEFT;
        case VK_RIGHT:
            return KEY_RIGHT;
        case VK_UP:
            return KEY_UP;
        case VK_DOWN:
            return KEY_DOWN;
        case VK_LSHIFT:
            return KEY_LEFT_SHIFT;
        case VK_RSHIFT:
            return KEY_RIGHT_SHIFT;
        case VK_LCONTROL:
            return KEY_LEFT_CONTROL;
        case VK_RCONTROL:
            return KEY_RIGHT_CONTROL;
        case VK_LMENU:
            return KEY_LEFT_ALT;
        case VK_RMENU:
            return KEY_RIGHT_ALT;
        case VK_SHIFT: {
            UINT scan_code = (UINT)(((UINT_PTR)l_param >> 16U) & 0xffU);
            UINT right_shift_scan_code = MapVirtualKeyA(VK_RSHIFT, MAPVK_VK_TO_VSC);
            return scan_code == right_shift_scan_code ? KEY_RIGHT_SHIFT : KEY_LEFT_SHIFT;
        }
        case VK_CONTROL:
            return ((UINT_PTR)l_param & ((UINT_PTR)1U << 24U)) != 0 ?
                       KEY_RIGHT_CONTROL : KEY_LEFT_CONTROL;
        case VK_MENU:
            return ((UINT_PTR)l_param & ((UINT_PTR)1U << 24U)) != 0 ?
                       KEY_RIGHT_ALT : KEY_LEFT_ALT;
        default:
            return KEY_UNKNOWN;
    }
}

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
        case WM_KEYDOWN:
        case WM_KEYUP: {
            if (!win32_is_altgr_control(w_param, l_param)) {
                key_code key = win32_translate_key(w_param, l_param);
                input_process_key(key, message == WM_KEYDOWN ? TRUE : FALSE);
            }
            return 0;
        }
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP: {
            key_code key = win32_translate_key(w_param, l_param);
            input_process_key(key, message == WM_SYSKEYDOWN ? TRUE : FALSE);
        } break;
        case WM_MOUSEMOVE:
            input_process_mouse_move(GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param));
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            input_process_mouse_move(GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param));
            if (message == WM_LBUTTONDOWN) {
                state->mouse_button_mask |= 1U;
                SetCapture(window);
            } else {
                state->mouse_button_mask &= 0xfeU;
            }
            input_process_mouse_button(
                MOUSE_BUTTON_LEFT,
                message == WM_LBUTTONDOWN ? TRUE : FALSE
            );
            if (state->mouse_button_mask == 0) {
                ReleaseCapture();
            }
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            input_process_mouse_move(GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param));
            if (message == WM_RBUTTONDOWN) {
                state->mouse_button_mask |= 2U;
                SetCapture(window);
            } else {
                state->mouse_button_mask &= 0xfdU;
            }
            input_process_mouse_button(
                MOUSE_BUTTON_RIGHT,
                message == WM_RBUTTONDOWN ? TRUE : FALSE
            );
            if (state->mouse_button_mask == 0) {
                ReleaseCapture();
            }
            return 0;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
            input_process_mouse_move(GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param));
            if (message == WM_MBUTTONDOWN) {
                state->mouse_button_mask |= 4U;
                SetCapture(window);
            } else {
                state->mouse_button_mask &= 0xfbU;
            }
            input_process_mouse_button(
                MOUSE_BUTTON_MIDDLE,
                message == WM_MBUTTONDOWN ? TRUE : FALSE
            );
            if (state->mouse_button_mask == 0) {
                ReleaseCapture();
            }
            return 0;
        case WM_MOUSEWHEEL: {
            state->mouse_wheel_remainder += (i32)GET_WHEEL_DELTA_WPARAM(w_param);
            i32 wheel_steps = state->mouse_wheel_remainder / WHEEL_DELTA;
            state->mouse_wheel_remainder %= WHEEL_DELTA;
            if (wheel_steps != 0) {
                input_process_mouse_wheel(wheel_steps);
            }
        }
            return 0;
        case WM_CAPTURECHANGED:
            state->mouse_button_mask = 0;
            input_process_mouse_button(MOUSE_BUTTON_LEFT, FALSE);
            input_process_mouse_button(MOUSE_BUTTON_RIGHT, FALSE);
            input_process_mouse_button(MOUSE_BUTTON_MIDDLE, FALSE);
            return 0;
        case WM_SETFOCUS:
            input_process_focus(TRUE);
            return 0;
        case WM_KILLFOCUS:
            state->mouse_button_mask = 0;
            state->mouse_wheel_remainder = 0;
            input_process_focus(FALSE);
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
    window_class.style = 0;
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
