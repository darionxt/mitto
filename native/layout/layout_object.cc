// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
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
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Copyright 2022 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_properties.json5
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/layout/fragment_builder.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_object_hot.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object_inl.h
// Upstream: third_party/blink/renderer/core/layout/layout_object_inlines.h
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#include "mitto/layout/layout_object.h"

#include <algorithm>
#include <utility>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/node.h"
#include "mitto/fonts/font.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/forms/layout_fieldset.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object_child_list.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/scroll_anchor.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_property_equality.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/style_scroll_types.h"

namespace mitto {

namespace {

// Whether a rule for ::-webkit-scrollbar has come or gone. Two styles are equal
// all the same.
bool HasScrollbarRuleChanged(const ComputedStyle& old_style,
                             const ComputedStyle& new_style) {
  return old_style.HasPseudoElementStyle(kPseudoIdScrollbar) !=
         new_style.HasPseudoElementStyle(kPseudoIdScrollbar);
}

// Whether a box is to be laid out after the change, as
// ComputedStyle::VisualInvalidationDiff() says. The colors and shadows of a
// box, which pages change most, are for paint alone, with what the style tells
// of where they come from; any other change counts.
bool NeedsLayoutAfter(const ComputedStyle& old_style,
                      const ComputedStyle& new_style) {
  if (HasScrollbarRuleChanged(old_style, new_style)) {
    return true;
  }
  ComputedStyleBuilder builder(old_style);
  builder.SetColor(new_style.Color());
  builder.SetColorIsCurrentColor(new_style.ColorIsCurrentColor());
  builder.SetColorIsDerivedFromParent(new_style.ColorIsDerivedFromParent());
  builder.SetInternalVisitedColor(new_style.InternalVisitedColor());
  builder.SetInternalVisitedColorIsCurrentColor(
      new_style.InternalVisitedColorIsCurrentColor());
  if (new_style.HasAuthorHighlightColors()) {
    builder.SetHasAuthorHighlightColors();
  }
  builder.SetBackgroundColor(new_style.BackgroundColor());
  if (new_style.HasAuthorBackground()) {
    builder.SetHasAuthorBackground();
  }
  builder.SetInternalVisitedBackgroundColor(
      new_style.InternalVisitedBackgroundColor());
  builder.SetBorderTopColor(new_style.BorderTopColor());
  builder.SetBorderRightColor(new_style.BorderRightColor());
  builder.SetBorderBottomColor(new_style.BorderBottomColor());
  builder.SetBorderLeftColor(new_style.BorderLeftColor());
  if (new_style.HasAuthorBorder()) {
    builder.SetHasAuthorBorder();
  }
  builder.SetOutlineColor(new_style.OutlineColor());
  builder.SetBoxShadow(new_style.BoxShadow());
  return !(*builder.BuildStyle() == new_style);
}

bool HasCollapsedHiddenBorderChanged(EBorderStyle old_style,
                                     EBorderStyle new_style) {
  return (old_style == EBorderStyle::kHidden &&
          new_style == EBorderStyle::kNone) ||
         (old_style == EBorderStyle::kNone &&
          new_style == EBorderStyle::kHidden);
}

// Whether Blink lays the box itself out after the change, by what
// ComputedStyle::VisualInvalidationDiff() says of a full layout.
bool NeedsLayoutInBlinkAfter(const ComputedStyle& old_style,
                             const ComputedStyle& new_style) {
  if (!old_style.LayoutEqual(new_style) ||
      old_style.IsStackingContextWithoutContainment() !=
          new_style.IsStackingContextWithoutContainment()) {
    return true;
  }

  // The borders.
  if (old_style.BorderTopWidth() != new_style.BorderTopWidth() ||
      old_style.BorderRightWidth() != new_style.BorderRightWidth() ||
      old_style.BorderBottomWidth() != new_style.BorderBottomWidth() ||
      old_style.BorderLeftWidth() != new_style.BorderLeftWidth()) {
    return true;
  }
  // In the collapsing border model, 'hidden' suppresses other borders, while
  // 'none' does not, so these style differences can be width differences.
  if (old_style.IsDisplayTableType() &&
      old_style.BorderCollapse() == EBorderCollapse::kCollapse &&
      (HasCollapsedHiddenBorderChanged(old_style.BorderTopStyle(),
                                       new_style.BorderTopStyle()) ||
       HasCollapsedHiddenBorderChanged(old_style.BorderBottomStyle(),
                                       new_style.BorderBottomStyle()) ||
       HasCollapsedHiddenBorderChanged(old_style.BorderLeftStyle(),
                                       new_style.BorderLeftStyle()) ||
       HasCollapsedHiddenBorderChanged(old_style.BorderRightStyle(),
                                       new_style.BorderRightStyle()))) {
    return true;
  }

  // The lines between columns and rows, as they come but not as they go.
  const GapDataList<EBorderStyle> no_rule(EBorderStyle::kNone);
  if ((old_style.ColumnRuleStyle() == no_rule &&
       new_style.ColumnRuleStyle() != no_rule) ||
      (old_style.RowRuleStyle() == no_rule &&
       new_style.RowRuleStyle() != no_rule)) {
    return true;
  }

  // The scrollbars.
  if (HasScrollbarRuleChanged(old_style, new_style) ||
      !old_style.ScrollbarColor() != !new_style.ScrollbarColor()) {
    return true;
  }

  // The strokes of SVG.
  return (old_style.StrokePaint().type == SvgPaint::Type::kNone) !=
             (new_style.StrokePaint().type == SvgPaint::Type::kNone) ||
         !old_style.StrokeDashArray() != !new_style.StrokeDashArray() ||
         (old_style.Visibility() == EVisibility::kCollapse) !=
             (new_style.Visibility() == EVisibility::kCollapse);
}

// LayoutBoxModelObject::StickyConstrainedAxes(). A sticky box without an inset
// along an axis is in the flow there.
PhysicalAxes StickyConstrainedAxes(const ComputedStyle& style) {
  PhysicalAxes axes = kPhysicalAxesNone;
  if (style.GetPosition() != EPosition::kSticky) {
    return axes;
  }
  if (!style.Top().IsAuto() || !style.Bottom().IsAuto()) {
    axes |= kPhysicalAxesVertical;
  }
  if (!style.Left().IsAuto() || !style.Right().IsAuto()) {
    axes |= kPhysicalAxesHorizontal;
  }
  return axes;
}

// FragmentBuilder::PropagateStickyDescendants(): whether `object`, which is in
// `box`, sticks to a scroll container further out along one of the axes. One
// that scrolls along a single axis lets the other through.
bool SticksOutsideOf(const LayoutBox& box, const LayoutObject& object) {
  PhysicalAxes pending = StickyConstrainedAxes(object.Style());
  const LayoutBox* container = pending ? object.ContainingBlock() : nullptr;
  while (container && pending) {
    pending -= ScrollableAxes(*container);
    container = container == &box ? nullptr : container->ContainingBlock();
  }
  return static_cast<bool>(pending);
}

// FragmentBuilder::PropagateSnapAreas() and PropagateScrollInitialTarget():
// whether `object`, which is in `box`, is a place where a scroll container
// further out snaps or starts. The nearest one takes it, whatever its axes.
bool SnapsOrStartsOutsideOf(const LayoutBox& box, const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  if (style.GetScrollSnapAlign() == ScrollSnapAlign() &&
      style.ScrollInitialTarget() == EScrollInitialTarget::kNone) {
    return false;
  }
  const LayoutBox* const container = object.ContainingScrollContainer();
  return !container || !container->IsDescendantOf(&box);
}

// PhysicalFragment::HasPropagatedLayoutObjects(), but for anchors.
bool HasPropagatedLayoutObjects(const LayoutBox& box) {
  for (const LayoutObject* object = box.NextInPreOrder(&box); object;
       object = object->NextInPreOrder(&box)) {
    // A text has the style of its parent.
    if (!object->IsText() && (SticksOutsideOf(box, *object) ||
                              SnapsOrStartsOutsideOf(box, *object))) {
      return true;
    }
  }
  return false;
}

// Whether Blink can lay `object` out without its containers. Nothing here is
// MathML, an item of grid lanes or a part of a custom scrollbar.
bool ObjectIsRelayoutBoundary(const LayoutObject& object) {
  const auto* const box = DynamicTo<LayoutBox>(&object);
  const LayoutResult* const layout_result =
      box ? box->GetCachedLayoutResult(nullptr) : nullptr;
  if (!layout_result) {
    return false;
  }
  const PhysicalFragment& fragment = layout_result->GetPhysicalFragment();
  // A box that starts no formatting context of its own can pass floats and
  // margins to a sibling.
  if (fragment.IsLayoutObjectDestroyedOrMoved() || fragment.GetBreakToken() ||
      fragment.HasOutOfFlowPositionedDescendants() || fragment.GetAnchorMap() ||
      !fragment.IsFormattingContextRoot()) {
    return false;
  }

  const bool is_svg_root = box->IsSVGRoot();
  if ((!HasSelfPaintingLayer(*box) && !is_svg_root) || box->IsTablePart()) {
    return false;
  }

  // A positioned box that relies on its static position.
  const ComputedStyle& style = box->Style();
  if (box->IsOutOfFlowPositioned() &&
      ((style.Left().IsAuto() && style.Right().IsAuto()) ||
       (style.Top().IsAuto() && style.Bottom().IsAuto()))) {
    return false;
  }

  // An item needs what its flexbox or its grid knows of it.
  const LayoutBox* const containing_block = box->ContainingBlock();
  if (!containing_block || containing_block->IsLayoutGrid() ||
      box->IsFlexItem()) {
    return false;
  }

  const bool has_contained_size =
      box->ShouldApplyLayoutContainment() && box->ShouldApplySizeContainment();
  if (!has_contained_size && !is_svg_root) {
    if (!style.Width().IsFixed() || !style.Height().IsFixed()) {
      return false;
    }
    if (!box->IsTextControl() &&
        (box->GetOverflowClipAxes() != kOverflowClipBothAxis ||
         box->IsInsideMulticol())) {
      return false;
    }
  }
  return !HasPropagatedLayoutObjects(*box);
}

// StyleDifference::disable_scroll_anchoring: whether the change is one of those
// that css_properties.json5 marks with "scroll-anchor", or of a transform.
// https://drafts.csswg.org/css-scroll-anchoring-1/#suppression-triggers
bool DisablesScrollAnchoring(const ComputedStyle& old_style,
                             const ComputedStyle& new_style) {
  static constexpr CssPropertyId kProperties[] = {
      // "scroll-anchor".
      CssPropertyId::kBottom,
      CssPropertyId::kContainIntrinsicHeight,
      CssPropertyId::kContainIntrinsicWidth,
      CssPropertyId::kFrameSizing,
      CssPropertyId::kHeight,
      CssPropertyId::kLeft,
      CssPropertyId::kMarginBottom,
      CssPropertyId::kMarginLeft,
      CssPropertyId::kMarginRight,
      CssPropertyId::kMarginTop,
      CssPropertyId::kMaxHeight,
      CssPropertyId::kMaxWidth,
      CssPropertyId::kMinHeight,
      CssPropertyId::kMinWidth,
      CssPropertyId::kPaddingBottom,
      CssPropertyId::kPaddingLeft,
      CssPropertyId::kPaddingRight,
      CssPropertyId::kPaddingTop,
      CssPropertyId::kPosition,
      CssPropertyId::kRight,
      CssPropertyId::kTop,
      CssPropertyId::kWidth,
      // "transform-property" and "transform-other".
      CssPropertyId::kOffsetAnchor,
      CssPropertyId::kOffsetDistance,
      CssPropertyId::kOffsetPath,
      CssPropertyId::kOffsetPosition,
      CssPropertyId::kOffsetRotate,
      CssPropertyId::kPerspective,
      CssPropertyId::kPerspectiveOrigin,
      CssPropertyId::kRotate,
      CssPropertyId::kScale,
      CssPropertyId::kTransform,
      CssPropertyId::kTransformBox,
      CssPropertyId::kTransformOrigin,
      CssPropertyId::kTranslate,
  };
  return old_style.HasTransform() != new_style.HasTransform() ||
         !std::ranges::all_of(kProperties, [&](CssPropertyId id) {
           return css_property_equality::LonghandsEqual(id, old_style,
                                                        new_style);
         });
}

void ClearAncestorScrollAnchors(const LayoutObject& object) {
  for (const LayoutObject* ancestor = object.Parent(); ancestor;
       ancestor = ancestor->Parent()) {
    const auto* const box = DynamicTo<LayoutBox>(ancestor);
    const ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr;
    if (area && area->GetScrollAnchor()) {
      area->GetScrollAnchor()->Clear();
    }
  }
}

LayoutObject* FindColumnSpannerContainer(
    const LayoutObject* spanner,
    LayoutObject::AncestorSkipInfo* skip_info) {
  DCHECK(spanner->IsColumnSpanAll());
  // Blink goes up by containing blocks. Everything between is in the flow, as
  // a positioned box keeps the boxes in it from being spanners.
  for (LayoutObject* walker = spanner->Parent(); walker;
       walker = walker->Parent()) {
    if (walker->IsMulticolContainer()) {
      return walker;
    }
    if (skip_info) {
      skip_info->Update(*walker);
    }
  }
  // It's possible to end up here, because this function is also called after
  // the object has been taken out of the tree, during destruction.
  return nullptr;
}

template <typename Predicate>
LayoutObject* FindAncestorByPredicate(const LayoutObject* descendant,
                                      LayoutObject::AncestorSkipInfo* skip_info,
                                      Predicate predicate) {
  for (LayoutObject* object = descendant->Parent(); object;) {
    if (predicate(object)) {
      return object;
    }
    if (skip_info) {
      skip_info->Update(*object);
    }

    if (object->IsColumnSpanAll()) [[unlikely]] {
      object = FindColumnSpannerContainer(object, skip_info);
      continue;
    }
    object = object->Parent();
  }
  return nullptr;
}

// Whether an inner width that a change makes dirty leaves one around it dirty
// even where this box's own was so before.
bool ShouldInvalidateBeyond(const LayoutObject& object) {
  // No width is ever computed for text, inline boxes, and a table's rows and
  // sections alone, so that nothing clears their marks.
  return object.IsLayoutInline() || object.IsText() || object.IsTableRow() ||
         object.IsTableSection();
}

}  // namespace

scoped_refptr<const ComputedStyle> CreateAnonymousStyle(
    const ComputedStyle& parent_style,
    EDisplay display) {
  ComputedStyleBuilder builder(ComputedStyle::Initial(), parent_style);
  builder.SetUnicodeBidi(parent_style.GetUnicodeBidi());
  builder.SetDisplay(display);
  return builder.BuildStyle();
}

LayoutObject::LayoutObject(Node* node) : node_(node), is_anonymous_(!node) {}

LayoutObject::~LayoutObject() = default;

void LayoutObject::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  visitor->Trace(parent_);
  visitor->Trace(previous_);
  visitor->Trace(next_);
}

