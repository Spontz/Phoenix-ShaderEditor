#pragma once

#include <imgui.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <optional>

namespace shadereditor {
// What the user did with the navigation gizmo this frame.
struct ViewGizmoAction {
    bool hovered {false};               // the mouse belongs to the gizmo, not to the preview
    glm::vec2 orbitDelta {0.0F, 0.0F};  // dragging on the gizmo, in screen pixels
    std::optional<glm::vec3> lookFrom;  // world axis the user clicked
};

// Blender style navigation gizmo drawn in the top right corner of the preview image: it shows the
// world axes as the camera sees them (Y is up, as in the shaders). Clicking an axis views the
// scene from it, clicking the axis already facing the user switches to the opposite one.
// With `interactive` false (scene cameras) it only displays the orientation.
ViewGizmoAction drawViewGizmo(const glm::mat4& view, const ImVec2& imageMin, const ImVec2& imageSize, bool interactive);
}  // namespace shadereditor
