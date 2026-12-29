#include "app/application/Application.h"
#include "ui/panels/ViewGizmo.h"

#include <shadereditor_version.h>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/common.hpp>
#include <glm/mat2x2.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_stdlib.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shobjidl.h>
#include <wrl/client.h>
#endif

#include <algorithm>
#include <array>
#include <charconv>
#include <cfloat>
#include <cwchar>
#include <fstream>
#include <cmath>
#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace shadereditor {
namespace {
constexpr float kDefaultEditorTextScale = 1.0F;
constexpr float kMinEditorTextScale = 0.75F;
constexpr float kMaxEditorTextScale = 2.0F;

std::string formatShaderSource(const std::string& source) {
    std::istringstream input(source);
    std::ostringstream output;
    std::string line;
    int indent = 0;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto first = line.find_first_not_of(" \t");
        const std::string trimmed = first == std::string::npos ? std::string {} : line.substr(first);
        if (trimmed.empty()) {
            continue;
        }
        if (trimmed.rfind("#type ", 0) == 0) {
            indent = 0;
            if (trimmed == "#type fragment" && output.tellp() > std::streampos(0)) {
                output << "\n\n";
            }
            output << trimmed << '\n';
            continue;
        }

        std::string chunk;
        auto emitChunk = [&]() {
            const auto chunkStart = chunk.find_first_not_of(" \t");
            if (chunkStart != std::string::npos) {
                output << std::string(static_cast<std::size_t>(indent) * 4U, ' ')
                       << chunk.substr(chunkStart) << '\n';
            }
            chunk.clear();
        };
        for (const char character : trimmed) {
            if (character == '{') {
                emitChunk();
                output << std::string(static_cast<std::size_t>(indent) * 4U, ' ') << "{" << '\n';
                ++indent;
            } else if (character == '}') {
                emitChunk();
                indent = std::max(0, indent - 1);
                output << std::string(static_cast<std::size_t>(indent) * 4U, ' ') << "}" << '\n';
            } else if (character == ';') {
                chunk += character;
                emitChunk();
            } else {
                chunk += character;
            }
        }
        emitChunk();
    }
    return output.str();
}

std::filesystem::path executableDirectory() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    while (true) {
        const DWORD copied = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (copied == 0) {
            break;
        }
        if (copied < buffer.size() - 1) {
            buffer.resize(copied);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
#endif
    // Non-Windows builds fall back to the process working directory until a dedicated helper is needed.
    return std::filesystem::current_path();
}

std::optional<float> parseFloatSetting(std::string_view text) {
    float value = 0.0F;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto [ptr, error] = std::from_chars(begin, end, value);
    if (error != std::errc {} || ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

std::optional<bool> parseBoolSetting(std::string_view text) {
    if (text == "1" || text == "true") {
        return true;
    }
    if (text == "0" || text == "false") {
        return false;
    }
    return std::nullopt;
}

#ifdef _WIN32
std::optional<std::filesystem::path> openFileDialog(
    const wchar_t* title,
    const wchar_t* filter,
    const std::filesystem::path& initialDirectory,
    DiagnosticsState& diagnostics) {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE) {
        diagnostics.addError("Could not initialize native file dialog: " + std::to_string(initialized));
        return std::nullopt;
    }
    struct ComGuard {
        bool uninitialize;
        ~ComGuard() { if (uninitialize) CoUninitialize(); }
    } guard {SUCCEEDED(initialized)};
    const auto check = [&](HRESULT result, const char* operation) {
        if (FAILED(result)) {
            diagnostics.addError(std::string(operation) + ": " + std::to_string(result));
            return false;
        }
        return true;
    };
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (!check(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(dialog.GetAddressOf())), "Could not create native file dialog")) {
        return std::nullopt;
    }
    std::vector<COMDLG_FILTERSPEC> filters;
    for (const wchar_t* entry = filter; *entry != L'\0';) {
        const wchar_t* name = entry;
        entry += std::wcslen(entry) + 1;
        const wchar_t* pattern = entry;
        entry += std::wcslen(entry) + 1;
        filters.push_back({name, pattern});
    }
    FILEOPENDIALOGOPTIONS options {};
    if (!check(dialog->GetOptions(&options), "Could not read file dialog options") ||
        !check(dialog->SetOptions(options | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM |
                                  FOS_NOCHANGEDIR), "Could not set file dialog options") ||
        !check(dialog->SetTitle(title), "Could not set file dialog title") ||
        !check(dialog->SetFileTypes(static_cast<UINT>(filters.size()), filters.data()),
               "Could not set file dialog filters")) {
        return std::nullopt;
    }
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if (!check(SHCreateItemFromParsingName(initialDirectory.c_str(), nullptr,
                                          IID_PPV_ARGS(folder.GetAddressOf())),
               "Could not resolve file dialog directory") ||
        !check(dialog->SetFolder(folder.Get()), "Could not set file dialog directory")) {
        return std::nullopt;
    }
    const HRESULT shown = dialog->Show(nullptr);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        return std::nullopt;
    }
    if (!check(shown, "Could not show native file dialog")) {
        return std::nullopt;
    }
    Microsoft::WRL::ComPtr<IShellItem> selected;
    if (!check(dialog->GetResult(selected.GetAddressOf()), "Could not read file dialog selection")) {
        return std::nullopt;
    }
    PWSTR selectedPath = nullptr;
    if (!check(selected->GetDisplayName(SIGDN_FILESYSPATH, &selectedPath),
               "Could not read selected file path")) {
        return std::nullopt;
    }
    const std::filesystem::path path(selectedPath);
    CoTaskMemFree(selectedPath);
    return path;
}