bool LayoutObject::IsValidColumnSpannerInTree() const {
  return false;
}

LayoutObject* LayoutObject::SlowFirstChild() const {
  const LayoutObjectChildList* const children = VirtualChildren();
  return children ? children->FirstChild() : nullptr;
}

LayoutObject* LayoutObject::SlowLastChild() const {
  const LayoutObjectChildList* const children = VirtualChildren();
  return children ? children->LastChild() : nullptr;
}

LayoutObjectChildList* LayoutObject::VirtualChildren() {
  return nullptr;
}

const LayoutObjectChildList* LayoutObject::VirtualChildren() const {
  return nullptr;
}

bool LayoutObject::IsDescendantOf(const LayoutObject* ancestor) const {
  for (const LayoutObject* object = this; object; object = object->Parent()) {
    if (object == ancestor) {
      return true;
    }
  }
  return false;
}

bool LayoutObject::IsContainedBy(const LayoutObject* object) const {
  for (const LayoutObject* container = this; container;
       container = container->Container()) {
    if (container == object) {
      return true;
    }
  }
  return false;
}

bool LayoutObject::IsBeforeInPreOrder(const LayoutObject& other) const {
  DCHECK_NE(this, &other);
  const auto depth = [](const LayoutObject* object) {
    int count = 0;
    for (; object; object = object->Parent()) {
      ++count;
    }
    return count;
  };
  // The children of the nearest common ancestor that the two are in, null for
  // the one that is the ancestor.
  const LayoutObject* ancestor = this;
  const LayoutObject* other_ancestor = &other;
  const LayoutObject* last = nullptr;
  const LayoutObject* other_last = nullptr;
  const int difference = depth(this) - depth(&other);
  for (int i = 0; i < difference; ++i) {
    last = ancestor;
    ancestor = ancestor->Parent();
  }
  for (int i = 0; i < -difference; ++i) {
    other_last = other_ancestor;
    other_ancestor = other_ancestor->Parent();
  }
  while (ancestor != other_ancestor) {
    last = ancestor;
    ancestor = ancestor->Parent();
    other_last = other_ancestor;
    other_ancestor = other_ancestor->Parent();
  }
  DCHECK(ancestor);
  if (!last) {
    return true;
  }
  if (!other_last) {
    return false;
  }
  for (const LayoutObject* sibling = last->NextSibling(); sibling;
       sibling = sibling->NextSibling()) {
    if (sibling == other_last) {
      return true;
    }
  }
  return false;
}

