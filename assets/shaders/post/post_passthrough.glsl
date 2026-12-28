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
void main() {
    FragColor = texture(iChannel0, uv);
}
