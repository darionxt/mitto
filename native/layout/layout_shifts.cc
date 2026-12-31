// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// Upstream: third_party/blink/renderer/core/paint/paint_invalidator.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.h
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.cc
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.h
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc

#include "mitto/layout/layout_shifts.h"

#include <math.h>

#include <algorithm>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/fonts/font.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/filter_rects.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_font.h"
#include "mitto/style/writing_direction_mode.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// In CSS pixels.
constexpr float kMovementThreshold = 3;

// Whether `image` is there and goes over its box.
bool HasOutset(const NinePieceImage& image) {
  const auto is_zero = [](const NinePieceImage::Side& side) {
    const double* const number = std::get_if<double>(&side);
    return number ? *number == 0 : std::get<Length>(side).IsZero();
  };
  const NinePieceImage::Sides& outset = image.Outset();
  return image.GetImage() && !(is_zero(outset.top) && is_zero(outset.right) &&
                               is_zero(outset.bottom) && is_zero(outset.left));
}

// ComputedStyle::HasVisualOverflowingEffect(), but for the rules of a gap,
// which a box without content doesn't show.
bool HasVisualOverflowingEffect(const ComputedStyle& style) {
  return style.BoxShadow() || style.HasOutline() ||
         HasOutset(style.BorderImage()) || HasOutset(style.MaskBoxImage());
}

// The corner that `box` starts from, by its writing mode and direction, in
// physical coordinates, for one of `size` whose top left corner is at
// `paint_offset`. See
// https://wicg.github.io/layout-instability/#starting-point.
gfx::PointF StartingPoint(const PhysicalOffset& paint_offset,
                          const LayoutBox& box,
                          const PhysicalSize& size) {
  PhysicalOffset starting_point = paint_offset;
  const WritingDirectionMode writing_direction =
      box.Style().GetWritingDirection();
  if (writing_direction.IsFlippedBlocks()) {
    starting_point.left += size.width;
  }
  if (writing_direction.IsRtl()) {
    if (writing_direction.IsHorizontal()) {
      starting_point.left += size.width;
    } else {
      starting_point.top += size.height;
    }
  }
  return gfx::PointF(starting_point);
}

// The part of `rect` that is logically below a starting point. Where lines go
// to the left it is all that is between its left edge and that point.
PhysicalRect RectBelowStartingPoint(const PhysicalRect& rect,
                                    const PhysicalOffset& starting_point,
                                    LayoutUnit logical_height,
                                    WritingDirectionMode writing_direction) {
  PhysicalRect result = rect;
  if (writing_direction.IsHorizontal()) {
    result.ShiftTopEdgeTo(starting_point.top);
    result.SetHeight(logical_height);
  } else {
    result.SetWidth(logical_height);
    if (writing_direction.IsFlippedBlocks()) {
      result.ShiftRightEdgeTo(starting_point.left);
    } else {
      result.ShiftLeftEdgeTo(starting_point.left);
    }
  }
  return result;
}

bool EqualWithinMovementThreshold(const gfx::PointF& a,
                                  const gfx::PointF& b,
                                  float threshold) {
  return fabsf(a.x() - b.x()) < threshold && fabsf(a.y() - b.y()) < threshold;
}

struct TextStart {
  LogicalOffset starting_point;
  LayoutUnit logical_height;
};

// LayoutText::LogicalStartingPointAndHeight().
TextStart TextStartOf(const LayoutText& text) {
  InlineCursor cursor;
  if (text.IsInInlineFormattingContext()) {
    cursor.MoveTo(text);
  }
  if (!cursor) {
    return {};
  }
  const PhysicalOffset physical_offset =
      cursor.Current().OffsetInContainerFragment();
  const WritingDirectionMode writing_direction =
      text.Style().GetWritingDirection();
  if (writing_direction.IsHorizontalLtr()) {
    cursor.MoveToLastForSameLayoutObject();
    return {{physical_offset.left, physical_offset.top},
            cursor.Current().RectInContainerFragment().Bottom() -
                physical_offset.top};
  }
  const WritingModeConverter converter(writing_direction,
                                       text.ContainingBlock()->StitchedSize());
  const LogicalOffset starting_point =
      converter.ToLogical(physical_offset, cursor.Current().Size());
  cursor.MoveToLastForSameLayoutObject();
  const LogicalOffset ending_point =
      converter.ToLogical(cursor.Current().RectInContainerFragment())
          .EndOffset();
  return {starting_point,
          ending_point.block_offset - starting_point.block_offset};
}

