// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/layout_flexible_box.h"

#include <utility>

#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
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

// Whether the drop-down `select` takes its children as a box of
// `appearance: base-select` does, as the factory makes its box.
bool SupportsBaseAppearance(const HTMLSelectElement& select,
                            const ComputedStyle& style) {
  return style.EffectiveAppearance() == AppearanceValue::kBaseSelect &&
         !(select.UsesMenuList() && select.IsMultiple());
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

bool LayoutFlexibleBox::HasPartsWithoutBoxes() const {
  const Node* const node = GetNode();
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  if (element.HasHTMLTagName(u"input")) {
    const InputType::Type type =
        static_cast<const HTMLInputElement&>(element).GetInputType().type();
    if (type != InputType::Type::kCheckbox && type != InputType::Type::kRadio) {
      return true;
    }
    // Chrome sizes it by the theme's part, as
    // LayoutBox::DefaultIntrinsicContentInlineSize() gives it.
    const AppearanceValue appearance = Style().EffectiveAppearance();
    return appearance == AppearanceValue::kCheckbox ||
           appearance == AppearanceValue::kRadio;
  }
  if (element.HasHTMLTagName(u"select")) {
    // A list box has only a slot for its options, as Blink's
    // ListBoxSelectType::CreateShadowSubtree() makes it.
    return static_cast<const HTMLSelectElement&>(element).UsesMenuList();
  }
  return element.HasHTMLTagName(u"meter") ||
         element.HasHTMLTagName(u"progress") ||
         element.HasHTMLTagName(u"details") ||
         element.HasHTMLTagName(u"marquee") ||
         element.HasHTMLTagName(u"option") ||
         element.HasHTMLTagName(u"optgroup");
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
    const ComputedStyle* const select_style = select.GetComputedStyle();
    if (select.UsesMenuList() &&
        (!select_style || !SupportsBaseAppearance(select, *select_style))) {
      // Blink lets only the select's inner element, which shows the label of
      // the selected option, have a box, so that the options and the other
      // children are hidden while they still have a style. The select here
      // has no inner element yet, so none of its children has a box.
      return false;
    }
  }
  return LayoutBlock::IsChildAllowed(child, style);
}

}  // namespace mitto
