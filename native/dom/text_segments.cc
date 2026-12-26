// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/text_segments.cc
// Upstream: third_party/blink/renderer/core/editing/text_offset_mapping.cc

#include "mitto/dom/text_segments.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "base/memory/stack_allocated.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

namespace {

// What of a block's inline children a finder sees at once: from `first` to
// `last`, inclusive, which are not anonymous, between two blocks that are in
// the lines. Neither is there for a block that is empty or holds only anonymous
// objects, which then has a node.
struct InlineContents {
  STACK_ALLOCATED();

 public:
  EphemeralRangeInFlatTree Range() const;
  // The nearest places that are not in it, or null at the ends of the document.
  PositionInFlatTree LastPositionBeforeBlockFlow() const;
  PositionInFlatTree FirstPositionAfterBlockFlow() const;

  const LayoutBlockFlow* block_flow = nullptr;
  // The block-in-inline in `block_flow` before `first`, e.g.
  //  <span><div>...</div>abc</span>
  //  LayoutInline {SPAN}
  //    LayoutBlockFlow (anonymous) <= block-in-inline
  //      LayoutBlockFlow {DIV}
  //        ...
  //    LayoutText "abc"
  const LayoutObject* block_in_inline_before = nullptr;
  const LayoutObject* first = nullptr;
  const LayoutObject* last = nullptr;
  const LayoutObject* block_in_inline_after = nullptr;
};

// TODO(editing-dev): We may not need to do full-subtree traversal, but we're
// not sure, e.g. ::first-line.
bool HasNonPseudoNode(const LayoutObject& parent) {
  for (const LayoutObject* runner = &parent; runner;
       runner = runner->NextInPreOrder(&parent)) {
    if (runner->NonPseudoNode()) {
      return true;
    }
  }
  return false;
}

bool CanBeInlineContentsContainer(const LayoutBlockFlow& block_flow) {
  if (!block_flow.ChildrenInline() || block_flow.IsInline()) {
    return false;
  }
  if (block_flow.IsRuby()) {
    // We should not make a ruby as block as inline contents container, because
    // ruby base text comes after ruby text in layout tree.
    return false;
  }
  // It is OK as long as `block_flow` is associated to non-pseudo Node even if
  // it is empty block or containing only anonymous objects. Since we can't
  // create a range, we exclude one if its entire subtree is anonymous.
  return HasNonPseudoNode(block_flow);
}

const Node* PreviousNodeSkippingAncestors(const Node& node) {
  const Node* parent = FlatTreeTraversal::Parent(node);
  for (const Node* runner = FlatTreeTraversal::Previous(node); runner;
       runner = FlatTreeTraversal::Previous(*runner)) {
    if (runner != parent) {
      return runner;
    }
    parent = FlatTreeTraversal::Parent(*runner);
  }
  return nullptr;
}

// Returns outer most nested inline formatting context.
const LayoutBlockFlow& RootInlineContentsContainerOf(
    const LayoutBlockFlow& block_flow) {
  DCHECK(block_flow.ChildrenInline());
  const LayoutBlockFlow* root_block_flow = &block_flow;
  for (const LayoutBox* runner = block_flow.ContainingBlock(); runner;
       runner = runner->ContainingBlock()) {
    const auto* const containing_block_flow =
        DynamicTo<LayoutBlockFlow>(runner);
    if (!containing_block_flow || !containing_block_flow->ChildrenInline()) {
      break;
    }
    root_block_flow = containing_block_flow;
  }
  DCHECK(!root_block_flow->IsInline());
  return *root_block_flow;
}

// Whether a walk forward goes past what is in `node`: a text control, or any
// element that has a shadow tree of the user agent's, whatever its slots take.
// Those left out show nothing of what is in them.
bool ShouldSkipChildren(const Node& node) {
  static constexpr std::u16string_view kHosts[] = {
      u"details",  u"input",  u"marquee", u"meter",    u"object",
      u"optgroup", u"option", u"select",  u"textarea", u"progress"};
  return std::ranges::any_of(kHosts, [&](std::u16string_view name) {
    return IsHTMLElementNamed(node, name);
  });
}

const LayoutObject* NextForInlineContents(const LayoutObject& layout_object,
                                          const LayoutObject& container) {
  if (layout_object.IsBlockInInline()) {
    return layout_object.NextInPreOrderAfterChildren(&container);
  }
  const Node* const node = layout_object.NonPseudoNode();
  if (node && ShouldSkipChildren(*node)) {
    return layout_object.NextInPreOrderAfterChildren(&container);
  }
  return layout_object.NextInPreOrder(&container);
}

const Node* FindFirstNonPseudoNodeIn(const LayoutObject& container) {
  for (const LayoutObject* layout_object = container.SlowFirstChild();
       layout_object;
       layout_object = NextForInlineContents(*layout_object, container)) {
    if (const Node* const node = layout_object->NonPseudoNode()) {
      return node;
    }
  }
  return nullptr;
}

const Node* FindLastNonPseudoNodeIn(const LayoutObject& container) {
  const Node* last_node = nullptr;
  for (const LayoutObject* layout_object = container.SlowFirstChild();
       layout_object;
       layout_object = NextForInlineContents(*layout_object, container)) {
    if (const Node* const node = layout_object->NonPseudoNode()) {
      last_node = node;
    }
  }
  return last_node;
}

// This is a helper function to compute inline layout object run from
// LayoutBlockFlow.
//
// Note: Since "inline-block" is not considered as text segment boundary, we
// should not consider it as block for scanning.
// Example in selection text:
//  <div>|ab<b style="display:inline-block">CD</b>ef</div>
//  selection.modify('extent', 'forward', 'word')
//  <div>^ab<b style="display:inline-block">CD</b>ef|</div>
const LayoutBlockFlow* ComputeInlineContentsAsBlockFlow(
    const LayoutObject& layout_object) {
  const LayoutObject* block = DynamicTo<LayoutBlock>(&layout_object);
  if (!block) {
    block = layout_object.ContainingBlock();
  }
  const auto* block_flow = DynamicTo<LayoutBlockFlow>(block);
  if (!block_flow || !block_flow->ChildrenInline()) {
    return nullptr;
  }
  if (block_flow->IsInline()) {
    block_flow = &RootInlineContentsContainerOf(*block_flow);
  }
  // Skip it if it's an anonymous wrapper created for pseudo-elements.
  return CanBeInlineContentsContainer(*block_flow) ? block_flow : nullptr;
}

InlineContents CreateInlineContentsFromBlockFlow(
    const LayoutBlockFlow& block_flow,
    const LayoutObject& target) {
  DCHECK(block_flow.ChildrenInline());
  DCHECK(target.NonPseudoNode());
  InlineContents result;
  result.block_flow = &block_flow;
  const LayoutObject* layout_object = nullptr;
  for (layout_object = block_flow.FirstChild(); layout_object;
       layout_object = NextForInlineContents(*layout_object, block_flow)) {
    if (layout_object->NonPseudoNode()) {
      result.last = layout_object;
      if (!result.first) {
        result.first = layout_object;
      }
    }
    // Exclude out-of-flow objects (float/absolute/fixed) that are DOM
    // descendants of `target`, since they don't participate in the inline
    // formatting context.
    if (layout_object == &target ||
        (layout_object->IsFloatingOrOutOfFlowPositioned() &&
         layout_object->GetNode() &&
         NodeTraversal::IsDescendantOf(*layout_object->GetNode(),
                                       *target.GetNode()))) {
      result.last = result.first;
      break;
    }
    if (layout_object->IsBlockInInline()) {
      if (target.IsDescendantOf(layout_object)) {
        // Note: We reach here when `target` is `position:absolute` or
        // `position:fixed`, as ContainingBlock() handles them specially.
        result.last = result.first;
        break;
      }
      result.block_in_inline_before = layout_object;
      result.first = nullptr;
      result.last = nullptr;
    }
  }
  if (!result.first) {
    if (!block_flow.NonPseudoNode()) {
      return InlineContents();
    }
    result.block_in_inline_before = nullptr;
    return result;
  }
  for (; layout_object;
       layout_object = NextForInlineContents(*layout_object, block_flow)) {
    if (layout_object->IsBlockInInline()) {
      result.block_in_inline_after = layout_object;
      break;
    }
    if (layout_object->NonPseudoNode()) {
      result.last = layout_object;
    }
  }
  DCHECK(result.last);
  return result;
}

InlineContents ComputeInlineContentsFromNode(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object) {
    return InlineContents();
  }
  const LayoutBlockFlow* const block_flow =
      ComputeInlineContentsAsBlockFlow(*layout_object);
  if (!block_flow) {
    return InlineContents();
  }
  // If the node is inside a user agent shadow root and `block_flow` is
  // anonymous and outside the shadow root, the shadow host's object counts.
  if (node.IsInUserAgentShadowRoot() && block_flow->IsAnonymous()) {
    const LayoutObject* const host_object =
        node.OwnerShadowHost()->GetLayoutObject();
    return host_object
               ? CreateInlineContentsFromBlockFlow(*block_flow, *host_object)
               : InlineContents();
  }
  return CreateInlineContentsFromBlockFlow(*block_flow, *layout_object);
}