// What ObjectPaintProperties::CSSTransformPropertiesOutsideToInside() tells of
// a box.
struct CssTransforms {
  // Whether one of them is a layout shift root.
  bool has_root = false;
  // Of those that are none.
  gfx::Vector2dF translation_2d;
};

CssTransforms CssTransformsOf(const LayoutObject& object) {
  CssTransforms transforms;
  if (object.IsSVGChild() || !HasTransform(object)) {
    return transforms;
  }
  const auto& box = To<LayoutBox>(object);
  const ComputedStyle& style = box.Style();
  const gfx::RectF reference_box(ComputeReferenceBox(box));
  // UpdateIndividualTransform(): each property has a node of its own, so that
  // one that undoes another is still a root.
  const auto add = [&transforms](const gfx::Transform& transform,
                                 bool is_animated) {
    // IsLayoutShiftRootTransform().
    if (is_animated || !transform.IsIdentityOr2dTranslation()) {
      transforms.has_root = true;
    } else {
      transforms.translation_2d += transform.To2dTranslation();
    }
  };
  const auto add_operation = [&](const auto* operation, bool is_animated) {
    gfx::Transform transform;
    if (operation) {
      operation->data.Apply(reference_box.size(), transform);
    }
    add(transform, is_animated);
  };
  add_operation(style.Translate(), style.HasCurrentTranslateAnimation());
  add_operation(style.Rotate(), style.HasCurrentRotateAnimation());
  add_operation(style.Scale(), style.HasCurrentScaleAnimation());
  gfx::Transform offset;
  ApplyTransform(style, offset, &box, reference_box,
                 ComputedStyle::kExcludeTransformOperations,
                 ComputedStyle::kExcludeTransformOrigin,
                 ComputedStyle::kIncludeMotionPath,
                 ComputedStyle::kExcludeIndependentTransformProperties);
  add(offset, /*is_animated=*/false);
  gfx::Transform transform;
  ApplyTransform(style, transform, &box, reference_box,
                 ComputedStyle::kIncludeTransformOperations,
                 ComputedStyle::kExcludeTransformOrigin,
                 ComputedStyle::kExcludeMotionPath,
                 ComputedStyle::kExcludeIndependentTransformProperties);
  add(transform, style.HasCurrentTransformAnimation());
  return transforms;
}

// ScrollTranslation(): how far what is in a scroll container is from where it
// is in the scrollable overflow. It moves too as the overflow grows on the side
// that the container doesn't start on.
std::optional<gfx::Vector2dF> ScrollTranslationOf(const LayoutBox& box) {
  if (!box.IsScrollContainer()) {
    return std::nullopt;
  }
  if (const ScrollableArea* const area = box.GetScrollableArea()) {
    return area->HasScrollNode()
               ? std::optional(
                     -area->ScrollOffsetToPosition(area->GetScrollOffset())
                          .OffsetFromOrigin())
               : std::nullopt;
  }
  const gfx::Point origin = ScrollOrigin(box);
  return origin.IsOrigin()
             ? std::nullopt
             : std::optional(-gfx::Vector2dF(origin.OffsetFromOrigin()));
}

// Whether `box` is fixed to a viewport that has something to scroll to, whether
// or not the user can scroll there.
bool IsFixedInScroller(const LayoutBox& box) {
  if (!box.IsFixedToView()) {
    return false;
  }
  const LayoutView& view = *box.View();
  const Scrollbars* const scrollbars = view.GetScrollbars();
  return scrollbars && scrollbars->HasOverflow(view);
}

