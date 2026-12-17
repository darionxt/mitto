// The boxes of a document, and what keeps them as its styles ask for.
//
// An update goes through the elements twice. First StyleEngine brings their
// styles up to date, parents before children, and after each element this
// compares its new style with the one that its box has. A box that stays gets
// the new style at once, which marks it for layout. A node whose boxes have to
// be made anew is marked, and one that has no boxes any more loses them at
// once. Then the marks are followed, and the boxes made. Blink has its own flat
// tree with marks of its own for the first part, which the comparison stands
// for: whatever raised a document's version, an update finds what changed.
//
// Layout is a step after that, which a read of geometry asks for, and only
// lays out what is marked.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/text.cc
// Upstream: third_party/blink/renderer/core/html/html_html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_DOM_BOX_TREE_H_
#define MITTO_DOM_BOX_TREE_H_

#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class Document;
class Element;
class LayoutObject;
class LayoutView;
class Node;
struct PhysicalSize;
class StyleEngine;
class Text;

class BoxTree final : public cppgc::GarbageCollected<BoxTree> {
 public:
  BoxTree(Document& document, StyleEngine& style_engine);
  BoxTree(const BoxTree&) = delete;
  BoxTree& operator=(const BoxTree&) = delete;
  ~BoxTree();

  void Trace(cppgc::Visitor* visitor) const;

  // The box of the viewport, around the root element's.
  LayoutView& View() const { return *view_; }

  // Document::UpdateStyleAndLayoutTree(): brings styles and boxes up to date.
  void Update();
  // LocalFrameView::UpdateLayout(), after Update(). The viewport has `size`, in
  // layout's pixels.
  void Layout(const PhysicalSize& size);

  // For StyleEngine::UpdateStyles(). `element` has `style` now, and `children`
  // in the flat tree, out of which this takes those that are not to get a
  // style or a box yet: `content-visibility` hides them.
  void DidUpdateStyle(Element& element,
                      const ComputedStyle& style,
                      std::vector<Node*>& children);
  // `element` is in `display: none`.
  void DidLoseStyle(Element& element);

 private:
  void EraseHiddenContent(Element& element,
                          const ComputedStyle& style,
                          std::vector<Node*>& children);
  // Takes the boxes of the nodes that were children of `element` at the last
  // update and are not now.
  void DetachFormerChildren(Element& element,
                            const std::vector<Node*>& children);
  // Text::RecalcTextStyle(), where `parent` keeps its box.
  void UpdateStyleOf(Text& text, const Element& parent);
  // Gives the box of `element` another style, and moves it if it goes into the
  // flow or out of it.
  void UpdateStyleOfBox(Element& element,
                        const ComputedStyle& old_style,
                        const ComputedStyle& style);

  // Whether `element`, <html> or <body>, keeps the body's styles from the
  // viewport.
  bool ShouldStopBodyPropagation(const Element& element) const;
  // HTMLHtmlElement::LayoutStyleForElement(): `style` of the root element with
  // the writing mode and the direction of <body>.
  scoped_refptr<const ComputedStyle> LayoutStyleForRoot(
      const ComputedStyle& style) const;
  void PropagateWritingModeAndDirectionToRoot();
  void ViewportDefiningElementDidChange();
  void PropagateStyleToViewport();
  // Whether something around the document keeps scrollbars from its viewport.
  bool ForbidsScrollbars() const;

  void Rebuild();

  const cppgc::Member<Document> document_;
  const cppgc::Member<StyleEngine> style_engine_;
  const cppgc::Member<LayoutView> view_;
  // The StyleEngine::Version() that the boxes are of.
  uint64_t version_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_BOX_TREE_H_
