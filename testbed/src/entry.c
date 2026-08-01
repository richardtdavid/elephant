#include "game.h"
#include <entry.h>

// function to create game
b8 create_game(game* out_game) {
    if (!out_game) {
        return FALSE;
    }

    out_game->app_config.start_pos_x = 100;
    out_game->app_config.start_pos_y = 100;
    out_game->app_config.start_width = 1280;
    out_game->app_config.start_height = 720;
    out_game->app_config.name = "Elephant Engine Testbed";
    out_game->update = game_update;
    out_game->render = game_render;
    out_game->initialize = game_initialize;
    out_game->shutdown = game_shutdown;
    out_game->on_resize = game_on_resize;

    out_game->state = 0;

    return TRUE;
}
