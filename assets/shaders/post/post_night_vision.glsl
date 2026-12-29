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
// Night vision goggles: light amplification, green phosphor, sensor noise and two round
// eyepieces.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform vec3 iResolution = vec3(1.0);
uniform float iTime = 0.0;

uniform float gain = 2.2;
uniform float noiseAmount = 0.16;
uniform float eyepieceSize = 0.62;  // radius relative to the image height

void main() {
    vec3 source = textureLod(iChannel0, uv, 0.0).rgb;
    float light = dot(source, vec3(0.3, 0.6, 0.1));
    float amplified = 1.0 - exp(-light * gain * 1.6);

    float noise = fract(sin(dot(gl_FragCoord.xy + fract(iTime * 13.7) * 613.0, vec2(12.9898, 78.233))) * 43758.5453);
    amplified += (noise - 0.5) * noiseAmount;
    amplified *= 0.92 + 0.08 * sin(gl_FragCoord.y * 3.14159);

    // Two overlapping circles, like binocular tubes.
    vec2 p = (gl_FragCoord.xy - 0.5 * iResolution.xy) / iResolution.y;
    float separation = 0.32;
    float tube = min(length(p - vec2(separation, 0.0)), length(p + vec2(separation, 0.0)));
    float mask = smoothstep(eyepieceSize, eyepieceSize - 0.12, tube);

    FragColor = vec4(vec3(0.15, 1.0, 0.25) * amplified * mask, 1.0);
}