// Whether `object` needs one of ObjectPaintProperties beside those of its
// contents.
bool NeedsPropertiesOfItsOwn(const LayoutObject& object,
                             const PaintProperties::Nodes& nodes) {
  const ComputedStyle& style = object.Style();
  if (nodes.paint_offset_translation || HasTransformRelatedProperty(object) ||
      HasCSSClip(object) ||
      style.BackfaceVisibility() == EBackfaceVisibility::kHidden) {
    return true;
  }
  return HasLayer(object) &&
         (style.HasNonInitialOpacity() || style.HasNonInitialFilter() ||
          style.HasNonInitialBackdropFilter() || style.HasBlendMode() ||
          style.HasMask() || style.HasClipPath() || HasReflection(object));
}

bool IsOpacityZero(const LayoutObject& object) {
  return object.Style().Opacity() == 0 &&
         (object.IsSVGChild() || HasLayer(object));
}

bool IsMulticolContainer(const LayoutObject& object) {
  const auto* const block_flow = DynamicTo<LayoutBlockFlow>(object);
  return block_flow && block_flow->IsMulticolContainer();
}

}  // namespace

// PrePaintTreeWalk, with the parts of PaintPropertyTreeBuilder and of
// PaintInvalidator that shifts take.
class LayoutShifts::Walker {
  CPPGC_STACK_ALLOCATED();

 public:
  Walker(const LayoutView& view,
         const HeapValueVector<Place>& old_places,
         HeapValueVector<Place>& new_places,
         PaintProperties& paint_properties,
         InkOverflow& ink_overflow,
         Client& client)
      : view_(view),
        old_places_(old_places),
        new_places_(new_places),
        paint_properties_(paint_properties),
        ink_overflow_(ink_overflow),
        client_(client) {}

  void Walk() {
    // The boxes are gone over without a call for each: a page can nest them
    // deeper than the stack.
    std::vector<Context> contexts = {ContextForFrame()};
    const LayoutObject* object = &view_;
    while (object) {
      Context context = contexts.back();
      Visit(*object, context);
      if (const LayoutObject* const child =
              object->ChildPaintBlockedByDisplayLock()
                  ? nullptr
                  : object->SlowFirstChild()) {
        contexts.push_back(std::move(context));
        object = child;
        continue;
      }
      while (object != &view_ && !object->NextSibling()) {
        object = object->Parent();
        contexts.pop_back();
      }
      object = object == &view_ ? nullptr : object->NextSibling();
    }
  }

 private:
  // PaintPropertyTreeBuilderFragmentContext::ContainingBlockContext: what has
  // changed since the last look between a box and its layout shift root.
  struct Deltas {
    // The offsets that spaces start at.
    PhysicalOffset additional_offset;
    gfx::Vector2dF scroll_translation;
    // What ScrollOrigin() has of that, which the paint offsets here leave out.
    gfx::Vector2dF scroll_origin;
    gfx::Vector2dF scroll_anchor_adjustment;
    // Whether it was another root before.
    bool has_other_root = false;
  };

  // LayoutShiftTracker::ContainingBlockScope: the block that a text is in.
  struct ContainingBlock {
    PhysicalSize old_size;
    PhysicalSize new_size;
    PhysicalRect old_rect;
    PhysicalRect new_rect;
  };

  // Of what is in a box.
  struct Context {
    Deltas current;
    Deltas absolute_position;
    Deltas fixed_position;
    // Of 2D translations.
    gfx::Vector2dF translation_2d;
    bool is_opacity_zero = false;
    // In columns, of which nothing is told.
    bool is_inside_opaque_root = false;
    std::optional<ContainingBlock> containing_block;

    // Of the box itself: the space that it is in, whether the next look tells
    // nothing of it, and how far it moved in its space.
    raw_ptr<const PaintProperties::TransformNode> parent_transform = nullptr;
    bool parent_skips_next = true;
    PhysicalOffset parent_movement;
  };

