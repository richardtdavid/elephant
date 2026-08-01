#include "renderer/builtin_shaders.h"

_Alignas(4) const u32 builtin_vertex_color_vertex_shader[] = {
#include "vertex_color.vert.inc"
};

const u64 builtin_vertex_color_vertex_shader_size = sizeof(builtin_vertex_color_vertex_shader);

_Alignas(4) const u32 builtin_vertex_color_fragment_shader[] = {
#include "vertex_color.frag.inc"
};

const u64 builtin_vertex_color_fragment_shader_size = sizeof(builtin_vertex_color_fragment_shader);
