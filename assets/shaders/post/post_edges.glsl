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
// Sobel edge detector on the color luminance.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform float edgeStrength = 2.0;
uniform vec3 edgeColor = vec3(0.6, 1.0, 0.9);
uniform float sourceAmount = 0.0;  // 0 = edges only, 1 = edges over the original image

// Luminance of the pixel at `position`, clamped to the image (no filtering needed).
float luminance(ivec2 position, ivec2 limit) {
    vec3 color = texelFetch(iChannel0, clamp(position, ivec2(0), limit), 0).rgb;
    return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 limit = textureSize(iChannel0, 0) - 1;

    // The eight neighbors are read once and shared by both gradient directions.
    float tl = luminance(p + ivec2(-1, 1), limit), tc = luminance(p + ivec2(0, 1), limit), tr = luminance(p + ivec2(1, 1), limit);
    float ml = luminance(p + ivec2(-1, 0), limit), mr = luminance(p + ivec2(1, 0), limit);
    float bl = luminance(p + ivec2(-1, -1), limit), bc = luminance(p + ivec2(0, -1), limit), br = luminance(p + ivec2(1, -1), limit);
    float gx = (tr + 2.0 * mr + br) - (tl + 2.0 * ml + bl);
    float gy = (tl + 2.0 * tc + tr) - (bl + 2.0 * bc + br);

    float edge = clamp(length(vec2(gx, gy)) * edgeStrength, 0.0, 1.0);
    vec4 source = texelFetch(iChannel0, p, 0);
    FragColor = vec4(mix(source.rgb * sourceAmount, edgeColor, edge), source.a);
}