  // What the boxes around the frame say. Blink goes over those of a page and of
  // the frames in its process in one walk.
  Context ContextForFrame() const {
    Context context;
    const LayoutView* view = &view_;
    while (true) {
      Frame* const frame = view->GetDocument().GetFrame();
      if (!frame || &event_handling_util::LocalRootOf(*frame) == frame) {
        return context;
      }
      const LayoutBox* const owner = OwnerLayoutBox(*view);
      if (!owner) {
        return context;
      }
      for (const LayoutObject* object = owner; object;
           object = object->Parent()) {
        context.is_opacity_zero |= IsOpacityZero(*object);
        // Columns only count while they have a new layout too, as they do in
        // Chrome when it first sees a document in one of their frames.
        context.is_inside_opaque_root |=
            old_places_.empty() && IsMulticolContainer(*object);
      }
      view = owner->View();
    }
  }

  // Null for a box that was not there.
  const Place* OldPlaceOf(const LayoutObject& object) {
    // Mostly they are the same boxes in the same order.
    if (next_old_place_ < old_places_.size() &&
        old_places_[next_old_place_].object == &object) {
      return &old_places_[next_old_place_++];
    }
    if (!old_indexes_) {
      old_indexes_.emplace();
      for (size_t i = 0; i < old_places_.size(); ++i) {
        if (const LayoutObject* const old_object = old_places_[i].object) {
          old_indexes_->insert_or_assign(old_object, i);
        }
      }
    }
    const auto found = old_indexes_->find(&object);
    if (found == old_indexes_->end()) {
      return nullptr;
    }
    next_old_place_ = found->second + 1;
    return &old_places_[found->second];
  }

  // LayoutShiftTracker::NeedsToTrack().
  bool NeedsToTrack(const LayoutObject& object,
                    const PhysicalRect& visual_overflow_rect,
                    const Context& context) const {
    // SVG elements don't participate in the normal layout algorithms and are
    // more likely to be used for animations. The columns of a table are never
    // looked at.
    if (object.IsSVGChild() || object.IsLayoutTableCol() ||
        object.Style().Visibility() != EVisibility::kVisible) {
      return false;
    }
    if (object.IsText()) {
      return context.containing_block && !object.IsBR() &&
             !object.Style().GetFont()->GetFont().ShouldSkipDrawing();
    }
    const auto* const box = DynamicTo<LayoutBox>(object);
    if (!box) {
      return false;
    }
    // Normally we paint by snapping to whole pixels, so rects smaller than half
    // a pixel may be invisible.
    if (visual_overflow_rect.Width() < 0.5 ||
        visual_overflow_rect.Height() < 0.5) {
      return false;
    }
    // The style may ask for it where it can't be, as that of a row of a table.
    const Element* const element = box->GetElement();
    const DisplayLockContext* const lock =
        element ? element->GetDisplayLockContext() : nullptr;
    if (lock && lock->IsAuto() && lock->IsLocked()) {
      return false;
    }
    // Anonymous boxes are no nodes to tell of, sticky ones move as something
    // scrolls, and a view can't move by itself.
    if (box->IsAnonymous() || box->IsStickyPositioned() ||
        box->IsLayoutView() || IsSliderThumb(box->GetNode())) {
      return false;
    }
    if (const auto* const block = DynamicTo<LayoutBlock>(box)) {
      // Just the simplest case. For more complex ones a page has `visibility:
      // hidden`.
      return block->FirstChild() || box->Style().HasBoxDecorationBackground() ||
             box->IsScrollContainer() ||
             HasVisualOverflowingEffect(box->Style());
    }
    return true;
  }

