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
uniform float cellHeight = 16.0;
uniform vec3 inkColor = vec3(1.0);
uniform vec3 paperColor = vec3(0.0);

// Seven 5-bit rows for space, dot, colon, dash, plus, star, O and hash.
const int glyphs[56] = int[56](
    0,0,0,0,0,0,0, 0,0,0,0,0,12,12, 0,12,12,0,12,12,0,
    0,0,0,31,0,0,0, 0,4,4,31,4,4,0, 0,17,10,31,10,17,0,
    14,17,17,17,17,17,14, 10,31,10,10,31,10,0);
void main() {
    vec2 cell = vec2(max(cellHeight, 7.0) * 0.625, max(cellHeight, 7.0));
    vec2 cellOrigin = floor(gl_FragCoord.xy / cell) * cell;
    vec2 sampleUv = clamp((cellOrigin + cell * 0.5) / iResolution.xy, 0.0, 1.0);
    vec4 source = texture(iChannel0, sampleUv);
    float luminance = dot(source.rgb, vec3(0.2126, 0.7152, 0.0722));
    int glyph = int(clamp(floor(luminance * 8.0), 0.0, 7.0));
    vec2 local = fract(gl_FragCoord.xy / cell);
    int column = int(clamp(floor(local.x * 5.0), 0.0, 4.0));
    int row = int(clamp(floor((1.0 - local.y) * 7.0), 0.0, 6.0));
    bool ink = ((glyphs[glyph * 7 + row] >> (4 - column)) & 1) != 0;
    FragColor = vec4(ink ? inkColor : paperColor, source.a);
}
