// Copyright 2019 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_box_utils.h"

#include <stddef.h>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// An out-of-flow positioned box in a column, and where it is in the root
// fragmentation context.
struct OutOfFlowDescendant {
  CPPGC_DISALLOW_NEW();

  void UpdateLocation() const {
    // Need to locate the containing block manually here. OOF fragments in a
    // fragmentation context are direct children of the enclosing fragmentainer,
    // not the actual containing block.
    const LayoutBox* const actual_containing_block = box->ContainingBlock();
    const PhysicalBoxFragment& first_container_fragment =
        *actual_containing_block->GetPhysicalFragment(0);
    box->SetLocation(
        offset_from_root_fragmentation_context -
        first_container_fragment.OffsetFromRootFragmentationContext());
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(box); }

  cppgc::Member<LayoutBox> box;
  PhysicalOffset offset_from_root_fragmentation_context;
};

using OutOfFlowDescendants = HeapValueVector<OutOfFlowDescendant>;

void SetChildLocation(const PhysicalBoxFragment& parent_node_fragment,
                      const PhysicalBoxFragment& child_fragment,
                      PhysicalOffset child_fragment_offset,
                      const PhysicalBoxFragment* parent_fragmentainer,
                      PhysicalOffset parent_fragmentainer_offset,
                      OutOfFlowDescendants* oof_descendants) {
  if (!child_fragment.IsFirstForNode()) {
    return;
  }

  // An inline box has none.
  LayoutBox* const child_layout_box =
      DynamicTo<LayoutBox>(child_fragment.GetMutableLayoutObject());
  if (!child_layout_box) {
    return;
  }

  if (parent_fragmentainer && child_fragment.IsOutOfFlowPositioned()) {
    // The containing block of an out-of-flow positioned element may be an
    // in-flow one in a subsequent fragmentainer. We therefore need to handle
    // all in-flow elements in the fragmentation context before we can calculate
    // the offset of an OOF relatively to its actual containing block. Store the
    // offset relatively to the root fragmentation context for now, and get back
    // to resolving it properly later.
    oof_descendants->push_back(
        {child_layout_box,
         parent_fragmentainer->OffsetFromRootFragmentationContext() +
             child_fragment_offset});
    return;
  }

  // The offset will be relative to the first fragment of the containing
  // LayoutBox. A fragmentainer doesn't create a LayoutBox, so its offset must
  // be included when the parent node is a fragmentation context root (e.g. a
  // multicol container) and the child is a direct CSS box child.
  PhysicalOffset offset = parent_fragmentainer_offset + child_fragment_offset;

  if (!parent_node_fragment.IsFirstForNode()) {
    // Add the distance between the first container fragment for the node, and
    // this container fragment.
    if (const auto* const parent_box =
            DynamicTo<LayoutBox>(parent_node_fragment.GetLayoutObject())) {
      offset += parent_node_fragment.OffsetFromRootFragmentationContext() -
                parent_box->GetPhysicalFragment(0)
                    ->OffsetFromRootFragmentationContext();
    }
  }

  child_layout_box->SetLocation(offset);
}

void UpdateBoxChildLocations(const PhysicalBoxFragment& parent_fragment,
                             OutOfFlowDescendants* oof_descendants) {
  // First walk the inline formatting context, if any.
  if (const FragmentItems* const items = parent_fragment.Items()) {
    for (const FragmentItem& item : items->Items()) {
      if (const PhysicalBoxFragment* const child_box_fragment =
              item.BoxFragment()) {
        SetChildLocation(parent_fragment, *child_box_fragment,
                         item.OffsetInContainerFragment(),
                         /*parent_fragmentainer=*/nullptr,
                         /*parent_fragmentainer_offset=*/PhysicalOffset(),
                         oof_descendants);
      }
    }
  }

  // Then walk child box fragments.
  for (const PhysicalFragmentLink& child : parent_fragment.Children()) {
    // Skip any line-boxes we have as children. This is handled when walking
    // the fragment items (see above).
    const auto* const child_box_fragment =
        DynamicTo<PhysicalBoxFragment>(child.fragment.Get());
    if (!child_box_fragment) {
      continue;
    }

    if (child_box_fragment->IsColumnBox()) {
      // This is a column (fragmentainer). Walk actual child nodes (inside the
      // fragmentainer).
      for (const PhysicalFragmentLink& grandchild :
           child_box_fragment->Children()) {
        SetChildLocation(
            parent_fragment, To<PhysicalBoxFragment>(*grandchild.fragment),
            grandchild.offset, /*parent_fragmentainer=*/child_box_fragment,
            /*parent_fragmentainer_offset=*/child.offset, oof_descendants);
      }
    } else {
      DCHECK(!child_box_fragment->IsFragmentainerBox());
      SetChildLocation(parent_fragment, *child_box_fragment, child.offset,
                       /*parent_fragmentainer=*/nullptr,
                       /*parent_fragmentainer_offset=*/PhysicalOffset(),
                       oof_descendants);
    }
  }
}

// `fragmentainer` is the innermost column that holds the fragment, or null in a
// spanner of the root. `oof_descendants` is null in a box that stays whole and
// is repeated, whose descendants have their locations, but no place yet.
void UpdateFragmentedDescendants(const PhysicalBoxFragment& fragment,
                                 PhysicalOffset accumulated_offset,
                                 const PhysicalBoxFragment* fragmentainer,
                                 OutOfFlowDescendants* oof_descendants);

