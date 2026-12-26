// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What editing's algorithms ask of the tree that they walk over, beside the
// walk itself: how far a position in a node may go.
//
// Upstream: third_party/blink/renderer/core/editing/editing_strategy.h
// Upstream: third_party/blink/renderer/core/editing/editing_strategy.cc

#ifndef MITTO_DOM_EDITING_STRATEGY_H_
#define MITTO_DOM_EDITING_STRATEGY_H_

#include <stdint.h>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node_traversal.h"

namespace mitto {

class Node;

// Editing algorithm defined on node traversal.
template <typename Traversal>
class EditingAlgorithm : public Traversal {
 public:
  EditingAlgorithm() = delete;

  // The offset of the last place in `node` where a caret may stand, if it is a
  // text that shows, and LastOffsetForEditing() of any other node.
  static uint32_t CaretMaxOffset(const Node& node);
  // This method is used to create positions in the DOM. It returns the
  // maximum valid offset in a node. It returns 1 for some elements even
  // though they do not have children, which creates technically invalid DOM
  // Positions. Be sure to call `ParentAnchoredEquivalent()` on a Position
  // before using it to create a DOM Range, or an exception will be thrown.
  static uint32_t LastOffsetForEditing(const Node& node);
  // The outermost node around `node`, or `node` itself, that the user can only
  // select as a whole, by `user-select: all`, or null.
  static const Node* RootUserSelectAllForNode(const Node* node);
};

extern template class EditingAlgorithm<NodeTraversal>;
extern template class EditingAlgorithm<FlatTreeTraversal>;

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_STRATEGY_H_
