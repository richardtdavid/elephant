#include "platform/platform.h"

#if EPHPLATFORM_LINUX

#include "core/input.h"
#include "core/logger.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xcb/xcb.h>

typedef struct internal_state {
    xcb_connection_t* connection;
    xcb_window_t window;
    xcb_screen_t* screen;
    xcb_atom_t wm_protocols;
    xcb_atom_t wm_delete_window;
    xcb_get_keyboard_mapping_reply_t* keyboard_mapping;
    xcb_keycode_t keyboard_min_keycode;
    u16 keyboard_keycode_count;
    u32 width;
    u32 height;
    b8 mapped;
} internal_state;

enum {
    X11_KEYSYM_BACKSPACE = 0xff08,
    X11_KEYSYM_TAB = 0xff09,
    X11_KEYSYM_RETURN = 0xff0d,
    X11_KEYSYM_ESCAPE = 0xff1b,
    X11_KEYSYM_LEFT = 0xff51,
    X11_KEYSYM_UP = 0xff52,
    X11_KEYSYM_RIGHT = 0xff53,
    X11_KEYSYM_DOWN = 0xff54,
    X11_KEYSYM_SHIFT_LEFT = 0xffe1,
    X11_KEYSYM_SHIFT_RIGHT = 0xffe2,
    X11_KEYSYM_CONTROL_LEFT = 0xffe3,
    X11_KEYSYM_CONTROL_RIGHT = 0xffe4,
    X11_KEYSYM_ALT_LEFT = 0xffe9,
    X11_KEYSYM_ALT_RIGHT = 0xffea
};

static b8 refresh_keyboard_mapping(internal_state* state) {
    const xcb_setup_t* setup = xcb_get_setup(state->connection);
    u16 keycode_count = (u16)(
        (u16)setup->max_keycode - (u16)setup->min_keycode + 1U
    );
    xcb_get_keyboard_mapping_cookie_t cookie = xcb_get_keyboard_mapping(
        state->connection,
        setup->min_keycode,
        (u8)keycode_count
    );
    xcb_generic_error_t* error = 0;
    xcb_get_keyboard_mapping_reply_t* mapping = xcb_get_keyboard_mapping_reply(
        state->connection,
        cookie,
        &error
    );
    if (!mapping) {
        if (error) {
            EPHERROR("XCB keyboard mapping request failed with code %u.", error->error_code);
            free(error);
        } else {
            EPHERROR("XCB keyboard mapping request returned no reply.");
        }
        return FALSE;
    }
    free(error);
    u32 expected_keysym_count =
        (u32)keycode_count * (u32)mapping->keysyms_per_keycode;
    i32 actual_keysym_count = xcb_get_keyboard_mapping_keysyms_length(mapping);
    if (mapping->keysyms_per_keycode == 0 || actual_keysym_count < 0 ||
        (u32)actual_keysym_count < expected_keysym_count) {
        EPHERROR("XCB keyboard mapping reply is truncated.");
        free(mapping);
        return FALSE;
    }

    b8 replaced_existing_mapping = state->keyboard_mapping != 0;
    free(state->keyboard_mapping);
    state->keyboard_mapping = mapping;
    state->keyboard_min_keycode = setup->min_keycode;
    state->keyboard_keycode_count = keycode_count;
    if (replaced_existing_mapping) {
        input_process_keyboard_reset();
    }
    return TRUE;
}

static key_code linux_translate_keysym(xcb_keysym_t keysym) {
    if (keysym >= 'A' && keysym <= 'Z') {
        return (key_code)(KEY_A + keysym - 'A');
    }
    if (keysym >= 'a' && keysym <= 'z') {
        return (key_code)(KEY_A + keysym - 'a');
    }
    if (keysym >= '0' && keysym <= '9') {
        return (key_code)(KEY_0 + keysym - '0');
    }

    switch (keysym) {
        case X11_KEYSYM_ESCAPE:
            return KEY_ESCAPE;
        case ' ':
            return KEY_SPACE;
        case X11_KEYSYM_RETURN:
            return KEY_ENTER;
        case X11_KEYSYM_TAB:
            return KEY_TAB;
        case X11_KEYSYM_BACKSPACE:
            return KEY_BACKSPACE;
        case X11_KEYSYM_LEFT:
            return KEY_LEFT;
        case X11_KEYSYM_RIGHT:
            return KEY_RIGHT;
        case X11_KEYSYM_UP:
            return KEY_UP;
        case X11_KEYSYM_DOWN:
            return KEY_DOWN;
        case X11_KEYSYM_SHIFT_LEFT:
            return KEY_LEFT_SHIFT;
        case X11_KEYSYM_SHIFT_RIGHT:
            return KEY_RIGHT_SHIFT;
        case X11_KEYSYM_CONTROL_LEFT:
            return KEY_LEFT_CONTROL;
        case X11_KEYSYM_CONTROL_RIGHT:
            return KEY_RIGHT_CONTROL;
        case X11_KEYSYM_ALT_LEFT:
            return KEY_LEFT_ALT;
        case X11_KEYSYM_ALT_RIGHT:
            return KEY_RIGHT_ALT;
        default:
            return KEY_UNKNOWN;
    }
}

