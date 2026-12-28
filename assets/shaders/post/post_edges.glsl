#type vertex
#version 460 core
layout(location = 0) in vec2 aPos;
out vec2 uv;
void main() {
    uv = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
#type fragment
#version 460 core
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform vec3 iResolution;
uniform float edgeStrength = 2.0;
float luminance(vec2 pos) {
    return dot(texture(iChannel0, pos).rgb, vec3(0.2126, 0.7152, 0.0722));
}
void main() {
    vec2 pixel = 1.0 / iResolution.xy;
    float gx = -luminance(uv + pixel * vec2(-1, -1)) + luminance(uv + pixel * vec2(1, -1))
             - 2.0 * luminance(uv + pixel * vec2(-1, 0)) + 2.0 * luminance(uv + pixel * vec2(1, 0))
             - luminance(uv + pixel * vec2(-1, 1)) + luminance(uv + pixel * vec2(1, 1));
    float gy = -luminance(uv + pixel * vec2(-1, -1)) - 2.0 * luminance(uv + pixel * vec2(0, -1))
             - luminance(uv + pixel * vec2(1, -1)) + luminance(uv + pixel * vec2(-1, 1))
             + 2.0 * luminance(uv + pixel * vec2(0, 1)) + luminance(uv + pixel * vec2(1, 1));
    float edge = clamp(length(vec2(gx, gy)) * edgeStrength, 0.0, 1.0);
    FragColor = vec4(vec3(edge), texture(iChannel0, uv).a);
}
