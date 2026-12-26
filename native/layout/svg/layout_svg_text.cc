// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text.cc

#include "mitto/layout/svg/layout_svg_text.h"

#include "base/check_op.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/svg/layout_svg_inline.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LayoutSVGText::LayoutSVGText(SVGTextElement* element)
    : LayoutSVGBlock(element, SvgType::kText) {}

const char* LayoutSVGText::GetName() const {
  return "LayoutSVGText";
}

void LayoutSVGText::StyleDidChange(const ComputedStyle* old_style,
                                   const ComputedStyle& new_style) {
  LayoutSVGBlock::StyleDidChange(old_style, new_style);
  if (old_style && TransformUsesReferenceBox() && !NeedsTransformUpdate() &&
      transform_helper::CheckReferenceBoxDependencies(*old_style, new_style)) {
    SetNeedsTransformUpdate();
  }
}

bool LayoutSVGText::CreatesNewFormattingContext() const {
  return true;
}

bool LayoutSVGText::RespectsCSSOverflow() const {
  return false;
}

bool LayoutSVGText::IsChildAllowed(LayoutObject* child,
                                   const ComputedStyle&) const {
  return child->IsSVGInline() ||
         (child->IsText() && svg_layout_support::IsLayoutableTextNode(*child));
}

void LayoutSVGText::AddChild(LayoutObject* child, LayoutObject* before_child) {
  LayoutSVGBlock::AddChild(child, before_child);
  SubtreeStructureChanged();
}

void LayoutSVGText::RemoveChild(LayoutObject* child) {
  SubtreeStructureChanged();
  LayoutSVGBlock::RemoveChild(child);
}

void LayoutSVGText::SubtreeStructureChanged() {
  if (BeingDestroyed() || !EverHadLayout()) {
    return;
  }
  SetNeedsTextMetricsUpdate();
  SetNeedsLayout();
}

void LayoutSVGText::UpdateFont() {
  for (LayoutObject* descendant = FirstChild(); descendant;
       descendant = descendant->NextInPreOrder(this)) {
    if (auto* const text = DynamicTo<LayoutSVGInlineText>(descendant)) {
      text->UpdateScaledFont();
    }
  }
}

SVGLayoutResult LayoutSVGText::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  // If the screen scaling factor changed we need to update the text
  // metrics. Ditto for a viewport change (see below).
  if (layout_info.scale_factor_changed || layout_info.viewport_changed) {
    SetNeedsTextMetricsUpdate();
  }

  // If the root layout size changed (eg. window size changes), or the screen
  // scale factor has changed, then recompute the on-screen font size. Since
  // the computation of layout attributes uses the text metrics, we need to
  // update them before updating the layout attributes.
  if (needs_text_metrics_update_ || NeedsTransformUpdate()) {
    // Recompute the transform before updating font and corresponding
    // metrics. At this point our bounding box may be incorrect, so
    // any box relative transforms will be incorrect. Since the scaled
    // font size only needs the scaling components to be correct, this
    // should be fine. We update the transform again after computing
    // the bounding box below, and after that we clear the
    // |needs_transform_update_| flag.
    UpdateTransformBeforeLayout();
    UpdateFont();
    SetSelfNeedsCollectInlines();
    needs_text_metrics_update_ = false;
  }

  const gfx::RectF old_boundaries = ObjectBoundingBox();

  const ComputedStyle& style = Style();
  ConstraintSpaceBuilder builder(style.GetWritingMode(),
                                 style.GetWritingDirection(),
                                 /* is_new_fc */ true);
  builder.SetAvailableSize(LogicalSize());
  BlockNode(this).Layout(builder.ToConstraintSpace());

  needs_update_bounding_box_ = true;
  InvalidateDescendantObjectBoundingBoxes();

  bool bounds_changed = old_boundaries != ObjectBoundingBox();
  if (UpdateTransformAfterLayout(layout_info, bounds_changed)) {
    bounds_changed = true;
  }

  // Any element of the <text> subtree is advertised as having a viewport
  // dependence. On any viewport size change, we have to relayout the text
  // subtree, as the effective 'on-screen' font size may change.
  return {.bounds_changed = bounds_changed, .has_viewport_dependence = true};
}

