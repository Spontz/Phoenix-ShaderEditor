#pragma once

#include <array>
#include <string_view>

namespace shadereditor {
// Inputs that the renderer supplies to every post-processing shader. The names are reserved for
// that shader type; declaring one with a different type is reported as a compile error.
struct PostProcessBuiltIn {
    std::string_view name;
    std::string_view glslType;
};

inline constexpr std::array<PostProcessBuiltIn, 12> kPostProcessBuiltIns {{
    {"iChannel0", "sampler2D"},       // scene color
    {"iChannel1", "sampler2D"},       // scene window depth
    {"iChannel2", "sampler2D"},       // scene color with a mip pyramid, for cheap wide blurs
    {"iResolution", "vec3"},          // framebuffer size in pixels
    {"iTime", "float"},               // playback time in seconds
    {"iProjection", "mat4"},          // projection of the camera that drew the scene
    {"iInverseProjection", "mat4"},   // clip space back to view space
    {"iView", "mat4"},                // world space to view space
    {"iInverseView", "mat4"},         // view space back to world space
    {"iCameraRange", "vec2"},         // near and far clip distances
    {"iSceneDepthRange", "vec2"},     // view distance of the nearest/farthest point of the scene bounds
    {"iSceneRadius", "float"},        // radius of the scene bounding sphere
}};

[[nodiscard]] constexpr const PostProcessBuiltIn* findPostProcessBuiltIn(std::string_view name) {
    for (const auto& builtIn : kPostProcessBuiltIns) {
        if (builtIn.name == name) {
            return &builtIn;
        }
    }
    return nullptr;
}
}  // namespace shadereditor
