#include "catch2/catch_test_macros.hpp"

#include "ui/panels/ViewGizmo.h"

#include <glm/geometric.hpp>

namespace {
// Runs ImGui without a window or renderer and feeds it mouse events.
struct GizmoHarness {
    bool interactive {true};
    glm::vec2 orbitTotal {0.0F, 0.0F};
    std::optional<glm::vec3> lookFrom;
    bool hovered {false};
    ImVec2 center;
    float unit {0.0F};

    GizmoHarness() {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(400.0F, 300.0F);
        io.DeltaTime = 1.0F / 60.0F;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        frame();
    }
    ~GizmoHarness() { ImGui::DestroyContext(); }

    // Identity view: the camera looks down -Z, so +Z faces the user.
    void frame() {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(400.0F, 300.0F));
        ImGui::Begin("Render", nullptr, ImGuiWindowFlags_NoDecoration);
        const auto action = shadereditor::drawViewGizmo(glm::mat4(1.0F), ImVec2(0.0F, 0.0F), ImVec2(400.0F, 300.0F), interactive);
        unit = ImGui::GetFontSize();
        center = ImVec2(400.0F - unit * 4.3F, unit * 4.3F);
        ImGui::End();
        ImGui::EndFrame();
        orbitTotal += action.orbitDelta;
        hovered = action.hovered;
        if (action.lookFrom) lookFrom = action.lookFrom;
    }
    void move(float x, float y) { ImGui::GetIO().AddMousePosEvent(x, y); frame(); }
    void button(bool down) { ImGui::GetIO().AddMouseButtonEvent(0, down); frame(); frame(); }
    void click(float x, float y) { move(x, y); frame(); button(true); button(false); }
};
}

TEST_CASE("navigation gizmo snaps to clicked axes and orbits on drag") {
    GizmoHarness gizmo;
    const float axisLength = gizmo.unit * 3.0F;

    gizmo.click(gizmo.center.x + axisLength, gizmo.center.y);
    REQUIRE(gizmo.hovered);
    REQUIRE(gizmo.lookFrom == glm::vec3(1.0F, 0.0F, 0.0F));

    gizmo.lookFrom.reset();
    gizmo.click(gizmo.center.x, gizmo.center.y - axisLength);
    REQUIRE(gizmo.lookFrom == glm::vec3(0.0F, 1.0F, 0.0F));

    // The axis already facing the viewer switches to the opposite side.
    gizmo.lookFrom.reset();
    gizmo.click(gizmo.center.x, gizmo.center.y);
    REQUIRE(gizmo.lookFrom == glm::vec3(0.0F, 0.0F, -1.0F));

    gizmo.lookFrom.reset();
    gizmo.move(gizmo.center.x, gizmo.center.y);
    gizmo.button(true);
    gizmo.move(gizmo.center.x - 30.0F, gizmo.center.y + 20.0F);
    gizmo.move(gizmo.center.x - 60.0F, gizmo.center.y + 40.0F);
    gizmo.button(false);
    REQUIRE(glm::length(gizmo.orbitTotal) > 0.0F);
    REQUIRE(!gizmo.lookFrom);

    // Away from the gizmo the preview keeps the mouse.
    gizmo.move(20.0F, 250.0F);
    gizmo.frame();
    REQUIRE(!gizmo.hovered);

    // Scene cameras: display only.
    gizmo.interactive = false;
    gizmo.click(gizmo.center.x + axisLength, gizmo.center.y);
    REQUIRE(!gizmo.hovered);
    REQUIRE(!gizmo.lookFrom);
}