bool LayoutSVGText::IsObjectBoundingBoxValid() const {
  return HasFragmentItems();
}

bool LayoutSVGText::LacksInkBounds() const {
  ObjectBoundingBox();
  return lacks_ink_bounds_;
}

gfx::RectF LayoutSVGText::ObjectBoundingBox() const {
  if (needs_update_bounding_box_) {
    // Compute a box containing repositioned text in the non-scaled coordinate.
    // We don't need to take into account of ink overflow here. We should
    // return a union of "advance x EM height".
    // https://svgwg.org/svg2-draft/coords.html#BoundingBoxes
    gfx::RectF bbox;
    bool lacks_ink_bounds = false;
    DCHECK_LE(PhysicalFragmentCount(), 1u);
    if (PhysicalFragmentCount()) {
      if (const FragmentItems* const items = GetPhysicalFragment(0)->Items()) {
        for (const FragmentItem& item : items->Items()) {
          if (item.IsSvgText()) {
            // Do not use item.RectInContainerFragment() in order to avoid
            // precision loss.
            bbox.Union(item.ObjectBoundingBox());
            lacks_ink_bounds |= item.LacksInkBounds();
          }
        }
      }
    }
    bounding_box_ = bbox;
    lacks_ink_bounds_ = lacks_ink_bounds;
    needs_update_bounding_box_ = false;
  }
  return bounding_box_;
}

gfx::RectF LayoutSVGText::StrokeBoundingBox() const {
  const gfx::RectF box = ObjectBoundingBox();
  if (box.IsEmpty()) {
    return gfx::RectF();
  }
  return svg_layout_support::ExtendTextBBoxWithStroke(*this, box);
}

gfx::RectF LayoutSVGText::DecoratedBoundingBox() const {
  return StrokeBoundingBox();
}

void LayoutSVGText::SetNeedsPositioningValuesUpdate() {
  // The lines take the positions as they collect their items.
  SetSelfNeedsCollectInlines();
}

void LayoutSVGText::SetNeedsTextMetricsUpdate() {
  needs_text_metrics_update_ = true;
  // We need to re-shape text.
  SetSelfNeedsCollectInlines();
}

void LayoutSVGText::InvalidateDescendantObjectBoundingBoxes() {
  for (LayoutObject* object = NextInPreOrder(this); object;
       object = object->NextInPreOrder(this)) {
    if (auto* const svg_inline = DynamicTo<LayoutSVGInline>(object)) {
      svg_inline->InvalidateObjectBoundingBox();
    }
  }
}

bool LayoutSVGText::NodeAtPoint(HitTestResult& result,
                                const HitTestLocation& hit_test_location,
                                const PhysicalOffset& accumulated_offset,
                                HitTestPhase phase) {
  const TransformedHitTestLocation local_location(hit_test_location,
                                                  LocalToSVGParentTransform());
  if (!local_location) {
    return false;
  }

  if (Style().ClipPath() && !HitTestClipPath(*this, *local_location)) {
    return false;
  }

  // LayoutBlock::NodeAtPoint().
  const PhysicalBoxFragment& fragment = *GetPhysicalFragment(0);
  return MayIntersect(fragment, result, *local_location, accumulated_offset) &&
         BoxFragmentPainter(fragment).NodeAtPoint(result, *local_location,
                                                  accumulated_offset, phase);
}

// static
LayoutSVGText* LayoutSVGText::LocateLayoutSVGTextAncestor(LayoutObject* start) {
  for (LayoutObject* object = start; object; object = object->Parent()) {
    if (auto* const text = DynamicTo<LayoutSVGText>(object)) {
      return text;
    }
  }
  return nullptr;
}

// static
const LayoutSVGText* LayoutSVGText::LocateLayoutSVGTextAncestor(
    const LayoutObject* start) {
  for (const LayoutObject* object = start; object; object = object->Parent()) {
    if (const auto* const text = DynamicTo<LayoutSVGText>(object)) {
      return text;
    }
  }
  return nullptr;
}

// static
void LayoutSVGText::NotifySubtreeStructureChanged(LayoutObject* object) {
  if (LayoutSVGText* const text = LocateLayoutSVGTextAncestor(object)) {
    text->SubtreeStructureChanged();
  }
}

}  // namespace mitto
