#version 450

layout(location = 0) in vec3 fragment_color;
layout(location = 1) in vec2 fragment_texture_coordinates;
layout(location = 0) out vec4 output_color;

layout(set = 0, binding = 0) uniform sampler2D color_texture;

void main() {
    output_color = texture(color_texture, fragment_texture_coordinates) *
                   vec4(fragment_color, 1.0);
}
