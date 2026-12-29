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
// Identity filter: shows the scene exactly as rendered. Load it to remove other effects.
in vec2 uv;
out vec4 FragColor;
uniform sampler2D iChannel0;  // scene color

void main() {
    FragColor = texture(iChannel0, uv);
}
