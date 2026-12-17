// Gives nodes their boxes, and takes them away.
//
// A node gets its boxes after its parent has one, and in the order of the flat
// tree, so that each can tell from the box before it whether white space shows.
// The marks say where the tree has to change: SetNeedsReattachLayoutTree() on a
// node leaves a trail down from the root, which RebuildLayoutTree() follows.
// The style that a node's box gets is Element::BoxStyle(), and the flat tree is
// the one of NodeBoxState. BoxTree keeps both, and leads the rest.
//
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/dom/text.cc
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc

#ifndef MITTO_DOM_LAYOUT_TREE_BUILDER_H_
#define MITTO_DOM_LAYOUT_TREE_BUILDER_H_

#include "v8/include/cppgc/macros.h"

namespace mitto {

class Element;
class LayoutObject;
class Node;
class Text;
class WhitespaceAttacher;

// What a node learns of its surroundings as it gets its box.
struct AttachContext {
  CPPGC_STACK_ALLOCATED();

 public:
  // The box that a new one goes into, or null where none may be made.
  LayoutObject* parent = nullptr;
  // LayoutObject of the previous in-flow sibling. We use this to know whether
  // we need to create a LayoutText for a whitespace text node.
  LayoutObject* previous_in_flow = nullptr;
  // The next sibling, once something has asked for it.
  LayoutObject* next_sibling = nullptr;
  bool next_sibling_valid = false;
  // Whether `previous_in_flow` is known. Else a text of white space alone gets
  // no box until the box before it is.
  bool use_previous_in_flow = false;
};

// Marks `node`, which is in the tree, and the way down to it.
void SetNeedsReattachLayoutTree(Node& node);
// Marks only the way down to it.
void MarkAncestorsWithChildNeedsReattachLayoutTree(Node& node);

// Makes the boxes of `node` and of all that is in it.
void AttachLayoutTree(Node& node, AttachContext& context);
// Takes `node` out of the tree for good, with all that is in it: its boxes, its
// marks, its style and its place in the flat tree. Nothing happens if the node
// is not in there.
void DetachLayoutTree(Node& node);
// Gives `text` its box, or takes it away, where that is not as `context` has
// it.
void ReattachLayoutTreeIfNeeded(Text& text, AttachContext& context);
// Gives the box of `text` its new data, or marks the text where those need
// another box or none.
void UpdateTextLayoutObject(Text& text);

// Whether RebuildLayoutTree() has anything to do in `element`.
bool NeedsRebuildLayoutTree(const Element& element,
                            const WhitespaceAttacher& whitespace_attacher);
// Follows the marks from `element` down and clears them.
void RebuildLayoutTree(Element& element,
                       WhitespaceAttacher& whitespace_attacher);

bool ContainsOnlyWhitespaceOrEmpty(const Text& text);

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_TREE_BUILDER_H_
