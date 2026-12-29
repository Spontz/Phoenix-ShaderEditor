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
// Old CRT television: curved glass, scanlines, RGB phosphor mask, bleed and vignette.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform vec3 iResolution = vec3(1.0);
uniform float iTime = 0.0;

uniform float curvature = 0.08;
uniform float scanlineStrength = 0.3;
uniform float maskStrength = 0.25;
uniform float colorBleed = 0.0015;
uniform float brightness = 1.25;

void main() {
    // Barrel distortion of the screen.
    vec2 centered = uv * 2.0 - 1.0;
    centered *= 1.0 + curvature * dot(centered.yx, centered.yx);
    vec2 p = centered * 0.5 + 0.5;
    if (any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0)))) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 color = vec3(textureLod(iChannel0, p + vec2(colorBleed, 0.0), 0.0).r,
                      textureLod(iChannel0, p, 0.0).g,
                      textureLod(iChannel0, p - vec2(colorBleed, 0.0), 0.0).b);

    float scan = sin((p.y * iResolution.y / 3.0 + iTime * 2.0) * 6.2831853) * 0.5 + 0.5;
    color *= 1.0 - scanlineStrength * scan;
    // Vertical red/green/blue phosphor stripes.
    int stripe = int(gl_FragCoord.x) % 3;
    vec3 mask = vec3(stripe == 0, stripe == 1, stripe == 2);
    color *= mix(vec3(1.0), mask * 1.8, maskStrength);
    color *= pow(clamp(16.0 * p.x * p.y * (1.0 - p.x) * (1.0 - p.y), 0.0, 1.0), 0.18);
    FragColor = vec4(color * brightness, 1.0);
}
