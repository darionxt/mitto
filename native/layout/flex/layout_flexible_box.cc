// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/layout_flexible_box.h"

#include <utility>

#include "mitto/dom/element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

LayoutFlexibleBox::LayoutFlexibleBox(Node* node) : LayoutBlock(node) {
  AddType(kFlexibleBox);
}

namespace {

LogicalToPhysical<bool> GetOverflowConverter(const ComputedStyle& style) {
  const bool is_wrap_reverse = style.ResolvedIsFlexWrapReverse();
  const bool is_direction_reverse = style.ResolvedIsReverseFlexDirection();

  bool inline_start = false;
  bool inline_end = true;
  bool block_start = false;
  bool block_end = true;

  if (style.ResolvedIsColumnFlexDirection()) {
    if (is_direction_reverse) {
      std::swap(block_start, block_end);
    }
    if (is_wrap_reverse) {
      std::swap(inline_start, inline_end);
    }
  } else {
    if (is_direction_reverse) {
      std::swap(inline_start, inline_end);
    }
    if (is_wrap_reverse) {
      std::swap(block_start, block_end);
    }
  }

  return LogicalToPhysical(style.GetWritingDirection(), inline_start,
                           inline_end, block_start, block_end);
}

}  // namespace

bool LayoutFlexibleBox::HasTopOverflow() const {
  return GetOverflowConverter(Style()).Top();
}

bool LayoutFlexibleBox::HasLeftOverflow() const {
  return GetOverflowConverter(Style()).Left();
}

const char* LayoutFlexibleBox::GetName() const {
  return "LayoutFlexibleBox";
}

bool LayoutFlexibleBox::IsChildAllowed(LayoutObject* child,
                                       const ComputedStyle& style) const {
  const Node* const node = GetNode();
  if (node && node->IsElementNode() &&
      static_cast<const Element*>(node)->HasHTMLTagName(u"select"))
      [[unlikely]] {
    const auto& select = static_cast<const HTMLSelectElement&>(*node);
    // `style` has the wrong appearance value. `select.GetComputedStyle()` is
    // up to date.
    if (select.UsesMenuList() && !select.IsAppearanceBase()) {
      // For a size=1 appearance:auto <select>, we only render the active option
      // label through the InnerElement. We do not allow adding layout objects
      // for options, optgroups, or any other child nodes in order to hide them
      // while still allowing them to have a ComputedStyle.
      return child->GetNode() && child->GetNode() == select.InnerElement();
    }
  }
  return LayoutBlock::IsChildAllowed(child, style);
}

}  // namespace mitto
