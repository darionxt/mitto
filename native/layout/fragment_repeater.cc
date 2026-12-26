// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/fragment_repeater.h"

#include <stddef.h>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"

namespace mitto {

namespace {

bool IsRepeatedOrLast(const PhysicalBoxFragment& fragment) {
  const BlockBreakToken* const break_token = fragment.GetBreakToken();
  return !break_token || break_token->IsRepeated();
}

// Remove all cloned results, but keep the first original one(s).
void RemoveClonedResults(LayoutBox& layout_box) {
  for (size_t index = 0; index < layout_box.PhysicalFragmentCount(); ++index) {
    if (IsRepeatedOrLast(*layout_box.GetPhysicalFragment(index))) {
      layout_box.ShrinkLayoutResults(index + 1);
      return;
    }
  }
  NOTREACHED();
}

void UpdateBreakTokens(LayoutBox& layout_box) {
  const BlockNode node(&layout_box);
  const size_t fragment_count = layout_box.PhysicalFragmentCount();

  // If this box is a fragmentation context root, we also need to update the
  // break tokens of the fragmentainers, since they aren't associated with a
  // layout object on their own.
  const PhysicalBoxFragment* last_fragmentainer = nullptr;
  unsigned fragmentainer_sequence_number = 0;

  for (size_t index = 0; index < fragment_count; ++index) {
    const unsigned sequence_number = base::checked_cast<unsigned>(index);
    const PhysicalBoxFragment& fragment =
        *layout_box.GetPhysicalFragment(index);
    const BlockBreakToken* break_token = fragment.GetBreakToken();
    if (!IsRepeatedOrLast(fragment)) {
      // It may already have a break token, if there's another fragmentation
      // context inside the repeated root. But we need to update the sequence
      // number, unless we're inside the very first fragment generated for the
      // repeated root.
      if (break_token->SequenceNumber() != sequence_number) {
        break_token = BlockBreakToken::CreateForBreakInRepeatedFragment(
            node, sequence_number, break_token->ConsumedBlockSize(),
            break_token->IsAtBlockEnd());
      }
    } else if (index + 1 < fragment_count) {
      // Unless it's the very last fragment, it needs a break token.
      break_token = BlockBreakToken::CreateRepeated(node, sequence_number);
    } else {
      break_token = nullptr;
    }
    fragment.GetMutableForCloning().SetBreakToken(break_token);

    // That's all we have to do, unless this is a fragmentation context root.
    if (!fragment.IsFragmentationContextRoot()) {
      continue;
    }

    // If this is a fragmentation context root, we also need to update the
    // fragmentainers (which don't have a LayoutBox associated with them).
    for (const PhysicalFragmentLink& child : fragment.Children()) {
      if (!child->IsFragmentainerBox()) {
        continue;
      }
      const auto& fragmentainer = To<PhysicalBoxFragment>(*child.fragment);
      const BlockBreakToken* const fragmentainer_break_token =
          fragmentainer.GetBreakToken();
      if (!IsRepeatedOrLast(fragmentainer)) {
        if (fragmentainer_break_token->SequenceNumber() !=
            fragmentainer_sequence_number) {
          fragmentainer.GetMutableForCloning().SetBreakToken(
              BlockBreakToken::CreateForBreakInRepeatedFragment(
                  node, fragmentainer_sequence_number,
                  fragmentainer_break_token->ConsumedBlockSize(),
                  /*is_at_block_end=*/false));
        }
      } else {
        fragmentainer.GetMutableForCloning().SetBreakToken(
            BlockBreakToken::CreateRepeated(node,
                                            fragmentainer_sequence_number));

        // Since this fragmentainer didn't have a break token, it might be the
        // very last one, but it's not straight-forward to figure out whether
        // this is actually the case. So just keep track of what we're visiting.
        // It's been given a break token for now. If it turns out that this was
        // the last fragmentainer, we'll remove it again further below.
        last_fragmentainer = &fragmentainer;
      }
      ++fragmentainer_sequence_number;
    }
  }

  // The last fragmentainer shouldn't have an outgoing break token, but it got
  // one above.
  if (last_fragmentainer) {
    last_fragmentainer->GetMutableForCloning().SetBreakToken(nullptr);
  }
}

// The result that `fragment` is a shallow copy of.
const LayoutResult& GetClonableLayoutResult(
    const LayoutBox& layout_box,
    const PhysicalBoxFragment& fragment) {
  if (!IsRepeatedOrLast(fragment)) {
    return *layout_box.GetLayoutResult(
        fragment.GetBreakToken()->SequenceNumber());
  }
  // Cloned results may already have been added (so we can't just pick the last
  // one), but the break tokens have not yet been updated. Look for the first
  // result without a break token. Or look for the first result with a repeated
  // break token (unless the repeated break token is the result of an inner
  // fragmentation context), in case we've already been through this. This will
  // actually be the very first result, unless there's a fragmentation context
  // established inside the repeated root.
  for (size_t index = 0; index < layout_box.PhysicalFragmentCount(); ++index) {
    if (IsRepeatedOrLast(*layout_box.GetPhysicalFragment(index))) {
      return *layout_box.GetLayoutResult(index);
    }
  }
  NOTREACHED();
}

}  // namespace

// static
void FragmentRepeater::DeepCloneRepeatableRoot(LayoutBox& repeatable_root) {
  const size_t fragment_count = repeatable_root.PhysicalFragmentCount();
  DCHECK_GE(fragment_count, 1u);
  for (size_t i = 1; i < fragment_count; ++i) {
    FragmentRepeater repeater(/*is_first_clone=*/i == 1,
                              /*is_last_fragment=*/i + 1 == fragment_count);
    repeater.CloneChildFragments(*repeatable_root.GetPhysicalFragment(i));
  }

  // The break tokens for the repeated root itself have already been set
  // correctly during layout (i.e. there's an outgoing repeat-break-token for
  // all fragments but the last). And the code above also takes care of child
  // fragment cloning, and update of any break tokens on CSS box children and
  // their descendants. But if the repeated root establishes a fragmentation
  // context, the child fragmentainers need to update their break tokens as
  // well. This is always carried out after having performed the cloning of all
  // fragments, in order to get the sequence numbers right.
  UpdateBreakTokens(repeatable_root);
}

void FragmentRepeater::CloneChildFragments(
    const PhysicalBoxFragment& cloned_fragment) {
  if (cloned_fragment.HasItems()) {
    // Fragment items have already been cloned, but any atomic inlines were
    // shallowly cloned. Deep-clone them now, if any.
    for (const FragmentItem& cloned_item : cloned_fragment.Items()->Items()) {
      const PhysicalBoxFragment* const child_box_fragment =
          cloned_item.BoxFragment();
      if (!child_box_fragment || child_box_fragment->IsInlineBox()) {
        // We don't need to clone non-atomic inlines.
        continue;
      }
      cloned_item.ReplaceBoxFragment(Repeat(*child_box_fragment));
    }
  }

  // Blink copies the lines too, for painting.
  for (PhysicalFragmentLink& child :
       cloned_fragment.GetMutableForCloning().Children()) {
    const auto* const child_box =
        DynamicTo<PhysicalBoxFragment>(child.fragment.Get());
    if (!child_box) {
      continue;
    }
    if (child_box->IsCSSBox()) {
      child.fragment = &Repeat(*child_box);
    } else {
      const PhysicalBoxFragment* const cloned_fragmentainer =
          PhysicalBoxFragment::Clone(*child_box);
      CloneChildFragments(*cloned_fragmentainer);
      child.fragment = cloned_fragmentainer;
    }
  }
}

const PhysicalBoxFragment& FragmentRepeater::Repeat(
    const PhysicalBoxFragment& fragment) {
  auto& layout_box = To<LayoutBox>(*fragment.GetMutableLayoutObject());
  const LayoutResult* const cloned_result =
      LayoutResult::Clone(GetClonableLayoutResult(layout_box, fragment));
  const auto& cloned_fragment =
      To<PhysicalBoxFragment>(cloned_result->GetPhysicalFragment());

  if (is_first_clone_ && cloned_fragment.IsFirstForNode()) {
    // We're (re-)inserting cloned results, and we're at the first clone. Remove
    // the old results first.
    RemoveClonedResults(layout_box);
  }

  CloneChildFragments(cloned_fragment);

  // The first-for-node bit has also been cloned. But we're obviously not the
  // first anymore if we're repeated.
  cloned_fragment.GetMutableForCloning().ClearIsFirstForNode();

  layout_box.AppendLayoutResult(cloned_result);
  if (is_last_fragment_ && IsRepeatedOrLast(cloned_fragment)) {
    // We've reached the end. We can finally add missing break tokens, and
    // update cloned sequence numbers.
    UpdateBreakTokens(layout_box);
    layout_box.ClearNeedsLayout();
    layout_box.FinalizeLayoutResults();
  }
  return cloned_fragment;
}

}  // namespace mitto
