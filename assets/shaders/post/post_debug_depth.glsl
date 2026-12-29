#type vertex
#version 460 core
// Full-screen triangle; uv covers [0, 1] over the image (origin bottom-left).
layout(location = 0) in vec2 aPos;
out vec2 uv;
void main() {
    uv = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
#type fragment
#version 460 core
// DEBUG: inspects the depth buffer. The bottom bar is the legend (near on the left).
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel1;
uniform mat4 iInverseProjection = mat4(1.0);
uniform mat4 iInverseView = mat4(1.0);
uniform vec2 iSceneDepthRange = vec2(0.1, 10.0);
uniform float iSceneRadius = 1.0;

// 0 false color of the linear depth, 1 linear grayscale (near = white),
// 2 raw window depth (mostly white: it is non-linear), 3 world space grid.
uniform int mode = 0;

// Red (near) -> yellow -> green -> cyan -> blue (far).
vec3 rainbow(float x) {
    float hue = clamp(x, 0.0, 1.0) * 0.66;
    return clamp(abs(fract(hue + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

void main() {
    float depth = textureLod(iChannel1, uv, 0.0).r;
    vec4 view = iInverseProjection * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    view /= view.w;
    float range = max(iSceneDepthRange.y - iSceneDepthRange.x, 1e-5);
    float linear = clamp((-view.z - iSceneDepthRange.x) / range, 0.0, 1.0);

    if (uv.y < 0.03) {
        FragColor = vec4(mode == 0 ? rainbow(uv.x) : vec3(1.0 - uv.x), 1.0);
        return;
    }
    if (mode == 2) {
        FragColor = vec4(vec3(depth), 1.0);
        return;
    }
    if (depth >= 1.0) {  // background: no geometry
        FragColor = vec4(0.06, 0.06, 0.08, 1.0);
        return;
    }
    vec3 color = mode == 1 ? vec3(1.0 - linear) : rainbow(linear);
    if (mode == 3) {
        // Grid lines every quarter of the scene radius, anchored in world space.
        vec3 world = (iInverseView * view).xyz / max(iSceneRadius * 0.25, 1e-5);
        vec3 lines = 1.0 - clamp(abs(fract(world - 0.5) - 0.5) / max(fwidth(world), vec3(1e-5)) - 0.5, 0.0, 1.0);
        color = vec3(0.12) + lines * 0.85;
    }
    FragColor = vec4(color, 1.0);
}
