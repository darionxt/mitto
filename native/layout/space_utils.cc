// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/space_utils.h"

#include <algorithm>

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/bfc_offset.h"

namespace mitto {

namespace {

const Element* ElementOf(const BlockNode& node) {
  Node* dom_node = node.GetDOMNode();
  return dom_node && dom_node->IsElementNode() ? static_cast<Element*>(dom_node)
                                               : nullptr;
}

bool IsFormControl(const Element& element) {
  return element.HasHTMLTagName(u"button") ||
         element.HasHTMLTagName(u"input") ||
         element.HasHTMLTagName(u"select") ||
         element.HasHTMLTagName(u"textarea");
}

}  // namespace

bool AdjustToClearance(LayoutUnit clearance_offset, BfcOffset* offset) {
  DCHECK(offset);
  if (clearance_offset > offset->block_offset) {
    offset->block_offset = clearance_offset;
    return true;
  }

  return false;
}

void SetOrthogonalFallbackInlineSize(const ComputedStyle& parent_style,
                                     const LayoutInputNode child,
                                     ConstraintSpaceBuilder* builder) {
  DCHECK(!IsParallelWritingMode(parent_style.GetWritingMode(),
                                child.Style().GetWritingMode()));

  PhysicalSize orthogonal_children_containing_block_size =
      child.InitialContainingBlockSize();

  LayoutUnit fallback_size =
      parent_style.IsHorizontalWritingMode()
          ? orthogonal_children_containing_block_size.height
          : orthogonal_children_containing_block_size.width;

  LayoutUnit size(LayoutUnit::Max());
  if (parent_style.LogicalHeight().IsFixed()) {
    // Note that during layout, fixed size will already be taken care of (and
    // set in the constraint space), but when calculating intrinsic sizes of
    // orthogonal children, that won't be the case.
    size = LayoutUnit(parent_style.LogicalHeight().Pixels());
  }
  if (parent_style.LogicalMaxHeight().IsFixed()) {
    size = std::min(size, LayoutUnit(parent_style.LogicalMaxHeight().Pixels()));
  }
  if (parent_style.LogicalMinHeight().IsFixed()) {
    size = std::max(size, LayoutUnit(parent_style.LogicalMinHeight().Pixels()));
  }
  // Calculate the content-box size.
  if (parent_style.BoxSizing() == EBoxSizing::kBorderBox) {
    // We're unable to resolve percentages at this point, so make sure we're
    // only dealing with fixed-size values.
    const PhysicalToLogical<const Length&> padding =
        parent_style.LogicalPaddings();
    if (!padding.BlockStart().IsFixed() || !padding.BlockEnd().IsFixed()) {
      builder->SetOrthogonalFallbackInlineSize(fallback_size);
      return;
    }

    const PhysicalToLogical<int> borders = parent_style.LogicalBorderWidths();
    LayoutUnit border_padding(borders.BlockStart() + borders.BlockEnd() +
                              padding.BlockStart().Pixels() +
                              padding.BlockEnd().Pixels());

    size -= border_padding;
    size = size.ClampNegativeToZero();
  }

  fallback_size = std::min(fallback_size, size);
  builder->SetOrthogonalFallbackInlineSize(fallback_size);
}

bool ShouldBlockContainerChildStretchAutoInlineSize(const BlockNode& child) {
  if (child.IsReplaced()) {
    return false;
  }
  if (child.IsTable()) {
    return false;
  }
  const Element* element = ElementOf(child);
  if (element && IsFormControl(*element)) {
    // Base appearance elements shouldn't have any special layout behavior
    // applied to them.
    return element->HasHTMLTagName(u"select") &&
           static_cast<const HTMLSelectElement*>(element)
               ->SupportsBaseAppearance(child.Style().EffectiveAppearance());
  }
  return true;
}

}  // namespace mitto
