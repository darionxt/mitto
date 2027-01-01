// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/fragment_items.h"

#include <map>
#include <utility>

#include "base/check.h"
#include "base/memory/raw_ptr.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/physical_box_fragment.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

FragmentItems::FragmentItems(FragmentItemsBuilder* builder)
    : text_content_(std::move(builder->text_content_)),
      first_line_text_content_(std::move(builder->first_line_text_content_)) {
  items_.reserve(builder->items_.size());
  for (FragmentItemsBuilder::ItemWithOffset& item : builder->items_) {
    items_.push_back(std::move(item.item));
  }
}

FragmentItems::FragmentItems(const FragmentItems&) = default;

FragmentItems::~FragmentItems() = default;

// static
bool FragmentItems::IsSubSpan(const Span& span) const {
  const Span items = Items();
  return span.empty() || (span.data() >= items.data() && !items.empty() &&
                          &span.back() <= &items.back());
}

void FragmentItems::FinalizeAfterLayout(const LayoutBox& container) {
  // The last item of each object so far. Nothing allocates on the heap while
  // the map lives, and the items do not move.
  struct LastItem {
    CPPGC_PLUGIN_IGNORE("The fragments of |container| hold the items.")
    raw_ptr<const FragmentItem> item;
    uint32_t fragment_id;
    uint32_t total_item_index;
  };
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::map<const LayoutObject*, LastItem> last_items;

  uint32_t total_item_index = 0;
  uint32_t line_fragment_id = FragmentItem::kInitialLineFragmentId;
  for (size_t i = 0; i < container.PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *container.GetPhysicalFragment(i);
    const FragmentItems* fragment_items = fragment.Items();
    if (!fragment_items) [[unlikely]] {
      continue;
    }

    fragment_items->size_of_earlier_fragments_ = total_item_index;
    for (const FragmentItem& item : fragment_items->Items()) {
      ++total_item_index;
      if (item.Type() == FragmentItem::kLine) {
        DCHECK_EQ(item.DeltaToNextForSameLayoutObject(), 0u);
        item.SetFragmentId(line_fragment_id++);
        continue;
      }
      LayoutObject* const layout_object = item.GetMutableLayoutObject();
      DCHECK(!layout_object->IsOutOfFlowPositioned());
      DCHECK(layout_object->IsInInlineFormattingContext());

      item.SetDeltaToNextForSameLayoutObject(0);
      const bool use_break_token =
          layout_object->IsFloating() || !layout_object->IsInline();
      if (use_break_token) [[unlikely]] {
        // Fragments that aren't really on a line, such as floats, will have
        // block break tokens if they continue in a subsequent fragmentainer, so
        // just check that. Floats in particular will continue as regular box
        // fragment children in subsequent fragmentainers, i.e. they will not
        // be fragment items (even if we're in an inline formatting context).
        // So we're not going to find the last fragment by just looking for
        // items.
        DCHECK(item.BoxFragment() && !item.BoxFragment()->IsInlineBox());
        item.SetIsLastForNode(!item.BoxFragment()->GetBreakToken());
      } else {
        DCHECK(layout_object->IsInline());
        // This will be updated later if following fragments are found.
        item.SetIsLastForNode(true);
      }

      // If this is the first fragment, associate with |layout_object|.
      const auto [last_item_entry, is_first] = last_items.try_emplace(
          layout_object, LastItem{&item, /*fragment_id=*/0, total_item_index});
      if (is_first) {
        item.SetFragmentId(0);
        layout_object->SetFirstInlineFragmentItemIndex(total_item_index);
        continue;
      }

      // Update the last item for |layout_object|.
      LastItem& last = last_item_entry->second;
      const FragmentItem* last_item = last.item;
      DCHECK_EQ(last_item->DeltaToNextForSameLayoutObject(), 0u);
      const uint32_t last_index = last.total_item_index;
      DCHECK_GT(last_index, 0u);
      DCHECK_LT(last_index, total_item_index);
      last_item->SetDeltaToNextForSameLayoutObject(total_item_index -
                                                   last_index);
      // Because we found a following fragment, reset |IsLastForNode| for the
      // last item except:
      // a. |IsLastForNode| is computed from break token. The last item already
      //    has the correct value.
      // b. Ellipses for atomic inlines. |IsLastForNode| of the last box item
      //    should be set to ease handling of this edge case.
      if (!use_break_token && !(layout_object->IsBox() && item.IsEllipsis())) {
        last_item->SetIsLastForNode(false);
      }

      // Update this item.
      item.SetFragmentId(++last.fragment_id);
      last.item = &item;
      last.total_item_index = total_item_index;
    }
  }
}

// static
void FragmentItems::ClearAssociatedFragments(LayoutObject* container) {
  // Clear by traversing |LayoutObject| tree rather than |FragmentItem|
  // because a) we don't need to modify |FragmentItem|, and in general the
  // number of |LayoutObject| is less than the number of |FragmentItem|.
  for (LayoutObject* child = container->SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (!child->IsInInlineFormattingContext() || child->IsOutOfFlowPositioned())
        [[unlikely]] {
      continue;
    }
    child->ClearFirstInlineFragmentItemIndex();

    // Children of |LayoutInline| are part of this inline formatting context,
    // but children of other |LayoutObject| (e.g., floats, oof, inline-blocks)
    // are not.
    if (child->IsLayoutInline()) {
      ClearAssociatedFragments(child);
    }
  }
}

void FragmentItems::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(items_);
}

}  // namespace mitto
