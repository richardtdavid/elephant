#include "core/input.h"

#include <stdio.h>

static int check(b8 condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

int main(void) {
    if (check(input_initialize(), "input should initialize")) return 1;

    input_process_key(KEY_W, TRUE);
    if (check(input_is_key_down(KEY_W), "W should be down")) return 1;
    if (check(input_is_key_pressed(KEY_W), "W should be newly pressed")) return 1;
    input_update();
    if (check(input_is_key_down(KEY_W), "W should remain down after update")) return 1;
    if (check(!input_is_key_pressed(KEY_W), "held W should not repeat pressed edge")) return 1;

    input_process_key(KEY_W, FALSE);
    if (check(input_is_key_released(KEY_W), "W should report released edge")) return 1;

    input_process_key(KEY_ESCAPE, TRUE);
    input_process_key(KEY_ESCAPE, FALSE);
    if (check(input_is_key_pressed(KEY_ESCAPE), "quick Escape should retain pressed edge")) return 1;
    if (check(input_is_key_released(KEY_ESCAPE), "quick Escape should retain released edge")) return 1;

    input_process_mouse_move(100, 200);
    i32 delta_x = 1;
    i32 delta_y = 1;
    input_get_mouse_delta(&delta_x, &delta_y);
    if (check(delta_x == 0 && delta_y == 0, "first mouse move should establish origin")) return 1;
    input_process_mouse_move(106, 197);
    input_get_mouse_delta(&delta_x, &delta_y);
    if (check(delta_x == 6 && delta_y == -3, "mouse delta should accumulate")) return 1;

    input_process_mouse_button(MOUSE_BUTTON_RIGHT, TRUE);
    input_process_mouse_move(110, 205);
    input_process_mouse_wheel(2);
    if (check(input_is_mouse_button_pressed(MOUSE_BUTTON_RIGHT), "right mouse should press")) return 1;
    if (check(input_get_mouse_wheel_delta() == 2, "wheel delta should accumulate")) return 1;
    input_get_mouse_drag_delta(MOUSE_BUTTON_RIGHT, &delta_x, &delta_y);
    if (check(delta_x == 4 && delta_y == 8, "drag delta should use event-time button state")) return 1;

    input_process_mouse_button(MOUSE_BUTTON_LEFT, TRUE);
    input_process_mouse_button(MOUSE_BUTTON_LEFT, FALSE);
    if (check(input_is_mouse_button_pressed(MOUSE_BUTTON_LEFT), "quick click should retain pressed edge")) return 1;
    if (check(input_is_mouse_button_released(MOUSE_BUTTON_LEFT), "quick click should retain released edge")) return 1;

    input_process_key(KEY_A, TRUE);
    input_process_keyboard_reset();
    if (check(!input_is_key_down(KEY_A), "keyboard reset should clear keys")) return 1;
    if (check(input_is_mouse_button_down(MOUSE_BUTTON_RIGHT), "keyboard reset should preserve mouse")) return 1;

    input_update();
    input_get_mouse_delta(&delta_x, &delta_y);
    if (check(delta_x == 0 && delta_y == 0, "mouse delta should reset each frame")) return 1;
    if (check(input_get_mouse_wheel_delta() == 0, "wheel delta should reset each frame")) return 1;

    input_process_key(KEY_A, TRUE);
    input_process_focus(FALSE);
    if (check(!input_is_mouse_button_down(MOUSE_BUTTON_RIGHT), "focus loss should clear buttons")) return 1;
    if (check(!input_is_key_down(KEY_A), "focus loss should clear keys")) return 1;

    input_shutdown();
    return 0;
}
