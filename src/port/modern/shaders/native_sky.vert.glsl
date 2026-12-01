#version 450

layout(set = 1, binding = 0, std140) uniform NativeCamera {
    vec4 position;
    vec4 viewRow0;
    vec4 viewRow1;
    vec4 viewRow2;
    vec4 projection;
} camera;

layout(location = 0) out vec3 worldDirection;
layout(location = 1) out vec2 screenUV;

void main() {
    vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec2 clip = corner * 2.0 - 1.0;
    screenUV = vec2(corner.x, 1.0 - corner.y);
    vec3 viewDirection = vec3(clip.x / camera.projection.x,
                              clip.y / camera.projection.y, -1.0);
    // Keep the distant ocean level as the vehicle banks. Pitch still moves
    // the horizon vertically; yaw still selects the same world-space sky.
    vec3 forward = normalize(-camera.viewRow2.xyz);
    vec3 right = cross(forward, vec3(0.0, 1.0, 0.0));
    right = dot(right, right) > 0.0001 ? normalize(right) : camera.viewRow0.xyz;
    vec3 up = normalize(cross(right, forward));
    worldDirection = right * viewDirection.x + up * viewDirection.y - forward * viewDirection.z;
    gl_Position = vec4(clip, 1.0, 1.0);
}
