// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Gives white space its boxes and takes them away, as what is around it
// changes.
//
// A text of nothing but white space has a box only where a line could show it,
// which depends on the box before it. While the boxes of a tree are rebuilt,
// the siblings are visited from the last to the first, and this remembers the
// text that was visited last until the box that decides on it is known.
//
// Upstream: third_party/blink/renderer/core/dom/whitespace_attacher.h
// Upstream: third_party/blink/renderer/core/dom/whitespace_attacher.cc

#ifndef MITTO_DOM_WHITESPACE_ATTACHER_H_
#define MITTO_DOM_WHITESPACE_ATTACHER_H_

#include "v8/include/cppgc/macros.h"

namespace mitto {

class Element;
class LayoutObject;
class Node;
class Text;

class WhitespaceAttacher {
  CPPGC_STACK_ALLOCATED();

 public:
  WhitespaceAttacher() = default;
  WhitespaceAttacher(const WhitespaceAttacher&) = delete;
  WhitespaceAttacher& operator=(const WhitespaceAttacher&) = delete;
  ~WhitespaceAttacher();

  void DidVisitText(Text& text);
  void DidReattachText(Text& text);
  void DidVisitElement(Element& element);
  void DidReattachElement(Element& element, LayoutObject* previous_in_flow);
  bool LastTextNodeNeedsReattach() const {
    return last_text_node_needs_reattach_;
  }
  void SetReattachAllWhitespaceNodes() {
    reattach_all_whitespace_nodes_ = true;
  }
  bool TraverseIntoDisplayContents() const {
    return last_text_node_needs_reattach_ || reattach_all_whitespace_nodes_;
  }

 private:
  void DidReattach(Node& node, LayoutObject* previous_in_flow);
  void ReattachWhitespaceSiblings(LayoutObject* previous_in_flow);
  void ForceLastTextNodeNeedsReattach();
  void UpdateLastTextNodeFromDisplayContents();

  void SetLastTextNode(Text* text) {
    last_display_contents_ = nullptr;
    last_text_node_ = text;
    if (!text) {
      last_text_node_needs_reattach_ = false;
    }
  }

  // If we encounter a display:contents, without traversing its flat tree
  // children during layout tree rebuild, we store that element and start
  // traversing it for text nodes as needed if we re-attach a preceding node
  // without encountering a text node or an in-flow element first.
  //
  // If there is already a text node which needs re-attachment, we traverse into
  // the display:contents element instead as we need to find the last in-flow
  // descendant of that subtree which is used to check if the re-attached text
  // node needs a LayoutText or not.
  //
  // Invariants:
  // DCHECK(!last_display_contents_ || !last_text_node_needs_reattach_)
  // DCHECK(last_text_node_ || !last_text_node_needs_reattach_)
  Element* last_display_contents_ = nullptr;

  // The last text node we've visited during rebuild for this attacher.
  Text* last_text_node_ = nullptr;

  // Set to true if we need to re-attach last_text_node_ when:
  // 1. We visiting a previous in-flow sibling, or
  // 2. We get to the start of the sibling list during the rebuild.
  bool last_text_node_needs_reattach_ = false;

  // Removing a node from the DOM may cause the need for a whitespace
  // LayoutObject to be attached or detached. When the display type changes on
  // an element, the WhitespaceAttacher keeps track of the last text node seen
  // and re-attaches whitespaces as necessary during the tree walk. When
  // removing an element from the tree, we can not selectively track which
  // whitespace nodes which needs to be checked for re-attachment. Thus, we need
  // to check all LayoutText children of the layout tree parent of the removed
  // node for re-attachment. Set to true when all whitespace children needs to
  // be checked for re-attachement.
  bool reattach_all_whitespace_nodes_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_WHITESPACE_ATTACHER_H_
