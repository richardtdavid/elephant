#include "game.h"
#include <core/application.h>
#include <core/input.h>
#include <core/logger.h>
#include <renderer/renderer.h>
#include <math.h>
#include <stdlib.h>


b8 game_initialize(game* game_inst) {
    if (!game_inst) {
        return FALSE;
    }
    game_inst->state = calloc(1, sizeof(game_state));
    if (!game_inst->state) {
        EPHERROR("Could not allocate testbed game state.");
        return FALSE;
    }
    renderer_set_camera(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    EPHDEBUG("game_initialize() called");
    return TRUE;
}

void game_shutdown(game* game_inst) {
    if (!game_inst) {
        return;
    }
    free(game_inst->state);
    game_inst->state = 0;
}

b8 game_update(game* game_inst, f32 delta_time) {
    if (!game_inst || !game_inst->state) {
        return FALSE;
    }
    game_state* state = (game_state*)game_inst->state;
    state->delta_time = delta_time;

    if (input_is_key_pressed(KEY_ESCAPE)) {
        application_request_quit();
        return TRUE;
    }

    f32 move_speed = input_is_key_down(KEY_LEFT_SHIFT) || input_is_key_down(KEY_RIGHT_SHIFT)
        ? 4.0f
        : 2.0f;
    f32 move_amount = move_speed * delta_time;
    f32 forward_x = sinf(state->camera_yaw);
    f32 forward_z = cosf(state->camera_yaw);
    f32 right_x = cosf(state->camera_yaw);
    f32 right_z = -sinf(state->camera_yaw);
    f32 forward_input = (input_is_key_down(KEY_W) ? 1.0f : 0.0f) -
                        (input_is_key_down(KEY_S) ? 1.0f : 0.0f);
    f32 right_input = (input_is_key_down(KEY_D) ? 1.0f : 0.0f) -
                      (input_is_key_down(KEY_A) ? 1.0f : 0.0f);
    f32 vertical_input = (input_is_key_down(KEY_E) ? 1.0f : 0.0f) -
                         (input_is_key_down(KEY_Q) ? 1.0f : 0.0f);
    f32 movement_length = sqrtf(
        forward_input * forward_input + right_input * right_input +
        vertical_input * vertical_input
    );
    if (movement_length > 1.0f) {
        forward_input /= movement_length;
        right_input /= movement_length;
        vertical_input /= movement_length;
    }
    state->camera_x += (forward_x * forward_input + right_x * right_input) * move_amount;
    state->camera_z += (forward_z * forward_input + right_z * right_input) * move_amount;
    state->camera_y += vertical_input * move_amount;

    f32 look_speed = 1.5f * delta_time;
    if (input_is_key_down(KEY_RIGHT)) {
        state->camera_yaw += look_speed;
    }
    if (input_is_key_down(KEY_LEFT)) {
        state->camera_yaw -= look_speed;
    }
    if (input_is_key_down(KEY_UP)) {
        state->camera_pitch += look_speed;
    }
    if (input_is_key_down(KEY_DOWN)) {
        state->camera_pitch -= look_speed;
    }

    i32 mouse_delta_x = 0;
    i32 mouse_delta_y = 0;
    input_get_mouse_drag_delta(MOUSE_BUTTON_RIGHT, &mouse_delta_x, &mouse_delta_y);
    state->camera_yaw += (f32)mouse_delta_x * 0.003f;
    state->camera_pitch -= (f32)mouse_delta_y * 0.003f;
    if (state->camera_pitch > 1.4f) {
        state->camera_pitch = 1.4f;
    } else if (state->camera_pitch < -1.4f) {
        state->camera_pitch = -1.4f;
    }

    renderer_set_camera(
        state->camera_x,
        state->camera_y,
        state->camera_z,
        state->camera_yaw,
        state->camera_pitch
    );
    return TRUE;
}

b8 game_render(game* game_inst, f32 delta_time) {
    (void)game_inst;
    (void)delta_time;
    return TRUE;
}

void game_on_resize(game* game_inst, u32 width, u32 height) {
    (void)game_inst;
    (void)width;
    (void)height;
    EPHDEBUG("Window resized to %ux%u.", width, height);
}
