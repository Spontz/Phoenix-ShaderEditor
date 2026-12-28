#include "catch2/catch_test_macros.hpp"

#include "imgui_color_text_edit/TextEditor.h"
#include "app/workspace/WorkspaceController.h"
#include "ui/panels/ShaderEditorPanel.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cstdlib>

namespace {
std::string editorText(const TextEditor& editor) {
    return editor.GetText();
}
}

TEST_CASE("editor preserves whether the document has a final newline") {
    TextEditor editor;
    editor.SetText("");
    REQUIRE(editorText(editor).empty());
    editor.SetText("last line");
    REQUIRE(editorText(editor) == "last line");
    editor.SetText("last line\n");
    REQUIRE(editorText(editor) == "last line\n");
}

TEST_CASE("editor finds literal matches with tabs, UTF-8 and line boundaries") {
    TextEditor editor;
    editor.SetText("\tfoo foo\nf\xc3\xb3o foo");
    const auto matches = editor.FindMatches("foo");
    REQUIRE(matches.size() == 3);
    REQUIRE(matches[0].start == TextEditor::Coordinates(0, 4));
    REQUIRE(matches[0].end == TextEditor::Coordinates(0, 7));
    REQUIRE(matches[1].start == TextEditor::Coordinates(0, 8));
    REQUIRE(matches[2].start == TextEditor::Coordinates(1, 4));
    REQUIRE(editor.FindMatches("Foo").empty());
    REQUIRE(editor.FindMatches("").empty());

    const auto multiline = editor.FindMatches("foo\nf\xc3\xb3o");
    REQUIRE(multiline.size() == 1);
    REQUIRE(multiline[0].start == TextEditor::Coordinates(0, 8));
    REQUIRE(multiline[0].end == TextEditor::Coordinates(1, 3));
    REQUIRE(editor.FindMatches("foo\n").size() == 1);

    editor.SetText("aaaa");
    REQUIRE(editor.FindMatches("aa").size() == 2);
    REQUIRE(editor.FindMatches("a\n").empty());
}

TEST_CASE("search navigates in both directions and wraps") {
    TextEditor editor;
    editor.SetText("one two one");
    REQUIRE(editor.FindNext("one"));
    REQUIRE(editor.GetCursorPosition() == TextEditor::Coordinates(0, 3));
    REQUIRE(editor.GetSelectedText() == "one");
    REQUIRE(editor.FindNext("one"));
    REQUIRE(editor.GetCursorPosition() == TextEditor::Coordinates(0, 11));
    REQUIRE(editor.FindNext("one"));
    REQUIRE(editor.GetCursorPosition() == TextEditor::Coordinates(0, 3));
    REQUIRE(editor.FindNext("one", true));
    REQUIRE(editor.GetCursorPosition() == TextEditor::Coordinates(0, 11));
    REQUIRE(!editor.FindNext("missing"));
    REQUIRE(editor.GetSelectedText() == "one");
}

TEST_CASE("search handles many matches on a long line") {
    TextEditor editor;
    editor.SetText(std::string(50000, 'x'));
    const auto matches = editor.FindMatches("x");
    REQUIRE(matches.size() == 50000);
    REQUIRE(matches.front().start == TextEditor::Coordinates(0, 0));
    REQUIRE(matches.back().end == TextEditor::Coordinates(0, 50000));
}

TEST_CASE("replacement operations preserve undo and redo history") {
    TextEditor editor;
    editor.SetText("\tx foo x\nx");
    REQUIRE(editor.ReplaceNext("x", "wide"));
    REQUIRE(editorText(editor) == "\twide foo x\nx");
    REQUIRE(editor.CanUndo());
    editor.Undo();
    REQUIRE(editorText(editor) == "\tx foo x\nx");
    REQUIRE(editor.CanRedo());
    editor.Redo();
    REQUIRE(editorText(editor) == "\twide foo x\nx");

    REQUIRE(editor.ReplaceAll("x", "\tzz") == 2);
    REQUIRE(editorText(editor) == "\twide foo \tzz\n\tzz");
    editor.Undo();
    REQUIRE(editorText(editor) == "\twide foo x\nx");
    editor.Redo();
    REQUIRE(editorText(editor) == "\twide foo \tzz\n\tzz");
    REQUIRE(editor.ReplaceAll("", "x") == 0);
    REQUIRE(editor.ReplaceAll("zz", "zz") == 0);

    REQUIRE(editor.ReplaceAll("zz", "") == 2);
    REQUIRE(editorText(editor) == "\twide foo \t\n\t");
    editor.Undo();
    REQUIRE(editorText(editor) == "\twide foo \tzz\n\tzz");
}

TEST_CASE("replace all does not recursively match inserted text and is one undo") {
    TextEditor editor;
    editor.SetText("aa aa");
    REQUIRE(editor.ReplaceAll("aa", "aaaa") == 2);
    REQUIRE(editorText(editor) == "aaaa aaaa");
    editor.Undo();
    REQUIRE(editorText(editor) == "aa aa");
    REQUIRE(!editor.CanUndo());
    editor.Redo();
    REQUIRE(editorText(editor) == "aaaa aaaa");
}

