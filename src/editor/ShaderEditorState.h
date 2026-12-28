#pragma once

#include "editor/ShaderPairDocument.h"
#include <cstddef>

namespace shadereditor {
class ShaderEditorState {
  public:
    void attachDocument(ShaderPairDocument document);
    void updateSource(const std::string& source);
    void updateVertexSource(const std::string& source);
    void updateFragmentSource(const std::string& source);
    [[nodiscard]] ShaderPairDocument& document() { return document_; }
    [[nodiscard]] const ShaderPairDocument& document() const { return document_; }
    [[nodiscard]] std::size_t documentRevision() const { return documentRevision_; }

  private:
    ShaderPairDocument document_;
    std::size_t documentRevision_ {0};
};
}  // namespace shadereditor

