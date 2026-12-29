#pragma once

#include "app/platform/FlyModeInput.h"
#include "app/platform/WindowContext.h"
#include "app/workspace/DiagnosticsState.h"
#include "app/workspace/WorkspaceController.h"
#include "ui/dockspace/DockspaceHost.h"
#include "ui/panels/DiagnosticsPanel.h"
#include "ui/panels/ModelInfoPanel.h"
#include "ui/panels/RenderViewPanel.h"
#include "ui/panels/ShaderEditorPanel.h"
#include "ui/panels/ShaderErrorsPanel.h"
#include "ui/panels/UniformsPanel.h"
#include "ui/widgets/DocumentDialogs.h"
#include "imgui_color_text_edit/TextEditor.h"

#include <imgui.h>

#include <glm/vec4.hpp>

#include <filesystem>

namespace shadereditor {
// Owns the window lifetime and renders all top-level dockable panels.
class Application {
  public:
    Application();
    bool initialize();
    int run();
    void shutdown();

    [[nodiscard]] WorkspaceController& workspace() { return workspace_; }

  private:
    // Example shaders live under the runtime assets folder next to the executable.
    bool loadExampleShaders();
    bool openShaderFromDialog();
    bool saveShaderAsFromDialog();
    bool openImageForUniform(const std::string& uniformName);
    // Prompts for a 3D model file (glTF/GLB/FBX/OBJ/etc., anything Assimp supports) and imports
    // it as the new preview render target.
    bool openModelFromDialog();
    // Each major tool panel is drawn independently so ImGui docking can rearrange them.
    void drawMainMenu();
    void drawWorkspaceHost();
    void drawShaderEditorWindow();
    void drawRenderViewWindow();
    void drawUniformsWindow();
    void drawDiagnosticsWindow();
    void drawShaderErrorsWindow();
    void drawShaderHelpWindow();
    void drawConfigurationWindow();
    void drawModelInfoWindow();
    void registerPanels();
    void drawUi();
    // Fly mode: capture the mouse and move the camera with WASD until Esc or F.
    void startFlyMode();
    void stopFlyMode();
    void updateFlyMode();
    // Crosshair and key help drawn over the preview while flying.
    void drawFlyOverlay(const ImVec2& imageMin, const ImVec2& imageSize);
    void loadApplicationSettings();
    void saveApplicationSettings();
    void applyEditorTextScale();
    void applyVsyncSetting();

    // Native window + OpenGL context bootstrap.
    WindowContext windowContext_;
    FlyModeInput flyModeInput_;
    // Shared log stream rendered by the diagnostics UI.
    DiagnosticsState diagnostics_;
    // Central document, uniform and preview state.
    WorkspaceController workspace_;
    DockspaceHost dockspaceHost_;
    ShaderEditorPanel shaderEditorPanel_;
    ShaderEditorPanel postEditorPanel_;
    RenderViewPanel renderViewPanel_;
    UniformsPanel uniformsPanel_;
    DiagnosticsPanel diagnosticsPanel_;
    ShaderErrorsPanel shaderErrorsPanel_;
    ModelInfoPanel modelInfoPanel_;
    DocumentDialogs documentDialogs_;
    // Runtime paths for the bundled example shaders.
    std::filesystem::path exampleShaderPath_;
    std::filesystem::path pixelLightingShaderPath_;
    std::filesystem::path shaderDialogDirectory_;
    std::filesystem::path postShaderDialogDirectory_;
    std::filesystem::path modelDialogDirectory_;
    bool showShaderEditor_ {true};
    bool showRenderView_ {true};
    bool showUniforms_ {true};
    bool showDiagnostics_ {false};
    bool showShaderErrors_ {true};
    bool showShaderHelp_ {false};
    bool showConfiguration_ {false};
    bool showModelInfo_ {false};
    bool showSearch_ {false};
    bool showReplace_ {false};
    bool focusSearch_ {false};
    std::string searchText_;
    std::string replaceText_;
    std::string searchStatus_;
    TextEditor shaderEditor_;
    TextEditor postEditor_;
    float editorTextScale_ {1.0F};
    bool vsyncEnabled_ {true};
    glm::vec4 renderBackgroundColor_ {0.09F, 0.10F, 0.13F, 1.0F};
    // Dear ImGui persists its dock layout beside the executable, never in the runtime assets tree.
    std::string imguiIniPath_;
    std::filesystem::path settingsPath_;
};
}  // namespace shadereditor
