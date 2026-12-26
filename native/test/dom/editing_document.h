// A laid out document with a selection that its markup shows, and positions as
// text, for the tests of editing.

#ifndef MITTO_TEST_DOM_EDITING_DOCUMENT_H_
#define MITTO_TEST_DOM_EDITING_DOCUMENT_H_

#include <string>
#include <string_view>

#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/window.h"
#include "mitto/test/dom/styled_document.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// A window with a context that shows the document, while it lasts.
class ShowingWindow {
 public:
  explicit ShowingWindow(Document& document);
  ShowingWindow(const ShowingWindow&) = delete;
  ShowingWindow& operator=(const ShowingWindow&) = delete;
  ~ShowingWindow();

 private:
  // A window has its context while it has timers. None is set here, so they
  // need none of V8's.
  DOMTimerCoordinator timers_;
  const cppgc::Persistent<Window> window_;
};

class EditingDocument {
  CPPGC_STACK_ALLOCATED();

 public:
  // A document in standards mode without a doctype, which a window shows and
  // whose body has the markup, as those of Blink's tests. A "^" in its texts
  // and comments is the anchor of the selection and a "|" the focus, or both
  // without a "^". One that nothing else is in goes, and its place is an offset
  // in its parent. The text controls outside of shadow trees have the user
  // agent's in them.
  explicit EditingDocument(std::u16string_view body);
  EditingDocument(const EditingDocument&) = delete;
  EditingDocument& operator=(const EditingDocument&) = delete;
  ~EditingDocument();

  Document& operator*() const { return *document_; }
  Document* operator->() const { return &*document_; }

  // The element with this id in the document, or in the shadow tree of the one
  // that `host` is the id of. It must be there.
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Element& ById(std::u16string_view host, std::u16string_view id) const {
    return document_.ById(host, id);
  }
  // The first child of the element with this id.
  Node& ChildOf(std::u16string_view id) const { return *ById(id).FirstChild(); }

  // Lays out what a test has changed.
  void UpdateLayout() const;

  const SelectionInDomTree& Selection() const { return selection_; }
  const Position& Focus() const { return selection_.focus; }

  // The markup of the body as it is now, without attributes and `<style>`
  // elements, with a "^" at the anchor of `selection` and a "|" at its focus,
  // or only a "|" at both. A place outside of the body does not show.
  std::string Markup(const SelectionInDomTree& selection) const;
  std::string Markup(const Position& caret) const;
  std::string Markup(const PositionInFlatTree& caret) const;

 private:
  const StyledDocument document_;
  // Nothing is editable in a document that no window shows.
  const ShowingWindow window_;
  SelectionInDomTree selection_;
  cppgc::Persistent<BoxTree> tree_;
};

// As Blink prints them: `P id="host"`, `#text "abc"`, `null`.
std::string Dump(const Node* node);
// `#text "abc"@offsetInAnchor[1]`, `BR@beforeAnchor`, `null`.
std::string Dump(const Position& position);
std::string Dump(const PositionInFlatTree& position);
// The anchor and the focus, as `BR@beforeAnchor, BR@afterAnchor`.
std::string Dump(const SelectionInDomTree& selection);
std::string Dump(const SelectionInFlatTree& selection);

}  // namespace mitto

#endif  // MITTO_TEST_DOM_EDITING_DOCUMENT_H_
