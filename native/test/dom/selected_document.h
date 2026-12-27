#ifndef MITTO_TEST_DOM_SELECTED_DOCUMENT_H_
#define MITTO_TEST_DOM_SELECTED_DOCUMENT_H_

#include <string>
#include <string_view>

#include "mitto/dom/selection_template.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/test_frame.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;
class Element;

// An EditingDocument in a frame, whose selection is the one of its markup.
class SelectedDocument {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit SelectedDocument(std::u16string_view body);
  SelectedDocument(const SelectedDocument&) = delete;
  SelectedDocument& operator=(const SelectedDocument&) = delete;
  ~SelectedDocument();

  Document& operator*() const { return *document_; }
  Document* operator->() const { return &*document_; }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  void Select(const SelectionInDomTree& selection) const;
  // The markup of the body with the selection that there is now.
  std::string Markup() const;

 private:
  const EditingDocument document_;
  const TestFrame frame_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_SELECTED_DOCUMENT_H_