  void Visit(const LayoutObject& object, Context& context) {
    const Place* const old_place = OldPlaceOf(object);
    const Place old = old_place ? *old_place : Place();
    const PaintProperties::State state =
        paint_properties_.LocalBorderBox(object);
    const PaintProperties::Nodes nodes = paint_properties_.NodesOf(object);
    const auto* const box = DynamicTo<LayoutBox>(object);
    Deltas& current = context.current;

    Place place;
    place.object = &object;
    place.paint_offset = state.paint_offset;
    place.paint_offset_translation = nodes.paint_offset_translation;
    place.text_starting_point = old.text_starting_point;

    // PaintPropertyTreeBuilder::InitPaintProperties() and
    // FragmentPaintPropertyTreeBuilder::UpdateForSelf(). A space that moved
    // counts by the difference.
    if (object.IsBoxModelObject() && object.IsOutOfFlowPositioned()) {
      current = object.IsFixedPositioned() ? context.fixed_position
                                           : context.absolute_position;
    }
    if (old.paint_offset_translation) {
      current.additional_offset -=
          PhysicalOffset(*old.paint_offset_translation);
    }
    if (nodes.paint_offset_translation &&
        !old.assumes_paint_offset_translation) {
      current.additional_offset +=
          PhysicalOffset(*nodes.paint_offset_translation);
    }
    const CssTransforms transforms = CssTransformsOf(object);
    context.translation_2d += transforms.translation_2d - old.translation_2d;
    // The next look doesn't take the translations beside a root back.
    if (!transforms.has_root) {
      place.translation_2d = transforms.translation_2d;
    }
    context.is_opacity_zero |= IsOpacityZero(object);

    // IsLayoutShiftRoot(). For the box itself the nodes of its contents are
    // those that it had, unless it lost all that it had.
    const bool has_sticky_constraints =
        object.IsStickyPositioned() &&
        object.Style().HasStickyConstrainedPosition();
    const bool is_root_by_itself =
        object.IsLayoutView() || transforms.has_root ||
        IsA<LayoutSVGRoot>(object) || has_sticky_constraints ||
        (box && IsFixedInScroller(*box)) ||
        NeedsAnchorPositionScrollAdjustment(object);
    place.is_root_by_contents = nodes.isolates || nodes.clips_overflow;
    const auto update_root = [&current, &old](bool is_layout_shift_root) {
      if (is_layout_shift_root != old.is_layout_shift_root) {
        current.has_other_root = true;
      } else if (is_layout_shift_root) {
        current.has_other_root = false;
      }
    };
    update_root(
        is_root_by_itself ||
        (old.is_root_by_contents && (place.is_root_by_contents ||
                                     NeedsPropertiesOfItsOwn(object, nodes))));
    if (object.IsLayoutView()) {
      current = {.has_other_root = current.has_other_root};
      context.translation_2d = gfx::Vector2dF();
    }

    if (box && !object.IsSVGChild() && !object.IsLayoutView()) {
      place.size = box->StitchedSize();
      place.visual_overflow_rect = ink_overflow_.VisualOverflowRect(*box);
    }
    // Blink only looks at boxes that it laid out or put elsewhere, or that have
    // another offset in their space, so what stays as it is in a space that
    // moves tells of nothing, and what shows or hides a box counts from its
    // next change on.
    if (!old_place || old.is_of_old_box ||
        object.ShouldCheckLayoutForShifts() ||
        place.paint_offset != old.paint_offset || place.size != old.size ||
        place.visual_overflow_rect != old.visual_overflow_rect) {
      Track(object, state, old, place, context);
    } else {
      place.skips_next = old.skips_next;
    }
    object.ClearShouldCheckLayoutForShifts();
    context.parent_transform = state.transform;
    context.parent_skips_next = place.skips_next;
    context.parent_movement = place.paint_offset - old.paint_offset;

    // FragmentPaintPropertyTreeBuilder::UpdateForChildren().
    const std::optional<gfx::Vector2dF> scroll_translation =
        box ? ScrollTranslationOf(*box) : std::nullopt;
    if (scroll_translation) {
      place.scroll_translation = *scroll_translation;
      place.scroll_origin =
          gfx::Vector2dF(ScrollOrigin(*box).OffsetFromOrigin());
      current.scroll_translation =
          place.scroll_translation - old.scroll_translation;
      current.scroll_origin = place.scroll_origin - old.scroll_origin;
      if (ScrollableArea* const area = box->GetScrollableArea()) {
        current.scroll_anchor_adjustment +=
            area->TakePendingScrollAnchorAdjustment();
      }
    }
    if (object.IsBoxModelObject()) {
      if (object.CanContainAbsolutePositionObjects()) {
        context.absolute_position = current;
      }
      if (object.IsLayoutView() || object.CanContainFixedPositionObjects()) {
        context.fixed_position = current;
      }
    }
    place.is_layout_shift_root = is_root_by_itself || place.is_root_by_contents;
    update_root(place.is_layout_shift_root);
    if (old.is_layout_shift_root || place.is_layout_shift_root) {
      // A root may have an offset that is not zero, whose change is not one of
      // what is in it.
      current.additional_offset = old.paint_offset - place.paint_offset;
      context.translation_2d = gfx::Vector2dF();
      if (!scroll_translation) {
        current.scroll_translation = gfx::Vector2dF();
        current.scroll_origin = gfx::Vector2dF();
        current.scroll_anchor_adjustment = gfx::Vector2dF();
      }
    }
    new_places_.push_back(place);
  }

