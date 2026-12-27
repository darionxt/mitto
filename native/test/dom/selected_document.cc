#include "mitto/test/dom/selected_document.h"

#include "mitto/dom/document.h"
#include "mitto/dom/frame_selection.h"

namespace mitto {

SelectedDocument::SelectedDocument(std::u16string_view body)
    : document_(body), frame_(*document_) {
  Select(document_.Selection());
}

SelectedDocument::~SelectedDocument() = default;

void SelectedDocument::Select(const SelectionInDomTree& selection) const {
  document_->EnsureFrameSelection().SetSelection(selection,
                                                 SelectionFocus::kDoNotSet);
}

std::string SelectedDocument::Markup() const {
  return document_.Markup(
      document_->EnsureFrameSelection().GetSelectionInDomTree());
}

}  // namespace mitto
