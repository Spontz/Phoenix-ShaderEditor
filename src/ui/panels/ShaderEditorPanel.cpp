#include "ui/panels/ShaderEditorPanel.h"

#include "imgui_color_text_edit/TextEditor.h"

namespace shadereditor {
ShaderEditorPanel::ShaderEditorPanel(WorkspaceController& controller) : controller_(controller) {}

bool ShaderEditorPanel::pressUpdateButton() {
    // Button clicks and keyboard shortcuts share the same workspace update entry point.
    return controller_.updateActiveShader();
}

bool ShaderEditorPanel::pressCtrlEnter() { return controller_.handleKeyChord("Ctrl+Enter"); }

void ShaderEditorPanel::synchronizeText(TextEditor& editor, const std::string& source) {
    const auto revision = controller_.editorState().documentRevision();
    if (!displayedSource_ || *displayedSource_ != source ||
        !displayedRevision_ || *displayedRevision_ != revision) {
        editor.SetText(source);
        displayedSource_ = source;
        displayedRevision_ = revision;
        editorText_ = editor.GetText();
    }
}

void ShaderEditorPanel::applyTextChanges(TextEditor& editor) {
    const std::string text = editor.GetText();
    if (text != editorText_) {
        editorText_ = text;
        displayedSource_ = text;
        controller_.editorState().updateSource(text);
    }
}
}  // namespace shadereditor