void UpdateFragmentedDescendant(const PhysicalBoxFragment& fragment,
                                PhysicalOffset accumulated_offset,
                                const PhysicalBoxFragment* fragmentainer,
                                OutOfFlowDescendants* oof_descendants) {
  const auto* const box = DynamicTo<LayoutBox>(fragment.GetLayoutObject());
  const bool is_in_whole_box = !oof_descendants || fragment.IsMonolithic();
  fragment.SetPlaceInFragmentationContext(accumulated_offset, fragmentainer,
                                          is_in_whole_box);

  if (is_in_whole_box) {
    // Only nodes that are potentially fragmented need to go through this, and
    // those of a table section that is repeated.
    if (oof_descendants && (!box || box->PhysicalFragmentCount() == 1)) {
      return;
    }
    oof_descendants = nullptr;
  }

  if (box && box->ChildLayoutBlockedByDisplayLock()) {
    return;
  }

  UpdateFragmentedDescendants(
      fragment, accumulated_offset,
      fragment.IsFragmentainerBox() ? &fragment : fragmentainer,
      oof_descendants);

  // Update the location for children, unless the parent is a fragmentainer.
  // We want locations to be relative to the containing LayoutBox, and a
  // fragmentainer doesn't create a LayoutBox. Its offset will still be taken
  // into account, though. This will be updated when handling the parent of
  // the fragmentainer (i.e. the fragmentation context root).
  if (oof_descendants && !fragment.IsFragmentainerBox()) {
    UpdateBoxChildLocations(fragment, oof_descendants);
  }
}

// Visits every box fragment in `fragment`, depth-first, those in its inline
// formatting context too.
void UpdateFragmentedDescendants(const PhysicalBoxFragment& fragment,
                                 PhysicalOffset accumulated_offset,
                                 const PhysicalBoxFragment* fragmentainer,
                                 OutOfFlowDescendants* oof_descendants) {
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    if (const auto* const child_box_fragment =
            DynamicTo<PhysicalBoxFragment>(child.fragment.Get())) {
      UpdateFragmentedDescendant(*child_box_fragment,
                                 accumulated_offset + child.offset,
                                 fragmentainer, oof_descendants);
    }
  }

  if (const FragmentItems* const items = fragment.Items()) {
    // What is in an inline box follows it in the list.
    for (const FragmentItem& item : items->Items()) {
      if (const PhysicalBoxFragment* const child_box_fragment =
              item.BoxFragment()) {
        UpdateFragmentedDescendant(
            *child_box_fragment,
            accumulated_offset + item.OffsetInContainerFragment(),
            fragmentainer, oof_descendants);
      }
    }
  }
}

}  // namespace

LayoutUnit BoxInlineSize(const LayoutBox& box) {
  DCHECK_GT(box.PhysicalFragmentCount(), 0u);

  // The fragments may differ in it, for which Blink has nothing either.
  return ToLogicalSize(box.GetPhysicalFragment(0)->Size(),
                       box.Style().GetWritingMode())
      .inline_size;
}

LayoutUnit BoxTotalBlockSize(const LayoutBox& box) {
  size_t num_fragments = box.PhysicalFragmentCount();
  DCHECK_GT(num_fragments, 0u);

  // Calculate the total block size by looking at the last two block fragments
  // with a non-zero block-size.
  LayoutUnit total_block_size;
  while (num_fragments > 0) {
    const LayoutUnit block_size =
        ToLogicalSize(box.GetPhysicalFragment(num_fragments - 1)->Size(),
                      box.Style().GetWritingMode())
            .block_size;
    if (block_size > LayoutUnit()) {
      total_block_size += block_size;
      break;
    }
    num_fragments--;
  }

  if (num_fragments > 1) {
    total_block_size += box.GetPhysicalFragment(num_fragments - 2)
                            ->GetBreakToken()
                            ->ConsumedBlockSize();
  }
  return total_block_size;
}

void UpdateChildLayoutBoxLocations(const PhysicalBoxFragment& fragment) {
  // The children of a locked box keep what its last layout gave them.
  if (To<LayoutBox>(fragment.GetLayoutObject())
          ->ChildLayoutBlockedByDisplayLock()) {
    return;
  }

  // We should only be here for nodes that don't participate in a fragmentation
  // context.
  DCHECK(fragment.IsOnlyForNode());

  if (!fragment.IsFragmentationContextRoot()) {
    UpdateBoxChildLocations(fragment, /*oof_descendants=*/nullptr);
    return;
  }

  // This is a multicol container that does not participate in an outer
  // fragmentation context. Everything inside has been laid out, and we can
  // finally update the locations for all parts of the entire subtree that
  // participate in this fragmentation context. Update the location for all
  // in-flow descendants. Collect any out-of-flow positioned descendants for
  // later.
  OutOfFlowDescendants oof_descendants;
  UpdateFragmentedDescendants(fragment, PhysicalOffset(),
                              /*fragmentainer=*/nullptr, &oof_descendants);

  // Update for the root fragment. Collect any out-of-flow positioned children
  // there as well.
  UpdateBoxChildLocations(fragment, &oof_descendants);

  // Finally, walk through all the OOFs collected, and update their location.
  for (const OutOfFlowDescendant& descendant : oof_descendants) {
    descendant.UpdateLocation();
  }
}

}  // namespace mitto
