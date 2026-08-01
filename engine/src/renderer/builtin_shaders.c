#include "renderer/builtin_shaders.h"

_Alignas(4) const u32 builtin_triangle_vertex_shader[] = {
#include "triangle.vert.inc"
};

const u64 builtin_triangle_vertex_shader_size = sizeof(builtin_triangle_vertex_shader);

_Alignas(4) const u32 builtin_triangle_fragment_shader[] = {
#include "triangle.frag.inc"
};

const u64 builtin_triangle_fragment_shader_size = sizeof(builtin_triangle_fragment_shader);