LayoutView* LayoutObject::View() const {
  const LayoutObject* root = this;
  while (root->Parent()) {
    root = root->Parent();
  }
  return DynamicTo<LayoutView>(const_cast<LayoutObject*>(root));
}

LayoutObject* LayoutObject::NextInPreOrder() const {
  if (LayoutObject* const child = SlowFirstChild()) {
    return child;
  }
  return NextInPreOrderAfterChildren();
}

LayoutObject* LayoutObject::NextInPreOrder(
    const LayoutObject* stay_within) const {
  if (LayoutObject* const child = SlowFirstChild()) {
    return child;
  }
  return NextInPreOrderAfterChildren(stay_within);
}

LayoutObject* LayoutObject::NextInPreOrderAfterChildren() const {
  return NextInPreOrderAfterChildren(nullptr);
}

LayoutObject* LayoutObject::NextInPreOrderAfterChildren(
    const LayoutObject* stay_within) const {
  for (const LayoutObject* object = this; object && object != stay_within;
       object = object->Parent()) {
    if (object->NextSibling()) {
      return object->NextSibling();
    }
  }
  return nullptr;
}

LayoutObject* LayoutObject::PreviousInPreOrder() const {
  LayoutObject* object = PreviousSibling();
  if (!object) {
    return Parent();
  }
  while (LayoutObject* const last_child = object->SlowLastChild()) {
    object = last_child;
  }
  return object;
}