  // PaintInvalidator::UpdateLayoutShiftTracking(), of an object that Blink
  // checks.
  void Track(const LayoutObject& object,
             const PaintProperties::State& state,
             const Place& old,
             Place& place,
             Context& context) {
    if (context.is_opacity_zero || context.is_inside_opaque_root ||
        !NeedsToTrack(object, place.visual_overflow_rect, context)) {
      return;
    }

    // Where it would have been before by the spaces as they are now. See
    // core/layout/layout-shift-tracker-old-paint-offset.md in Blink.
    const Deltas& current = context.current;
    const PhysicalOffset old_paint_offset =
        old.paint_offset - current.additional_offset -
        PhysicalOffset::FromVector2dFRound(context.translation_2d +
                                           current.scroll_translation +
                                           current.scroll_origin);
    if (const auto* const text = DynamicTo<LayoutText>(object)) {
      TrackText(*text, state, old_paint_offset, old, place, context);
      return;
    }

    const auto& box = To<LayoutBox>(object);
    PhysicalRect new_rect = place.visual_overflow_rect;
    new_rect.Move(place.paint_offset);
    PhysicalRect old_rect = old.visual_overflow_rect;
    old_rect.Move(old_paint_offset);

    const auto* const block_flow = DynamicTo<LayoutBlockFlow>(box);
    context.is_inside_opaque_root |= IsMulticolContainer(box);
    if (block_flow && block_flow->ChildrenInline() &&
        block_flow->FirstChild()) {
      context.containing_block = ContainingBlock{
          .old_size = old.size,
          .new_size = place.size,
          .old_rect = old_rect,
          .new_rect = new_rect,
      };
    }

    place.skips_next = false;
    if (old.skips_next || current.has_other_root || new_rect.IsEmpty() ||
        old_rect.IsEmpty()) {
      return;
    }
    // What has a layer of its own may be outside of the boxes around it. A box
    // that moved along with the one around it, in the same space, is a part of
    // that one's move.
    if (HasSelfPaintingLayer(object) || context.parent_skips_next ||
        context.parent_transform != state.transform ||
        context.parent_movement != place.paint_offset - old.paint_offset) {
      TellOfShift(object, state, old_rect, new_rect,
                  StartingPoint(old_paint_offset, box, old.size),
                  StartingPoint(place.paint_offset, box, place.size), context);
    }
  }

