// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/list_marker.h"

#include <memory>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource_style_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/list/layout_list_marker_image.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_image.h"

namespace mitto::list_marker {

namespace {

// ListMarker::MarkerText().
std::u16string TextOf(const ListStyleTypeData& type,
                      int value,
                      const CounterStyleMap& counter_styles) {
  if (type.IsString()) {
    return type.GetStringValue();
  }
  if (type.IsSymbols()) {
    return CounterStyle::CreateAnonymous(type.GetSymbols())
        ->GenerateRepresentationWithPrefixAndSuffix(value);
  }
  // GetListStyleCategory(): a symbol is the same for every number.
  const CounterStyle& counter_style =
      counter_styles.Find(type.GetCounterStyleName());
  return counter_style.GenerateRepresentationWithPrefixAndSuffix(
      counter_style.Symbol() != SymbolMarker::kNone ? 0 : value);
}

LayoutUnit DisclosureSymbolSize(const ComputedStyle& style) {
  return LayoutUnit(style.GetFontDescription().specified_size *
                    style.EffectiveZoom() * 0.66);
}

// FontMetrics::Ascent().
int AscentOf(const ComputedStyle& style) {
  return style.GetFont()
      ->GetFont()
      .PrimaryFont()
      .metrics()
      .GetFontHeight()
      .ascent.ToInt();
}

// Has `marker` show `image`. One that shows it already keeps its box.
void UpdateImage(LayoutObject& marker, const StyleImage& image) {
  LayoutObject* const child = marker.SlowFirstChild();
  if (const auto* const shown = DynamicTo<LayoutImage>(child);
      shown &&
      static_cast<const LayoutImageResourceStyleImage*>(shown->ImageResource())
              ->GetStyleImage() == image) {
    return;
  }
  if (child) {
    child->Destroy();
  }
  auto* const layout_image =
      bindings::MakeGarbageCollected<LayoutListMarkerImage>(
          marker.GetDocument());
  layout_image->SetStyle(
      CreateAnonymousStyle(marker.Style(), EDisplay::kInline));
  layout_image->SetImageResource(
      bindings::MakeGarbageCollected<LayoutImageResourceStyleImage>(
          base::WrapRefCounted(&image)));
  layout_image->SetIsGeneratedContent();
  marker.AddChild(layout_image);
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

bool GeneratesImage(const ComputedStyle& list_item_style, Document& document) {
  const StyleImage* const image = list_item_style.ListStyleImage();
  return image && !HasStyleImageFailed(*image, document);
}

void UpdateContent(LayoutObject& marker,
                   int value,
                   const CounterStyleMap& counter_styles) {
  DCHECK(marker.IsListMarker());
  const bool has_content = marker.Style().Content();
  const ComputedStyle& list_item_style = ListItemOf(marker).Style();
  const ListStyleTypeData* const type = list_item_style.ListStyleType();
  if (has_content) {
    return;
  }
  if (GeneratesImage(list_item_style, marker.GetDocument())) {
    UpdateImage(marker, *list_item_style.ListStyleImage());
    return;
  }
  // An image that failed stays there without a size if there is no text for it.
  if (!type) {
    return;
  }
  std::u16string text = TextOf(*type, value, counter_styles);
  const SymbolMarker symbol =
      type->IsCounterStyle()
          ? counter_styles.Find(type->GetCounterStyleName()).Symbol()
          : SymbolMarker::kNone;
  // There should be at most one child.
  if (LayoutObject* const child = marker.SlowFirstChild()) {
    if (auto* const layout_text = DynamicTo<LayoutText>(child)) {
      layout_text->SetText(std::move(text));
      layout_text->SetSymbol(symbol);
      return;
    }
    child->Destroy();
  }
  LayoutText* const layout_text = LayoutText::CreateAnonymous(
      marker.GetDocument(), base::WrapRefCounted(&marker.Style()),
      std::move(text));
  layout_text->SetSymbol(symbol);
  marker.AddChild(layout_text);
}

LayoutUnit WidthOfSymbol(const ComputedStyle& style, SymbolMarker symbol) {
  DCHECK_NE(symbol, SymbolMarker::kNone);
  if (style.GetFontDescription().specified_size == 0) [[unlikely]] {
    // See http://crbug.com/1228157
    return LayoutUnit();
  }
  return symbol == SymbolMarker::kDisclosure
             ? DisclosureSymbolSize(style)
             : LayoutUnit((AscentOf(style) * 2 / 3 + 1) / 2 + 2);
}

LayoutUnit InlineOffsetOutside(const LayoutObject& marker,
                               LayoutUnit marker_inline_size) {
  // InlineMarginsForOutside(). The end margin only takes back the rest, so that
  // the marker takes no room.
  const ComputedStyle& style = marker.Style();
  if (style.Content()) {
    // Even if a counter of its own starts it with a symbol.
    return -marker_inline_size;
  }
  if (GeneratesImage(ListItemOf(marker).Style(), marker.GetDocument())) {
    return -marker_inline_size - kMarkerPadding;
  }
  const auto* const text = DynamicTo<LayoutText>(marker.SlowFirstChild());
  if (!text || text->Symbol() == SymbolMarker::kNone) {
    return -marker_inline_size;
  }
  const LayoutUnit offset = text->Symbol() == SymbolMarker::kDisclosure
                                ? DisclosureSymbolSize(style)
                                : LayoutUnit(AscentOf(style) * 2 / 3);
  return -offset - kMarkerPadding - 1;
}

}  // namespace mitto::list_marker