bool LayoutObject::CanHaveChildren() const {
  return VirtualChildren();
}

bool LayoutObject::IsChildAllowed(LayoutObject* child,
                                  const ComputedStyle& style) const {
  return true;
}

void LayoutObject::AddChild(LayoutObject* new_child,
                            LayoutObject* before_child) {
  LayoutObjectChildList* const children = VirtualChildren();
  CHECK(children);
  if (!RequiresAnonymousTableWrappers(new_child)) {
    children->InsertChildNode(this, new_child, before_child);
    if (auto* const text = DynamicTo<LayoutText>(new_child)) {
      text->PreviousTextMayHaveChanged();
    }
    return;
  }

  // A part of a table that is in none: it goes into the anonymous table before
  // it, or into a new one.
  // https://www.w3.org/TR/CSS2/tables.html#anonymous-boxes
  LayoutObject* const after_child =
      before_child ? before_child->PreviousSibling() : children->LastChild();
  LayoutObject* table = nullptr;
  if (after_child && after_child->IsAnonymous() && after_child->IsTable()) {
    table = after_child;
  } else {
    table = LayoutTable::CreateAnonymousWithParent(*this);
    children->InsertChildNode(this, table, before_child);
  }
  table->AddChild(new_child);
}

void LayoutObject::RemoveChild(LayoutObject* old_child) {
  LayoutObjectChildList* const children = VirtualChildren();
  CHECK(children);

  // With the child gone, the anonymous boxes on both sides of it may be one.
  auto* const previous_sibling =
      DynamicTo<LayoutBoxModelObject>(old_child->PreviousSibling());
  auto* const next_sibling =
      DynamicTo<LayoutBoxModelObject>(old_child->NextSibling());
  children->RemoveChildNode(this, old_child);
  LayoutBoxModelObject::AttemptToMerge(previous_sibling, next_sibling);
}

void LayoutObject::Destroy() {
  // Set first, so that RemoveChild() of the parent and of the anonymous boxes
  // around this one leave it alone.
  being_destroyed_ = true;
  WillBeDestroyed();
}

void LayoutObject::DestroyAndCleanupAnonymousWrappers() {
  LayoutObject* destroy_root = this;
  for (LayoutObject* parent = destroy_root->Parent();
       parent && parent->IsAnonymous(); parent = parent->Parent()) {
    // The anonymous fieldset contents wrapper should be kept.
    if (parent->Parent() && parent->Parent()->IsFieldset()) {
      break;
    }
    if (destroy_root->PreviousSibling() || destroy_root->NextSibling()) {
      break;
    }
    destroy_root = parent;
  }
  destroy_root->Destroy();
}

bool LayoutObject::IsDocumentElement() const {
  return node_ && GetDocument().DocumentElement() == node_;
}

bool LayoutObject::IsBody() const {
  const Element* const element = GetElement();
  return element && element->HasHTMLTagName(u"body");
}

bool LayoutObject::IsButtonOrInputButton() const {
  const Element* const element = GetElement();
  if (!element || !element->IsHTMLElement()) {
    return false;
  }
  if (element->LocalName() == u"input") {
    return static_cast<const HTMLInputElement*>(element)
        ->GetInputType()
        .IsButton();
  }
  return element->LocalName() == u"button";
}

bool LayoutObject::IsMenuList() const {
  const Element* const element = GetElement();
  return element && element->HasHTMLTagName(u"select") &&
         static_cast<const HTMLSelectElement*>(element)->UsesMenuList();
}

bool LayoutObject::IsTextField() const {
  return false;
}

bool LayoutObject::IsTextArea() const {
  return false;
}

bool LayoutObject::IsTextControlInnerEditor() const {
  return false;
}

bool LayoutObject::IsFieldset() const {
  return false;
}

bool LayoutObject::IsRenderedLegendCandidate() const {
  // Note, we can't directly use LayoutObject::IsFloating() because in the
  // case where the legend is a flex/grid item, LayoutObject::IsFloating()
  // could get set to false, even if the legend's computed style indicates
  // that it is floating.
  const Element* const element = GetElement();
  return element && !IsOutOfFlowPositioned() && !Style().IsFloating() &&
         element->HasHTMLTagName(u"legend");
}

bool LayoutObject::IsRenderedLegend() const {
  // We may not be inserted into the tree yet.
  const auto* const fieldset = DynamicTo<LayoutFieldset>(Parent());
  return fieldset && IsRenderedLegendCandidate() &&
         fieldset->FindInFlowLegend() == this;
}

const LayoutObject* LayoutObject::ScrollerForTextOverflow() const {
  return this;
}

scoped_refptr<const ComputedStyle> LayoutObject::CreateAnonymousChildStyle(
    EDisplay display) const {
  return CreateAnonymousStyle(Style(), display);
}

bool LayoutObject::CanHaveFirstLineOrLetter() const {
  // Only block containers have a first formatted line.
  if (!IsLayoutBlockFlow() || !Style().IsDisplayBlockContainer()) {
    return false;
  }
  // https://github.com/w3c/csswg-drafts/issues/13926
  // FirstLineAndLetterExcludeInputTextarea, which 157 has on: a
  // TextControlElement.
  const Node* const node = GetNode();
  if (node && node->IsElementNode()) {
    const auto& element = static_cast<const Element&>(*node);
    if (element.HasHTMLTagName(u"input") ||
        element.HasHTMLTagName(u"textarea")) {
      return false;
    }
  }
  return true;
}

bool LayoutObject::IsInTopLayer() const {
  // The boxes in the top layer are children of the view, and beside them only
  // the document element's is.
  return !IsDocumentElement() && Parent() && Parent()->IsLayoutView();
}

bool LayoutObject::IsHorizontalTypographicMode() const {
  return mitto::IsHorizontalTypographicMode(Style().GetWritingMode());
}

bool LayoutObject::RespectsCSSOverflow() const {
  return false;
}

Element* LayoutObject::GetElement() const {
  Node* const node = GetNode();
  return node && node->IsElementNode() ? static_cast<Element*>(node) : nullptr;
}

bool LayoutObject::ChildPaintBlockedByDisplayLock() const {
  const Node* const node = GetNode();
  return node && node->BoxState().is_hidden_content_open;
}

