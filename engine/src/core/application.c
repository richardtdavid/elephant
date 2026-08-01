#include "application.h"
#include "game_types.h"
#include "input.h"
#include "logger.h"
#include "platform/platform.h"
#include "renderer/renderer.h"

typedef struct application_state {
    game* game_inst;
    b8 is_running;
    b8 is_suspended;
    b8 logging_initialized;
    b8 input_initialized;
    b8 platform_initialized;
    b8 renderer_initialized;
    b8 game_initialized;
    platform_state platform;
    u32 width;
    u32 height;
    f64 last_time;
} application_state;

static b8 initialized = FALSE;
static application_state app_state;

static void application_shutdown(void) {
    if (app_state.game_initialized && app_state.game_inst && app_state.game_inst->shutdown) {
        app_state.game_inst->shutdown(app_state.game_inst);
        app_state.game_initialized = FALSE;
    }

    if (app_state.renderer_initialized) {
        renderer_shutdown();
        app_state.renderer_initialized = FALSE;
    }

    if (app_state.platform_initialized) {
        platform_shutdown(&app_state.platform);
        app_state.platform_initialized = FALSE;
    }

    if (app_state.input_initialized) {
        input_shutdown();
        app_state.input_initialized = FALSE;
    }

    if (app_state.logging_initialized) {
        shutdown_logging();
        app_state.logging_initialized = FALSE;
    }

    app_state.is_running = FALSE;
    initialized = FALSE;
}
EPHAPI b8 application_create(game* game_inst) {
    if (initialized) {
        EPHERROR("application_create called more than once.");
        return FALSE;
    }
    if (!game_inst || !game_inst->app_config.name ||
        !game_inst->initialize || !game_inst->shutdown || !game_inst->update ||
        !game_inst->render || !game_inst->on_resize ||
        game_inst->app_config.start_width == 0 || game_inst->app_config.start_height == 0) {
        EPHERROR("application_create received an invalid game configuration.");
        return FALSE;
    }

    platform_zero_memory(&app_state, sizeof(app_state));
    app_state.game_inst = game_inst;

    if (!initialize_logging()) {
        return FALSE;
    }
    app_state.logging_initialized = TRUE;

    if (!input_initialize()) {
        application_shutdown();
        return FALSE;
    }
    app_state.input_initialized = TRUE;

    app_state.is_running = TRUE;
    app_state.is_suspended = FALSE;

    if (!platform_startup(
         &app_state.platform,
         game_inst->app_config.name,
         game_inst->app_config.start_pos_x,
         game_inst->app_config.start_pos_y,
         game_inst->app_config.start_width,
         game_inst->app_config.start_height
        )
    ) {
        application_shutdown();
        return FALSE;
    }
    app_state.platform_initialized = TRUE;

    if (!platform_get_window_size(&app_state.platform, &app_state.width, &app_state.height)) {
        EPHFATAL("Could not query initial window size.");
        application_shutdown();
        return FALSE;
    }

    if (!renderer_initialize(game_inst->app_config.name, &app_state.platform)) {
        EPHFATAL("Renderer failed to initialize.");
        application_shutdown();
        return FALSE;
    }
    app_state.renderer_initialized = TRUE;
    // Once initialization starts, shutdown owns any partially-created game state.
    app_state.game_initialized = TRUE;
    if(!app_state.game_inst->initialize(app_state.game_inst)) {
        EPHFATAL("Game failed to initialize");
        application_shutdown();
        return FALSE;
    }
    app_state.game_inst->on_resize(app_state.game_inst, app_state.width, app_state.height);

    app_state.last_time = platform_get_absolute_time();
    initialized = TRUE;
    return TRUE;
}

EPHAPI b8 application_run(void) {
    if (!initialized) {
        EPHERROR("application_run called before application_create.");
        return FALSE;
    }

    b8 result = TRUE;
    while(app_state.is_running){
        platform_message_result message_result = platform_pump_messages(&app_state.platform);
        if (message_result != PLATFORM_MESSAGE_CONTINUE) {
            result = message_result == PLATFORM_MESSAGE_QUIT;
            app_state.is_running = FALSE;
            break;
        }

        u32 width = 0;
        u32 height = 0;
        if (!platform_get_window_size(&app_state.platform, &width, &height)) {
            EPHERROR("Could not query window size.");
            result = FALSE;
            break;
        }

        if (width != app_state.width || height != app_state.height) {
            app_state.width = width;
            app_state.height = height;
            app_state.is_suspended = width == 0 || height == 0;
            renderer_on_resize(width, height);
            app_state.game_inst->on_resize(app_state.game_inst, width, height);
            if (!app_state.is_running) {
                break;
            }
        }

        if(!app_state.is_suspended) {
            f64 current_time = platform_get_absolute_time();
            f64 delta = current_time - app_state.last_time;
            app_state.last_time = current_time;
            if (delta > 0.25) {
                delta = 0.25;
            }

            if(!app_state.game_inst->update(app_state.game_inst, (f32)delta)) {
                EPHFATAL("Game update failed, shutting down.");
                result = FALSE;
                break;
            }

            if (!app_state.is_running) {
                break;
            }

            // call the game's render routine
            if(!app_state.game_inst->render(app_state.game_inst, (f32)delta)) {
                EPHFATAL("Game render failed, shutting down.");
                result = FALSE;
                break;
            }

            if (!app_state.is_running) {
                break;
            }

            if (!renderer_draw_frame()) {
                EPHFATAL("Renderer failed to draw a frame, shutting down.");
                result = FALSE;
                break;
            }
        } else {
            app_state.last_time = platform_get_absolute_time();
            platform_sleep(16);
        }
        input_update();
    }

    application_shutdown();
    return result;
}

EPHAPI void application_request_quit(void) {
    app_state.is_running = FALSE;
}