// The first contents that `node` or one that `next` gives after it has.
InlineContents FindInlineContents(
    const Node* node,
    base::FunctionRef<const Node*(const Node&)> next) {
  for (; node; node = next(*node)) {
    const InlineContents contents = ComputeInlineContentsFromNode(*node);
    if (contents.block_flow) {
      return contents;
    }
  }
  return InlineContents();
}

// The node before `node`, which is in no text control, where a control, or what
// else has a shadow tree of the user agent's, stands for all that is in it.
const Node* PreviousNodeSkippingTextControl(const Node& node) {
  DCHECK(!EnclosingTextControl(&node));
  const Node* const previous = PreviousNodeSkippingAncestors(node);
  return previous && previous->IsInUserAgentShadowRoot()
             ? previous->OwnerShadowHost()
             : previous;
}

EphemeralRangeInFlatTree InlineContents::Range() const {
  DCHECK(block_flow);
  if (!first) {
    const Node& node = *block_flow->NonPseudoNode();
    return EphemeralRangeInFlatTree(
        PositionInFlatTree::FirstPositionInNode(node),
        PositionInFlatTree::LastPositionInNode(node));
  }
  const Node& first_node = *first->NonPseudoNode();
  const Node& last_node = *last->NonPseudoNode();
  return EphemeralRangeInFlatTree(
      first_node.IsTextNode() ? PositionInFlatTree(first_node, 0)
                              : PositionInFlatTree::BeforeNode(first_node),
      last_node.IsTextNode() ? PositionInFlatTree::LastPositionInNode(last_node)
                             : PositionInFlatTree::AfterNode(last_node));
}