Document& LayoutObject::GetDocument() const {
  CHECK(node_);
  return node_->GetDocument();
}

namespace {

// Whether `object`, or for a fieldset its content, has scrollbars that
// ::-webkit-scrollbar gives it, of which the rules can say something else while
// the style of the box stays the same.
bool HasCustomScrollbars(const LayoutObject& object,
                         const ComputedStyle& style) {
  if (object.IsFieldset()) {
    return style.HasCustomScrollbarStyle();
  }
  const auto* const box = DynamicTo<LayoutBox>(object);
  return box && box->GetScrollbars() && box->GetScrollbars()->HasCustom();
}

}  // namespace

void LayoutObject::SetStyle(scoped_refptr<const ComputedStyle> new_style,
                            ApplyStyleChanges apply_changes) {
  if (style_ == new_style) {
    return;
  }
  // Only layout can tell what anchors make of a style, so one that looks like
  // the old one can give another place. A text has its element's style, whose
  // scrollbars are not its own.
  if (apply_changes == ApplyStyleChanges::kNo ||
      (style_ && *style_ == *new_style &&
       !new_style->HasAnchorFunctionsWithoutEvaluator() &&
       (IsText() || (!HasScrollbarRuleChanged(*style_, *new_style) &&
                     !HasCustomScrollbars(*this, *new_style))))) {
    style_ = std::move(new_style);
    return;
  }
  const PaintLayerType old_layer_type =
      style_ ? LayerTypeRequired(*this) : kNoPaintLayer;
  StyleWillChange(style_.get(), *new_style);
  const scoped_refptr<const ComputedStyle> old_style =
      std::exchange(style_, std::move(new_style));
  StyleDidChange(old_style.get(), *style_);
  // LayoutBoxModelObject::StyleDidChange(): a layer that comes, goes or paints
  // itself from now on, or no longer, has the box laid out.
  if (old_style && ever_had_layout_ &&
      LayerTypeRequired(*this) != old_layer_type) {
    SetChildNeedsLayout();
  }
}

LayoutObject* LayoutObject::Container(AncestorSkipInfo* skip_info) const {
#if DCHECK_IS_ON()
  if (skip_info) {
    DCHECK(!skip_info->AncestorSkipped());
  }
#endif
  if (IsTextOrSVGChild()) {
    return Parent();
  }
  switch (Style().GetPosition()) {
    case EPosition::kFixed:
      return ContainerForFixedPosition(skip_info);
    case EPosition::kAbsolute:
      return ContainerForAbsolutePosition(skip_info);
    case EPosition::kStatic:
    case EPosition::kRelative:
    case EPosition::kSticky:
      return IsColumnSpanAll() ? ContainerForColumnSpanner(skip_info)
                               : Parent();
  }
  NOTREACHED();
}

LayoutObject* LayoutObject::ContainerForAbsolutePosition(
    AncestorSkipInfo* skip_info) const {
  return FindAncestorByPredicate(
      this, skip_info, [](const LayoutObject* candidate) {
        return candidate->CanContainAbsolutePositionObjects();
      });
}

LayoutObject* LayoutObject::ContainerForFixedPosition(
    AncestorSkipInfo* skip_info) const {
  return FindAncestorByPredicate(
      this, skip_info, [](const LayoutObject* candidate) {
        return candidate->CanContainFixedPositionObjects();
      });
}

LayoutObject* LayoutObject::ContainerForColumnSpanner(
    AncestorSkipInfo* skip_info) const {
  return FindColumnSpannerContainer(this, skip_info);
}

LayoutBox* LayoutObject::ContainingBlock() const {
  LayoutObject* const container = Container();
  return container ? container->InclusiveContainingBlock() : nullptr;
}

LayoutBlockFlow* LayoutObject::FragmentItemsContainer() const {
  DCHECK(!IsOutOfFlowPositioned());
  return DynamicTo<LayoutBlockFlow>(ContainingBlock());
}

bool LayoutObject::IsFirstInlineFragmentSafe() const {
  DCHECK(IsInline());
  LayoutBlockFlow* block_flow = FragmentItemsContainer();
  return block_flow && !block_flow->NeedsLayout();
}

LayoutBox* LayoutObject::ContainingBlockForAbsolutePosition() const {
  LayoutObject* const container = ContainerForAbsolutePosition();
  return container ? container->InclusiveContainingBlock() : nullptr;
}

LayoutBox* LayoutObject::ContainingBlockForFixedPosition() const {
  LayoutObject* const container = ContainerForFixedPosition();
  return container ? container->InclusiveContainingBlock() : nullptr;
}

LayoutBox* LayoutObject::InclusiveContainingBlock() {
  LayoutBox* const box = DynamicTo<LayoutBox>(this);
  return box ? box : ContainingBlock();
}

LayoutBox* LayoutObject::ContainingFragmentationContextRoot() const {
  if (!IsInsideMulticol()) {
    return nullptr;
  }
  bool found_column_spanner = IsColumnSpanAll();
  for (LayoutBox* ancestor = ContainingBlock(); ancestor;
       ancestor = ancestor->ContainingBlock()) {
    if (ancestor->IsMulticolContainer()) {
      // Column spanners do not participate in the fragmentation context
      // of their nearest fragmentation context, but rather the next above,
      // if there is one.
      return found_column_spanner
                 ? ancestor->ContainingFragmentationContextRoot()
                 : ancestor;
    }
    if (ancestor->IsColumnSpanAll()) {
      found_column_spanner = true;
    }
  }
  return nullptr;
}

void LayoutObject::SetIsInsideMulticolIncludingDescendants(
    bool inside_multicol) {
  LayoutObject* next = nullptr;
  for (LayoutObject* object = this; object; object = next) {
    const bool was_inside_multicol = object->IsInsideMulticol();
    object->SetIsInsideMulticol(inside_multicol);
    // Not changed, or nested multicol (in which case the truth is still in
    // there). Skip the subtree.
    next =
        inside_multicol == was_inside_multicol || object->IsMulticolContainer()
            ? object->NextInPreOrderAfterChildren(this)
            : object->NextInPreOrder(this);
  }
}

void LayoutObject::SetParent(LayoutObject* parent) {
  parent_ = parent;
  const bool inside_multicol =
      parent && (parent->IsInsideMulticol() || parent->IsMulticolContainer());
  if (inside_multicol != IsInsideMulticol()) {
    SetIsInsideMulticolIncludingDescendants(inside_multicol);
  }
}

