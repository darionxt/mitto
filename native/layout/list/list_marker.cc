// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/list_marker.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/list/layout_outside_list_marker.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/list_style_type_data.h"

namespace mitto::list_marker {

namespace {

// 'list-style-image' markers have a 7px margin, as Chrome on Macs had first.
constexpr int kImageMargin = 7;

// ListMarker::MarkerText(), or nullopt for a marker that is no text.
std::optional<std::u16string> TextOf(const ComputedStyle& list_item_style,
                                     int value,
                                     const CounterStyleMap& counter_styles) {
  const ListStyleTypeData* const type = list_item_style.ListStyleType();
  if (!type || list_item_style.ListStyleImage()) {
    return std::nullopt;
  }
  if (type->IsString()) {
    return type->GetStringValue();
  }
  if (type->IsSymbols()) {
    return CounterStyle::CreateAnonymous(type->GetSymbols())
        ->GenerateRepresentationWithPrefixAndSuffix(value);
  }
  // GetListStyleCategory(): a symbol is the same for every number.
  const CounterStyle& counter_style =
      counter_styles.Find(type->GetCounterStyleName());
  return counter_style.GenerateRepresentationWithPrefixAndSuffix(
      counter_style.RendersAsSymbolMarker() ? 0 : value);
}

// GetListStyleCategory(): whether the marker is an image or a symbol, which
// Blink gives a size of its own.
bool IsImageOrSymbol(const ComputedStyle& list_item_style,
                     const CounterStyleMap& counter_styles) {
  if (list_item_style.ListStyleImage()) {
    return true;
  }
  const ListStyleTypeData* const type = list_item_style.ListStyleType();
  return type && type->IsCounterStyle() &&
         counter_styles.Find(type->GetCounterStyleName())
             .RendersAsSymbolMarker();
}

}  // namespace

LayoutObject* MarkerOf(const LayoutObject& list_item) {
  const Element* const element = list_item.GetElement();
  const PseudoElement* const marker =
      element ? element->GetPseudoElement(kPseudoIdMarker) : nullptr;
  return marker ? marker->GetLayoutObject() : nullptr;
}

LayoutObject& ListItemOf(const LayoutObject& marker) {
  LayoutObject* const list_item =
      layout_tree_builder_traversal::ParentElement(*marker.GetElement())
          ->GetLayoutObject();
  CHECK(list_item);
  DCHECK(list_item->IsListItem());
  return *list_item;
}

void UpdateText(LayoutObject& marker,
                int value,
                const CounterStyleMap& counter_styles) {
  DCHECK(marker.IsListMarker());
  const bool has_content = marker.Style().Content();
  if (auto* const outside = DynamicTo<LayoutOutsideListMarker>(marker)) {
    outside->SetHasStandInSize(
        !has_content &&
        IsImageOrSymbol(ListItemOf(marker).Style(), counter_styles));
  }
  if (has_content) {
    return;
  }
  // There should be at most one child.
  LayoutObject* const child = marker.SlowFirstChild();
  std::optional<std::u16string> text =
      TextOf(ListItemOf(marker).Style(), value, counter_styles);
  if (!text) {
    if (child) {
      child->Destroy();
    }
    return;
  }
  if (child) {
    To<LayoutText>(child)->SetText(*std::move(text));
    return;
  }
  marker.AddChild(LayoutText::CreateAnonymous(
      marker.GetDocument(), base::WrapRefCounted(&marker.Style()),
      *std::move(text)));
}

LayoutUnit InlineOffsetOutside(const ComputedStyle& marker_style,
                               const ComputedStyle& list_item_style,
                               LayoutUnit marker_inline_size) {
  // InlineMarginsForOutside(). The end margin only takes back the rest, so that
  // the marker takes no room. Blink places a symbol by the ascent of the font.
  if (!marker_style.Content() && list_item_style.ListStyleImage()) {
    return -marker_inline_size - kImageMargin;
  }
  return -marker_inline_size;
}

}  // namespace mitto::list_marker