PositionInFlatTree InlineContents::LastPositionBeforeBlockFlow() const {
  DCHECK(block_flow);
  if (block_in_inline_before) {
    for (const LayoutObject* block = block_in_inline_before->SlowLastChild();
         block; block = block->PreviousSibling()) {
      if (const Node* const block_node = block->NonPseudoNode()) {
        return PositionInFlatTree::LastPositionInNode(*block_node);
      }
      if (const Node* const last_node = FindLastNonPseudoNodeIn(*block)) {
        return PositionInFlatTree::AfterNode(*last_node);
      }
    }
  }
  if (const Node* const node = block_flow->NonPseudoNode()) {
    // Without a parent, we reached the start of the document.
    return FlatTreeTraversal::Parent(*node)
               ? PositionInFlatTree::BeforeNode(*node)
               : PositionInFlatTree();
  }
  return PositionInFlatTree::BeforeNode(*first->NonPseudoNode());
}

PositionInFlatTree InlineContents::FirstPositionAfterBlockFlow() const {
  DCHECK(block_flow);
  if (block_in_inline_after) {
    for (const LayoutObject* block = block_in_inline_after->SlowFirstChild();
         block; block = block->NextSibling()) {
      if (const Node* const block_node = block->NonPseudoNode()) {
        return PositionInFlatTree::BeforeNode(*block_node);
      }
      if (const Node* const first_node = FindFirstNonPseudoNodeIn(*block)) {
        return PositionInFlatTree::BeforeNode(*first_node);
      }
    }
  }
  if (const Node* const node = block_flow->NonPseudoNode()) {
    // Without a parent, we reached the end of the document.
    return FlatTreeTraversal::Parent(*node)
               ? PositionInFlatTree::AfterNode(*node)
               : PositionInFlatTree();
  }
  return PositionInFlatTree::AfterNode(*last->NonPseudoNode());
}