Node* LayoutObject::NonPseudoNode() const {
  Node* const node = GetNode();
  return node && node->GetPseudoId() == kPseudoIdNone ? node : nullptr;
}

bool LayoutObject::IsStyleGenerated() const {
  if (const auto* const fragment = DynamicTo<LayoutTextFragment>(this)) {
    return !fragment->AssociatedTextNode();
  }
  return !NonPseudoNode();
}

LayoutBox* LayoutObject::EnclosingBox() const {
  for (LayoutObject* object = const_cast<LayoutObject*>(this); object;
       object = object->Parent()) {
    if (object->IsBox()) {
      return To<LayoutBox>(object);
    }
  }
  return nullptr;
}

bool LayoutObject::IsLayoutImage() const {
  return false;
}

bool LayoutObject::IsImage() const {
  return false;
}

bool LayoutObject::IsLayoutEmbeddedContent() const {
  return false;
}

bool LayoutObject::IsFrame() const {
  return false;
}

bool LayoutObject::IsFrameSet() const {
  return false;
}

bool LayoutObject::IsCanvas() const {
  return false;
}

bool LayoutObject::IsVideo() const {
  return false;
}

bool LayoutObject::IsReplacedNormalFlowStackingContext() const {
  return false;
}

LayoutBox* LayoutObject::ContainingScrollContainer() const {
  LayoutBox* container = ContainingBlock();
  while (container && !container->IsScrollContainer()) {
    container = container->ContainingBlock();
  }
  return container;
}

void LayoutObject::SetScrollAnchorDisablingStyleChangedOnAncestor() {
  // Walk up the parent chain and find the first scrolling block to disable
  // scroll anchoring on.
  const Element* const viewport_defining_element =
      GetDocument().ViewportDefiningElement();
  for (LayoutObject* object = Parent(); object; object = object->Parent()) {
    if (object->IsLayoutBlock() &&
        (object->IsScrollContainer() ||
         (viewport_defining_element &&
          object->GetNode() == viewport_defining_element))) {
      object->scroll_anchor_disabling_style_changed_ = true;
      return;
    }
  }
}

void LayoutObject::SetNeedsLayout(MarkingBehavior mark_parents) {
  const bool already_needed_layout =
      self_needs_full_layout_ && needs_layout_in_blink_;
  self_needs_full_layout_ = true;
  needs_layout_in_blink_ = true;
  is_subgrid_min_max_sizes_cache_dirty_ = true;
  is_table_column_constraints_dirty_ = true;
  if (!already_needed_layout && mark_parents == kMarkContainerChain) {
    MarkContainerChainForLayout();
  }
}

void LayoutObject::SetNeedsLayoutAndIntrinsicWidthsRecalc() {
  SetNeedsLayout();
  SetIntrinsicLogicalWidthsDirty();
}

void LayoutObject::SetNeedsLayoutButNotInBlink() {
  if (!self_needs_full_layout_) {
    self_needs_full_layout_ = true;
    is_subgrid_min_max_sizes_cache_dirty_ = true;
    is_table_column_constraints_dirty_ = true;
    MarkContainerChain();
  }
  SetIntrinsicLogicalWidthsDirty();
}

void LayoutObject::SetChildNeedsLayout(MarkingBehavior mark_parents) {
  const bool already_needed_layout =
      child_needs_full_layout_ && needs_layout_in_blink_;
  child_needs_full_layout_ = true;
  needs_layout_in_blink_ = true;
  is_subgrid_min_max_sizes_cache_dirty_ = true;
  is_table_column_constraints_dirty_ = true;
  if (!already_needed_layout && mark_parents == kMarkContainerChain) {
    MarkContainerChainForLayout();
  }
}

void LayoutObject::SetNeedsSimplifiedLayout() {
  const bool already_needed_layout =
      needs_simplified_layout_ && needs_layout_in_blink_;
  needs_simplified_layout_ = true;
  needs_layout_in_blink_ = true;
  if (!already_needed_layout) {
    MarkContainerChainForLayout();
  }
}

LayoutObject* LayoutObject::LaidOutWith() {
  return IsInline() && !IsFloatingOrOutOfFlowPositioned() ? ContainingBlock()
                                                          : this;
}

void LayoutObject::ClearNeedsLayout() {
  ever_had_layout_ = true;
  if (scroll_anchor_disabling_style_changed_) {
    if (LaidOutWith()->NeedsLayoutButNotInBlink()) {
      View()->KeepScrollAnchorDisablingStyleChange(*this);
    }
    scroll_anchor_disabling_style_changed_ = false;
  }
  if (!should_check_layout_for_shifts_) {
    should_check_layout_for_shifts_ =
        !LaidOutWith()->NeedsLayoutButNotInBlink();
  }
  needs_layout_in_blink_ = false;
  self_needs_full_layout_ = false;
  child_needs_full_layout_ = false;
  needs_simplified_layout_ = false;
  should_skip_layout_cache_ = false;
}

void LayoutObject::MarkContainerChainForLayout() {
  SetContainersNeedLayoutInBlink();
  MarkContainerChain();
}

void LayoutObject::SetContainersNeedLayoutInBlink() {
  LayoutView* const view = View();
  const LayoutObject* last = this;
  while (true) {
    LayoutObject* const object =
        !last->IsTextOrSVGChild() && last->Style().HasOutOfFlowPosition()
            ? last->ContainingBlock()
            : last->Container();
    if (!object || object->needs_layout_in_blink_) {
      return;
    }
    object->needs_layout_in_blink_ = true;
    // The view goes first: the other takes a walk through all that is in it.
    if (view && !view->needs_layout_in_blink_ &&
        ObjectIsRelayoutBoundary(*object)) {
      view->ScheduleRelayoutOfSubtree(*To<LayoutBox>(object));
      return;
    }
    last = object;
  }
}

