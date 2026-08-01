#include "game.h"
#include <core/logger.h>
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
    ((game_state*)game_inst->state)->delta_time = delta_time;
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