TEST_CASE("format-style whole document replacement is undoable and new documents clear history") {
    TextEditor editor;
    editor.SetText("original\n");
    editor.ReplaceAllText("formatted\n");
    REQUIRE(editorText(editor) == "formatted\n");
    editor.Undo();
    REQUIRE(editorText(editor) == "original\n");
    editor.Redo();
    REQUIRE(editorText(editor) == "formatted\n");
    editor.SetSelection(TextEditor::Coordinates(0, 0), TextEditor::Coordinates(0, 5));
    editor.SetText("new");
    REQUIRE(!editor.HasSelection());
    REQUIRE(!editor.CanUndo());
}

TEST_CASE("editor synchronization retains replacement undo history") {
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    shadereditor::ShaderEditorPanel panel(workspace);
    TextEditor editor;
    const std::string source = "#type vertex\r\nvoid main() {}\r\n";
    panel.synchronizeText(editor, source);
    REQUIRE(editor.ReplaceNext("main", "entry"));
    panel.applyTextChanges(editor);
    panel.synchronizeText(editor, workspace.editorState().document().source);
    REQUIRE(editor.CanUndo());
    editor.Undo();
    panel.applyTextChanges(editor);
    REQUIRE(workspace.editorState().document().source.find("main") != std::string::npos);
}

TEST_CASE("selected occurrences are drawn and disappear after clearing selection") {
    const char* enabled = std::getenv("SHADEREDITOR_TEST_OPENGL");
    if (enabled == nullptr || std::string(enabled) != "1") {
        return;
    }

    REQUIRE(glfwInit() == GLFW_TRUE);
    struct ContextGuard {
        GLFWwindow* window {nullptr};
        bool imgui {false};
        bool glfwBackend {false};
        bool glBackend {false};
        ~ContextGuard() {
            if (glBackend) ImGui_ImplOpenGL3_Shutdown();
            if (glfwBackend) ImGui_ImplGlfw_Shutdown();
            if (imgui) ImGui::DestroyContext();
            if (window) glfwDestroyWindow(window);
            glfwTerminate();
        }
    } context;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    context.window = glfwCreateWindow(640, 480, "editor test", nullptr, nullptr);
    REQUIRE(context.window != nullptr);
    glfwMakeContextCurrent(context.window);
    REQUIRE(gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)) != 0);
    ImGui::CreateContext();
    context.imgui = true;
    ImGui::GetIO().IniFilename = nullptr;
    REQUIRE(ImGui_ImplGlfw_InitForOpenGL(context.window, true));
    context.glfwBackend = true;
    REQUIRE(ImGui_ImplOpenGL3_Init("#version 460"));
    context.glBackend = true;

    TextEditor editor;
    editor.SetHandleKeyboardInputs(false);
    editor.SetHandleMouseInputs(false);
    editor.SetText("foo and foo");
    editor.SetSelection(TextEditor::Coordinates(0, 0), TextEditor::Coordinates(0, 3));
    bool focusEditor = false;
    const auto highlightVertices = [&]() {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(10.0F, 10.0F));
        ImGui::SetNextWindowSize(ImVec2(600.0F, 400.0F));
        ImGui::Begin("Editor test");
        if (focusEditor) ImGui::SetNextWindowFocus();
        editor.Render("source", ImVec2(560.0F, 300.0F));
        ImGui::End();
        const ImU32 highlightColor = ImGui::GetColorU32(ImVec4(1.0F, 0.65F, 0.1F, 0.35F));
        ImGui::Render();
        int vertices = 0;
        const ImDrawData* drawData = ImGui::GetDrawData();
        for (int i = 0; i < drawData->CmdListsCount; ++i) {
            for (const ImDrawVert& vertex : drawData->CmdLists[i]->VtxBuffer) {
                if (vertex.col == highlightColor) {
                    ++vertices;
                }
            }
        }
        return vertices;
    };
    highlightVertices();
    REQUIRE(highlightVertices() == 4);
    editor.SetSelection(TextEditor::Coordinates(0, 0), TextEditor::Coordinates(0, 0));
    REQUIRE(highlightVertices() == 0);

    editor.SetText("foo\nbar\nfoo\nbar");
    editor.SetSelection(TextEditor::Coordinates(0, 0), TextEditor::Coordinates(1, 3));
    REQUIRE(highlightVertices() == 8);
    editor.ReplaceAll("foo", "other");
    editor.SetSelection(TextEditor::Coordinates(0, 0), TextEditor::Coordinates(0, 5));
    REQUIRE(highlightVertices() == 4);

    editor.SetText("before");
    editor.ReplaceAllText("after");
    editor.SetHandleKeyboardInputs(true);
    focusEditor = true;
    highlightVertices();
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
    io.AddKeyEvent(ImGuiKey_Z, true);
    highlightVertices();
    REQUIRE(editorText(editor) == "before");
    io.AddKeyEvent(ImGuiKey_Z, false);
    highlightVertices();
    io.AddKeyEvent(ImGuiMod_Shift, true);
    io.AddKeyEvent(ImGuiKey_LeftShift, true);
    io.AddKeyEvent(ImGuiKey_Z, true);
    highlightVertices();
    REQUIRE(editorText(editor) == "after");
    io.AddKeyEvent(ImGuiKey_Z, false);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    io.AddKeyEvent(ImGuiKey_LeftShift, false);
    highlightVertices();
    io.AddKeyEvent(ImGuiKey_Z, true);
    highlightVertices();
    REQUIRE(editorText(editor) == "before");
    io.AddKeyEvent(ImGuiKey_Z, false);
    highlightVertices();
    io.AddKeyEvent(ImGuiKey_Y, true);
    highlightVertices();
    REQUIRE(editorText(editor) == "after");
}
