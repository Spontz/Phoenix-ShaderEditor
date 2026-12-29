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
// Turns the image into ASCII art: one glyph per cell, chosen by brightness.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;
uniform vec3 iResolution = vec3(1.0);
uniform float cellHeight = 14.0;          // glyph height in pixels
uniform vec3 inkColor = vec3(0.55, 1.0, 0.6);
uniform vec3 paperColor = vec3(0.01, 0.03, 0.02);
uniform float colorAmount = 0.6;          // 0 = inkColor only, 1 = glyphs take scene colors

// Seven 5-bit rows for space, dot, colon, dash, plus, star, O and hash.
const int glyphs[56] = int[56](
    0,0,0,0,0,0,0, 0,0,0,0,0,12,12, 0,12,12,0,12,12,0,
    0,0,0,31,0,0,0, 0,4,4,31,4,4,0, 0,17,10,31,10,17,0,
    14,17,17,17,17,17,14, 10,31,10,10,31,10,0);

void main() {
    // Every pixel of a cell reads the same color at the cell center.
    float height = max(floor(cellHeight), 7.0);
    vec2 cell = vec2(floor(height * 0.625), height);
    vec2 cellOrigin = floor(gl_FragCoord.xy / cell) * cell;
    vec2 sampleUv = clamp((cellOrigin + cell * 0.5) / iResolution.xy, 0.0, 1.0);
    vec4 source = textureLod(iChannel0, sampleUv, 0.0);

    float luminance = dot(source.rgb, vec3(0.2126, 0.7152, 0.0722));
    int glyph = int(clamp(floor(luminance * 9.5), 0.0, 7.0));  // dark backgrounds stay blank
    vec2 local = fract(gl_FragCoord.xy / cell);
    int column = int(local.x * 5.0);
    int row = int((1.0 - local.y) * 7.0);
    bool ink = ((glyphs[glyph * 7 + min(row, 6)] >> (4 - min(column, 4))) & 1) != 0;

    vec3 glyphColor = mix(inkColor, source.rgb / max(max(source.r, max(source.g, source.b)), 0.2), colorAmount);
    FragColor = vec4(ink ? glyphColor : paperColor, source.a);
}
