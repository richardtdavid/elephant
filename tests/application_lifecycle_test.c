#include "core/application.h"
#include "core/logger.h"
#include "game_types.h"
#include "platform/platform.h"
#include "renderer/renderer.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct mock_state {
    b8 logging_result;
    b8 platform_result;
    b8 renderer_result;
    b8 game_initialize_result;
    b8 game_update_result;
    b8 request_quit_on_update;
    i32 logging_initialize_calls;
    i32 logging_shutdown_calls;
    i32 platform_startup_calls;
    i32 platform_shutdown_calls;
    i32 renderer_initialize_calls;
    i32 renderer_shutdown_calls;
    i32 renderer_draw_calls;
    i32 game_initialize_calls;
    i32 game_shutdown_calls;
    i32 game_update_calls;
    i32 game_render_calls;
    i32 resize_calls;
    i32 pump_calls;
    f64 time;
    f32 last_delta;
} mock_state;

static mock_state mock;

static void reset_mock(void) {
    memset(&mock, 0, sizeof(mock));
    mock.logging_result = TRUE;
    mock.platform_result = TRUE;
    mock.renderer_result = TRUE;
    mock.game_initialize_result = TRUE;
    mock.game_update_result = TRUE;
}

static int check(b8 condition, const char* message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

b8 initialize_logging(void) {
    ++mock.logging_initialize_calls;
    return mock.logging_result;
}

void shutdown_logging(void) {
    ++mock.logging_shutdown_calls;
}

void log_output(log_level level, const char* message, ...) {
    (void)level;
    (void)message;
}

b8 platform_startup(
    platform_state* state,
    const char* application_name,
    i32 x,
    i32 y,
    u32 width,
    u32 height
) {
    (void)application_name;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    ++mock.platform_startup_calls;
    if (mock.platform_result) {
        state->internal_state = &mock;
    }
    return mock.platform_result;
}

void platform_shutdown(platform_state* state) {
    ++mock.platform_shutdown_calls;
    state->internal_state = 0;
}

platform_message_result platform_pump_messages(platform_state* state) {
    (void)state;
    ++mock.pump_calls;
    return mock.pump_calls == 1 ? PLATFORM_MESSAGE_CONTINUE : PLATFORM_MESSAGE_QUIT;
}

b8 platform_get_window_size(platform_state* state, u32* width, u32* height) {
    (void)state;
    *width = 1280;
    *height = 720;
    return TRUE;
}

void* platform_zero_memory(void* block, u64 size) {
    return memset(block, 0, (size_t)size);
}

f64 platform_get_absolute_time(void) {
    mock.time += 0.016;
    return mock.time;
}

void platform_sleep(u64 ms) {
    (void)ms;
}

b8 renderer_initialize(const char* application_name, platform_state* platform) {
    (void)application_name;
    (void)platform;
    ++mock.renderer_initialize_calls;
    return mock.renderer_result;
}

void renderer_shutdown(void) {
    ++mock.renderer_shutdown_calls;
}

b8 renderer_draw_frame(void) {
    ++mock.renderer_draw_calls;
    return TRUE;
}

void renderer_on_resize(u32 width, u32 height) {
    (void)width;
    (void)height;
}

static b8 game_initialize(game* game_inst) {
    (void)game_inst;
    ++mock.game_initialize_calls;
    return mock.game_initialize_result;
}

static void game_shutdown(game* game_inst) {
    (void)game_inst;
    ++mock.game_shutdown_calls;
}

static b8 game_update(game* game_inst, f32 delta_time) {
    (void)game_inst;
    ++mock.game_update_calls;
    mock.last_delta = delta_time;
    if (mock.request_quit_on_update) {
        application_request_quit();
    }
    return mock.game_update_result;
}

static b8 game_render(game* game_inst, f32 delta_time) {
    (void)game_inst;
    (void)delta_time;
    ++mock.game_render_calls;
    return TRUE;
}

static void game_resize(game* game_inst, u32 width, u32 height) {
    (void)game_inst;
    (void)width;
    (void)height;
    ++mock.resize_calls;
}

static game create_test_game(void) {
    game game_inst = {0};
    game_inst.app_config.start_pos_x = 10;
    game_inst.app_config.start_pos_y = 10;
    game_inst.app_config.start_width = 1280;
    game_inst.app_config.start_height = 720;
    game_inst.app_config.name = "Lifecycle Test";
    game_inst.initialize = game_initialize;
    game_inst.shutdown = game_shutdown;
    game_inst.update = game_update;
    game_inst.render = game_render;
    game_inst.on_resize = game_resize;
    return game_inst;
}

static int test_successful_lifecycle(void) {
    reset_mock();
    game game_inst = create_test_game();
    if (check(application_create(&game_inst), "application should initialize")) return 1;
    if (check(application_run(), "application should stop gracefully")) return 1;
    if (check(mock.game_initialize_calls == 1, "game initialize should run once")) return 1;
    if (check(mock.resize_calls == 1, "initial resize should run once")) return 1;
    if (check(mock.game_update_calls == 1, "game update should run once")) return 1;
    if (check(mock.game_render_calls == 1, "game render should run once")) return 1;
    if (check(mock.renderer_draw_calls == 1, "renderer draw should run once")) return 1;
    if (check(mock.last_delta > 0.015f && mock.last_delta < 0.017f, "delta should use platform clock")) return 1;
    if (check(mock.game_shutdown_calls == 1, "game shutdown should run once")) return 1;
    if (check(mock.renderer_shutdown_calls == 1, "renderer shutdown should run once")) return 1;
    if (check(mock.platform_shutdown_calls == 1, "platform shutdown should run once")) return 1;
    if (check(mock.logging_shutdown_calls == 1, "logging shutdown should run once")) return 1;
    return 0;
}

static int test_update_failure_propagates(void) {
    reset_mock();
    mock.game_update_result = FALSE;
    game game_inst = create_test_game();
    if (check(application_create(&game_inst), "failure test should initialize")) return 1;
    if (check(!application_run(), "update failure should propagate")) return 1;
    if (check(mock.game_render_calls == 0, "render should not run after update failure")) return 1;
    if (check(mock.renderer_draw_calls == 0, "renderer should not draw after update failure")) return 1;
    if (check(mock.game_shutdown_calls == 1, "failed loop should still shut game down")) return 1;
    return 0;
}

static int test_game_initialization_cleanup(void) {
    reset_mock();
    mock.game_initialize_result = FALSE;
    game game_inst = create_test_game();
    if (check(!application_create(&game_inst), "game initialization failure should propagate")) return 1;
    if (check(mock.game_shutdown_calls == 1, "partial game state should be cleaned up")) return 1;
    if (check(mock.renderer_shutdown_calls == 1, "renderer should unwind after game failure")) return 1;
    if (check(mock.platform_shutdown_calls == 1, "platform should unwind after game failure")) return 1;
    if (check(mock.logging_shutdown_calls == 1, "logging should unwind after game failure")) return 1;
    return 0;
}

static int test_update_can_request_quit(void) {
    reset_mock();
    mock.request_quit_on_update = TRUE;
    game game_inst = create_test_game();
    if (check(application_create(&game_inst), "quit test should initialize")) return 1;
    if (check(application_run(), "requested quit should be graceful")) return 1;
    if (check(mock.game_update_calls == 1, "quit should follow one update")) return 1;
    if (check(mock.game_render_calls == 0, "render should not run after requested quit")) return 1;
    if (check(mock.renderer_draw_calls == 0, "draw should not run after requested quit")) return 1;
    if (check(mock.game_shutdown_calls == 1, "requested quit should clean up")) return 1;
    return 0;
}

int main(void) {
    if (test_successful_lifecycle()) return 1;
    if (test_update_failure_propagates()) return 1;
    if (test_game_initialization_cleanup()) return 1;
    if (test_update_can_request_quit()) return 1;
    return 0;
}
