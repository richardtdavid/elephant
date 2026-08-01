#pragma once
#include <defines.h>
#include <game_types.h>

typedef struct game_state {
    f32 delta_time;
    f32 camera_x;
    f32 camera_y;
    f32 camera_z;
    f32 camera_yaw;
    f32 camera_pitch;
} game_state;

b8 game_initialize(game* game_inst);

void game_shutdown(game* game_inst);

b8 game_update(game* game_inst, f32 delta_time);

b8 game_render(game* game_inst, f32 delta_time);

void game_on_resize(game* game_inst, u32 width, u32 height);
