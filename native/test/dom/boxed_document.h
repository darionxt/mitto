// A document whose elements have boxes, for the tests of them.

#ifndef MITTO_TEST_DOM_BOXED_DOCUMENT_H_
#define MITTO_TEST_DOM_BOXED_DOCUMENT_H_

#include <string>
#include <string_view>

#include "mitto/dom/box_tree.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class ComputedStyle;
class Document;
class Element;
class LayoutObject;
class LayoutView;
class Node;

// `object` by its element's name and id, its text, or a star where it is
// anonymous, with what is in it: "div#a(b('x') *(i('y')))".
std::string Describe(const LayoutObject& object);

class BoxedDocument {
 public:
  explicit BoxedDocument(std::u16string_view markup,
                         const StyledDocumentOptions& options = {});
  BoxedDocument(const BoxedDocument&) = delete;
  BoxedDocument& operator=(const BoxedDocument&) = delete;
  ~BoxedDocument();

  Document& operator*() const { return *document_; }
  LayoutView& View() const { return tree_->View(); }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Element& ById(std::u16string_view host, std::u16string_view id) const {
    return document_.ById(host, id);
  }

  // What the body's box has in it, after an update. It must be the same as in
  // boxes that are all new.
  std::string Boxes() const;
  // The same as the updates so far have left them, where new boxes differ.
  std::string InBody() const;

  const ComputedStyle& StyleOf(std::u16string_view id) const {
    return document_.StyleOf(id);
  }
  // The same for a pseudo-element, after an update.
  const ComputedStyle& StyleOf(std::u16string_view id,
                               PseudoId pseudo_id,
                               std::u16string_view argument = {}) const;

  // An update alone.
  void Update() const { tree_->Update(); }
  void Detach() const { tree_->Detach(DetachKind::kForNewPlace); }

  // The box of an element after layout, such as "30x40@8,0", in a view of
  // `width`.
  std::string Place(std::u16string_view id, int width = 800) const;
  // The same for one in the shadow tree of `host`.
  std::string Place(std::u16string_view host, std::u16string_view id) const;

  void SetStyle(std::u16string_view id, std::u16string_view style) const;
  void SetClass(std::u16string_view id, std::u16string_view names) const;
  void Remove(std::u16string_view id) const;
  // Puts `id` before `next`, or at the end of `parent`.
  void Move(std::u16string_view id,
            std::u16string_view parent,
            Node* next = nullptr) const;
  // moveBefore() to the end of `parent`.
  void MoveKeepingState(std::u16string_view id,
                        std::u16string_view parent) const;

 protected:
  BoxTree& GetBoxTree() const { return *tree_; }

 private:
  std::string PlaceOf(const Element& element, int width) const;
  std::string StyleOfView() const;

  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_BOXED_DOCUMENT_H_
