#pragma once

#include "defines.h"

typedef enum key_code {
    KEY_UNKNOWN = 0,
    KEY_A,
    KEY_B,
    KEY_C,
    KEY_D,
    KEY_E,
    KEY_F,
    KEY_G,
    KEY_H,
    KEY_I,
    KEY_J,
    KEY_K,
    KEY_L,
    KEY_M,
    KEY_N,
    KEY_O,
    KEY_P,
    KEY_Q,
    KEY_R,
    KEY_S,
    KEY_T,
    KEY_U,
    KEY_V,
    KEY_W,
    KEY_X,
    KEY_Y,
    KEY_Z,
    KEY_0,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_7,
    KEY_8,
    KEY_9,
    KEY_ESCAPE,
    KEY_SPACE,
    KEY_ENTER,
    KEY_TAB,
    KEY_BACKSPACE,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT_SHIFT,
    KEY_RIGHT_SHIFT,
    KEY_LEFT_CONTROL,
    KEY_RIGHT_CONTROL,
    KEY_LEFT_ALT,
    KEY_RIGHT_ALT,
    KEY_COUNT
} key_code;

typedef enum mouse_button {
    MOUSE_BUTTON_LEFT = 0,
    MOUSE_BUTTON_RIGHT,
    MOUSE_BUTTON_MIDDLE,
    MOUSE_BUTTON_COUNT
} mouse_button;

EPHAPI b8 input_is_key_down(key_code key);
EPHAPI b8 input_was_key_down(key_code key);
EPHAPI b8 input_is_key_pressed(key_code key);
EPHAPI b8 input_is_key_released(key_code key);

EPHAPI b8 input_is_mouse_button_down(mouse_button button);
EPHAPI b8 input_was_mouse_button_down(mouse_button button);
EPHAPI b8 input_is_mouse_button_pressed(mouse_button button);
EPHAPI b8 input_is_mouse_button_released(mouse_button button);

EPHAPI void input_get_mouse_position(i32* x, i32* y);
EPHAPI void input_get_mouse_delta(i32* x, i32* y);
EPHAPI void input_get_mouse_drag_delta(mouse_button button, i32* x, i32* y);
EPHAPI i32 input_get_mouse_wheel_delta(void);

b8 input_initialize(void);
void input_shutdown(void);
void input_update(void);

void input_process_key(key_code key, b8 pressed);
void input_process_mouse_button(mouse_button button, b8 pressed);
void input_process_mouse_move(i32 x, i32 y);
void input_process_mouse_wheel(i32 delta);
void input_process_keyboard_reset(void);
void input_process_focus(b8 focused);
