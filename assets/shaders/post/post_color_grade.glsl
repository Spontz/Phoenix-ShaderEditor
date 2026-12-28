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
uniform vec3 tint = vec3(1.0, 0.8, 0.65);
uniform float saturation = 0.8;
void main() {
    vec4 source = texture(iChannel0, uv);
    float luminance = dot(source.rgb, vec3(0.2126, 0.7152, 0.0722));
    FragColor = vec4(mix(vec3(luminance), source.rgb, saturation) * tint, source.a);
}
