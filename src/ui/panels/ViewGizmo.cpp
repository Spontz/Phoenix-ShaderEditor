#include "ui/panels/ViewGizmo.h"

#include <glm/mat3x3.hpp>

#include <algorithm>
#include <array>

namespace shadereditor {
namespace {
struct AxisHandle {
    glm::vec3 direction;
    const char* label;  // only positive axes are labelled
    ImU32 color;
    ImU32 faded;
    ImVec2 position;
    float depth;        // view space z: larger is closer to the viewer
};

float distanceSquared(const ImVec2& a, const ImVec2& b) {
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}
}  // namespace

ViewGizmoAction drawViewGizmo(const glm::mat4& view, const ImVec2& imageMin, const ImVec2& imageSize, bool interactive) {
    ViewGizmoAction action;
    const float unit = ImGui::GetFontSize();
    const float length = unit * 3.0F;
    const float knob = unit * 0.7F;
    const float radius = length + knob;
    const ImVec2 center(imageMin.x + imageSize.x - radius - unit * 0.6F, imageMin.y + radius + unit * 0.6F);

    const ImU32 red = IM_COL32(246, 54, 82, 255);
    const ImU32 green = IM_COL32(122, 176, 32, 255);
    const ImU32 blue = IM_COL32(47, 132, 227, 255);
    std::array<AxisHandle, 6> axes {{
        {{1.0F, 0.0F, 0.0F}, "X", red, IM_COL32(246, 54, 82, 90), {}, 0.0F},
        {{-1.0F, 0.0F, 0.0F}, nullptr, red, IM_COL32(246, 54, 82, 90), {}, 0.0F},
        {{0.0F, 1.0F, 0.0F}, "Y", green, IM_COL32(122, 176, 32, 90), {}, 0.0F},
        {{0.0F, -1.0F, 0.0F}, nullptr, green, IM_COL32(122, 176, 32, 90), {}, 0.0F},
        {{0.0F, 0.0F, 1.0F}, "Z", blue, IM_COL32(47, 132, 227, 90), {}, 0.0F},
        {{0.0F, 0.0F, -1.0F}, nullptr, blue, IM_COL32(47, 132, 227, 90), {}, 0.0F},
    }};

    // Rotating each world axis into view space gives its direction on screen (ImGui y points down).
    const glm::mat3 rotation(view);
    for (auto& axis : axes) {
        const glm::vec3 seen = rotation * axis.direction;
        axis.position = ImVec2(center.x + seen.x * length, center.y - seen.y * length);
        axis.depth = seen.z;
    }
    // Painter's order: far handles first.
    std::sort(axes.begin(), axes.end(), [](const AxisHandle& a, const AxisHandle& b) { return a.depth < b.depth; });

    bool dragging = false;
    bool clicked = false;
    if (interactive) {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(center.x - radius, center.y - radius));
        ImGui::InvisibleButton("##viewGizmo", ImVec2(radius * 2.0F, radius * 2.0F));
        action.hovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
        dragging = ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left);
        if (dragging) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            action.orbitDelta = {delta.x, delta.y};
        }
        if (ImGui::IsItemDeactivated()) {
            const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0F);
            const float threshold = ImGui::GetIO().MouseDragThreshold;
            clicked = moved.x * moved.x + moved.y * moved.y <= threshold * threshold;
        }
        ImGui::SetCursorScreenPos(cursor);
    }

    // The front-most handle under the mouse wins.
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const AxisHandle* hoveredAxis = nullptr;
    if (action.hovered && !dragging) {
        for (const auto& axis : axes) {
            if (distanceSquared(mouse, axis.position) <= knob * knob * 1.7F) {
                hoveredAxis = &axis;
            }
        }
    }
    if (clicked && hoveredAxis != nullptr) {
        const bool alreadyFacing = hoveredAxis->depth > 0.99F;
        action.lookFrom = alreadyFacing ? -hoveredAxis->direction : hoveredAxis->direction;
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    if (action.hovered) {
        drawList->AddCircleFilled(center, radius + unit * 0.2F, IM_COL32(255, 255, 255, 35), 48);
    }
    for (const auto& axis : axes) {
        if (axis.label != nullptr) {
            drawList->AddLine(center, axis.position, axis.color, 2.5F);
            drawList->AddCircleFilled(axis.position, knob, axis.color);
            const ImVec2 size = ImGui::CalcTextSize(axis.label);
            drawList->AddText(ImVec2(axis.position.x - size.x * 0.5F, axis.position.y - size.y * 0.5F),
                              IM_COL32(10, 10, 10, 255), axis.label);
        } else {
            drawList->AddCircleFilled(axis.position, knob, axis.faded);
            drawList->AddCircle(axis.position, knob, axis.color, 0, 1.5F);
        }
        if (&axis == hoveredAxis) {
            drawList->AddCircle(axis.position, knob + 1.5F, IM_COL32_WHITE, 0, 2.0F);
        }
    }
    return action;
}
}  // namespace shadereditor