static key_code linux_translate_key(const internal_state* state, xcb_keycode_t keycode) {
    if (!state->keyboard_mapping || keycode < state->keyboard_min_keycode) {
        return KEY_UNKNOWN;
    }

    u16 keycode_index = (u16)keycode - (u16)state->keyboard_min_keycode;
    if (keycode_index >= state->keyboard_keycode_count ||
        state->keyboard_mapping->keysyms_per_keycode == 0) {
        return KEY_UNKNOWN;
    }

    xcb_keysym_t* keysyms = xcb_get_keyboard_mapping_keysyms(state->keyboard_mapping);
    u32 base_index = (u32)keycode_index * state->keyboard_mapping->keysyms_per_keycode;
    for (u8 column = 0; column < state->keyboard_mapping->keysyms_per_keycode; ++column) {
        key_code key = linux_translate_keysym(keysyms[base_index + column]);
        if (key != KEY_UNKNOWN) {
            return key;
        }
    }
    return KEY_UNKNOWN;
}

static b8 intern_atom(internal_state* state, const char* name, xcb_atom_t* atom) {
    xcb_intern_atom_cookie_t cookie = xcb_intern_atom(
        state->connection,
        FALSE,
        (u16)strlen(name),
        name
    );
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(state->connection, cookie, 0);
    if (!reply) {
        return FALSE;
    }
    *atom = reply->atom;
    free(reply);
    return TRUE;
}

static b8 request_succeeded(
    internal_state* state,
    xcb_void_cookie_t cookie,
    const char* operation
) {
    xcb_generic_error_t* error = xcb_request_check(state->connection, cookie);
    if (!error) {
        return TRUE;
    }
    EPHERROR("XCB %s failed with code %u.", operation, error->error_code);
    free(error);
    return FALSE;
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
        x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX ||
        width > UINT16_MAX || height > UINT16_MAX) {
        return FALSE;
    }

    internal_state* state = (internal_state*)calloc(1, sizeof(internal_state));
    if (!state) {
        EPHFATAL("Could not allocate XCB platform state.");
        return FALSE;
    }
    plat_state->internal_state = state;
    state->width = (u32)width;
    state->height = (u32)height;

    i32 screen_number = 0;
    state->connection = xcb_connect(0, &screen_number);
    if (!state->connection || xcb_connection_has_error(state->connection)) {
        EPHFATAL("Failed to connect to X server through XCB.");
        platform_shutdown(plat_state);
        return FALSE;
    }

    const xcb_setup_t* setup = xcb_get_setup(state->connection);
    xcb_screen_iterator_t screen_iterator = xcb_setup_roots_iterator(setup);
    for (i32 index = 0; index < screen_number; ++index) {
        xcb_screen_next(&screen_iterator);
    }
    state->screen = screen_iterator.data;
    if (!state->screen) {
        EPHFATAL("Could not select an XCB screen.");
        platform_shutdown(plat_state);
        return FALSE;
    }

    if (!refresh_keyboard_mapping(state)) {
        EPHFATAL("Could not load XCB keyboard mapping.");
        platform_shutdown(plat_state);
        return FALSE;
    }

    state->window = xcb_generate_id(state->connection);
    u32 value_mask = XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK;
    u32 event_mask = XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                      XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE |
                      XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_STRUCTURE_NOTIFY |
                      XCB_EVENT_MASK_FOCUS_CHANGE;
    u32 values[] = {state->screen->black_pixel, event_mask};
    xcb_void_cookie_t create_cookie = xcb_create_window_checked(
        state->connection,
        XCB_COPY_FROM_PARENT,
        state->window,
        state->screen->root,
        (i16)x,
        (i16)y,
        (u16)width,
        (u16)height,
        0,
        XCB_WINDOW_CLASS_INPUT_OUTPUT,
        state->screen->root_visual,
        value_mask,
        values
    );
    xcb_generic_error_t* create_error = xcb_request_check(state->connection, create_cookie);
    if (create_error) {
        EPHFATAL("XCB window creation failed with code %u.", create_error->error_code);
        free(create_error);
        platform_shutdown(plat_state);
        return FALSE;
    }

    xcb_void_cookie_t title_cookie = xcb_change_property_checked(
        state->connection,
        XCB_PROP_MODE_REPLACE,
        state->window,
        XCB_ATOM_WM_NAME,
        XCB_ATOM_STRING,
        8,
        (u32)strlen(application_name),
        application_name
    );
    if (!request_succeeded(state, title_cookie, "window title update")) {
        platform_shutdown(plat_state);
        return FALSE;
    }

    if (!intern_atom(state, "WM_PROTOCOLS", &state->wm_protocols) ||
        !intern_atom(state, "WM_DELETE_WINDOW", &state->wm_delete_window)) {
        EPHFATAL("Could not configure XCB close protocol.");
        platform_shutdown(plat_state);
        return FALSE;
    }

    xcb_void_cookie_t protocol_cookie = xcb_change_property_checked(
        state->connection,
        XCB_PROP_MODE_REPLACE,
        state->window,
        state->wm_protocols,
        XCB_ATOM_ATOM,
        32,
        1,
        &state->wm_delete_window
    );
    if (!request_succeeded(state, protocol_cookie, "close protocol update")) {
        platform_shutdown(plat_state);
        return FALSE;
    }

    xcb_void_cookie_t map_cookie = xcb_map_window_checked(state->connection, state->window);
    if (!request_succeeded(state, map_cookie, "window mapping")) {
        platform_shutdown(plat_state);
        return FALSE;
    }
    state->mapped = TRUE;
    if (xcb_flush(state->connection) <= 0) {
        EPHFATAL("Could not flush XCB window creation commands.");
        platform_shutdown(plat_state);
        return FALSE;
    }
    return TRUE;
}