  void TrackText(const LayoutText& text,
                 const PaintProperties::State& state,
                 const PhysicalOffset& old_paint_offset,
                 const Place& old,
                 Place& place,
                 const Context& context) {
    place.skips_next = old.skips_next;
    const TextStart start = TextStartOf(text);
    place.text_starting_point = start.starting_point;
    if (!old.text_starting_point ||
        *old.text_starting_point == start.starting_point ||
        context.current.has_other_root) {
      return;
    }

    // LayoutShiftTracker::NotifyTextPrePaint().
    const ContainingBlock& block = *context.containing_block;
    const WritingDirectionMode writing_direction =
        text.Style().GetWritingDirection();
    const PhysicalOffset old_starting_point =
        old_paint_offset +
        old.text_starting_point->ConvertToPhysical(
            writing_direction, block.old_size, PhysicalSize());
    const PhysicalOffset new_starting_point =
        place.paint_offset +
        start.starting_point.ConvertToPhysical(writing_direction,
                                               block.new_size, PhysicalSize());
    const PhysicalRect old_rect =
        RectBelowStartingPoint(block.old_rect, old_starting_point,
                               start.logical_height, writing_direction);
    const PhysicalRect new_rect =
        RectBelowStartingPoint(block.new_rect, new_starting_point,
                               start.logical_height, writing_direction);
    if (!old_rect.IsEmpty() && !new_rect.IsEmpty()) {
      TellOfShift(text, state, old_rect, new_rect,
                  gfx::PointF(old_starting_point),
                  gfx::PointF(new_starting_point), context);
    }
  }

  // LayoutShiftTracker::ObjectShifted().
  void TellOfShift(const LayoutObject& object,
                   const PaintProperties::State& state,
                   const PhysicalRect& old_rect,
                   const PhysicalRect& new_rect,
                   const gfx::PointF& old_starting_point,
                   const gfx::PointF& new_starting_point,
                   const Context& context) {
    const float threshold = kMovementThreshold * object.Style().EffectiveZoom();
    const gfx::Vector2dF& translation = context.translation_2d;
    const gfx::Vector2dF& scroll = context.current.scroll_translation;
    // It has to move also without the transforms, the scroll or both, which
    // count for no shift, and may do away with one.
    for (const gfx::Vector2dF& offset :
         {gfx::Vector2dF(), translation, scroll,
          scroll + context.current.scroll_anchor_adjustment,
          scroll + translation}) {
      if (EqualWithinMovementThreshold(old_starting_point + offset,
                                       new_starting_point, threshold)) {
        return;
      }
    }

    const PaintProperties::State root_state =
        paint_properties_.LocalBorderBox(view_);
    const auto [cached_clip_rect, is_new_clip] =
        clip_rects_.try_emplace(state.clip);
    if (is_new_clip) {
      cached_clip_rect->second =
          paint_properties_.ClipRectBelow(state, root_state);
    }
    std::optional<gfx::RectF> clip_rect = cached_clip_rect->second;
    const Frame* const frame = view_.GetDocument().GetFrame();
    if (frame && !frame->Parent()) {
      const gfx::RectF viewport{
          gfx::SizeF(FrameScrolling::VisibleViewportSize(view_.GetDocument()))};
      clip_rect =
          clip_rect ? gfx::IntersectRects(*clip_rect, viewport) : viewport;
    }
    const auto visible = [&clip_rect](const gfx::RectF& rect) {
      return clip_rect ? gfx::IntersectRects(rect, *clip_rect) : rect;
    };

    const gfx::Transform transform =
        paint_properties_
            .SourceToDestinationProjection(*state.transform,
                                           *root_state.transform)
            .value_or(gfx::Transform());
    // TODO(crbug.com/1187979): Shift by the scroll to keep backward
    // compatibility in https://crrev.com/c/2754969.
    gfx::PointF old_point = transform.MapPoint(old_starting_point + scroll);
    const gfx::PointF new_point = transform.MapPoint(new_starting_point);
    if (EqualWithinMovementThreshold(old_point, new_point, threshold)) {
      return;
    }
    gfx::RectF old_rect_in_root(old_rect);
    old_rect_in_root.Offset(scroll);
    const gfx::RectF visible_old_rect =
        visible(transform.MapRect(old_rect_in_root));
    const gfx::RectF visible_new_rect =
        visible(transform.MapRect(gfx::RectF(new_rect)));
    const bool is_old_seen = !gfx::ToRoundedRect(visible_old_rect).IsEmpty();
    const bool is_new_seen = !gfx::ToRoundedRect(visible_new_rect).IsEmpty();
    if (!is_old_seen && !is_new_seen) {
      return;
    }
    const float distance = std::max(fabsf(new_point.x() - old_point.x()),
                                    fabsf(new_point.y() - old_point.y()));
    // One that comes into view or goes out of it in the inline direction only
    // doesn't count.
    if (!is_old_seen || !is_new_seen) {
      if (object.IsHorizontalWritingMode()) {
        old_point.set_x(new_point.x());
      } else {
        old_point.set_y(new_point.y());
      }
      if (EqualWithinMovementThreshold(old_point, new_point, threshold)) {
        return;
      }
    }
    if (isfinite(distance)) {
      client_.DidShift(object, visible_old_rect, visible_new_rect, distance);
    }
  }

