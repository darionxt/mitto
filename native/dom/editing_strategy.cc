// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/editing_strategy.h"

#include "mitto/dom/character_data.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_text.h"

namespace mitto {

template <typename Traversal>
uint32_t EditingAlgorithm<Traversal>::CaretMaxOffset(const Node& node) {
  // For rendered text nodes, return the last position that a caret could
  // occupy.
  if (node.IsTextNode()) {
    if (const auto* const text =
            DynamicTo<LayoutText>(node.GetLayoutObject())) {
      // The rest of a text after its ::first-letter starts past 0.
      return text->TextStartOffset() + text->CaretMaxOffset();
    }
  }

  // For containers return the number of children. For others do the same as
  // above.
  return LastOffsetForEditing(node);
}

template <typename Traversal>
uint32_t EditingAlgorithm<Traversal>::LastOffsetForEditing(const Node& node) {
  if (node.IsCharacterDataNode()) {
    return static_cast<const CharacterData&>(node).Length();
  }

  if (Traversal::HasChildren(node)) {
    return Traversal::CountChildren(node);
  }

  // FIXME: Try return 0 here.

  if (!EditingIgnoresContent(node)) {
    return 0;
  }

  // EditingIgnoresContent uses the same logic in
  // IsEmptyNonEditableNodeInEditable (editing_utilities.cc). We don't
  // understand why this function returns 1 even when the node doesn't have
  // children.
  return 1;
}

template class EditingAlgorithm<NodeTraversal>;
template class EditingAlgorithm<FlatTreeTraversal>;

}  // namespace mitto