void platform_shutdown(platform_state* plat_state) {
    if (!plat_state || !plat_state->internal_state) {
        return;
    }
    internal_state* state = (internal_state*)plat_state->internal_state;
    free(state->keyboard_mapping);
    if (state->connection) {
        if (state->window) {
            xcb_destroy_window(state->connection, state->window);
            xcb_flush(state->connection);
        }
        xcb_disconnect(state->connection);
    }
    free(state);
    plat_state->internal_state = 0;
}

platform_message_result platform_pump_messages(platform_state* plat_state) {
    if (!plat_state || !plat_state->internal_state) {
        return PLATFORM_MESSAGE_ERROR;
    }
    internal_state* state = (internal_state*)plat_state->internal_state;
    xcb_generic_event_t* event = 0;
    xcb_generic_event_t* pending_event = 0;
    b8 quit_requested = FALSE;

    while ((event = pending_event ? pending_event : xcb_poll_for_event(state->connection)) != 0) {
        pending_event = 0;
        u8 event_type = event->response_type & 0x7f;
        switch (event_type) {
            case XCB_KEY_PRESS:
            case XCB_KEY_RELEASE: {
                xcb_key_press_event_t* key_event = (xcb_key_press_event_t*)event;
                if (event_type == XCB_KEY_RELEASE) {
                    pending_event = xcb_poll_for_queued_event(state->connection);
                    if (pending_event) {
                        u8 pending_type = pending_event->response_type & 0x7f;
                        xcb_key_press_event_t* pending_key = (xcb_key_press_event_t*)pending_event;
                        if (pending_type == XCB_KEY_PRESS &&
                            pending_key->detail == key_event->detail &&
                            pending_key->time == key_event->time) {
                            free(pending_event);
                            pending_event = 0;
                            break;
                        }
                    }
                }
                input_process_key(
                    linux_translate_key(state, key_event->detail),
                    event_type == XCB_KEY_PRESS ? TRUE : FALSE
                );
            } break;
            case XCB_BUTTON_PRESS:
            case XCB_BUTTON_RELEASE: {
                xcb_button_press_event_t* button_event = (xcb_button_press_event_t*)event;
                b8 pressed = event_type == XCB_BUTTON_PRESS ? TRUE : FALSE;
                input_process_mouse_move(button_event->event_x, button_event->event_y);
                switch (button_event->detail) {
                    case 1:
                        input_process_mouse_button(MOUSE_BUTTON_LEFT, pressed);
                        break;
                    case 2:
                        input_process_mouse_button(MOUSE_BUTTON_MIDDLE, pressed);
                        break;
                    case 3:
                        input_process_mouse_button(MOUSE_BUTTON_RIGHT, pressed);
                        break;
                    case 4:
                        if (pressed) {
                            input_process_mouse_wheel(1);
                        }
                        break;
                    case 5:
                        if (pressed) {
                            input_process_mouse_wheel(-1);
                        }
                        break;
                    default:
                        break;
                }
            } break;
            case XCB_MOTION_NOTIFY: {
                xcb_motion_notify_event_t* motion = (xcb_motion_notify_event_t*)event;
                input_process_mouse_move(motion->event_x, motion->event_y);
            } break;
            case XCB_FOCUS_IN:
                input_process_focus(TRUE);
                break;
            case XCB_FOCUS_OUT:
                input_process_focus(FALSE);
                break;
            case XCB_MAPPING_NOTIFY: {
                xcb_mapping_notify_event_t* mapping = (xcb_mapping_notify_event_t*)event;
                if (mapping->request == XCB_MAPPING_KEYBOARD && !refresh_keyboard_mapping(state)) {
                    EPHERROR("Could not refresh XCB keyboard mapping.");
                }
            } break;
            case XCB_MAP_NOTIFY:
                state->mapped = TRUE;
                break;
            case XCB_UNMAP_NOTIFY:
                state->mapped = FALSE;
                break;
            case XCB_CONFIGURE_NOTIFY: {
                xcb_configure_notify_event_t* configure = (xcb_configure_notify_event_t*)event;
                state->width = configure->width;
                state->height = configure->height;
            } break;
            case XCB_CLIENT_MESSAGE: {
                xcb_client_message_event_t* client = (xcb_client_message_event_t*)event;
                if (client->type == state->wm_protocols &&
                    client->data.data32[0] == state->wm_delete_window) {
                    quit_requested = TRUE;
                }
            } break;
            default:
                break;
        }
        free(event);
    }
    free(pending_event);

    if (quit_requested) {
        return PLATFORM_MESSAGE_QUIT;
    }
    if (xcb_connection_has_error(state->connection) != 0) {
        EPHERROR("XCB connection failed while processing messages.");
        return PLATFORM_MESSAGE_ERROR;
    }
    return PLATFORM_MESSAGE_CONTINUE;
}