  const LayoutView& view_;
  const HeapValueVector<Place>& old_places_;
  HeapValueVector<Place>& new_places_;
  PaintProperties& paint_properties_;
  InkOverflow& ink_overflow_;
  Client& client_;

  size_t next_old_place_ = 0;
  // Made once a box is not where it is looked for first. The old places are not
  // collected while it is there, as they are on the stack.
  std::optional<std::unordered_map<const LayoutObject*, size_t>> old_indexes_;
  // GeometryMapperClipCache: what the clips up to each leave in the view.
  std::unordered_map<const PaintProperties::ClipNode*,
                     std::optional<gfx::RectF>>
      clip_rects_;
};

LayoutShifts::Place::Place() = default;
LayoutShifts::Place::Place(const Place&) = default;
LayoutShifts::Place& LayoutShifts::Place::operator=(const Place&) = default;
LayoutShifts::Place::~Place() = default;

void LayoutShifts::Place::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(object);
}

LayoutShifts::LayoutShifts() = default;
LayoutShifts::~LayoutShifts() = default;

void LayoutShifts::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(places_);
}

void LayoutShifts::Look(const LayoutView& view,
                        PaintProperties& paint_properties,
                        InkOverflow& ink_overflow,
                        Client& client) {
  const HeapValueVector<Place> old_places = std::move(places_);
  places_ = {};
  places_.reserve(old_places.size());
  indexes_.reset();
  Walker(view, old_places, places_, paint_properties, ink_overflow, client)
      .Walk();
}

std::optional<LayoutShifts::Geometry> LayoutShifts::GeometryOf(
    const LayoutObject& object) {
  if (!object.IsBox() || places_.empty()) {
    return std::nullopt;
  }
  if (!indexes_) {
    indexes_.emplace();
    indexes_->reserve(places_.size());
    for (size_t i = 0; i < places_.size(); ++i) {
      if (const LayoutObject* const old_object = places_[i].object) {
        indexes_->insert_or_assign(old_object, i);
      }
    }
  }
  const auto found = indexes_->find(&object);
  if (found == indexes_->end()) {
    return std::nullopt;
  }
  const Place& place = places_[found->second];
  if (place.object != &object || place.skips_next ||
      (place.visual_overflow_rect.IsEmpty() && place.size.IsEmpty())) {
    return std::nullopt;
  }
  return Geometry{.paint_offset = place.paint_offset,
                  .size = place.size,
                  .visual_overflow_rect = place.visual_overflow_rect,
                  .has_paint_offset_translation =
                      place.paint_offset_translation.has_value()};
}

void LayoutShifts::SetGeometry(const LayoutObject& new_object,
                               const Geometry& geometry) {
  Place place;
  place.object = &new_object;
  place.paint_offset = geometry.paint_offset;
  place.size = geometry.size;
  place.visual_overflow_rect = geometry.visual_overflow_rect;
  place.skips_next = false;
  place.assumes_paint_offset_translation =
      geometry.has_paint_offset_translation;
  place.is_of_old_box = true;
  if (indexes_) {
    indexes_->insert_or_assign(&new_object, places_.size());
  }
  places_.push_back(place);
}

}  // namespace mitto
