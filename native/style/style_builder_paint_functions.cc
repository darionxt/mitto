// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// The functions of style_builder_functions.h for backgrounds, images, filters,
// transforms, generated content and SVG's paint.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_counter_content_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_builder_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/content_data.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/length.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_builder_paint_converter.h"
#include "mitto/style/style_image.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto::style_builder_functions {

namespace {

using style_builder_converter::ConvertElementReference;
using style_builder_converter::ConvertFilterOperations;
using style_builder_converter::ConvertKeyword;
using style_builder_converter::ConvertLength;
using style_builder_converter::ConvertSVGPaint;

// The parent's length, for the zoom of this style.
Length InheritedLength(StyleResolverState& state, const Length& length) {
  const float parent_zoom = state.parent_style().EffectiveZoom();
  if (parent_zoom == state.builder().EffectiveZoom()) {
    return length;
  }
  return ConvertLength(state, *CssValueOfLength(length, parent_zoom));
}

void SetBackgroundLayer(StyleResolverState& state,
                        FillLayer::Property property,
                        const CssValue& value) {
  FillLayers layers = state.builder().BackgroundLayers();
  layers.SetValue(property, state, value);
  state.builder().SetBackgroundLayers(std::move(layers));
}

ContentData::Item ConvertContentItem(StyleResolverState& state,
                                     const CssValue& item) {
  if (const auto* const string = DynamicTo<CssStringValue>(&item)) {
    return string->Value();
  }
  if (const auto* const quote = DynamicTo<CssIdentifierValue>(&item)) {
    return quote->value_id();
  }
  if (const auto* const counter = DynamicTo<CssCounterContentValue>(&item)) {
    return base::WrapRefCounted(counter);
  }
  return StyleImage::Create(state, item);
}

// A text that follows another becomes a part of it.
ContentData::Items ConvertContentItems(StyleResolverState& state,
                                       const CssValueList& list,
                                       bool joins_text) {
  ContentData::Items items;
  for (const scoped_refptr<const CssValue>& value : list) {
    ContentData::Item item = ConvertContentItem(state, *value);
    const auto* const text = std::get_if<std::u16string>(&item);
    auto* const last_text =
        items.empty() ? nullptr : std::get_if<std::u16string>(&items.back());
    if (joins_text && text && last_text) {
      *last_text += *text;
    } else {
      items.push_back(std::move(item));
    }
  }
  return items;
}

}  // namespace

void ApplyValueBackdropFilter(StyleResolverState& state,
                              const CssValue& value) {
  state.builder().SetBackdropFilter(ConvertFilterOperations(state, value));
}

void ApplyValueBackgroundClip(StyleResolverState& state,
                              const CssValue& value) {
  SetBackgroundLayer(state, FillLayer::Property::kClip, value);
}

void ApplyValueBorderImageSource(StyleResolverState& state,
                                 const CssValue& value) {
  state.builder().SetBorderImageSource(StyleImage::Create(state, value));
}

void ApplyInitialContent(StyleResolverState& state) {
  state.builder().SetContent(nullptr);
}

void ApplyInheritContent(StyleResolverState& state) {
  // CSS 2 has no inherited content, and Blink has none yet.
}

void ApplyValueContent(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    builder.SetContent(keyword->value_id() == CssValueId::kNone
                           ? base::MakeRefCounted<ContentData>()
                           : nullptr);
    return;
  }
  const auto& lists = To<CssValueList>(value);
  ContentData::Items items = ConvertContentItems(
      state, To<CssValueList>(lists.Item(0)), /*joins_text=*/true);
  ContentData::Items alt_items;
  if (lists.size() > 1) {
    alt_items = ConvertContentItems(state, To<CssValueList>(lists.Item(1)),
                                    /*joins_text=*/false);
  }
  builder.SetContent(base::MakeRefCounted<ContentData>(std::move(items),
                                                       std::move(alt_items)));
}

void ApplyInitialCursor(StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  builder.SetCursors(nullptr);
  builder.ResetCursor();
}

void ApplyInheritCursor(StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& parent = state.parent_style();
  builder.SetCursor(parent.Cursor());
  builder.SetCursors(base::WrapRefCounted(parent.Cursors()));
}

