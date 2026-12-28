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
uniform sampler2D iChannel1;
uniform float iTime;
uniform vec3 contourColor = vec3(0.1, 0.9, 1.0);
uniform float contourSpacing = 10.0;
uniform float contourWidth = 0.08;
uniform float contourStrength = 0.9;
uniform float contourSpeed = 0.3;

void main() {
    vec4 source = texture(iChannel0, uv);
    float depth = texture(iChannel1, uv).r;

    // Reciprocal window depth spreads perspective depth values near the far plane.
    // It is an artistic scale, not a reconstruction in world units.
    float depthScale = 1.0 / max(1.0 - depth, 0.0001);
    float phase = depthScale / max(contourSpacing, 0.01) - iTime * contourSpeed;
    float distanceToLine = abs(fract(phase + 0.5) - 0.5);
    float width = clamp(contourWidth, 0.001, 0.45);
    float antialias = clamp(fwidth(phase), 0.001, 0.2);
    float line = 1.0 - smoothstep(max(width - antialias, 0.0), width + antialias, distanceToLine);
    float amount = depth < 1.0 ? line * clamp(contourStrength, 0.0, 1.0) : 0.0;
    FragColor = vec4(mix(source.rgb, contourColor, amount), source.a);
}
