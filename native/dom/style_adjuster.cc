// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_adjuster.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_element.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_set_element.cc
// Upstream: third_party/blink/renderer/core/layout/list/list_marker.cc
// Upstream: third_party/blink/renderer/core/svg/svg_element.cc

#include "mitto/dom/style_adjuster.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/fixed_flat_set.h"
#include "base/dcheck_is_on.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/layout_theme.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/view_transition_run.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/list/list_marker.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/system_colors.h"

namespace mitto {

namespace {

bool IsSvg(const Node* node, std::u16string_view local_name) {
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  return element.NamespaceURI() == html_names::kSvgNamespace &&
         element.LocalName() == local_name;
}

bool IsOutermostSvg(const Element& element) {
  return IsSVGElement(&element) &&
         IsOutermostSVGSVGElement(static_cast<const SVGElement&>(element));
}

// https://drafts.csswg.org/css-display/#transformations
EDisplay EquivalentBlockDisplay(EDisplay display) {
  switch (display) {
    case EDisplay::kFlowRootListItem:
    case EDisplay::kBlock:
    case EDisplay::kTable:
    case EDisplay::kWebkitBox:
    case EDisplay::kFlex:
    case EDisplay::kGrid:
    case EDisplay::kBlockMath:
    case EDisplay::kBlockRuby:
    case EDisplay::kListItem:
    case EDisplay::kFlowRoot:
    case EDisplay::kLayoutCustom:
    case EDisplay::kGridLanes:
      return display;
    case EDisplay::kInlineTable:
      return EDisplay::kTable;
    case EDisplay::kWebkitInlineBox:
      return EDisplay::kWebkitBox;
    case EDisplay::kInlineFlex:
      return EDisplay::kFlex;
    case EDisplay::kInlineGrid:
      return EDisplay::kGrid;
    case EDisplay::kMath:
      return EDisplay::kBlockMath;
    case EDisplay::kRuby:
      return EDisplay::kBlockRuby;
    case EDisplay::kInlineLayoutCustom:
      return EDisplay::kLayoutCustom;
    case EDisplay::kInlineListItem:
      return EDisplay::kListItem;
    case EDisplay::kInlineFlowRootListItem:
      return EDisplay::kFlowRootListItem;
    case EDisplay::kInlineGridLanes:
      return EDisplay::kGridLanes;

    case EDisplay::kContents:
    case EDisplay::kInline:
    case EDisplay::kInlineBlock:
    case EDisplay::kTableRowGroup:
    case EDisplay::kTableHeaderGroup:
    case EDisplay::kTableFooterGroup:
    case EDisplay::kTableRow:
    case EDisplay::kTableColumnGroup:
    case EDisplay::kTableColumn:
    case EDisplay::kTableCell:
    case EDisplay::kTableCaption:
    case EDisplay::kRubyText:
      return EDisplay::kBlock;
    case EDisplay::kNone:
      NOTREACHED();
  }
  NOTREACHED();
}

// https://drafts.csswg.org/css-display/#inlinify
EDisplay EquivalentInlineDisplay(EDisplay display) {
  switch (display) {
    case EDisplay::kFlowRootListItem:
      return EDisplay::kInlineFlowRootListItem;
    case EDisplay::kBlock:
    case EDisplay::kFlowRoot:
      return EDisplay::kInlineBlock;
    case EDisplay::kTable:
      return EDisplay::kInlineTable;
    case EDisplay::kWebkitBox:
      return EDisplay::kWebkitInlineBox;
    case EDisplay::kFlex:
      return EDisplay::kInlineFlex;
    case EDisplay::kGrid:
      return EDisplay::kInlineGrid;
    case EDisplay::kGridLanes:
      return EDisplay::kInlineGridLanes;
    case EDisplay::kBlockMath:
      return EDisplay::kMath;
    case EDisplay::kBlockRuby:
      return EDisplay::kRuby;
    case EDisplay::kListItem:
      return EDisplay::kInlineListItem;
    case EDisplay::kLayoutCustom:
      return EDisplay::kInlineLayoutCustom;

    case EDisplay::kInlineFlex:
    case EDisplay::kInlineFlowRootListItem:
    case EDisplay::kInlineGrid:
    case EDisplay::kInlineLayoutCustom:
    case EDisplay::kInlineListItem:
    case EDisplay::kInlineGridLanes:
    case EDisplay::kInlineTable:
    case EDisplay::kMath:
    case EDisplay::kRuby:
    case EDisplay::kWebkitInlineBox:

    case EDisplay::kContents:
    case EDisplay::kInline:
    case EDisplay::kInlineBlock:
    case EDisplay::kTableRowGroup:
    case EDisplay::kTableHeaderGroup:
    case EDisplay::kTableFooterGroup:
    case EDisplay::kTableRow:
    case EDisplay::kTableColumnGroup:
    case EDisplay::kTableColumn:
    case EDisplay::kTableCell:
    case EDisplay::kTableCaption:
    case EDisplay::kRubyText:
      return display;

    case EDisplay::kNone:
      NOTREACHED();
  }
  NOTREACHED();
}

// Document::FirstBodyElement(), which no frameset is.
bool IsFirstBody(const Element& body) {
  const Element* const root = body.GetDocument().DocumentElement();
  if (!root || body.ParentNode() != root || !root->HasHTMLTagName(u"html")) {
    return false;
  }
  for (const Node* previous = body.PreviousSibling(); previous;
       previous = previous->PreviousSibling()) {
    if (previous->IsElementNode() &&
        static_cast<const Element*>(previous)->HasHTMLTagName(u"body")) {
      return false;
    }
  }
  return true;
}

// Whether `element` has a box in spite of display: none.
bool NeedsBoxWithoutDisplay(const Element& element) {
  return element.HasHTMLTagName(u"frameset") ||
         (element.HasHTMLTagName(u"frame") &&
          static_cast<const HTMLFrameOwnerElement&>(element).ContentFrame());
}

// Whether a box of ruby around `element` makes it inline: the boxes of
// fieldset, audio and video take only blocks. Null stands for a pseudo-element.
bool ShouldBeInlinified(const Element* element) {
  if (!element) {
    return true;
  }
  const Element* parent = element->FlatTreeParentElement();
  while (parent) {
    const ComputedStyle* const style = parent->GetComputedStyleOrEnsured();
    if (!style || style->Display() != EDisplay::kContents) {
      break;
    }
    parent = parent->FlatTreeParentElement();
  }
  return !parent || !(parent->HasHTMLTagName(u"fieldset") ||
                      parent->HasHTMLTagName(u"audio") ||
                      parent->HasHTMLTagName(u"video"));
}

void AdjustForHtmlElement(const Element& element,
                          ComputedStyleBuilder& builder) {
  // https://drafts.csswg.org/css-display/#unbox-html
  static constexpr auto kNoneForContents =
      base::MakeFixedFlatSet<std::u16string_view>(
          {u"audio", u"br", u"canvas", u"embed", u"iframe", u"img", u"input",
           u"meter", u"object", u"progress", u"select", u"textarea", u"video",
           u"wbr"});
  const std::u16string_view name = element.LocalName();
  if (builder.Display() == EDisplay::kContents &&
      kNoneForContents.contains(name)) {
    builder.SetDisplay(EDisplay::kNone);
  }

  if (name == u"table") {
    // -webkit-left and its kin, which align blocks too, end at a table.
    const ETextAlign align = builder.GetTextAlign();
    if (align == ETextAlign::kWebkitLeft ||
        align == ETextAlign::kWebkitCenter ||
        align == ETextAlign::kWebkitRight) {
      builder.SetTextAlign(ETextAlign::kStart);
    }
  } else if (name == u"frame" || name == u"frameset") {
    builder.SetPosition(EPosition::kStatic);
    builder.SetDisplay(EDisplay::kBlock);
    builder.SetFloating(EFloat::kNone);
  } else if (name == u"legend") {
    // The HTML Standard has this for the box of a fieldset's legend alone.
    if (builder.Display() != EDisplay::kContents) {
      builder.SetDisplay(EquivalentBlockDisplay(builder.Display()));
    }
  } else if (name == u"marquee") {
    builder.SetOverflowX(EOverflow::kHidden);
    builder.SetOverflowY(EOverflow::kHidden);
  } else if (name == u"textarea") {
    if (builder.OverflowX() == EOverflow::kVisible) {
      builder.SetOverflowX(EOverflow::kAuto);
    }
    if (builder.OverflowY() == EOverflow::kVisible) {
      builder.SetOverflowY(EOverflow::kAuto);
    }
  } else if (name == u"body") {
    if (!IsFirstBody(element)) {
      builder.SetIsSecondaryBodyElement();
    }
  }
}

// ListMarker::InlineMarginsForInside(). `list_item_style` is that of `element`,
// whose marker it is.
void SetMarginsOfInsideMarker(const Element& element,
                              const ComputedStyle& list_item_style,
                              ComputedStyleBuilder& builder) {
  if (builder.Content()) {
    return;
  }
  const ListStyleTypeData* const type = list_item_style.ListStyleType();
  Document& document = element.GetDocument();
  const bool is_image = list_marker::GeneratesImage(list_item_style, document);
  if (!is_image && (!type || !type->IsCounterStyle())) {
    return;
  }
  float start = 0;
  float end = 0;
  if (is_image) {
    end = list_marker::kMarkerPadding;
  } else {
    switch (document.GetStyleEngine()
                ->CounterStylesFor(type->Tree(), element)
                ->Find(type->GetCounterStyleName())
                .Symbol()) {
      case SymbolMarker::kNone:
        break;
      case SymbolMarker::kBullet:
        start = -1;
        end = builder.GetFontDescription().computed_size;
        break;
      case SymbolMarker::kDisclosure:
        end = 0.4f * builder.GetFontDescription().specified_size;
        break;
    }
  }
  end = TruncateToLayoutUnit(end);

  const bool is_left_to_right = builder.Direction() == TextDirection::kLtr;
  const Length first = Length::Fixed(is_left_to_right ? start : end);
  const Length last = Length::Fixed(is_left_to_right ? end : start);
  switch (builder.GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      builder.SetMarginLeft(first);
      builder.SetMarginRight(last);
      break;
    case WritingMode::kVerticalRl:
    case WritingMode::kVerticalLr:
    case WritingMode::kSidewaysRl:
      builder.SetMarginTop(first);
      builder.SetMarginBottom(last);
      break;
    case WritingMode::kSidewaysLr:
      builder.SetMarginBottom(first);
      builder.SetMarginTop(last);
      break;
  }
}

void AdjustForMarker(const Element& element,
                     const ComputedStyle& parent_style,
                     ComputedStyleBuilder& builder) {
  if (builder.StyleType() != kPseudoIdMarker) {
    return;
  }
  // ComputedStyle::MarkerShouldBeInside().
  if (parent_style.Display() == EDisplay::kInlineListItem ||
      parent_style.ListStylePosition() == EListStylePosition::kInside) {
    SetMarginsOfInsideMarker(element, parent_style, builder);
    return;
  }
  // Outside, it is a block container that does not break and keeps the spaces
  // at its end. Layout finds its margins.
  builder.SetDisplay(EDisplay::kInlineBlock);
  builder.SetWhiteSpaceCollapse(WhiteSpaceCollapse::kPreserve);
  builder.SetTextWrapMode(TextWrapMode::kNowrap);
}

bool HostIsInputFile(const Element* element) {
  const Element* const host = element && element->IsInUserAgentShadowRoot()
                                  ? element->OwnerShadowHost()
                                  : nullptr;
  return host && host->HasHTMLTagName(u"input") &&
         static_cast<const HTMLInputElement*>(host)
             ->GetInputType()
             .IsFileInputType();
}

// `element` is null for a pseudo-element.
void AdjustForDisplay(const Element* element,
                      const ComputedStyle& layout_parent_style,
                      ComputedStyleBuilder& builder) {
  // A file input is no flex or grid box for its parts.
  if (layout_parent_style.BlockifiesChildren() && !HostIsInputFile(element)) {
    builder.SetIsInBlockifyingDisplay();
    if (builder.Display() != EDisplay::kContents) {
      builder.SetDisplay(EquivalentBlockDisplay(builder.Display()));
      if (!builder.HasOutOfFlowPosition()) {
        builder.SetIsFlexOrGridOrCustomItem();
      }
    }
    if (layout_parent_style.IsDisplayFlex() ||
        layout_parent_style.IsDisplayWebkitBox() ||
        layout_parent_style.IsDisplayGrid() ||
        layout_parent_style.IsDisplayGridLanes() ||
        layout_parent_style.IsDisplayMath()) {
      builder.SetIsInsideDisplayIgnoringFloatingChildren();
    }
  }

  if (layout_parent_style.InlinifiesChildren() &&
      !builder.HasOutOfFlowPosition() && ShouldBeInlinified(element)) {
    builder.SetFloating(EFloat::kNone);
    builder.SetIsInInlinifyingDisplay();
    builder.SetDisplay(EquivalentInlineDisplay(builder.Display()));
  }

  if (builder.StyleType() == kPseudoIdScrollMarkerGroup) {
    builder.SetDisplay(EquivalentBlockDisplay(builder.Display()));
  }

  if (builder.Display() == EDisplay::kBlock) {
    return;
  }

  if (element && builder.Display() == EDisplay::kInline &&
      builder.GetWritingMode() != layout_parent_style.GetWritingMode()) {
    builder.SetDisplay(EDisplay::kInlineBlock);
  }

  // writing-mode does not apply to the parts of a table but its cells and its
  // caption. Their own borders by logical sides are where it had them.
  switch (builder.Display()) {
    case EDisplay::kTableColumn:
    case EDisplay::kTableColumnGroup:
    case EDisplay::kTableFooterGroup:
    case EDisplay::kTableHeaderGroup:
    case EDisplay::kTableRow:
    case EDisplay::kTableRowGroup:
      builder.SetWritingMode(layout_parent_style.GetWritingMode());
      builder.SetTextOrientation(layout_parent_style.GetTextOrientation());
      builder.UpdateFontOrientation();
      break;
    default:
      break;
  }

  // A -webkit-box that cuts its lines is a block with its lines cut.
  if (builder.BoxOrient() == EBoxOrient::kVertical &&
      (builder.WebkitLineClamp() != 0 ||
       builder.Continue() == EContinue::kCollapse ||
       builder.Continue() == EContinue::kWebkitLegacy)) {
    if (builder.Display() == EDisplay::kWebkitBox) {
      builder.SetDisplay(EDisplay::kFlowRoot);
      builder.SetIsSpecifiedDisplayWebkitBox();
    } else if (builder.Display() == EDisplay::kWebkitInlineBox) {
      builder.SetDisplay(EDisplay::kInlineBlock);
      builder.SetIsSpecifiedDisplayWebkitBox();
    }
  }
}

void AdjustForSvgElement(const Element& element,
                         const ComputedStyle& layout_parent_style,
                         ComputedStyleBuilder& builder) {
  if (builder.Display() != EDisplay::kNone) {
    builder.ResetTextDecorationSkipInk();
    builder.ResetTextEmphasisMark();
    builder.ResetTextUnderlineOffset();
    builder.ResetTextUnderlinePosition();
  }

  // https://drafts.csswg.org/css-display/#unbox-svg
  if (builder.Display() == EDisplay::kContents &&
      (IsOutermostSvg(element) ||
       !(IsSvg(&element, u"svg") || IsSvg(&element, u"g") ||
         IsSvg(&element, u"use") || IsSvg(&element, u"tspan")))) {
    builder.SetDisplay(EDisplay::kNone);
  }

  const bool is_text = IsSvg(&element, u"text");
  if ((is_text || IsSvg(&element, u"foreignObject")) &&
      builder.IsDisplayInlineType()) {
    builder.SetDisplay(EDisplay::kBlock);
  }

  if (is_text) {
    // It has no columns.
    builder.ResetColumnGap();
    builder.SetHasAutoColumnWidth();
    builder.SetHasAutoColumnHeight();
    builder.SetHasAutoColumnCount();
    builder.SetColumnRuleColor(
        GapDataList<StyleColor>(StyleColor::CurrentColor()));
    builder.SetColumnRuleStyle(GapDataList<EBorderStyle>(EBorderStyle::kNone));
    builder.SetColumnRuleWidth(GapDataList<int>(3));
    builder.ResetColumnFill();
    builder.ResetColumnWrap();
    builder.ResetColumnSpan();
  }

  EDominantBaseline baseline = builder.DominantBaseline();
  if (baseline == EDominantBaseline::kUseScript) {
    baseline = EDominantBaseline::kAlphabetic;
  } else if (baseline == EDominantBaseline::kNoChange ||
             baseline == EDominantBaseline::kResetSize) {
    baseline = layout_parent_style.CssDominantBaseline();
  }
  builder.SetCssDominantBaseline(baseline);
}

bool IsOverflowClipOrVisible(EOverflow overflow) {
  return overflow == EOverflow::kClip || overflow == EOverflow::kVisible;
}

// An axis that scrolls leaves the other one clipped, but not visible:
// https://drafts.csswg.org/css-overflow-3/#overflow-propagation
// StyleAdjuster::RunUncacheableStyleAdjustment(), of a document that has had a
// view transition.
void AdjustForViewTransition(const Element& element,
                             ComputedStyleBuilder& builder) {
  if (const ViewTransitionRun* const transition =
          DocumentViewTransitions::RunOf(element)) {
    if (!transition->HasDocumentScope()) {
      builder.SetHasLayoutContainmentForViewTransitionScope(true);
      if (transition->NeedsContainmentForDurationOfCapture()) {
        builder.SetHasSizeContainmentForViewTransitionScope(true);
      }
      builder.SetViewTransitionScope(EViewTransitionScope::kAll);
    }
    builder.SetForcesStackingContext(true);
  }
  if (element.GetDocument().GetViewTransitions()->RunOfParticipant(element)) {
    builder.SetElementIsViewTransitionParticipant();
  }
}

void AdjustOverflow(ComputedStyleBuilder& builder) {
  if (builder.IsDisplayTable() &&
      !(IsOverflowClipOrVisible(builder.OverflowX()) &&
        IsOverflowClipOrVisible(builder.OverflowY()))) {
    // A table can hide what overflows, and only along both axes.
    if (builder.OverflowX() != EOverflow::kHidden ||
        builder.OverflowY() != EOverflow::kHidden) {
      builder.SetOverflowX(EOverflow::kVisible);
      builder.SetOverflowY(EOverflow::kVisible);
    }
  } else if (!IsOverflowClipOrVisible(builder.OverflowY())) {
    if (builder.OverflowX() == EOverflow::kVisible) {
      builder.SetOverflowX(EOverflow::kAuto);
    }
  } else if (!IsOverflowClipOrVisible(builder.OverflowX())) {
    if (builder.OverflowY() == EOverflow::kVisible) {
      builder.SetOverflowY(EOverflow::kAuto);
    }
  }

  if (builder.OverflowX() == EOverflow::kOverlay) {
    builder.SetOverflowX(EOverflow::kAuto);
  }
  if (builder.OverflowY() == EOverflow::kOverlay) {
    builder.SetOverflowY(EOverflow::kAuto);
  }
}

// AdjustSliderContainerStyle(): only a vertical writing mode, or an appearance
// for one, turns a slider. `touch-action` has no use in a Page.
void AdjustSliderContainer(const Element& element,
                           ComputedStyleBuilder& builder) {
  if (!IsHorizontalWritingMode(builder.GetWritingMode())) {
    return;
  }
  if (builder.Appearance() == AppearanceValue::kSliderVertical) {
    builder.SetWritingMode(WritingMode::kVerticalRl);
    // It's always in RTL because the slider value increases up even in LTR.
    builder.SetDirection(TextDirection::kRtl);
    return;
  }
  if (static_cast<const HTMLInputElement*>(element.OwnerShadowHost())
          ->DataList()) {
    builder.SetAlignSelf(StyleSelfAlignmentData(ItemPosition::kCenter,
                                                OverflowAlignment::kUnsafe));
  }
}

// Whether the box and what is in it have the look that only CSS gives a
// control. What has a look of its own and does not choose that one is out of
// it.
void AdjustForBaseAppearance(const StyleResolverState::ElementContext& element,
                             ComputedStyleBuilder& builder) {
  const AppearanceValue appearance = builder.Appearance();
  const bool is_base = appearance == AppearanceValue::kBaseSelect ||
                       appearance == AppearanceValue::kBase;
  if (is_base && element.SupportsBaseAppearance(appearance)) {
    builder.SetInBaseAppearance(true);
  }
  if (builder.InBaseAppearance() && !is_base &&
      (element.SupportsBaseAppearance(AppearanceValue::kBase) ||
       element.SupportsBaseAppearance(AppearanceValue::kBaseSelect)) &&
      !element.IsFileSelectorButton()) {
    builder.SetInBaseAppearance(false);
  }
}

// A window without a frame is the only one there is.
bool IsInMainFrame(const Document& document) {
  Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return window && !(frame && frame->Parent());
}

StyleIntrinsicLength WithAuto(const StyleIntrinsicLength& length) {
  return StyleIntrinsicLength(/*has_auto=*/true, length.GetLength());
}

// What a page gives up at computed value time where its colors are forced:
// https://drafts.csswg.org/css-color-adjust-1/#forced-colors-properties
void AdjustForForcedColorsMode(const StyleResolverState& state,
                               ComputedStyleBuilder& builder) {
  if (!builder.InForcedColorsMode() ||
      builder.ForcedColorAdjust() != EForcedColorAdjust::kAuto) {
    return;
  }
  builder.ResetTextShadow();
  builder.ResetBoxShadow();
  builder.SetColorScheme({u"light", u"dark"});
  builder.ResetScrollbarColor();
  if (const StyleAutoColor& accent_color = builder.AccentColor();
      !accent_color.IsAutoColor() &&
      builder.ShouldForceColor(accent_color.ToStyleColor())) {
    builder.ResetAccentColor();
  }
  if (!builder.BackgroundLayers().HasUrlImage()) {
    builder.ClearBackgroundImages();
  }

  // As the theme has them, which the initial values know nothing of.
  const auto resolved = [&state](const StyleColor& color) {
    const CssValueId keyword = color.SystemColorKeyword();
    return StyleColor(
        SystemColor(keyword, state.prefers_dark(), state.system_theme()),
        keyword);
  };
  if (builder.InternalForcedBackgroundColor().IsSystemColor()) {
    builder.SetInternalForcedBackgroundColor(
        resolved(builder.InternalForcedBackgroundColor()));
  }
  if (builder.InternalForcedColor().IsSystemColor()) {
    builder.SetInternalForcedColor(resolved(builder.InternalForcedColor()));
  }

  using VariantEmoji = StyleFontDescription::VariantEmoji;
  if (const VariantEmoji emoji = builder.GetFontDescription().variant_emoji;
      emoji == VariantEmoji::kNormal || emoji == VariantEmoji::kUnicode) {
    StyleFontDescription description = builder.GetFontDescription();
    description.variant_emoji = VariantEmoji::kText;
    builder.SetFont(base::MakeRefCounted<StyleFont>(
        std::move(description), state.font_cache(), state.font_selector()));
  }
}

}  // namespace

void AdjustComputedStyle(const Element& element, StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& layout_parent_style = state.layout_parent_style();
  const PseudoId pseudo_id = state.pseudo_id();
  // What the element is says nothing of a pseudo-element of it.
  const bool is_element = !state.is_for_pseudo_element();
  const bool is_html = is_element && element.IsHTMLElement();
  const bool is_svg =
      is_element && element.NamespaceURI() == html_names::kSvgNamespace;
  const bool is_math_ml =
      is_element && element.NamespaceURI() == html_names::kMathMlNamespace;

  if (is_html && (builder.Display() != EDisplay::kNone ||
                  NeedsBoxWithoutDisplay(element))) {
    AdjustForHtmlElement(element, builder);
  }

  const bool is_root_element = is_element && state.is_root_element();
  const bool is_in_top_layer = is_element && !is_root_element &&
                               builder.Overlay() == EOverlay::kAuto &&
                               pseudo_class_state::IsInTopLayer(element);
  if (builder.Display() != EDisplay::kNone &&
      (is_in_top_layer || pseudo_id == kPseudoIdBackdrop)) {
    // https://drafts.csswg.org/css-position-4/#top-styling
    if (!builder.HasOutOfFlowPosition()) {
      builder.SetPosition(EPosition::kAbsolute);
    }
    if (builder.Display() == EDisplay::kContents) {
      builder.SetDisplay(EDisplay::kBlock);
    }
  }

  if (is_svg && !IsOutermostSvg(element)) {
    builder.ResetPosition();
  }

  if (builder.Display() != EDisplay::kNone) {
    if (is_root_element ||
        (builder.Display() != EDisplay::kContents &&
         (builder.HasOutOfFlowPosition() || builder.IsFloating()))) {
      builder.SetDisplay(EquivalentBlockDisplay(builder.Display()));
    }

    if (is_math_ml && element.LocalName() == u"mtd" &&
        builder.Display() == EDisplay::kTableCell) {
      builder.SetForcesBlockifiesChildren();
    }
    // Only MathML's elements can be laid out as math.
    if (!is_math_ml && builder.IsDisplayMath()) {
      builder.SetDisplay(builder.Display() == EDisplay::kBlockMath
                             ? EDisplay::kBlock
                             : EDisplay::kInline);
    }

    AdjustForMarker(element, state.parent_style(), builder);

    if (pseudo_id != kPseudoIdScrollMarker) {
      AdjustForDisplay(is_element ? &element : nullptr, layout_parent_style,
                       builder);
    }

    if (pseudo_id == kPseudoIdScrollMarkerGroup) {
      // Layout changes its boxes, and if it is in the flow, its size must not
      // change those around it.
      builder.SetContain(
          builder.Contain() | kContainsLayout |
          (builder.HasOutOfFlowPosition() ? kContainsNone : kContainsSize));
    }

    // Nothing is behind the root element of a page.
    if (is_root_element && IsInMainFrame(element.GetDocument())) {
      builder.SetBackdropFilter({});
    }
  }

  if (pseudo_id == kPseudoIdFirstLetter) {
    builder.SetDisplay(builder.IsFloating() ? EDisplay::kBlock
                                            : EDisplay::kInline);
    builder.SetContainerFont(
        base::WrapRefCounted(state.parent_style().GetFont()));
  }

  if (is_svg) {
    AdjustForSvgElement(element, layout_parent_style, builder);
  }

  // z-index applies where the element is positioned, or where its box is an
  // item of its parent's.
  builder.SetForcesStackingContext(false);
  if (builder.GetPosition() != EPosition::kStatic ||
      layout_parent_style.IsDisplayFlex() ||
      layout_parent_style.IsDisplayWebkitBox() ||
      layout_parent_style.IsDisplayGrid() ||
      layout_parent_style.IsDisplayGridLanes()) {
    builder.SetAllowsZIndex(true);
    if (!builder.HasAutoZIndex()) {
      builder.SetForcesStackingContext(true);
    }
  }
  if (is_root_element || is_in_top_layer || pseudo_id == kPseudoIdBackdrop ||
      pseudo_id == kPseudoIdViewTransition ||
      (is_element && (IsSvg(&element, u"foreignObject") ||
                      (element.HasHTMLTagName(u"video") &&
                       element.FindAttribute(u"controls") &&
                       builder.GetPosition() == EPosition::kStatic)))) {
    builder.SetForcesStackingContext(true);
  }
  if (is_element && element.GetDocument().GetViewTransitions()) {
    AdjustForViewTransition(element, builder);
  }

  if (builder.OverflowX() != EOverflow::kVisible ||
      builder.OverflowY() != EOverflow::kVisible) {
    AdjustOverflow(builder);
  }

  // StopPropagateTextDecorations(). Those of a highlight go to the highlights
  // in it by inheritance alone.
  const bool stops_decorations =
      builder.IsAtomicInlineDisplayType() || builder.IsFloating() ||
      builder.HasOutOfFlowPosition() || (is_svg && IsOutermostSvg(element)) ||
      builder.Display() == EDisplay::kRubyText || state.is_for_highlight();
  builder.SetBaseTextDecorationData(
      stops_decorations ? TextDecorationLine::kNone
                        : layout_parent_style.AppliedTextDecorationData());

  if (state.is_for_highlight() && builder.ColorIsCurrentColor()) {
    // What the text would have without any highlight.
    builder.SetColor(state.originating_style()->Color());
  }

  builder.AdjustBackgroundLayers();
  builder.AdjustMaskLayers();

  AdjustForForcedColorsMode(state, builder);

  if (is_element && IsSliderContainer(element)) {
    AdjustSliderContainer(element, builder);
  }

  AdjustStyleForEditing(builder);

  // https://drafts.csswg.org/css-display/#unbox-mathml
  if (is_math_ml && builder.Display() == EDisplay::kContents) {
    builder.SetDisplay(EDisplay::kNone);
  }

  if (builder.GetPosition() == EPosition::kSticky) {
    builder.SetSubtreeIsSticky(true);
  }

  // `legacy` alone takes the `legacy center` and its like of the parent.
  if (state.parent_style().JustifyItems().PositionType() ==
          ItemPositionType::kLegacy &&
      builder.JustifyItems().GetComputedPosition() == ItemPosition::kLegacy) {
    builder.SetJustifyItems(state.parent_style().JustifyItems());
  }

  if (!builder.TextOverflow().IsClip() &&
      element.ShadowPseudoId() == u"-webkit-input-placeholder") {
    builder.SetTextOverflow(
        static_cast<const TextControlElement&>(*element.OwnerShadowHost())
            .ValueForTextOverflow());
  }

  if (builder.ContentVisibility() == EContentVisibility::kAuto) {
    builder.SetContainIntrinsicWidth(WithAuto(builder.ContainIntrinsicWidth()));
    builder.SetContainIntrinsicHeight(
        WithAuto(builder.ContainIntrinsicHeight()));
  }

  // RunUncacheableStyleAdjustment().
  if (is_element && builder.Appearance() != AppearanceValue::kNone) {
    AdjustForTheme(element, state.element(), state.features(), builder);
  } else {
    builder.SetEffectiveAppearance(AppearanceValue::kNone);
  }
  AdjustForBaseAppearance(state.element(), builder);

  if (is_element) {
    element.AdjustStyle(builder);
  }
}

void AdjustStyleForEditing(ComputedStyleBuilder& builder) {
  if (builder.UserModify() != EUserModify::kReadWritePlaintextOnly) {
    return;
  }
  const bool wraps = builder.GetTextWrapMode() == TextWrapMode::kWrap;
  if (builder.GetWhiteSpaceCollapse() == WhiteSpaceCollapse::kCollapse ||
      (builder.GetWhiteSpaceCollapse() == WhiteSpaceCollapse::kPreserveBreaks &&
       wraps)) {
    builder.SetWhiteSpaceCollapse(WhiteSpaceCollapse::kPreserve);
  }
}

void AdjustStyleForTextCombine(ComputedStyleBuilder& builder) {
  DCHECK_EQ(builder.Display(), EDisplay::kInlineBlock);
  // Set box sizes
  const fonts::Font& font = builder.GetFont()->GetFont();
  DCHECK(fonts::IsVerticalBaseline(font.description().orientation));
  // ComputedStyle::ComputedFontSizeAsFixed() and
  // ComputedStyleBuilder::FontHeight() of Blink's.
  const LayoutUnit one_em =
      LayoutUnit::FromFloatRound(builder.GetFontDescription().computed_size);
  const LayoutUnit line_height =
      font.PrimaryFont().metrics().GetFontHeight().LineHeight();
  const Length width = Length::Fixed(line_height.ToFloat());
  const Length height = Length::Fixed(one_em.ToFloat());
  builder.SetContainIntrinsicWidth(
      StyleIntrinsicLength(/*has_auto=*/false, width));
  builder.SetContainIntrinsicHeight(
      StyleIntrinsicLength(/*has_auto=*/false, height));
  builder.SetHeight(height);
  builder.SetLineHeight(height);
  builder.SetMaxHeight(height);
  builder.SetMaxWidth(width);
  builder.SetMinHeight(height);
  builder.SetMinWidth(width);
  builder.SetWidth(width);
  AdjustStyleForCombinedText(builder);
}

void AdjustStyleForCombinedText(ComputedStyleBuilder& builder) {
  builder.ResetTextCombine();
  builder.SetTextAlign(ETextAlign::kCenter);
  builder.SetTextDecorationLine(TextDecorationLine::kNone);
  builder.SetTextEmphasisMark(TextEmphasisMark::kNone);
  builder.SetVerticalAlign(EVerticalAlign::kMiddle);
  builder.SetWordBreak(EWordBreak::kKeepAll);
  builder.SetWritingMode(WritingMode::kHorizontalTb);
  // Blink's SetLetterSpacing() and SetWordSpacing() ('normal'), which are of
  // the font here.
  StyleFontDescription description = builder.GetFontDescription();
  description.letter_spacing = Length::Fixed(0);
  description.word_spacing = Length::Fixed(0);
  if (description != builder.GetFontDescription()) {
    builder.SetFont(builder.GetFont()->WithDescription(std::move(description)));
  }

  builder.ResetBaseTextDecorationData();
  builder.ResetTextIndent();
  builder.UpdateFontOrientation();

#if DCHECK_IS_ON()
  DCHECK_EQ(builder.GetFont()->GetFont().description().orientation,
            fonts::FontOrientation::kHorizontal);
  LayoutTextCombine::AssertStyleIsValid(*builder.BuildStyle());
#endif
}

}  // namespace mitto