// The contents that `position` is in, or the nearest before or after it, or
// none. Those of a position in a text control are in the control.
InlineContents FindBackwardInlineContents(const PositionInFlatTree& position) {
  const Node* const previous_node =
      position.IsNotNull() ? position.NodeAsRangeLastNode() : nullptr;
  if (!previous_node) {
    return InlineContents();
  }
  if (const TextControlElement* const control =
          EnclosingTextControl(position)) {
    // The first position in a text control has a node before the control.
    return FlatTreeTraversal::IsDescendantOf(*previous_node, *control)
               ? FindInlineContents(previous_node,
                                    [control](const Node& node) {
                                      return FlatTreeTraversal::Previous(
                                          node, control);
                                    })
               : InlineContents();
  }
  // As of span@beforeAnchor in <input value=foo><span>bar</span>.
  const TextControlElement* const last_control =
      EnclosingTextControl(previous_node);
  return FindInlineContents(last_control ? last_control : previous_node,
                            &PreviousNodeSkippingTextControl);
}

InlineContents FindForwardInlineContents(const PositionInFlatTree& position) {
  const Node* const next_node =
      position.IsNotNull() ? position.NodeAsRangeFirstNode() : nullptr;
  if (!next_node) {
    return InlineContents();
  }
  if (const TextControlElement* const control =
          EnclosingTextControl(position)) {
    // The last position in a text control has a node after the control.
    return FlatTreeTraversal::IsDescendantOf(*next_node, *control)
               ? FindInlineContents(next_node,
                                    [control](const Node& node) {
                                      return FlatTreeTraversal::Next(node,
                                                                     control);
                                    })
               : InlineContents();
  }
  DCHECK(!EnclosingTextControl(next_node));
  return FindInlineContents(next_node, [](const Node& node) {
    return ShouldSkipChildren(node)
               ? FlatTreeTraversal::NextSkippingChildren(node)
               : FlatTreeTraversal::Next(node);
  });
}

// How much of the text of `range`, which is `length` long, comes before
// `position`.
size_t ComputeTextOffset(const EphemeralRangeInFlatTree& range,
                         const PositionInFlatTree& position,
                         size_t length) {
  if (ComparePositions(position, range.StartPosition()) <= 0) {
    return 0;
  }
  if (ComparePositions(position, range.EndPosition()) >= 0) {
    return length;
  }
  return CaretText(EphemeralRangeInFlatTree(range.StartPosition(), position))
      .size();
}

PositionInFlatTree PositionOf(const TextBoundary& boundary,
                              const EphemeralRangeInFlatTree& range,
                              size_t length) {
  DCHECK_LE(boundary.offset, length);
  if (boundary.side == CharacterSide::kBefore && boundary.offset >= 1 &&
      boundary.offset == length) {
    return PositionInCaretText(range, length - 1, CharacterSide::kAfter);
  }
  return PositionInCaretText(range, boundary.offset, boundary.side);
}

}  // namespace

PositionInFlatTree FindTextBoundaryForward(const PositionInFlatTree& position,
                                           TextBoundaryFinder finder) {
  DCHECK(position.IsNotNull());
  PositionInFlatTree last_position = position;
  bool is_first = true;
  for (InlineContents contents = FindForwardInlineContents(position);
       contents.block_flow; contents = FindForwardInlineContents(
                                contents.FirstPositionAfterBlockFlow())) {
    const EphemeralRangeInFlatTree range = contents.Range();
    const std::u16string text = CaretText(range);
    const size_t offset =
        is_first ? ComputeTextOffset(range, position, text.size()) : 0;
    is_first = false;
    if (const std::optional<TextBoundary> boundary = finder(text, offset)) {
      return PositionOf(*boundary, range, text.size());
    }
    last_position = range.EndPosition();
  }
  return last_position;
}

PositionInFlatTree FindTextBoundaryBackward(const PositionInFlatTree& position,
                                            TextBoundaryFinder finder) {
  DCHECK(position.IsNotNull());
  PositionInFlatTree last_position = position;
  bool is_first = true;
  for (InlineContents contents = FindBackwardInlineContents(position);
       contents.block_flow; contents = FindBackwardInlineContents(
                                contents.LastPositionBeforeBlockFlow())) {
    const EphemeralRangeInFlatTree range = contents.Range();
    const std::u16string text = CaretText(range);
    const size_t offset = is_first
                              ? ComputeTextOffset(range, position, text.size())
                              : text.size();
    is_first = false;
    if (const std::optional<TextBoundary> boundary = finder(text, offset)) {
      return PositionOf(*boundary, range, text.size());
    }
    last_position = range.StartPosition();
  }
  return last_position;
}

const LayoutBlockFlow* InlineContentsBlockOf(
    const PositionInFlatTree& position) {
  return FindForwardInlineContents(position).block_flow;
}

}  // namespace mitto