void LayoutObject::MarkContainerChain() {
  LayoutObject* object = Container();
  const LayoutObject* last = this;
  bool simplified_normal_flow_layout = NeedsSimplifiedLayoutOnly();
  while (object) {
    if (object->SelfNeedsFullLayout()) {
      return;
    }

    // The outermost box of a tree without a view gets no mark. It gets one as
    // the tree goes into the document's.
    LayoutObject* container = object->Container();
    if (!container && !object->IsLayoutView()) {
      return;
    }

    if (!last->IsTextOrSVGChild() && last->Style().HasOutOfFlowPosition()) {
      object = last->ContainingBlock();
      container = object->Container();
      simplified_normal_flow_layout = true;
    }

    if (simplified_normal_flow_layout) {
      if (object->NeedsSimplifiedLayout()) {
        return;
      }
      object->needs_simplified_layout_ = true;
    } else {
      if (object->ChildNeedsFullLayout()) {
        return;
      }
      object->child_needs_full_layout_ = true;
      object->is_subgrid_min_max_sizes_cache_dirty_ = true;
      object->is_table_column_constraints_dirty_ = true;
    }
    last = object;
    object = container;
  }
}

void LayoutObject::MarkParentForSpannerOrOutOfFlowPositionedChange() {
  LayoutObject* object = Parent();
  if (!object) {
    return;
  }

  // The lines that a positioned box would be in have a character in its place.
  // A column spanner has none, which makes no difference here.
  object->SetChildNeedsCollectInlines();

  const LayoutBox* const containing_block = ContainingBlock();
  while (object != containing_block) {
    object->SetChildNeedsLayout(kMarkOnlyThis);
    object = object->Container();
  }
  if (object) {
    object->SetChildNeedsLayout();
  }
}

void LayoutObject::SetIntrinsicLogicalWidthsDirty(
    MarkingBehavior mark_parents) {
  intrinsic_logical_widths_dirty_ = true;
  if (mark_parents == kMarkContainerChain &&
      (IsTextOrSVGChild() || !Style().HasOutOfFlowPosition())) {
    InvalidateContainerIntrinsicLogicalWidths();
  }
}

void LayoutObject::InvalidateContainerIntrinsicLogicalWidths() {
  LayoutObject* object = Container();
  while (object && (!object->IntrinsicLogicalWidthsDirty() ||
                    ShouldInvalidateBeyond(*object))) {
    LayoutObject* const container = object->Container();
    // As in MarkContainerChainForLayout().
    if (!container && !object->IsLayoutView()) {
      break;
    }
    object->SetIntrinsicLogicalWidthsDirty(kMarkOnlyThis);
    // A positioned box has no part in the sizes of its containing block.
    if (object->Style().HasOutOfFlowPosition()) {
      break;
    }
    object = container;
  }
}

void LayoutObject::SetNeedsCollectInlines() {
  if (NeedsCollectInlines()) {
    return;
  }
  if (IsSVGChild() && !IsSVGTextOrInTextContent() && !IsSVGForeignObject())
      [[unlikely]] {
    return;
  }
  needs_collect_inlines_ = true;
  if (Parent()) {
    Parent()->SetChildNeedsCollectInlines();
  }
}

void LayoutObject::SetChildNeedsCollectInlines() {
  for (LayoutObject* object = this; object && !object->NeedsCollectInlines();
       object = object->Parent()) {
    object->needs_collect_inlines_ = true;
    // What is not an inline box holds the lines, and ends the search.
    if (!object->IsLayoutInline()) {
      break;
    }
  }
}

void LayoutObject::InvalidateLayoutForFontUpdates() {
  // Unlike in Blink, a font that has no list yet does not count as valid:
  // SetStyle() may have taken an equal style with a new font after the box was
  // laid out by the font of the old one.
  if (!HasStyle() || IsFontFallbackValid()) {
    return;
  }
  // The lines of a block have a strut of its font.
  if (IsText() || IsLayoutInline()) {
    SetNeedsCollectInlines();
  }
  SetNeedsLayoutAndIntrinsicWidthsRecalc();
}

bool LayoutObject::IsFontFallbackValid() const {
  return Style().GetFont()->GetFont().HasValidFallbackList();
}

LayoutObject::PositionedState LayoutObject::ToPositionedState(
    EPosition position) {
  switch (position) {
    case EPosition::kStatic:
      return kIsStaticallyPositioned;
    case EPosition::kRelative:
      return kIsRelativelyPositioned;
    case EPosition::kAbsolute:
    case EPosition::kFixed:
      return kIsOutOfFlowPositioned;
    case EPosition::kSticky:
      return kIsStickyPositioned;
  }
  NOTREACHED();
}

void LayoutObject::SetDocumentForAnonymous(Document& document) {
  DCHECK(is_anonymous_);
  node_ = &document;
}

void LayoutObject::StyleDidChange(const ComputedStyle* old_style,
                                  const ComputedStyle& new_style) {
  if (new_style.AnchorName()) {
    MarkMayContainAnchor();
  }
  // A box that gets its first style is not in the tree yet, and gets its mark
  // as it goes in.
  if (!old_style) {
    return;
  }
  // SetNeedsLayout() does not go up from a box that has its mark already, and
  // another position may have given it another container since.
  if (SelfNeedsFullLayout() &&
      old_style->GetPosition() != new_style.GetPosition()) {
    MarkContainerChainForLayout();
  }
  // LayoutText::StyleDidChange() says nothing of either.
  if (!IsText()) {
    if (DisablesScrollAnchoring(*old_style, new_style)) {
      scroll_anchor_disabling_style_changed_ = true;
    }
    if (old_style->OverflowAnchor() != new_style.OverflowAnchor()) {
      ClearAncestorScrollAnchors(*this);
    }
  }
  if (new_style.HasAnchorFunctionsWithoutEvaluator() ||
      NeedsLayoutAfter(*old_style, new_style)) {
    // LayoutBox::TransformsChangeMayRequireLayout() asks for an anchor in it,
    // and AdjustStyleDifference() for SVG.
    if (new_style.HasAnchorFunctionsWithoutEvaluator() || MayContainAnchor() ||
        IsSVGChild() || NeedsLayoutInBlinkAfter(*old_style, new_style)) {
      SetNeedsLayoutAndIntrinsicWidthsRecalc();
      return;
    }
    SetNeedsLayoutButNotInBlink();
    // An inset of a box that is not static has its containing block laid out. A
    // text has its element's style, which Blink gives it only as something that
    // it inherits changes.
    LayoutBox* const containing_block =
        old_style->GetPosition() != EPosition::kStatic &&
                (!IsText() || !old_style->InheritedEqual(new_style)) &&
                (old_style->Top() != new_style.Top() ||
                 old_style->Right() != new_style.Right() ||
                 old_style->Bottom() != new_style.Bottom() ||
                 old_style->Left() != new_style.Left())
            ? ContainingBlock()
            : nullptr;
    if (containing_block && !containing_block->needs_layout_in_blink_) {
      containing_block->needs_layout_in_blink_ = true;
      containing_block->SetContainersNeedLayoutInBlink();
    }
  }
}

