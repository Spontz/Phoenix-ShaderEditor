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
// Oil painting (Kuwahara filter): each pixel takes the average of its most uniform quadrant,
// which flattens detail into brush strokes while keeping edges sharp.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;

uniform int brushRadius = 3;          // 1 - 6 pixels
uniform float brushSpacing = 1.5;     // pixels between samples (bigger strokes, same cost)
uniform float saturation = 1.2;

void main() {
    int radius = clamp(brushRadius, 1, 6);
    vec2 texel = brushSpacing / vec2(textureSize(iChannel0, 0));

    // Mean and variance of the four quadrants around the pixel.
    vec3 sum[4] = vec3[](vec3(0), vec3(0), vec3(0), vec3(0));
    vec3 squared[4] = vec3[](vec3(0), vec3(0), vec3(0), vec3(0));
    const vec2 directions[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1));
    for (int y = 0; y <= radius; ++y) {
        for (int x = 0; x <= radius; ++x) {
            for (int q = 0; q < 4; ++q) {
                vec3 color = textureLod(iChannel0, uv + directions[q] * vec2(x, y) * texel, 0.0).rgb;
                sum[q] += color;
                squared[q] += color * color;
            }
        }
    }

    float count = float((radius + 1) * (radius + 1));
    float bestVariance = 1e20;
    vec3 result = vec3(0.0);
    for (int q = 0; q < 4; ++q) {
        vec3 mean = sum[q] / count;
        vec3 variance = abs(squared[q] / count - mean * mean);
        float total = variance.r + variance.g + variance.b;
        if (total < bestVariance) {
            bestVariance = total;
            result = mean;
        }
    }
    float luminance = dot(result, vec3(0.2126, 0.7152, 0.0722));
    FragColor = vec4(mix(vec3(luminance), result, saturation), textureLod(iChannel0, uv, 0.0).a);
}