// "Save As" needs a native save dialog (as opposed to the open dialog above), which lets the
// user type a brand-new file name rather than requiring an existing file to be selected.
std::optional<std::filesystem::path> saveFileDialog(
    const wchar_t* title,
    const wchar_t* filter,
    const wchar_t* defaultExtension,
    const std::filesystem::path& initialDirectory,
    const std::filesystem::path& suggestedFileName) {
    std::vector<wchar_t> pathBuffer(32768, L'\0');
    const std::wstring suggestedFileNameString = suggestedFileName.wstring();
    if (!suggestedFileNameString.empty()) {
        const std::size_t copyLength = std::min(suggestedFileNameString.size(), pathBuffer.size() - 1);
        std::copy_n(suggestedFileNameString.begin(), copyLength, pathBuffer.begin());
    }
    OPENFILENAMEW dialog {};
    dialog.lStructSize = sizeof(dialog);
    dialog.lpstrTitle = title;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = pathBuffer.data();
    dialog.nMaxFile = static_cast<DWORD>(pathBuffer.size());
    const std::wstring initialDirectoryString = initialDirectory.wstring();
    dialog.lpstrInitialDir = initialDirectoryString.c_str();
    dialog.lpstrDefExt = defaultExtension;
    dialog.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&dialog)) {
        return std::nullopt;
    }
    return std::filesystem::path(pathBuffer.data());
}
#endif
}

Application::Application()
    : workspace_(diagnostics_),
      shaderEditorPanel_(workspace_),
      postEditorPanel_(workspace_),
      renderViewPanel_(workspace_),
      uniformsPanel_(workspace_),
      diagnosticsPanel_(diagnostics_),
      shaderErrorsPanel_(diagnostics_),
      modelInfoPanel_(workspace_) {
    shaderEditor_.SetLanguageDefinition(TextEditor::LanguageDefinition::GLSL());
    postEditor_.SetLanguageDefinition(TextEditor::LanguageDefinition::GLSL());
}

bool Application::initialize() {
    const std::string windowTitle = "Phoenix GLSL shader editor v." SHADEREDITOR_VERSION_TIMESTAMP;
    if (!windowContext_.initialize(1600, 900, windowTitle.c_str())) {
        return false;
    }
    settingsPath_ = executableDirectory() / "shader_editor_settings.ini";
    loadApplicationSettings();
    workspace_.setRenderBackgroundColor(renderBackgroundColor_);
    applyVsyncSetting();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    imguiIniPath_ = (executableDirectory() / "imgui.ini").string();
    io.IniFilename = imguiIniPath_.c_str();
#ifdef IMGUI_HAS_DOCK
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
#else
    diagnostics_.addError("Installed ImGui package does not expose docking support. Reinstall imgui with the vcpkg feature 'docking-experimental'.");
#endif
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(windowContext_.window(), true);
    ImGui_ImplOpenGL3_Init("#version 460");

    registerPanels();
    const std::filesystem::path runtimeAssetsDirectory = executableDirectory() / "assets" / "shaders";
    exampleShaderPath_ = runtimeAssetsDirectory / "model_basic.glsl";
    pixelLightingShaderPath_ = runtimeAssetsDirectory / "model_pixel_lighting.glsl";
    diagnostics_.addInfo("Runtime assets directory: " + runtimeAssetsDirectory.string());
    loadExampleShaders();
    if (!workspace_.openPostProcessShader(runtimeAssetsDirectory / "post" / "post_passthrough.glsl")) {
        diagnostics_.addError("Could not load the default post-processing shader.");
    }
    diagnostics_.addInfo("Application initialized.");
    return true;
}

int Application::run() {
    diagnostics_.addInfo("Using backend: " + windowContext_.backend());
    diagnostics_.addInfo("Application running.");

    while (!glfwWindowShouldClose(windowContext_.window())) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        drawUi();

        ImGui::Render();
        int displayWidth = 0;
        int displayHeight = 0;
        glfwGetFramebufferSize(windowContext_.window(), &displayWidth, &displayHeight);
        glViewport(0, 0, displayWidth, displayHeight);
        glClearColor(0.08F, 0.08F, 0.10F, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(windowContext_.window());
    }

    return 0;
}

void Application::shutdown() {
    saveApplicationSettings();
    workspace_.releaseOpenGlResources();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    windowContext_.shutdown();
    diagnostics_.addInfo("Application shutdown.");
}

void Application::registerPanels() {
    dockspaceHost_.registerPanel("shader-editor");
    dockspaceHost_.registerPanel("render-view");
    dockspaceHost_.registerPanel("uniforms");
    dockspaceHost_.registerPanel("diagnostics");
    dockspaceHost_.registerPanel("shader-errors");
    dockspaceHost_.registerPanel("configuration");
    dockspaceHost_.registerPanel("model-info");
}

void Application::startFlyMode() {
    renderViewPanel_.enterFlyMode();
    flyModeInput_.capture(windowContext_.window());
}

void Application::stopFlyMode() {
    flyModeInput_.release(windowContext_.window());
    renderViewPanel_.exitFlyMode();
}

