#pragma once

#include "app/workspace/WorkspaceController.h"

#include <optional>
#include <cstddef>
#include <string>

class TextEditor;

namespace shadereditor {
// Wraps editor-triggered commands so the UI stays thin.
class ShaderEditorPanel {
  public:
    explicit ShaderEditorPanel(WorkspaceController& controller);

    bool pressUpdateButton();
    bool pressCtrlEnter();
    void synchronizeText(TextEditor& editor, const std::string& source);
    void applyTextChanges(TextEditor& editor);

  private:
    WorkspaceController& controller_;
    std::optional<std::string> displayedSource_;
    std::optional<std::size_t> displayedRevision_;
    std::string editorText_;
};
}  // namespace shadereditor