void LayoutObject::InsertedIntoTree() {
  const Node* const node = GetNode();
  if (node && node->IsElementNode() &&
      static_cast<const Element*>(node)->MayBeImplicitAnchor()) {
    MarkMayContainAnchor();
  } else if (MayContainAnchor()) {
    Parent()->MarkMayContainAnchor();
  }
}

void LayoutObject::MarkMayContainAnchor() {
  for (LayoutObject* object = this; object && !object->MayContainAnchor();
       object = object->Parent()) {
    object->may_contain_anchor_ = true;
  }
}

void LayoutObject::PropagateStyleToAnonymousChildren() {
  for (LayoutObject* child = SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (!child->IsAnonymous() || child->Style().StyleType() != kPseudoIdNone ||
        child->AnonymousHasStylePropagationOverride()) {
      continue;
    }
    child->SetStyle(CreateAnonymousChildStyle(child->Style().Display()));
  }

  // The texts of a pseudo-element have its own style, and quotes and images one
  // that inherits from it.
  if (Style().StyleType() == kPseudoIdNone) {
    return;
  }
  LayoutObject* child = NextInPreOrder(this);
  while (child) {
    if (!child->IsAnonymous()) {
      child = child->NextInPreOrderAfterChildren(this);
      continue;
    }
    if (child->IsText()) {
      child->SetStyle(style_);
    } else if (child->IsQuote() || child->IsLayoutImage()) {
      child->SetStyle(CreateAnonymousStyle(Style(), EDisplay::kInline));
    }
    child = child->NextInPreOrder(this);
  }
}

bool LayoutObject::AnonymousHasStylePropagationOverride() const {
  return false;
}

void LayoutObject::WillBeDestroyed() {
  if (LayoutObjectChildList* const children = VirtualChildren()) {
    children->DestroyLeftoverChildren();
  }
  Remove();
}

bool LayoutObject::RequiresAnonymousTableWrappers(
    const LayoutObject* new_child) const {
  // https://www.w3.org/TR/CSS2/tables.html#anonymous-boxes
  if (new_child->IsLayoutTableCol()) {
    const bool is_column_in_column_group =
        new_child->Style().Display() == EDisplay::kTableColumn &&
        IsLayoutTableCol();
    return !IsTable() && !is_column_in_column_group;
  }
  if (new_child->IsTableCaption() || new_child->IsTableSection()) {
    return !IsTable();
  }
  if (new_child->IsTableRow()) {
    return !IsTableSection();
  }
  if (new_child->IsTableCell()) {
    return !IsTableRow();
  }
  return false;
}

bool LayoutObject::ComputeIsFixedContainer(const ComputedStyle& style) const {
  // Blink's others have no box here: the root of a view transition and what a
  // canvas of drawable content holds.
  //
  // The view holds what nothing else does. SVG foreignObjects become such
  // containers, so that descendants of a foreignObject cannot escape it.
  if (IsLayoutView() || IsSVGForeignObject() || IsTextControl()) {
    return true;
  }
  // crbug.com/1153042: If <fieldset> is a fixed container, its anonymous
  // content box should be a fixed container.
  if (IsAnonymous() && Parent() && Parent()->IsFieldset() &&
      Parent()->CanContainFixedPositionObjects()) {
    return true;
  }
  // https://www.w3.org/TR/filter-effects-1/#FilterProperty
  // https://drafts.fxtf.org/filter-effects-2/#backdrop-filter-operation
  // Those of the root element are for the whole canvas. An inline box is a
  // container by them too.
  if (!IsDocumentElement() &&
      (style.HasNonInitialFilter() || style.HasNonInitialBackdropFilter())) {
    return true;
  }
  // https://www.w3.org/TR/css-transforms-1/#containing-block-for-all-descendants
  // The computed `transform-style` counts and not the used one, which another
  // property can make flat. So this is Blink's HasTransformRelatedProperty()
  // without the used one.
  if (IsBox() && (style.HasTransform() || style.HasPerspective() ||
                  style.HasWillChangeAnyTransformProperty() ||
                  style.TransformStyle3D() == ETransformStyle3D::kPreserve3d)) {
    return true;
  }
  // https://www.w3.org/TR/css-contain-1/#containment-layout
  return IsEligibleForPaintOrLayoutContainment() &&
         (ShouldApplyPaintContainment(style) ||
          ShouldApplyLayoutContainment(style) ||
          style.HasWillChangeProperty(CssPropertyId::kContain));
}

bool LayoutObject::ComputeIsAbsoluteContainer(const ComputedStyle& style,
                                              bool is_fixed_container) const {
  return is_fixed_container || style.GetPosition() != EPosition::kStatic ||
         style.HasWillChangeProperty(CssPropertyId::kPosition) ||
         // crbug.com/1153042: If <fieldset> is an absolute container, its
         // anonymous content box should be an absolute container.
         (IsAnonymous() && Parent() && Parent()->IsFieldset() &&
          Parent()->CanContainAbsolutePositionObjects());
}

bool LayoutObject::HasInlineFragments() const {
  return false;
}

gfx::RectF LayoutObject::ObjectBoundingBox() const {
  NOTREACHED();
}

gfx::RectF LayoutObject::StrokeBoundingBox() const {
  NOTREACHED();
}

gfx::RectF LayoutObject::DecoratedBoundingBox() const {
  NOTREACHED();
}

AffineTransform LayoutObject::LocalToSVGParentTransform() const {
  return AffineTransform();
}

AffineTransform LayoutObject::LocalSVGTransform() const {
  return AffineTransform();
}

SVGLayoutResult LayoutObject::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  NOTREACHED();
}

bool LayoutObject::NodeAtPoint(HitTestResult& result,
                               const HitTestLocation& hit_test_location,
                               const PhysicalOffset& accumulated_offset,
                               HitTestPhase phase) {
  return false;
}

uint32_t LayoutObject::FirstInlineFragmentItemIndex() const {
  return 0u;
}

}  // namespace mitto