void Application::updateFlyMode() {
    if (!flyModeInput_.active()) {
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    FlyInput input;
    if (!flyModeInput_.poll(windowContext_.window(), io.MouseWheel, io.DeltaTime, input)) {
        stopFlyMode();
        return;
    }
    renderViewPanel_.updateFlyMode(input);
}

void Application::drawFlyOverlay(const ImVec2& imageMin, const ImVec2& imageSize) {
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 center(imageMin.x + imageSize.x * 0.5F, imageMin.y + imageSize.y * 0.5F);
    drawList->AddCircleFilled(center, 2.5F, IM_COL32(255, 255, 255, 220));
    drawList->AddCircle(center, 3.5F, IM_COL32(0, 0, 0, 160));

    char speed[32] {};
    std::snprintf(speed, sizeof(speed), "x%.2f", workspace_.renderSession().interactionState.flySpeed);
    const std::string help = std::string("FLY MODE - WASD move, E/Space up, Q/C down, Shift fast\n") +
                             "Wheel speed " + speed + ", P play/pause, Esc or F exit";
    const ImVec2 textSize = ImGui::CalcTextSize(help.c_str());
    const ImVec2 textPosition(imageMin.x + 10.0F, imageMin.y + imageSize.y - textSize.y - 10.0F);
    drawList->PushClipRect(imageMin, ImVec2(imageMin.x + imageSize.x, imageMin.y + imageSize.y), true);
    drawList->AddRectFilled(ImVec2(textPosition.x - 6.0F, textPosition.y - 4.0F),
                            ImVec2(textPosition.x + textSize.x + 6.0F, textPosition.y + textSize.y + 4.0F),
                            IM_COL32(0, 0, 0, 160), 4.0F);
    drawList->AddText(textPosition, IM_COL32(255, 255, 255, 230), help.c_str());
    drawList->PopClipRect();
}

void Application::drawUi() {
    // Camera movement is applied first so the preview renders this frame's position.
    updateFlyMode();
    // Keyboard shortcuts are dispatched before panels draw so menu actions and buttons stay in sync.
    if (ImGui::IsKeyDown(ImGuiMod_Ctrl) && ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
        shaderEditorPanel_.pressCtrlEnter();
    }
    if (ImGui::IsKeyDown(ImGuiMod_Ctrl) && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        workspace_.handleKeyChord("Ctrl+S");
    }

    drawWorkspaceHost();
    drawShaderEditorWindow();
    drawRenderViewWindow();
    drawUniformsWindow();
    drawDiagnosticsWindow();
    drawShaderErrorsWindow();
    drawShaderHelpWindow();
    drawConfigurationWindow();
    drawModelInfoWindow();
}

void Application::loadApplicationSettings() {
    if (settingsPath_.empty() || !std::filesystem::exists(settingsPath_)) {
        diagnostics_.addInfo("Using default application settings.");
        return;
    }

    std::ifstream input(settingsPath_);
    if (!input) {
        diagnostics_.addError("Could not open settings file: " + settingsPath_.string());
        return;
    }

    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            diagnostics_.addError("Invalid settings entry: " + line);
            continue;
        }
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        if (key == "editorTextScale") {
            const auto parsed = parseFloatSetting(value);
            if (parsed) {
                editorTextScale_ = std::clamp(*parsed, kMinEditorTextScale, kMaxEditorTextScale);
            } else {
                diagnostics_.addError("Invalid editorTextScale setting: " + value);
            }
        } else if (key == "vsyncEnabled") {
            const auto parsed = parseBoolSetting(value);
            if (parsed) {
                vsyncEnabled_ = *parsed;
            } else {
                diagnostics_.addError("Invalid vsyncEnabled setting: " + value);
            }
        } else if (key == "renderBackgroundColor") {
            std::istringstream stream(value);
            glm::vec4 color = renderBackgroundColor_;
            char comma1 = '\0';
            char comma2 = '\0';
            char comma3 = '\0';
            if (stream >> color.r >> comma1 >> color.g >> comma2 >> color.b >> comma3 >> color.a &&
                comma1 == ',' && comma2 == ',' && comma3 == ',' &&
                std::isfinite(color.r) && std::isfinite(color.g) && std::isfinite(color.b) && std::isfinite(color.a)) {
                renderBackgroundColor_ = glm::vec4(
                    std::clamp(color.r, 0.0F, 1.0F),
                    std::clamp(color.g, 0.0F, 1.0F),
                    std::clamp(color.b, 0.0F, 1.0F),
                    std::clamp(color.a, 0.0F, 1.0F));
            } else {
                diagnostics_.addError("Invalid renderBackgroundColor setting: " + value);
            }
        } else {
            diagnostics_.addInfo("Ignoring unknown settings entry: " + key);
        }
    }
}

void Application::saveApplicationSettings() {
    if (settingsPath_.empty()) {
        return;
    }
    std::ofstream output(settingsPath_);
    if (!output) {
        diagnostics_.addError("Could not write settings file: " + settingsPath_.string());
        return;
    }
    output << "editorTextScale=" << editorTextScale_ << '\n';
    output << "vsyncEnabled=" << (vsyncEnabled_ ? "true" : "false") << '\n';
    output << "renderBackgroundColor="
           << renderBackgroundColor_.r << ','
           << renderBackgroundColor_.g << ','
           << renderBackgroundColor_.b << ','
           << renderBackgroundColor_.a << '\n';
}

void Application::applyEditorTextScale() {
    editorTextScale_ = std::clamp(editorTextScale_, kMinEditorTextScale, kMaxEditorTextScale);
}

void Application::applyVsyncSetting() {
    if (!windowContext_.setVsyncEnabled(vsyncEnabled_)) {
        diagnostics_.addError("Could not apply vsync setting to the active window.");
    }
}

bool Application::loadExampleShaders() {
    if (!std::filesystem::exists(exampleShaderPath_)) {
        diagnostics_.addError("Example shader is missing from runtime assets folder: " + exampleShaderPath_.parent_path().string());
        return false;
    }

    const bool loaded = workspace_.openShader(exampleShaderPath_);
    if (loaded) {
        diagnostics_.addInfo("Loaded example shader from " + exampleShaderPath_.parent_path().string() + ".");
    }
    return loaded;
}

bool Application::openShaderFromDialog() {
#ifdef _WIN32
    auto& dialogDirectory = workspace_.editingPostProcess() ? postShaderDialogDirectory_ : shaderDialogDirectory_;
    const auto selected = openFileDialog(
        workspace_.editingPostProcess() ? L"Open Post-processing Shader" : L"Open Material Shader",
        L"GLSL Shader (*.glsl)\0*.glsl\0All Files (*.*)\0*.*\0",
        dialogDirectory.empty() ? executableDirectory() : dialogDirectory,
        diagnostics_);
    if (!selected) {
        return false;
    }

    dialogDirectory = selected->parent_path();
    return workspace_.openShader(*selected);
#else
    diagnostics_.addError("Native file dialogs are only implemented for Windows in this build.");
    return false;
#endif
}