void ApplyValueCursor(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    builder.SetCursors(nullptr);
    builder.SetCursor(ConvertKeyword<ECursor>(value));
    return;
  }
  ECursor keyword = ECursor::kAuto;
  std::vector<CursorList::Cursor> cursors;
  for (const scoped_refptr<const CssValue>& item : *list) {
    if (const auto* const image = DynamicTo<CssCursorImageValue>(item.get())) {
      cursors.emplace_back(StyleImage::Create(state, image->Image()),
                           image->hot_spot());
    } else {
      keyword = ConvertKeyword<ECursor>(*item);
    }
  }
  builder.SetCursors(
      cursors.empty() ? nullptr
                      : base::MakeRefCounted<CursorList>(std::move(cursors)));
  builder.SetCursor(keyword);
}

void ApplyValueFill(StyleResolverState& state, const CssValue& value) {
  state.builder().SetFillPaint(ConvertSVGPaint(state, value));
}

void ApplyValueFilter(StyleResolverState& state, const CssValue& value) {
  state.builder().SetFilter(ConvertFilterOperations(state, value));
}

void ApplyValueListStyleImage(StyleResolverState& state,
                              const CssValue& value) {
  state.builder().SetListStyleImage(StyleImage::Create(state, value));
}

void ApplyValueMarkerEnd(StyleResolverState& state, const CssValue& value) {
  state.builder().SetMarkerEndResource(ConvertElementReference(state, value));
}

void ApplyValueMarkerMid(StyleResolverState& state, const CssValue& value) {
  state.builder().SetMarkerMidResource(ConvertElementReference(state, value));
}

void ApplyValueMarkerStart(StyleResolverState& state, const CssValue& value) {
  state.builder().SetMarkerStartResource(ConvertElementReference(state, value));
}

void ApplyValueStroke(StyleResolverState& state, const CssValue& value) {
  state.builder().SetStrokePaint(ConvertSVGPaint(state, value));
}

void ApplyValueWebkitBorderImage(StyleResolverState& state,
                                 const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  NinePieceImage image(NinePieceImage::Type::kBorder);
  image.SetWholeValue(state, value);
  // Lengths are the widths of the border too.
  const auto width_of =
      [](const NinePieceImage::Side& side) -> std::optional<int> {
    const auto* const length = std::get_if<Length>(&side);
    return length && length->IsFixed()
               ? std::optional(base::saturated_cast<int>(length->Pixels()))
               : std::nullopt;
  };
  const NinePieceImage::Sides& sides = image.BorderSlices();
  if (const std::optional<int> top = width_of(sides.top)) {
    builder.SetBorderTopWidth(*top);
  }
  if (const std::optional<int> right = width_of(sides.right)) {
    builder.SetBorderRightWidth(*right);
  }
  if (const std::optional<int> bottom = width_of(sides.bottom)) {
    builder.SetBorderBottomWidth(*bottom);
  }
  if (const std::optional<int> left = width_of(sides.left)) {
    builder.SetBorderLeftWidth(*left);
  }
  builder.SetBorderImage(std::move(image));
}

void ApplyValueWebkitMaskBoxImageSource(StyleResolverState& state,
                                        const CssValue& value) {
  state.builder().SetMaskBoxImageSource(StyleImage::Create(state, value));
}

void ApplyInheritWebkitPerspectiveOriginX(StyleResolverState& state) {
  state.builder().SetPerspectiveOriginX(
      InheritedLength(state, state.parent_style().PerspectiveOrigin().X()));
}

void ApplyInheritWebkitPerspectiveOriginY(StyleResolverState& state) {
  state.builder().SetPerspectiveOriginY(
      InheritedLength(state, state.parent_style().PerspectiveOrigin().Y()));
}

void ApplyInheritWebkitTransformOriginX(StyleResolverState& state) {
  state.builder().SetTransformOriginX(
      InheritedLength(state, state.parent_style().GetTransformOrigin().x));
}

void ApplyInheritWebkitTransformOriginY(StyleResolverState& state) {
  state.builder().SetTransformOriginY(
      InheritedLength(state, state.parent_style().GetTransformOrigin().y));
}

void ApplyInheritWebkitTransformOriginZ(StyleResolverState& state) {
  state.builder().SetTransformOriginZ(
      InheritedLength(
          state, Length::Fixed(state.parent_style().GetTransformOrigin().z))
          .Pixels());
}

}  // namespace mitto::style_builder_functions
