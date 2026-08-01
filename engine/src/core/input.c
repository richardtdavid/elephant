#include "input.h"

#include <string.h>

typedef struct input_state {
    b8 current_keys[KEY_COUNT];
    b8 previous_keys[KEY_COUNT];
    b8 pressed_keys[KEY_COUNT];
    b8 released_keys[KEY_COUNT];
    b8 current_mouse_buttons[MOUSE_BUTTON_COUNT];
    b8 previous_mouse_buttons[MOUSE_BUTTON_COUNT];
    b8 pressed_mouse_buttons[MOUSE_BUTTON_COUNT];
    b8 released_mouse_buttons[MOUSE_BUTTON_COUNT];
    i32 mouse_x;
    i32 mouse_y;
    i32 mouse_delta_x;
    i32 mouse_delta_y;
    i32 mouse_drag_delta_x[MOUSE_BUTTON_COUNT];
    i32 mouse_drag_delta_y[MOUSE_BUTTON_COUNT];
    i32 mouse_wheel_delta;
    b8 has_mouse_position;
} input_state;

static input_state state;

static b8 input_key_is_valid(key_code key) {
    return key > KEY_UNKNOWN && key < KEY_COUNT;
}

static b8 input_mouse_button_is_valid(mouse_button button) {
    return button >= MOUSE_BUTTON_LEFT && button < MOUSE_BUTTON_COUNT;
}

b8 input_is_key_down(key_code key) {
    return input_key_is_valid(key) ? state.current_keys[key] : FALSE;
}

b8 input_was_key_down(key_code key) {
    return input_key_is_valid(key) ? state.previous_keys[key] : FALSE;
}

b8 input_is_key_pressed(key_code key) {
    return input_key_is_valid(key) ? state.pressed_keys[key] : FALSE;
}

b8 input_is_key_released(key_code key) {
    return input_key_is_valid(key) ? state.released_keys[key] : FALSE;
}

b8 input_is_mouse_button_down(mouse_button button) {
    return input_mouse_button_is_valid(button) ? state.current_mouse_buttons[button] : FALSE;
}

b8 input_was_mouse_button_down(mouse_button button) {
    return input_mouse_button_is_valid(button) ? state.previous_mouse_buttons[button] : FALSE;
}

b8 input_is_mouse_button_pressed(mouse_button button) {
    return input_mouse_button_is_valid(button) ? state.pressed_mouse_buttons[button] : FALSE;
}

b8 input_is_mouse_button_released(mouse_button button) {
    return input_mouse_button_is_valid(button) ? state.released_mouse_buttons[button] : FALSE;
}

void input_get_mouse_position(i32* x, i32* y) {
    if (x) {
        *x = state.mouse_x;
    }
    if (y) {
        *y = state.mouse_y;
    }
}

void input_get_mouse_delta(i32* x, i32* y) {
    if (x) {
        *x = state.mouse_delta_x;
    }
    if (y) {
        *y = state.mouse_delta_y;
    }
}

void input_get_mouse_drag_delta(mouse_button button, i32* x, i32* y) {
    if (x) {
        *x = input_mouse_button_is_valid(button) ? state.mouse_drag_delta_x[button] : 0;
    }
    if (y) {
        *y = input_mouse_button_is_valid(button) ? state.mouse_drag_delta_y[button] : 0;
    }
}

i32 input_get_mouse_wheel_delta(void) {
    return state.mouse_wheel_delta;
}

b8 input_initialize(void) {
    memset(&state, 0, sizeof(state));
    return TRUE;
}

void input_shutdown(void) {
    memset(&state, 0, sizeof(state));
}

void input_update(void) {
    memcpy(state.previous_keys, state.current_keys, sizeof(state.current_keys));
    memcpy(
        state.previous_mouse_buttons,
        state.current_mouse_buttons,
        sizeof(state.current_mouse_buttons)
    );
    memset(state.pressed_keys, 0, sizeof(state.pressed_keys));
    memset(state.released_keys, 0, sizeof(state.released_keys));
    memset(state.pressed_mouse_buttons, 0, sizeof(state.pressed_mouse_buttons));
    memset(state.released_mouse_buttons, 0, sizeof(state.released_mouse_buttons));
    state.mouse_delta_x = 0;
    state.mouse_delta_y = 0;
    memset(state.mouse_drag_delta_x, 0, sizeof(state.mouse_drag_delta_x));
    memset(state.mouse_drag_delta_y, 0, sizeof(state.mouse_drag_delta_y));
    state.mouse_wheel_delta = 0;
}

void input_process_key(key_code key, b8 pressed) {
    if (!input_key_is_valid(key)) {
        return;
    }

    b8 new_state = pressed ? TRUE : FALSE;
    if (state.current_keys[key] == new_state) {
        return;
    }
    state.current_keys[key] = new_state;
    if (new_state) {
        state.pressed_keys[key] = TRUE;
    } else {
        state.released_keys[key] = TRUE;
    }
}

void input_process_mouse_button(mouse_button button, b8 pressed) {
    if (!input_mouse_button_is_valid(button)) {
        return;
    }

    b8 new_state = pressed ? TRUE : FALSE;
    if (state.current_mouse_buttons[button] == new_state) {
        return;
    }
    state.current_mouse_buttons[button] = new_state;
    if (new_state) {
        state.pressed_mouse_buttons[button] = TRUE;
    } else {
        state.released_mouse_buttons[button] = TRUE;
    }
}

void input_process_mouse_move(i32 x, i32 y) {
    if (state.has_mouse_position) {
        i32 delta_x = x - state.mouse_x;
        i32 delta_y = y - state.mouse_y;
        state.mouse_delta_x += delta_x;
        state.mouse_delta_y += delta_y;
        for (u32 button = 0; button < MOUSE_BUTTON_COUNT; ++button) {
            if (state.current_mouse_buttons[button]) {
                state.mouse_drag_delta_x[button] += delta_x;
                state.mouse_drag_delta_y[button] += delta_y;
            }
        }
    } else {
        state.has_mouse_position = TRUE;
    }

    state.mouse_x = x;
    state.mouse_y = y;
}

void input_process_mouse_wheel(i32 delta) {
    state.mouse_wheel_delta += delta;
}

void input_process_keyboard_reset(void) {
    for (u32 key = KEY_A; key < KEY_COUNT; ++key) {
        if (state.current_keys[key]) {
            state.current_keys[key] = FALSE;
            state.released_keys[key] = TRUE;
        }
    }
}

void input_process_focus(b8 focused) {
    if (focused) {
        return;
    }

    input_process_keyboard_reset();
    for (u32 button = 0; button < MOUSE_BUTTON_COUNT; ++button) {
        if (state.current_mouse_buttons[button]) {
            state.current_mouse_buttons[button] = FALSE;
            state.released_mouse_buttons[button] = TRUE;
        }
    }
    state.mouse_delta_x = 0;
    state.mouse_delta_y = 0;
    memset(state.mouse_drag_delta_x, 0, sizeof(state.mouse_drag_delta_x));
    memset(state.mouse_drag_delta_y, 0, sizeof(state.mouse_drag_delta_y));
    state.mouse_wheel_delta = 0;
    state.has_mouse_position = FALSE;
}