bool Application::saveShaderAsFromDialog() {
#ifdef _WIN32
    // Default to the current document's folder/name so re-saving to a sibling file is a single click.
    const auto& document = workspace_.editorState().document();
    std::filesystem::path initialDirectory = executableDirectory();
    std::filesystem::path suggestedFileName;
    if (document.shaderPath) {
        initialDirectory = document.shaderPath->parent_path();
        suggestedFileName = document.shaderPath->filename();
    }

    const auto selected = saveFileDialog(
        L"Save Shader As",
        L"GLSL Shader (*.glsl)\0*.glsl\0All Files (*.*)\0*.*\0",
        L"glsl",
        initialDirectory,
        suggestedFileName);
    if (!selected) {
        return false;
    }

    return workspace_.saveShadersAs(*selected);
#else
    diagnostics_.addError("Native file dialogs are only implemented for Windows in this build.");
    return false;
#endif
}

bool Application::openModelFromDialog() {
#ifdef _WIN32
    // Filter list mirrors the formats Assimp's default importer registry handles well for
    // Phoenix-style content; "All Files" is kept as a fallback for less common formats.
    const auto selected = openFileDialog(
        L"Open 3D Model",
        L"3D Models (*.glb;*.gltf;*.fbx;*.obj;*.dae)\0*.glb;*.gltf;*.fbx;*.obj;*.dae\0All Files (*.*)\0*.*\0",
        modelDialogDirectory_.empty() ? executableDirectory() : modelDialogDirectory_,
        diagnostics_);
    if (!selected) {
        return false;
    }

    modelDialogDirectory_ = selected->parent_path();
    return workspace_.openModel(*selected);
#else
    diagnostics_.addError("Native file dialogs are only implemented for Windows in this build.");
    return false;
#endif
}

bool Application::openImageForUniform(const std::string& uniformName) {
#ifdef _WIN32
    const auto selected = openFileDialog(
        L"Open Image",
        L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.tga)\0*.png;*.jpg;*.jpeg;*.bmp;*.tga\0All Files (*.*)\0*.*\0",
        executableDirectory(),
        diagnostics_);
    if (!selected) {
        return false;
    }
    workspace_.applyUniform(uniformName, selected->string());
    return true;
#else
    diagnostics_.addError("Native file dialogs are only implemented for Windows in this build.");
    return false;
#endif
}