b8 platform_get_window_size(platform_state* plat_state, u32* width, u32* height) {
    if (!plat_state || !plat_state->internal_state || !width || !height) {
        return FALSE;
    }
    internal_state* state = (internal_state*)plat_state->internal_state;
    *width = state->mapped ? state->width : 0;
    *height = state->mapped ? state->height : 0;
    return TRUE;
}

const char* platform_get_vulkan_surface_extension(void) {
    return VK_KHR_XCB_SURFACE_EXTENSION_NAME;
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
    VkXcbSurfaceCreateInfoKHR create_info = {
        .sType = VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR,
        .connection = state->connection,
        .window = state->window
    };
    VkSurfaceKHR created_surface = VK_NULL_HANDLE;
    if (vkCreateXcbSurfaceKHR(instance, &create_info, allocator, &created_surface) != VK_SUCCESS) {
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

static void console_write(FILE* stream, const char* message, u8 colour) {
    static const char* colours[6] = {"0;41", "1;31", "1;33", "1;32", "1;34", "1;30"};
    u8 safe_colour = colour < 6 ? colour : 3;
    fprintf(stream, "\033[%sm%s\033[0m", colours[safe_colour], message);
    fflush(stream);
}

void platform_console_write(const char* message, u8 colour) {
    console_write(stdout, message, colour);
}

void platform_console_write_error(const char* message, u8 colour) {
    console_write(stderr, message, colour);
}

f64 platform_get_absolute_time(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0.0;
    }
    return (f64)now.tv_sec + (f64)now.tv_nsec * 0.000000001;
}

void platform_sleep(u64 ms) {
    struct timespec duration = {
        .tv_sec = (time_t)(ms / 1000),
        .tv_nsec = (long)((ms % 1000) * 1000000)
    };
    while (nanosleep(&duration, &duration) != 0 && errno == EINTR) {
    }
}

#endif
