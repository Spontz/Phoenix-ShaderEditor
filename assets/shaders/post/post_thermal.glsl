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
// Thermal camera: brightness and proximity become "heat", mapped to a false color ramp.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform sampler2D iChannel1;
uniform sampler2D iChannel2;
uniform mat4 iProjection = mat4(1.0);
uniform vec2 iSceneDepthRange = vec2(0.1, 10.0);
uniform float iTime = 0.0;

uniform float proximityHeat = 0.35;  // warmer when closer to the camera
uniform float sensorBlur = 1.5;      // mip level, thermal sensors are soft
uniform float noiseAmount = 0.04;

// Black, purple, red, orange, yellow, white.
vec3 thermalRamp(float heat) {
    const vec3 stops[6] = vec3[](vec3(0.0, 0.0, 0.05), vec3(0.3, 0.0, 0.55), vec3(0.85, 0.1, 0.35),
                                 vec3(1.0, 0.45, 0.0), vec3(1.0, 0.9, 0.1), vec3(1.0));
    float scaled = clamp(heat, 0.0, 1.0) * 5.0;
    int index = min(int(scaled), 4);
    return mix(stops[index], stops[index + 1], scaled - float(index));
}

void main() {
    vec3 color = textureLod(iChannel2, uv, sensorBlur).rgb;
    float heat = dot(color, vec3(0.3, 0.55, 0.15)) * 0.75;

    float depth = textureLod(iChannel1, uv, 0.0).r;
    if (depth < 1.0) {
        float distance = iProjection[3][2] / (depth * 2.0 - 1.0 + iProjection[2][2]);
        float proximity = 1.0 - clamp((distance - iSceneDepthRange.x) / max(iSceneDepthRange.y - iSceneDepthRange.x, 1e-5), 0.0, 1.0);
        heat += proximity * proximityHeat + 0.12;
    } else {
        heat *= 0.3;  // the sky and background are cold
    }
    float noise = fract(sin(dot(floor(gl_FragCoord.xy / 2.0) + fract(iTime) * 91.0, vec2(12.9898, 78.233))) * 43758.5453);
    heat += (noise - 0.5) * noiseAmount;
    FragColor = vec4(thermalRamp(heat), 1.0);
}
