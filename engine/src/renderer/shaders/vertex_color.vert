#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 texture_coordinates;
layout(location = 0) out vec4 fragment_color;
layout(location = 1) out vec2 fragment_texture_coordinates;

layout(push_constant) uniform Transform {
    vec4 camera_position;
    vec4 camera_state;
} transform;

void main() {
    float object_angle = transform.camera_state.w;
    float y_cosine = cos(object_angle);
    float y_sine = sin(object_angle);
    mat3 rotation_y = mat3(
        y_cosine, 0.0, -y_sine,
        0.0, 1.0, 0.0,
        y_sine, 0.0, y_cosine
    );

    float x_angle = object_angle * 0.6;
    float x_cosine = cos(x_angle);
    float x_sine = sin(x_angle);
    mat3 rotation_x = mat3(
        1.0, 0.0, 0.0,
        0.0, x_cosine, x_sine,
        0.0, -x_sine, x_cosine
    );

    vec3 world_position = rotation_y * rotation_x * position + vec3(0.0, 0.0, 2.5);
    vec3 relative_position = world_position - transform.camera_position.xyz;

    float camera_yaw = -transform.camera_state.x;
    float camera_yaw_cosine = cos(camera_yaw);
    float camera_yaw_sine = sin(camera_yaw);
    mat3 camera_rotation_y = mat3(
        camera_yaw_cosine, 0.0, -camera_yaw_sine,
        0.0, 1.0, 0.0,
        camera_yaw_sine, 0.0, camera_yaw_cosine
    );

    float camera_pitch = transform.camera_state.y;
    float camera_pitch_cosine = cos(camera_pitch);
    float camera_pitch_sine = sin(camera_pitch);
    mat3 camera_rotation_x = mat3(
        1.0, 0.0, 0.0,
        0.0, camera_pitch_cosine, camera_pitch_sine,
        0.0, -camera_pitch_sine, camera_pitch_cosine
    );
    vec3 view_position = camera_rotation_x * camera_rotation_y * relative_position;

    const float near_plane = 0.1;
    const float far_plane = 10.0;
    const float focal_length = 1.7320508;
    float clip_z = far_plane / (far_plane - near_plane) * view_position.z -
                   far_plane * near_plane / (far_plane - near_plane);
    gl_Position = vec4(
        focal_length * view_position.x / transform.camera_state.z,
        -focal_length * view_position.y,
        clip_z,
        view_position.z
    );
    fragment_color = color;
    fragment_texture_coordinates = texture_coordinates;
}
