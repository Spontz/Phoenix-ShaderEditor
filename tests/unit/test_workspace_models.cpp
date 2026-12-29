#include "catch2/catch_test_macros.hpp"

#include "app/workspace/UniformState.h"
#include "editor/ShaderPairDocument.h"
#include "rendering/shaders/UniformDefinition.h"
#include "ui/panels/ShaderEditorPanel.h"
#include "imgui_color_text_edit/TextEditor.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

TEST_CASE("shader updates preserve the selected scene camera and animation loop mode") {
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    REQUIRE(workspace.openShader(root / "assets" / "shaders" / "model_basic.glsl"));
    REQUIRE(workspace.openModel(root / "assets" / "models" / "KeyframeSamples" / "KeyframeCamera.gltf"));
    workspace.selectCamera(0);
    workspace.setAnimationLooping(false);
    REQUIRE(workspace.updateShaders());
    REQUIRE(workspace.selectedCameraIndex() == 0);
    REQUIRE(!workspace.animationLooping());

    workspace.applyUniform("color", glm::vec3(0.1F, 0.2F, 0.3F));
    REQUIRE(workspace.selectedCameraIndex() == 0);
    REQUIRE(!workspace.animationLooping());
}

TEST_CASE("model framing targets its bounding center after loading, resetting and reselecting") {
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto modelPath = root / "assets" / "models" / "KeyframeSamples" / "KeyframeCube.gltf";
    const auto imported = shadereditor::AssimpModelLoader {}.load(modelPath);
    REQUIRE(imported.success);
    const glm::vec3 center = imported.document.boundsCenter();
    REQUIRE(glm::length(center) > 0.1F);

    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    REQUIRE(workspace.openShader(root / "assets" / "shaders" / "model_basic.glsl"));
    REQUIRE(workspace.openModel(modelPath));
    REQUIRE(glm::distance(workspace.renderSession().interactionState.panOffset, center) < 0.001F);
    workspace.panPreview(glm::vec2(0.2F, 0.1F));
    workspace.resetPreviewInteraction();
    REQUIRE(glm::distance(workspace.renderSession().interactionState.panOffset, center) < 0.001F);
    workspace.selectPrimitive("sphere");
    REQUIRE(workspace.renderSession().interactionState.panOffset == glm::vec3(0.0F));
    REQUIRE(workspace.selectModel());
    REQUIRE(glm::distance(workspace.renderSession().interactionState.panOffset, center) < 0.001F);
}

TEST_CASE("save shortcut invokes the normal save error handling") {
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    REQUIRE(!workspace.handleKeyChord("Ctrl+S"));
    REQUIRE(!diagnostics.messages().empty());
}

TEST_CASE("shader editor preserves edits when the loaded source has different line endings") {
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    shadereditor::ShaderEditorPanel panel(workspace);
    TextEditor editor;
    const std::string source = "#type vertex\r\nvoid main() {}\r\n";
    shadereditor::ShaderPairDocument document;
    document.source = source;
    workspace.editorState().attachDocument(std::move(document));
    panel.synchronizeText(editor, source);
    panel.applyTextChanges(editor);
    REQUIRE(!workspace.editorState().document().isDirty);

    editor.SetCursorPosition(TextEditor::Coordinates(1, 0));
    editor.InsertText("// edit\n");
    const std::string edited = editor.GetText();
    panel.synchronizeText(editor, source);
    REQUIRE(editor.GetText() == edited);
    panel.applyTextChanges(editor);
    REQUIRE(workspace.editorState().document().source == edited);
    REQUIRE(workspace.editorState().document().isDirty);

    const std::string nextSource = "#type fragment\nvoid main() {}";
    panel.synchronizeText(editor, nextSource);
    REQUIRE(editor.GetText().find("#type fragment") == 0);
    editor.SetCursorPosition(TextEditor::Coordinates(1, 0));
    editor.InsertText("// edit\n");
    const std::string nextEdited = editor.GetText();
    panel.synchronizeText(editor, nextSource);
    REQUIRE(editor.GetText() == nextEdited);
}

TEST_CASE("shader document dirty state") {
    shadereditor::ShaderPairDocument document;
    document.markDirty();
    REQUIRE(document.isDirty);
    document.markSaved();
    REQUIRE(!document.isDirty);
}

TEST_CASE("uniform definition stores applied values") {
    shadereditor::UniformDefinition uniform;
    uniform.name = "u_color";
    uniform.currentValue = 1.0F;
    REQUIRE(std::get<float>(uniform.currentValue) == 1.0F);
}

TEST_CASE("uniform definition supports glm vector and matrix values") {
    shadereditor::UniformDefinition vecUniform;
    vecUniform.currentValue = glm::vec2(1.0F, 2.0F);
    REQUIRE(std::get<glm::vec2>(vecUniform.currentValue).x == 1.0F);

    shadereditor::UniformDefinition matUniform;
    matUniform.currentValue = glm::mat4(1.0F);
    REQUIRE(std::get<glm::mat4>(matUniform.currentValue)[0][0] == 1.0F);
}

TEST_CASE("uniform state preserves compatible values across refresh") {
    shadereditor::UniformState state;
    shadereditor::UniformDefinition original;
    original.name = "u_value";
    original.kind = "float";
    original.defaultValue = 0.0F;
    original.currentValue = 2.5F;
    state.setDefinitions({original});
    state.apply("u_value", 4.0F);

    shadereditor::UniformDefinition refreshed = original;
    refreshed.currentValue = refreshed.defaultValue;
    state.setDefinitions({refreshed});

    REQUIRE(std::get<float>(state.definitions().front().currentValue) == 4.0F);
}

TEST_CASE("uniform state resets changed types and removes stale definitions") {
    shadereditor::UniformState state;
    shadereditor::UniformDefinition original;
    original.name = "u_value";
    original.kind = "float";
    original.defaultValue = 0.0F;
    original.currentValue = 4.0F;
    state.setDefinitions({original});

    shadereditor::UniformDefinition changed = original;
    changed.kind = "vec2";
    changed.defaultValue = glm::vec2(1.0F, 2.0F);
    changed.currentValue = changed.defaultValue;
    shadereditor::UniformDefinition added;
    added.name = "u_added";
    added.kind = "int";
    added.defaultValue = 3;
    added.currentValue = added.defaultValue;
    state.setDefinitions({changed, added});

    REQUIRE(state.definitions().size() == 2);
    REQUIRE(std::get<glm::vec2>(state.definitions()[0].currentValue).x == 1.0F);
    REQUIRE(std::get<int>(state.definitions()[1].currentValue) == 3);
}

TEST_CASE("uniform state can become empty after successful refresh") {
    shadereditor::UniformState state;
    shadereditor::UniformDefinition definition;
    definition.name = "u_value";
    state.setDefinitions({definition});
    state.setDefinitions({});
    REQUIRE(state.definitions().empty());
}
