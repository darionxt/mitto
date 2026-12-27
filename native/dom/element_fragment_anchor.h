// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The scroll and the focus of a navigation to the part of a document that the
// fragment of its URL indicates. While the document loads, each layout scrolls
// there again, as what loads above it moves it, unless something else has
// scrolled the document since.
//
// Upstream: third_party/blink/renderer/core/page/scrolling/element_fragment_anchor.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/element_fragment_anchor.h
// Upstream: third_party/blink/renderer/core/page/scrolling/fragment_anchor.cc

#ifndef MITTO_DOM_ELEMENT_FRAGMENT_ANCHOR_H_
#define MITTO_DOM_ELEMENT_FRAGMENT_ANCHOR_H_

#include "mitto/layout/scrollable_area.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Node;

class ElementFragmentAnchor final
    : public cppgc::GarbageCollected<ElementFragmentAnchor> {
 public:
  // `anchor_node` is an element, or the document itself for its start.
  explicit ElementFragmentAnchor(Node& anchor_node);
  ElementFragmentAnchor(const ElementFragmentAnchor&) = delete;
  ElementFragmentAnchor& operator=(const ElementFragmentAnchor&) = delete;
  ~ElementFragmentAnchor();

  void Trace(cppgc::Visitor* visitor) const;

  // The document keeps this from now on. Gives the element the focus, now or
  // in a task of the next animation frame, which may run script.
  void Installed();
  // Scrolls there, after a layout. Returns whether the document is to keep this
  // for the next one.
  bool Invoke();
  // Something in the document has scrolled, which may be this.
  void DidScroll(ScrollType type);

 private:
  void ApplyFocusIfNeeded();

  const cppgc::WeakMember<Node> anchor_node_;
  const cppgc::Member<Document> document_;
  bool needs_focus_;
  // Whether Invoke() is to scroll.
  bool needs_invoke_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_FRAGMENT_ANCHOR_H_
