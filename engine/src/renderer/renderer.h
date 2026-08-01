#pragma once

#include "defines.h"
#include "platform/platform.h"

b8 renderer_initialize(const char* application_name, platform_state* platform);
void renderer_shutdown(void);
b8 renderer_draw_frame(void);
void renderer_on_resize(u32 width, u32 height);

EPHAPI void renderer_set_camera(f32 x, f32 y, f32 z, f32 yaw, f32 pitch);
