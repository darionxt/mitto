// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2007 Apple Inc.
// Copyright (C) 2007 Alp Toker <alp@atoker.com>
// Copyright (C) 2008 Collabora Ltd.
// Copyright (C) 2008, 2009 Google Inc.
// Copyright (C) 2009 Kenneth Rohde Christiansen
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

#include "mitto/dom/menu_list_inner_element.h"

#include <algorithm>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_font.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

// LayoutThemeDefault::MenuListArrowWidthInDIP(): the arrow of a scrollbar.
constexpr int kArrowWidth = 15;

// ClampedMenuListArrowPaddingSize(): in the display's scale at least, and
// otherwise in the zoom, though scrollbars aren't scaled by zoom.
float ArrowPadding(const Document& document, const ComputedStyle& style) {
  const Window* const window = document.DefaultView();
  const float device_scale =
      window ? static_cast<float>(window->Start().scale) : 1;
  return kArrowWidth * std::max(style.EffectiveZoom(), device_scale);
}

}  // namespace

MenuListPadding MenuListPaddingOf(const Document& document,
                                  const ComputedStyle& style) {
  if (style.EffectiveAppearance() == AppearanceValue::kNone) {
    return {};
  }
  const float zoom = style.EffectiveZoom();
  return {
      .inline_start = static_cast<int>(4 * zoom),
      .inline_end = static_cast<int>(zoom + ArrowPadding(document, style)),
      .block_start = static_cast<int>(zoom),
      .block_end = static_cast<int>(zoom),
  };
}

// static
MenuListInnerElement* MenuListInnerElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<MenuListInnerElement>(document);
}

MenuListInnerElement::MenuListInnerElement(Document& document)
    : HTMLDivElement(document) {}

scoped_refptr<const ComputedStyle>
MenuListInnerElement::CustomStyleForLayoutObject(StyleEngine& engine) {
  const auto& select =
      static_cast<const HTMLSelectElement&>(*OwnerShadowHost());
  const ComputedStyle& parent_style = *select.ComputedStyleOf(engine.Version());
  if (select.SupportsBaseAppearance(parent_style.EffectiveAppearance())) {
    return nullptr;
  }

  // StyleResolver::CreateAnonymousStyleBuilderWithDisplay().
  ComputedStyleBuilder builder(engine.InitialStyle(), parent_style,
                               ComputedStyleBuilder::ShadowBoundary::kCrossed);
  SetUpStyleInShadowTree(parent_style, engine, builder);
  builder.SetUnicodeBidi(parent_style.GetUnicodeBidi());
  builder.SetBaseTextDecorationData(parent_style.AppliedTextDecorationData());
  builder.SetDisplay(EDisplay::kBlock);

  builder.SetFlexGrow(1);
  builder.SetFlexShrink(1);
  // min-width: 0; is needed for correct shrinking.
  builder.SetMinWidth(Length::Fixed(0));
  // ComputedStyle::ApplyControlFixedSize(): a Page fills in no form.
  if (parent_style.FieldSizing() == EFieldSizing::kFixed) {
    builder.SetHasLineIfEmpty(true);
  }

  // Clip in the inline direction in order to prevent text from overlapping with
  // the dropdown icon, but don't clip in the block direction to prevent certain
  // fonts from being unexpectedly clipped.
  builder.SetTextOverflow(parent_style.TextOverflow());
  if (IsHorizontalWritingMode(builder.GetWritingMode())) {
    builder.SetOverflowY(EOverflow::kVisible);
    builder.SetOverflowX(EOverflow::kClip);
  } else {
    builder.SetOverflowY(EOverflow::kClip);
    builder.SetOverflowX(EOverflow::kVisible);
  }

  builder.SetUserModify(EUserModify::kReadOnly);

  if (builder.LineHeight().IsAuto()) {
    // line-height should be consistent with MenuListIntrinsicBlockSize() in
    // layout_box.cc.
    builder.SetLineHeight(Length::Fixed(builder.GetFont()
                                            ->GetFont()
                                            .PrimaryFont()
                                            .metrics()
                                            .GetFontHeight()
                                            .LineHeight()
                                            .ToFloat()));
  }

  // Use margin:auto instead of align-items:center to get safe centering, i.e.
  // when the content overflows, treat it the same as align-items: flex-start.
  // But we only do that for the cases where html.css would otherwise use
  // center.
  Length margin_block = Length::Fixed(0);
  const ItemPosition align_items =
      parent_style.AlignItems().GetComputedPosition();
  if (align_items == ItemPosition::kCenter ||
      align_items == ItemPosition::kAnchorCenter) {
    margin_block = Length::Auto();
    builder.SetAlignSelf(StyleSelfAlignmentData(ItemPosition::kStart,
                                                OverflowAlignment::kDefault));
  }

  // We set margin-* instead of padding-* to clip text by 'overflow: hidden'.
  const MenuListPadding padding =
      MenuListPaddingOf(GetDocument(), parent_style);
  const LogicalToPhysical<Length> margins(
      builder.GetWritingDirection(), Length::Fixed(padding.inline_start),
      Length::Fixed(padding.inline_end), margin_block, margin_block);
  builder.SetMarginTop(margins.Top());
  builder.SetMarginRight(margins.Right());
  builder.SetMarginBottom(margins.Bottom());
  builder.SetMarginLeft(margins.Left());
  builder.SetTextAlign(parent_style.GetTextAlign(/*is_last_line=*/true));
  const LogicalToPhysical<Length> paddings(
      builder.GetWritingDirection(), Length::Fixed(0), Length::Fixed(0),
      Length::Fixed(padding.block_start), Length::Fixed(padding.block_end));
  builder.SetPaddingTop(paddings.Top());
  builder.SetPaddingRight(paddings.Right());
  builder.SetPaddingBottom(paddings.Bottom());
  builder.SetPaddingLeft(paddings.Left());
  return builder.BuildStyle();
}

}  // namespace mitto
