// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/whitespace_attacher.h
// Upstream: third_party/blink/renderer/core/dom/whitespace_attacher.cc

#include "mitto/dom/whitespace_attacher.h"

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

namespace traversal = layout_tree_builder_traversal;

namespace {

Text* AsText(Node& node) {
  return node.IsTextNode() ? static_cast<Text*>(&node) : nullptr;
}

}  // namespace

WhitespaceAttacher::~WhitespaceAttacher() {
  if (last_text_node_ && last_text_node_needs_reattach_) {
    ReattachWhitespaceSiblings(nullptr);
  }
}

void WhitespaceAttacher::DidReattach(Node& node,
                                     LayoutObject* previous_in_flow) {
  // See Invariants in whitespace_attacher.h
  DCHECK(!last_display_contents_ || !last_text_node_needs_reattach_);

  ForceLastTextNodeNeedsReattach();

  // No subsequent text nodes affected.
  if (!last_text_node_) {
    return;
  }

  LayoutObject* layout_object = node.GetLayoutObject();
  if (!layout_object) {
    layout_object = previous_in_flow;
  }

  // Only in-flow boxes affect subsequent whitespace.
  if (layout_object && layout_object->AffectsWhitespaceSiblings()) {
    ReattachWhitespaceSiblings(layout_object);
  }
}

void WhitespaceAttacher::DidReattachText(Text& text) {
  if (text.Data().empty()) {
    return;
  }
  DidReattach(text, text.GetLayoutObject());
  SetLastTextNode(&text);
  if (!text.GetLayoutObject()) {
    last_text_node_needs_reattach_ = true;
  }
}

void WhitespaceAttacher::DidReattachElement(Element& element,
                                            LayoutObject* previous_in_flow) {
  DidReattach(element, previous_in_flow);
}

void WhitespaceAttacher::DidVisitText(Text& text) {
  if (text.Data().empty()) {
    return;
  }
  const bool is_whitespace = ContainsOnlyWhitespaceOrEmpty(text);
  if (!last_text_node_ || !last_text_node_needs_reattach_) {
    SetLastTextNode(&text);
    if (reattach_all_whitespace_nodes_ && is_whitespace) {
      last_text_node_needs_reattach_ = true;
    }
    return;
  }
  // At this point we have a last_text_node_ which needs re-attachment.
  // If last_text_node_needs_reattach_ is true, we traverse into
  // display:contents elements to find the first preceding in-flow sibling, at
  // which point we do the re-attachment (covered by LastTextNodeNeedsReattach()
  // check in Element::NeedsRebuildLayoutTree()). DidVisitElement() below
  // returns early for display:contents when last_text_node_needs_reattach_ is
  // non-null.
  DCHECK(!last_display_contents_);
  if (LayoutObject* const text_layout_object = text.GetLayoutObject()) {
    ReattachWhitespaceSiblings(text_layout_object);
  } else if (ContainsOnlyWhitespaceOrEmpty(*last_text_node_)) {
    AttachContext context;
    context.parent = traversal::ParentLayoutObject(text);
    ReattachLayoutTreeIfNeeded(*last_text_node_, context);
  }
  SetLastTextNode(&text);
  if (reattach_all_whitespace_nodes_ && is_whitespace) {
    last_text_node_needs_reattach_ = true;
  }
}

void WhitespaceAttacher::DidVisitElement(Element& element) {
  LayoutObject* const layout_object = element.GetLayoutObject();
  if (!layout_object) {
    // Don't set last_display_contents_ when we have a text node which needs to
    // be re-attached. See the comments in DidVisitText() above.
    if (last_text_node_needs_reattach_) {
      return;
    }
    if (traversal::HasDisplayContentsStyle(element)) {
      last_display_contents_ = &element;
    }
    return;
  }
  if (!last_text_node_ || !last_text_node_needs_reattach_) {
    SetLastTextNode(nullptr);
    return;
  }
  if (!layout_object->AffectsWhitespaceSiblings()) {
    return;
  }
  ReattachWhitespaceSiblings(layout_object);
}

void WhitespaceAttacher::ReattachWhitespaceSiblings(
    LayoutObject* previous_in_flow) {
  DCHECK(!last_display_contents_);
  DCHECK(last_text_node_);
  DCHECK(last_text_node_needs_reattach_);

  AttachContext context;
  context.previous_in_flow = previous_in_flow;
  context.use_previous_in_flow = true;
  context.parent = traversal::ParentLayoutObject(*last_text_node_);

  for (Node* sibling = last_text_node_; sibling;
       sibling = traversal::NextLayoutSibling(*sibling)) {
    LayoutObject* sibling_layout_object = sibling->GetLayoutObject();
    Text* const text_node = AsText(*sibling);
    if (text_node && ContainsOnlyWhitespaceOrEmpty(*text_node)) {
      const bool had_layout_object = sibling_layout_object;
      ReattachLayoutTreeIfNeeded(*text_node, context);
      sibling_layout_object = sibling->GetLayoutObject();
      // If sibling's layout object status didn't change we don't need to
      // continue checking other siblings since their layout object status
      // won't change either.
      const bool has_layout_object = sibling_layout_object;
      if (has_layout_object == had_layout_object) {
        break;
      }
      if (sibling_layout_object) {
        context.previous_in_flow = sibling_layout_object;
      }
    } else if (sibling_layout_object &&
               sibling_layout_object->AffectsWhitespaceSiblings()) {
      break;
    }
    context.next_sibling_valid = false;
    context.next_sibling = nullptr;
  }
  SetLastTextNode(nullptr);
}

void WhitespaceAttacher::ForceLastTextNodeNeedsReattach() {
  // If an element got re-attached, the need for a subsequent whitespace node
  // LayoutObject may have changed. Make sure we try a re-attach when we
  // encounter the next in-flow.
  if (last_text_node_needs_reattach_) {
    return;
  }
  if (last_display_contents_) {
    UpdateLastTextNodeFromDisplayContents();
  }
  if (last_text_node_) {
    last_text_node_needs_reattach_ = true;
  }
}

void WhitespaceAttacher::UpdateLastTextNodeFromDisplayContents() {
  DCHECK(last_display_contents_);
  DCHECK(traversal::HasDisplayContentsStyle(*last_display_contents_));
  Element* const contents_element = last_display_contents_;
  last_display_contents_ = nullptr;
  Node* sibling = traversal::FirstLayoutChild(*contents_element);
  if (!sibling) {
    sibling = traversal::NextLayoutSibling(*contents_element);
  }
  if (!sibling) {
    DCHECK(!last_text_node_);
    return;
  }
  DCHECK(!traversal::HasDisplayContentsStyle(*sibling));

  for (; sibling && sibling != last_text_node_;
       sibling = traversal::NextLayoutSibling(*sibling)) {
    Text* const text = AsText(*sibling);
    if (text && ContainsOnlyWhitespaceOrEmpty(*text)) {
      last_text_node_ = text;
      return;
    }
    const LayoutObject* const layout_object = sibling->GetLayoutObject();
    if (layout_object && layout_object->AffectsWhitespaceSiblings()) {
      last_text_node_ = nullptr;
      break;
    }
  }
}

}  // namespace mitto
