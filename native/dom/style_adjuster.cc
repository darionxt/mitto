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
// Upstream: third_party/blink/renderer/core/css/resolver/style_adjuster.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_element.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_set_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_element.cc

#include "mitto/dom/style_adjuster.h"

#include "base/containers/fixed_flat_set.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_resolver_state.h"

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

// SVGElement::IsOutermostSVGSVGElement(), without the shadow trees of `use`,
// which a Page does not make.
bool IsOutermostSvg(const Element& element) {
  if (!IsSvg(&element, u"svg")) {
    return false;
  }
  const Node* const parent = element.ParentNode();
  return !parent || IsSvg(parent, u"foreignObject") ||
         !parent->IsElementNode() ||
         static_cast<const Element*>(parent)->NamespaceURI() !=
             html_names::kSvgNamespace;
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
// fieldset, audio and video take only blocks.
bool ShouldBeInlinified(const Element& element) {
  const Element* parent = element.FlatTreeParentElement();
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

void AdjustForDisplay(const Element& element,
                      const ComputedStyle& layout_parent_style,
                      ComputedStyleBuilder& builder) {
  if (layout_parent_style.BlockifiesChildren()) {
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

  if (builder.Display() == EDisplay::kBlock) {
    return;
  }

  if (builder.Display() == EDisplay::kInline &&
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

// Collapsing white space is harmful where only plain text can be edited.
void AdjustForEditing(ComputedStyleBuilder& builder) {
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

StyleIntrinsicLength WithAuto(const StyleIntrinsicLength& length) {
  return StyleIntrinsicLength(/*has_auto=*/true, length.GetLength());
}

}  // namespace

void AdjustComputedStyle(const Element& element, StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& layout_parent_style = state.layout_parent_style();
  const bool is_html = element.IsHTMLElement();
  const bool is_svg = element.NamespaceURI() == html_names::kSvgNamespace;
  const bool is_math_ml =
      element.NamespaceURI() == html_names::kMathMlNamespace;

  if (is_html && (builder.Display() != EDisplay::kNone ||
                  NeedsBoxWithoutDisplay(element))) {
    AdjustForHtmlElement(element, builder);
  }

  // Element::IsInTopLayer(): a Page shows no element in full screen.
  const bool is_in_top_layer = !state.is_root_element() &&
                               builder.Overlay() == EOverlay::kAuto &&
                               (pseudo_class_state::IsModal(element) ||
                                pseudo_class_state::IsPopoverOpen(element));
  if (builder.Display() != EDisplay::kNone && is_in_top_layer) {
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
    if (state.is_root_element() ||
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

    AdjustForDisplay(element, layout_parent_style, builder);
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
  if (state.is_root_element() || is_in_top_layer ||
      IsSvg(&element, u"foreignObject") ||
      (element.HasHTMLTagName(u"video") && element.FindAttribute(u"controls") &&
       builder.GetPosition() == EPosition::kStatic)) {
    builder.SetForcesStackingContext(true);
  }

  if (builder.OverflowX() != EOverflow::kVisible ||
      builder.OverflowY() != EOverflow::kVisible) {
    AdjustOverflow(builder);
  }

  AdjustForEditing(builder);

  // https://drafts.csswg.org/css-display/#unbox-mathml
  if (is_math_ml && builder.Display() == EDisplay::kContents) {
    builder.SetDisplay(EDisplay::kNone);
  }

  if (builder.GetPosition() == EPosition::kSticky) {
    builder.SetSubtreeIsSticky(true);
  }

  if (builder.ContentVisibility() == EContentVisibility::kAuto) {
    builder.SetContainIntrinsicWidth(WithAuto(builder.ContainIntrinsicWidth()));
    builder.SetContainIntrinsicHeight(
        WithAuto(builder.ContainIntrinsicHeight()));
  }
}

}  // namespace mitto
