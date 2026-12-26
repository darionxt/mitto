// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/editing_strategy.h"

#include "mitto/dom/character_data.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// Whether UsedValueOfUserSelect() is `all`. A text control and what is editable
// count as `text`.
bool IsSelectedAsAWhole(const Node& node) {
  if (IsTextControl(node)) {
    return false;
  }
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  const ComputedStyle& style = layout_object->Style();
  return !style.IsInert() && style.UserModify() == EUserModify::kReadOnly &&
         style.UserSelect() == EUserSelect::kAll;
}

}  // namespace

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

template <typename Traversal>
const Node* EditingAlgorithm<Traversal>::RootUserSelectAllForNode(
    const Node* node) {
  if (!node || !IsSelectedAsAWhole(*node)) {
    return nullptr;
  }
  const Node* candidate_root = node;
  for (const Node* parent = Traversal::Parent(*node); parent;
       parent = Traversal::Parent(*parent)) {
    if (!parent->GetLayoutObject()) {
      continue;
    }
    if (!IsSelectedAsAWhole(*parent)) {
      break;
    }
    candidate_root = parent;
  }
  return candidate_root;
}

template class EditingAlgorithm<NodeTraversal>;
template class EditingAlgorithm<FlatTreeTraversal>;

}  // namespace mitto