void Application::drawMainMenu() {
    if (!ImGui::BeginMenuBar()) {
        return;
    }

    // Menu actions mirror the inline buttons from the editor panel.
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open model...")) {
            openModelFromDialog();
        }
        if (ImGui::MenuItem("Open shader...")) {
            openShaderFromDialog();
        }
        if (ImGui::MenuItem("Save shader", "Ctrl+S")) {
            workspace_.saveShaders();
        }
        if (ImGui::MenuItem("Save shader As...")) {
            saveShaderAsFromDialog();
        }
        if (ImGui::MenuItem("Update shader", "Ctrl+Enter")) {
            shaderEditorPanel_.pressUpdateButton();
        }
        if (ImGui::MenuItem("Exit")) {
            glfwSetWindowShouldClose(windowContext_.window(), GLFW_TRUE);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem("Shader Editor", nullptr, &showShaderEditor_);
        ImGui::MenuItem("Render", nullptr, &showRenderView_);
        ImGui::MenuItem("Uniforms", nullptr, &showUniforms_);
        ImGui::MenuItem("Diagnostics", nullptr, &showDiagnostics_);
        ImGui::MenuItem("Shader Errors", nullptr, &showShaderErrors_);
        ImGui::MenuItem("Shader Help", nullptr, &showShaderHelp_);
        ImGui::MenuItem("Model info", nullptr, &showModelInfo_);
        ImGui::MenuItem("Config", nullptr, &showConfiguration_);
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

void Application::drawWorkspaceHost() {
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(io.DisplaySize);

    constexpr ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    ImGui::Begin("Workspace", nullptr, windowFlags);
    ImGui::PopStyleVar(2);

    drawMainMenu();
#ifdef IMGUI_HAS_DOCK
    // The workspace host owns the single dockspace so every major tool panel can be rearranged safely.
    ImGui::DockSpace(ImGui::GetID("WorkspaceDockspace"), ImVec2(0.0F, 0.0F), ImGuiDockNodeFlags_PassthruCentralNode);
#else
    ImGui::TextUnformatted("Docking unavailable in current ImGui build");
#endif
    ImGui::End();
}

void Application::drawShaderEditorWindow() {
    if (!showShaderEditor_) {
        return;
    }

    if (ImGui::Begin("Shader Editor", &showShaderEditor_)) {
        if (ImGui::BeginTabBar("shader-types")) {
            const auto materialFlags = workspace_.materialEditorState().document().isDirty
                ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
            const auto postFlags = workspace_.postEditorState().document().isDirty
                ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem("Material", nullptr, materialFlags)) {
                workspace_.setEditingPostProcess(false);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Post-processing", nullptr, postFlags)) {
                workspace_.setEditingPostProcess(true);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        auto& currentState = workspace_.editorState();
        const auto& currentDocument = currentState.document();
        const std::string source = currentDocument.source;
        TextEditor& currentEditor = workspace_.editingPostProcess() ? postEditor_ : shaderEditor_;
        ShaderEditorPanel& currentPanel = workspace_.editingPostProcess() ? postEditorPanel_ : shaderEditorPanel_;
        const auto openSearch = [&](bool replace) {
            showSearch_ = true;
            showReplace_ = replace;
            focusSearch_ = true;
            searchStatus_.clear();
            const std::string selection = currentEditor.GetSelectedText();
            if (!selection.empty() && selection.find('\n') == std::string::npos) {
                searchText_ = selection;
            }
        };
        const bool editorFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (editorFocused && ImGui::IsKeyDown(ImGuiMod_Ctrl)) {
            if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
                openSearch(false);
            } else if (ImGui::IsKeyPressed(ImGuiKey_H, false)) {
                openSearch(true);
            }
        }
        const std::string shaderName = currentDocument.shaderPath.has_value()
            ? currentDocument.shaderPath->string()
            : std::string("Untitled shader");
        ImGui::TextUnformatted(currentDocument.isDirty ? (shaderName + " [*]").c_str() : shaderName.c_str());
        if (ImGui::Button("Open .glsl")) {
            openShaderFromDialog();
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            workspace_.saveShaders();
        }
        ImGui::SameLine();
        if (ImGui::Button("Save As")) {
            saveShaderAsFromDialog();
        }
        ImGui::SameLine();
        if (ImGui::Button("Update Shader")) {
            currentPanel.pressUpdateButton();
        }
        ImGui::SameLine();
        const bool formatRequested = ImGui::Button("Format Shader");
        ImGui::SameLine();
        if (ImGui::Button("Search")) {
            openSearch(false);
        }
        ImGui::SameLine();
        if (ImGui::Button("Search and Replace")) {
            openSearch(true);
        }

        currentPanel.synchronizeText(currentEditor, source);
        if (formatRequested) {
            currentEditor.ReplaceAllText(formatShaderSource(source));
        }

        const auto findMatch = [&](bool backwards) {
            searchStatus_ = currentEditor.FindNext(searchText_, backwards) ? "" : "No matches";
        };
        if (editorFocused && !searchText_.empty() && ImGui::IsKeyPressed(ImGuiKey_F3, false)) {
            findMatch(ImGui::GetIO().KeyShift);
        }
        if (showSearch_) {
            if (focusSearch_) {
                ImGui::SetKeyboardFocusHere();
                focusSearch_ = false;
            }
            ImGui::SetNextItemWidth(220.0F);
            const bool findOnEnter = ImGui::InputText("Find", &searchText_, ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::IsItemEdited()) {
                searchStatus_.clear();
            }
            if (findOnEnter && !searchText_.empty()) {
                findMatch(ImGui::GetIO().KeyShift);
                focusSearch_ = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(searchText_.empty());
            if (ImGui::Button("Previous")) {
                findMatch(true);
            }
            ImGui::SameLine();
            if (ImGui::Button("Next")) {
                findMatch(false);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Close")) {
                showSearch_ = false;
            }

            if (showReplace_) {
                ImGui::SetNextItemWidth(220.0F);
                ImGui::InputText("Replace with", &replaceText_);
                ImGui::SameLine();
                ImGui::BeginDisabled(searchText_.empty());
                if (ImGui::Button("Replace one")) {
                    if (currentEditor.ReplaceNext(searchText_, replaceText_)) {
                        searchStatus_ = "Replaced 1";
                    } else {
                        searchStatus_ = currentEditor.FindMatches(searchText_).empty() ? "No matches" : "No changes";
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Replace all")) {
                    const size_t count = currentEditor.ReplaceAll(searchText_, replaceText_);
                    searchStatus_ = count > 0 ? "Replaced " + std::to_string(count)
                                              : (currentEditor.FindMatches(searchText_).empty() ? "No matches" : "No changes");
                }
                ImGui::EndDisabled();
            }
            if (!searchStatus_.empty()) {
                ImGui::TextUnformatted(searchStatus_.c_str());
            }
        }
        ImVec2 editorSize = ImGui::GetContentRegionAvail();
        editorSize.y = std::max(1.0F, editorSize.y);
        currentEditor.SetFontScale(editorTextScale_);
        currentEditor.Render("##phoenix-source", editorSize, true);
        currentPanel.applyTextChanges(currentEditor);
        if (searchStatus_ == "No matches" && currentState.document().source != source) {
            searchStatus_.clear();
        }
    }
    ImGui::End();
}
void Application::drawRenderViewWindow() {
    if (!showRenderView_) {
        return;
    }

    if (ImGui::Begin("Render", &showRenderView_)) {
        const std::array<const char*, 5> primitiveIds {"plane", "cube", "torus", "sphere", "cylinder"};
        for (std::size_t index = 0; index < primitiveIds.size(); ++index) {
            if (index > 0) {
                ImGui::SameLine();
            }
            if (ImGui::Button(primitiveIds[index])) {
                renderViewPanel_.choosePrimitive(primitiveIds[index]);
            }
        }
        // Once a model has been imported (File > Open Model...), let the user switch back and
        // forth between it and the built-in primitives without re-importing (see
        // WorkspaceController::selectModel()).
        if (workspace_.hasLoadedModel()) {
            ImGui::SameLine();
            if (ImGui::Button("model")) {
                workspace_.selectModel();
            }
        }
        // Lets the user import a model directly from this panel, without going through the File
        // menu; reuses the exact same file dialog/import path as File > Open Model...
        ImGui::SameLine();
        if (ImGui::Button("Open model...")) {
            openModelFromDialog();
        }

        // Animation clip picker, shown only when the active model actually has animation clips
        // to choose from (static/untextured meshes and built-in primitives have none).
        const std::vector<std::string> animationNames = renderViewPanel_.animationNames();
        if (!animationNames.empty()) {
            int selectedIndex = renderViewPanel_.selectedAnimationIndex();
            // Slot 0 is always "None" (bind pose) so the user can freeze the model's rest pose.
            const int comboIndex = selectedIndex + 1;
            std::string previewLabel = selectedIndex < 0 ? "None" : animationNames[static_cast<std::size_t>(selectedIndex)];
            ImGui::SetNextItemWidth(220.0F);
            if (ImGui::BeginCombo("Animation", previewLabel.c_str())) {
                const bool noneSelected = comboIndex == 0;
                if (ImGui::Selectable("None", noneSelected)) {
                    renderViewPanel_.selectAnimation(-1);
                }
                for (std::size_t index = 0; index < animationNames.size(); ++index) {
                    const bool isSelected = comboIndex == static_cast<int>(index) + 1;
                    if (ImGui::Selectable(animationNames[index].c_str(), isSelected)) {
                        renderViewPanel_.selectAnimation(static_cast<int>(index));
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            // Loop vs hold policy for the selected clip (FR-008): "hold" freezes on the final
            // keyframe once the clip duration elapses instead of restarting.
            bool looping = renderViewPanel_.animationLooping();
            if (ImGui::Checkbox("Loop animation", &looping)) {
                renderViewPanel_.setAnimationLooping(looping);
            }
        }

        // Camera picker: "Free camera" (-1) drives the orbit camera, any other entry binds a
        // model-authored camera whose keyframes, when present, animate view/projection/uCameraPos.
        const std::vector<std::string> cameraNames = renderViewPanel_.cameraNames();
        const int selectedCamera = renderViewPanel_.selectedCameraIndex();
        const std::string cameraPreview = selectedCamera < 0 || selectedCamera >= static_cast<int>(cameraNames.size())
                                              ? std::string("Free camera")
                                              : cameraNames[static_cast<std::size_t>(selectedCamera)];
        ImGui::SetNextItemWidth(220.0F);
        if (ImGui::BeginCombo("Camera", cameraPreview.c_str())) {
            if (ImGui::Selectable("Free camera", selectedCamera < 0)) {
                renderViewPanel_.selectCamera(-1);
            }
            for (std::size_t index = 0; index < cameraNames.size(); ++index) {
                const bool isSelected = selectedCamera == static_cast<int>(index);
                if (ImGui::Selectable(cameraNames[index].c_str(), isSelected)) {
                    renderViewPanel_.selectCamera(static_cast<int>(index));
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        if (cameraNames.empty()) {
            ImGui::TextDisabled("This model has no cameras.");
        } else if (selectedCamera >= 0) {
            ImGui::TextDisabled("Scene camera active - orbit/pan/zoom disabled. Fly mode starts from it.");
        }
        ImGui::Separator();
        if (ImGui::Button("Reset View")) {
            renderViewPanel_.resetView();
        }
        ImGui::SameLine();
        const ImGuiIO& io = ImGui::GetIO();
        const bool flyKey = ImGui::IsWindowFocused() && !io.WantTextInput && !io.KeyCtrl && !io.KeyAlt &&
                            ImGui::IsKeyPressed(ImGuiKey_F, false);
        if (ImGui::Button("Fly mode (F)") || flyKey) {
            startFlyMode();
        }
        ImGui::Separator();

        // Playback transport for Phoenix's time-based auto-uniforms ("t"/"tend"/"beat").
        const PlaybackClockState& playback = workspace_.playbackClock();
        if (playback.isPlaying()) {
            if (ImGui::Button("Pause")) {
                workspace_.pausePreview();
            }
        } else {
            if (ImGui::Button("Play")) {
                workspace_.playPreview();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Time")) {
            workspace_.resetPreview();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(("t = " + std::to_string(playback.elapsedSeconds())).c_str());

        float sectionDuration = playback.sectionDurationSeconds();
        ImGui::SetNextItemWidth(100.0F);
        if (ImGui::InputFloat("tend", &sectionDuration)) {
            workspace_.setSectionDuration(sectionDuration);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(> 1.0 s; resets t when reached)");
        ImGui::SameLine();
        float bpm = playback.bpm();
        ImGui::SetNextItemWidth(100.0F);
        if (ImGui::InputFloat("bpm", &bpm)) {
            workspace_.setBpm(bpm);
        }
        ImGui::Separator();
        ImGui::Text("FPS: %.1f", workspace_.renderSession().displayFps);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(220.0F);
        if (ImGui::ColorEdit4("Background", &renderBackgroundColor_.x)) {
            workspace_.setRenderBackgroundColor(renderBackgroundColor_);
        }
        ImGui::Separator();

        const ImVec2 available = ImGui::GetContentRegionAvail();
        const int previewWidth = std::max(1, static_cast<int>(available.x));
        const int previewHeight = std::max(180, static_cast<int>(available.y - ImGui::GetTextLineHeightWithSpacing() * 2.0F));
        // The renderer draws to an offscreen OpenGL texture that is then embedded into ImGui.
        const auto& session = renderViewPanel_.renderPreview(previewWidth, previewHeight);
        if (session.frameStatus == FrameStatus::Error) {
            ImGui::TextWrapped("Render error: %s", session.errorMessage.c_str());
        }
        if (session.previewTextureId != 0) {
            ImGui::Image((ImTextureID)(intptr_t)session.previewTextureId,
                         ImVec2(static_cast<float>(previewWidth), static_cast<float>(previewHeight)),
                         ImVec2(0.0F, 1.0F),
                         ImVec2(1.0F, 0.0F));
            const bool imageHovered = ImGui::IsItemHovered();
            const bool sceneCamera = session.renderTargetKind == RenderTargetKind::Model && session.activeCameraIndex >= 0;
            const ImVec2 imageMin = ImGui::GetItemRectMin();
            const ImVec2 imageSize(static_cast<float>(previewWidth), static_cast<float>(previewHeight));
            const ViewGizmoAction gizmo = drawViewGizmo(session.viewMatrix, imageMin, imageSize,
                                                        !sceneCamera && !workspace_.flying());
            if (workspace_.flying()) {
                drawFlyOverlay(imageMin, imageSize);
            }
            if (gizmo.lookFrom) {
                renderViewPanel_.lookFrom(*gizmo.lookFrom);
            }
            if (gizmo.orbitDelta != glm::vec2(0.0F)) {
                renderViewPanel_.orbit(gizmo.orbitDelta * 0.01F);
            }
            if (imageHovered && !gizmo.hovered) {
                const ImVec2 dragDelta = ImGui::GetIO().MouseDelta;
                const float wheelDelta = ImGui::GetIO().MouseWheel;
                if (wheelDelta != 0.0F) {
                    renderViewPanel_.zoom(wheelDelta);
                }
                // Left-drag orbits the scene, right-drag pans it inside the preview viewport.
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    renderViewPanel_.orbit(glm::vec2(dragDelta.x * 0.01F, dragDelta.y * 0.01F));
                }
                if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                    renderViewPanel_.pan(glm::vec2(dragDelta.x * 0.005F, dragDelta.y * 0.005F));
                }
            }
        } else {
            ImGui::Dummy(ImVec2(static_cast<float>(previewWidth), static_cast<float>(previewHeight)));
        }
        ImGui::TextUnformatted("Left drag: orbit | Right drag: pan | Wheel: zoom | F: fly mode (WASD)");
    }
    ImGui::End();
}

void Application::drawUniformsWindow() {
    if (!showUniforms_) {
        return;
    }

    if (ImGui::Begin("Uniforms", &showUniforms_)) {
        ImGui::TextUnformatted(workspace_.editingPostProcess() ? "Post-processing shader" : "Material shader");
        ImGui::Separator();
        const auto& uniforms = workspace_.uniformState().definitions();
        if (uniforms.empty()) {
            ImGui::TextUnformatted("No uniforms discovered.");
        }

        for (const auto& uniform : uniforms) {
            // Widget selection is driven by the discovered GLSL type for each uniform.
            if (!uniform.editable) {
                ImGui::Text("%s (%s) [read only]", uniform.name.c_str(), uniform.kind.c_str());
                continue;
            }

            if (const auto* value = std::get_if<bool>(&uniform.currentValue)) {
                bool current = *value;
                if (ImGui::Checkbox(uniform.name.c_str(), &current)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<int>(&uniform.currentValue)) {
                int current = *value;
                if (ImGui::InputInt(uniform.name.c_str(), &current)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<float>(&uniform.currentValue)) {
                float current = *value;
                if (ImGui::DragFloat(uniform.name.c_str(), &current, 0.01F)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<glm::vec2>(&uniform.currentValue)) {
                glm::vec2 current = *value;
                if (ImGui::DragFloat2(uniform.name.c_str(), &current.x, 0.01F)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<glm::vec3>(&uniform.currentValue)) {
                glm::vec3 current = *value;
                if (ImGui::DragFloat3(uniform.name.c_str(), &current.x, 0.01F)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<glm::vec4>(&uniform.currentValue)) {
                glm::vec4 current = *value;
                if (ImGui::ColorEdit4(uniform.name.c_str(), &current.x)) {
                    workspace_.applyUniform(uniform.name, current);
                }
                continue;
            }

            if (const auto* value = std::get_if<glm::mat2>(&uniform.currentValue)) {
                glm::mat2 current = *value;
                bool changed = false;
                changed |= ImGui::InputFloat2((uniform.name + "##row0").c_str(), &current[0][0]);
                changed |= ImGui::InputFloat2((uniform.name + "##row1").c_str(), &current[1][0]);
                if (changed) {
                    workspace_.applyUniform(uniform.name, current);
                }
                ImGui::Text("%s (mat2)", uniform.name.c_str());
                continue;
            }

            if (const auto* value = std::get_if<glm::mat3>(&uniform.currentValue)) {
                glm::mat3 current = *value;
                bool changed = false;
                changed |= ImGui::InputFloat3((uniform.name + "##row0").c_str(), &current[0][0]);
                changed |= ImGui::InputFloat3((uniform.name + "##row1").c_str(), &current[1][0]);
                changed |= ImGui::InputFloat3((uniform.name + "##row2").c_str(), &current[2][0]);
                if (changed) {
                    workspace_.applyUniform(uniform.name, current);
                }
                ImGui::Text("%s (mat3)", uniform.name.c_str());
                continue;
            }

            if (const auto* value = std::get_if<glm::mat4>(&uniform.currentValue)) {
                glm::mat4 current = *value;
                bool changed = false;
                changed |= ImGui::InputFloat4((uniform.name + "##row0").c_str(), &current[0][0]);
                changed |= ImGui::InputFloat4((uniform.name + "##row1").c_str(), &current[1][0]);
                changed |= ImGui::InputFloat4((uniform.name + "##row2").c_str(), &current[2][0]);
                changed |= ImGui::InputFloat4((uniform.name + "##row3").c_str(), &current[3][0]);
                if (changed) {
                    workspace_.applyUniform(uniform.name, current);
                }
                ImGui::Text("%s (mat4)", uniform.name.c_str());
                continue;
            }

            if (const auto* value = std::get_if<std::string>(&uniform.currentValue)) {
                ImGui::Text("%s (sampler2D)", uniform.name.c_str());
                if (!value->empty()) {
                    ImGui::TextWrapped("%s", value->c_str());
                }
                ImGui::SameLine();
                if (ImGui::Button(("Load Image##" + uniform.name).c_str())) {
                    openImageForUniform(uniform.name);
                }
                continue;
            }

            ImGui::Text("%s (%s)", uniform.name.c_str(), uniform.kind.c_str());
        }
    }
    ImGui::End();
}

void Application::drawDiagnosticsWindow() {
    if (!showDiagnostics_) {
        return;
    }

    if (ImGui::Begin("Diagnostics", &showDiagnostics_)) {
        ImGui::BeginChild("diagnostics-scroll");
        for (const auto& message : diagnosticsPanel_.messages()) {
            ImGui::TextWrapped("%s", message.c_str());
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void Application::drawConfigurationWindow() {
    if (!showConfiguration_) {
        return;
    }

    if (ImGui::Begin("Config", &showConfiguration_)) {
        ImGui::TextUnformatted("Editor");
        ImGui::SetNextItemWidth(160.0F);
        if (ImGui::SliderFloat("Text size", &editorTextScale_, kMinEditorTextScale, kMaxEditorTextScale, "%.2fx")) {
            applyEditorTextScale();
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset##editor-text-size")) {
            editorTextScale_ = kDefaultEditorTextScale;
            applyEditorTextScale();
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Render");
        if (ImGui::Checkbox("VSync", &vsyncEnabled_)) {
            applyVsyncSetting();
        }
        ImGui::TextDisabled("Preferences are saved to %s", settingsPath_.string().c_str());
    }
    ImGui::End();
}

void Application::drawModelInfoWindow() {
    if (!showModelInfo_) {
        return;
    }

    if (ImGui::Begin("Model info", &showModelInfo_)) {
        ImGui::BeginChild("model-info-scroll");
        modelInfoPanel_.draw();
        ImGui::EndChild();
    }
    ImGui::End();
}

void Application::drawShaderErrorsWindow() {
    if (!showShaderErrors_) {
        return;
    }

    if (ImGui::Begin("Shader Errors", &showShaderErrors_)) {
        ImGui::BeginChild("shader-errors-scroll");
        std::string errors;
        for (const auto& error : shaderErrorsPanel_.errors()) {
            errors += error;
            errors.push_back('\n');
        }
        std::vector<char> buffer(errors.begin(), errors.end());
        buffer.push_back('\0');
        ImGui::InputTextMultiline(
            "##shader-errors-text",
            buffer.data(),
            buffer.size(),
            ImVec2(-FLT_MIN, -FLT_MIN),
            ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AllowTabInput);
        ImGui::EndChild();
    }
    ImGui::End();
}

void Application::drawShaderHelpWindow() {
    if (!showShaderHelp_) {
        return;
    }
    if (ImGui::Begin("Shader Help", &showShaderHelp_)) {
        const std::string helpText =
            "The Material shader draws the model into scene color and depth textures.\n"
            "The Post-processing shader filters the complete scene; the editor UI is not filtered.\n"
            "Bundled files are named model_*.glsl and post/post_*.glsl respectively.\n\n"
            "Post-processing shader inputs (read-only, supplied by the app):\n"
            "  iChannel0 (sampler2D): scene color; iChannel1 (sampler2D): scene depth;\n"
            "  iChannel2 (sampler2D): scene color with mipmaps, for wide blurs.\n"
            "  iResolution (vec3): pixel width, height, pixel aspect ratio 1.\n"
            "  iTime (float): playback time in seconds.\n"
            "  iProjection, iInverseProjection, iView, iInverseView (mat4): scene camera.\n"
            "  iCameraRange (vec2): near/far. iSceneDepthRange (vec2): distances bounding the scene.\n"
            "  iSceneRadius (float): scene bounding radius.\n"
            "  Depth is non-linear: distance = iProjection[3][2] / (d * 2 - 1 + iProjection[2][2]).\n"
            "  Edit the Material and Post-processing tabs separately; controls target the active tab.\n\n"
            "Material shader: Phoenix GLSL globals supplied by ShaderEditor\n\n"
            "The app supplies the camera, playback and imported-mesh values below automatically.\n"
            "Camera inputs are hidden; other auto values may appear as read-only rows.\n\n"
            "Camera / transform:\n"
            "  view (mat4): view matrix of the active camera (free camera or the model camera\n"
            "    selected in the Render panel), supplied exactly like Phoenix does.\n"
            "  projection (mat4): projection matrix of the active camera.\n"
            "  MVP (mat4): model-view-projection matrix, always projection * view * model.\n"
            "  model (mat4): model matrix of the mesh being drawn, as authored in the model file\n"
            "    (plus its animated scene-node transform for node-keyframed objects). Orbit and pan\n"
            "    move the free camera, not the model, so this never contains preview navigation;\n"
            "    used by shaders that need to transform normals/tangents into world space.\n"
            "  uCameraPos (vec3): world-space position of the active camera; it follows the\n"
            "    selected model camera, including its keyframe animation, every frame.\n"
            "  These engine matrices are never listed in the Uniforms panel.\n\n"
            "Playback clock (spec 004 Phoenix auto-uniforms):\n"
            "  t (float): elapsed seconds since playback was last reset; drives time-based effects.\n"
            "  tend (float): configured section duration in seconds (Render panel 'tend' field).\n"
            "  beat (float): normalized phase of the current beat, always in [0, 1); it resets to\n"
            "    0 on each beat boundary and advances according to the configured BPM.\n"
            "  vpWidth (float): current Render preview viewport width in pixels.\n"
            "  vpHeight (float): current Render preview viewport height in pixels.\n"
            "  aspectRatio (float): current Render preview viewport width / height.\n\n"
            "Imported model material (per active mesh, from the model's own Assimp materials):\n"
            "  Mat_Ka (vec3): ambient color.\n"
            "  Mat_Kd (vec3): diffuse color.\n"
            "  Mat_Ks (vec3): specular color.\n"
            "  Mat_KsStrenght (float): specular strength/shininess.\n"
            "  texture_diffuseN / texture_specularN / texture_normalN / texture_heightN / ... (sampler2D):\n"
            "    one uniform per texture slot the mesh's material carries, named\n"
            "    \"texture_\" + Phoenix texture type + 1-based index (e.g. texture_diffuse1).\n"
            "    Bound automatically from the imported model's on-disk or embedded (.glb) images.\n"
            "  metallicFactor, roughnessFactor, transmissionFactor, materialOpacity (float),\n"
            "  emissiveFactor (vec3): imported material properties.\n"
            "  hasPbrTextures, hasPbrWorkflow, hasDiffuseTexture, hasNormalMap,\n"
            "  hasEmissiveTexture, hasSpecularMap, hasHeightMap (bool): material flags.\n\n"
            "Skeletal animation (imported models with bones):\n"
            "  gBones[100] (mat4 array): per-bone skinning matrices for the currently selected\n"
            "    animation clip (Render panel 'Animation' dropdown), recomputed every frame.\n\n"
            "Vertex attributes (both built-in primitives and imported models):\n"
            "  aPos (0), aNormal (1), aTexCoords (2), aTangent (3), aBiTangent (4),\n"
            "  aBoneID (5, uvec4), aBoneWeight (6, vec4).\n\n"
            "For primitives, choose images for sampler2D uniforms in the Uniforms panel.\n"
            "Imported mesh material textures take precedence when present.\n\n"
            "Declare inputs in each stage that needs them; pass vertex outputs to fragments using out/in.";
        std::vector<char> buffer(helpText.begin(), helpText.end());
        buffer.push_back('\0');
        ImGui::InputTextMultiline(
            "##shader-help-text",
            buffer.data(),
            buffer.size(),
            ImVec2(-FLT_MIN, -FLT_MIN),
            ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AllowTabInput);
    }
    ImGui::End();
}
}  // namespace shadereditor
