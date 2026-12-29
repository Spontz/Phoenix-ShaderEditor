#include "app/platform/FlyModeInput.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>

namespace shadereditor {
namespace {
constexpr int kImGuiIgnoreInput = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard;

// GLFW key codes name physical positions, so WASD stays in place on any keyboard layout.
bool down(GLFWwindow* window, int key) { return glfwGetKey(window, key) == GLFW_PRESS; }
}

void FlyModeInput::capture(GLFWwindow* window) {
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported()) {
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }
    glfwGetCursorPos(window, &lastX_, &lastY_);
    ImGui::GetIO().ConfigFlags |= kImGuiIgnoreInput;
    // The key that started fly mode may still be held.
    escapeDown_ = down(window, GLFW_KEY_ESCAPE);
    exitKeyDown_ = down(window, GLFW_KEY_F);
    playKeyDown_ = down(window, GLFW_KEY_P);
    active_ = true;
}

void FlyModeInput::release(GLFWwindow* window) {
    if (glfwRawMouseMotionSupported()) {
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
    }
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    ImGui::GetIO().ConfigFlags &= ~kImGuiIgnoreInput;
    active_ = false;
}

bool FlyModeInput::poll(GLFWwindow* window, float wheel, float seconds, FlyInput& input) {
    if (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_FALSE) {
        return false;
    }
    const bool escape = down(window, GLFW_KEY_ESCAPE);
    const bool exitKey = down(window, GLFW_KEY_F);
    const bool playKey = down(window, GLFW_KEY_P);
    const bool leave = (escape && !escapeDown_) || (exitKey && !exitKeyDown_);
    input.togglePlayback = playKey && !playKeyDown_;
    escapeDown_ = escape;
    exitKeyDown_ = exitKey;
    playKeyDown_ = playKey;

    double x = 0.0;
    double y = 0.0;
    glfwGetCursorPos(window, &x, &y);
    input.mouseDelta = {static_cast<float>(x - lastX_), static_cast<float>(y - lastY_)};
    lastX_ = x;
    lastY_ = y;

    const auto axis = [window](bool positive, bool negative) { return (positive ? 1.0F : 0.0F) - (negative ? 1.0F : 0.0F); };
    input.move = {axis(down(window, GLFW_KEY_D), down(window, GLFW_KEY_A)),
                  axis(down(window, GLFW_KEY_E) || down(window, GLFW_KEY_SPACE),
                       down(window, GLFW_KEY_Q) || down(window, GLFW_KEY_C)),
                  axis(down(window, GLFW_KEY_W), down(window, GLFW_KEY_S))};
    input.fast = down(window, GLFW_KEY_LEFT_SHIFT) || down(window, GLFW_KEY_RIGHT_SHIFT);
    input.wheel = wheel;
    input.seconds = std::min(seconds, 0.1F);  // no huge jumps after a stall
    return !leave;
}
}  // namespace shadereditor
