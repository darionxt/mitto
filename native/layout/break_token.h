// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the layout of a node goes on in the next fragmentainer or line.
//
// Upstream: third_party/blink/renderer/core/layout/break_token.h
// Upstream: third_party/blink/renderer/core/layout/break_token.cc

#ifndef MITTO_LAYOUT_BREAK_TOKEN_H_
#define MITTO_LAYOUT_BREAK_TOKEN_H_

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/layout_input_node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// A break token is a continuation token for layout. A single layout input node
// can have multiple fragments asssociated with it.
//
// Each fragment whose node needs to resume layout in a future fragmentainer
// (column, line, etc.) will have a break token associated with it.
//
// See CSS Fragmentation (https://drafts.csswg.org/css-break/) for a detailed
// description of different types of breaks which can occur in CSS.
//
// Each layout algorithm which can fragment, e.g. block-flow can optionally
// accept a break token. For example:
//
// LayoutInputNode* node = ...;
// PhysicalFragment* fragment = node->Layout(space);
// PhysicalFragment* fragment2 =
//     node->Layout(space, fragment->GetBreakToken());
//
// The break token should encapsulate enough information to "resume" the layout.
class BreakToken : public cppgc::GarbageCollected<BreakToken> {
 public:
  BreakToken(const BreakToken&) = delete;
  BreakToken& operator=(const BreakToken&) = delete;

  bool IsBlockType() const { return type_ == LayoutInputNode::kBlock; }
  bool IsInlineType() const { return type_ == LayoutInputNode::kInline; }

  // Return true if this break token is for a node that's being resumed in a
  // parallel flow.
  virtual bool IsInParallelFlow() const = 0;

  virtual void Trace(cppgc::Visitor* visitor) const;

 protected:
  explicit BreakToken(LayoutInputNode node);
  // Not virtual, as the heap destroys an object as the class it was made as.
  ~BreakToken() = default;

 private:
  const LayoutInputNode::LayoutInputNodeType type_;
};

using BreakTokenVector = HeapValueVector<cppgc::Member<const BreakToken>>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_BREAK_TOKEN_H_
