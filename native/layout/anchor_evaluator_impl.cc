// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_evaluator_impl.cc

#include "mitto/layout/anchor_evaluator_impl.h"

#include <algorithm>

#include "base/auto_reset.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "base/types/optional_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/anchor_position_scroll_data.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_layout_algorithm.h"
#include "mitto/layout/grid/layout_grid.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

CssValueId PhysicalAnchorValueUsing(CssValueId x,
                                    CssValueId flipped_x,
                                    CssValueId y,
                                    CssValueId flipped_y,
                                    WritingDirectionMode writing_direction,
                                    bool is_y_axis) {
  if (is_y_axis) {
    return writing_direction.IsFlippedY() ? flipped_y : y;
  }
  return writing_direction.IsFlippedX() ? flipped_x : x;
}

// The logical <anchor-side> keywords map to one of the physical keywords
// depending on the property the function is being used in and the writing mode.
// https://drafts.csswg.org/css-anchor-1/#anchor-pos
CssValueId PhysicalAnchorValueFromLogicalOrAuto(
    CssValueId anchor_value,
    WritingDirectionMode writing_direction,
    WritingDirectionMode self_writing_direction,
    bool is_y_axis) {
  switch (anchor_value) {
    case CssValueId::kSelfStart:
      writing_direction = self_writing_direction;
      [[fallthrough]];
    case CssValueId::kStart:
      return PhysicalAnchorValueUsing(CssValueId::kLeft, CssValueId::kRight,
                                      CssValueId::kTop, CssValueId::kBottom,
                                      writing_direction, is_y_axis);
    case CssValueId::kSelfEnd:
      writing_direction = self_writing_direction;
      [[fallthrough]];
    case CssValueId::kEnd:
      return PhysicalAnchorValueUsing(CssValueId::kRight, CssValueId::kLeft,
                                      CssValueId::kBottom, CssValueId::kTop,
                                      writing_direction, is_y_axis);
    default:
      return anchor_value;
  }
}

// https://drafts.csswg.org/css-anchor-position-1/#valdef-anchor-inside
// https://drafts.csswg.org/css-anchor-position-1/#valdef-anchor-outside
CssValueId PhysicalAnchorValueFromInsideOutside(CssValueId anchor_value,
                                                bool is_y_axis,
                                                bool is_right_or_bottom) {
  if (anchor_value != CssValueId::kInside &&
      anchor_value != CssValueId::kOutside) {
    return anchor_value;
  }
  const bool takes_right_or_bottom =
      is_right_or_bottom == (anchor_value == CssValueId::kInside);
  if (is_y_axis) {
    return takes_right_or_bottom ? CssValueId::kBottom : CssValueId::kTop;
  }
  return takes_right_or_bottom ? CssValueId::kRight : CssValueId::kLeft;
}

// Resolve `anchor_value` (part of an anchor() function) for the given anchor
// rectangle. Returns `nullopt` if the query is invalid (due to wrong axis).
std::optional<LayoutUnit> ResolveAnchorValue(
    PhysicalRect anchor_rect,
    CssValueId anchor_value,
    float percentage,
    LayoutUnit available_size,
    WritingDirectionMode container_writing_direction,
    WritingDirectionMode self_writing_direction,
    const PhysicalOffset& offset_to_padding_box,
    bool is_y_axis,
    bool is_right_or_bottom) {
  // Make the offset relative to the padding box, because the containing block
  // is formed by the padding edge.
  // https://www.w3.org/TR/CSS21/visudet.html#containing-block-details
  anchor_rect.offset -= offset_to_padding_box;

  anchor_value = PhysicalAnchorValueFromLogicalOrAuto(
      anchor_value, container_writing_direction, self_writing_direction,
      is_y_axis);
  anchor_value = PhysicalAnchorValueFromInsideOutside(anchor_value, is_y_axis,
                                                      is_right_or_bottom);
  const LayoutUnit start = is_y_axis ? anchor_rect.Y() : anchor_rect.X();
  const LayoutUnit end = is_y_axis ? anchor_rect.Bottom() : anchor_rect.Right();
  LayoutUnit value;
  switch (anchor_value) {
    case CssValueId::kCenter:
      value = start + LayoutUnit::FromFloatRound((end - start) * 0.5);
      break;
    case CssValueId::kLeft:
    case CssValueId::kRight:
      if (is_y_axis) {
        return std::nullopt;  // Wrong axis.
      }
      value = anchor_value == CssValueId::kLeft ? start : end;
      break;
    case CssValueId::kTop:
    case CssValueId::kBottom:
      if (!is_y_axis) {
        return std::nullopt;  // Wrong axis.
      }
      value = anchor_value == CssValueId::kTop ? start : end;
      break;
    case CssValueId::kInvalid: {
      // The percentage is logical, between the `start` and `end` sides. Convert
      // to the physical percentage.
      // https://drafts.csswg.org/css-anchor-1/#anchor-pos
      if (is_y_axis ? container_writing_direction.IsFlippedY()
                    : container_writing_direction.IsFlippedX()) {
        percentage = 100 - percentage;
      }
      const LayoutUnit size =
          is_y_axis ? anchor_rect.Height() : anchor_rect.Width();
      value = start + LayoutUnit::FromFloatRound(size * percentage / 100);
      break;
    }
    default:
      NOTREACHED();
  }

  // The |value| is for the "start" side of insets. For the "end" side of
  // insets, return the distance from |available_size|.
  return is_right_or_bottom ? available_size - value : value;
}

// Resolve `anchor_size_value` (part of an anchor-size() function) for the given
// anchor size.
LayoutUnit ResolveAnchorSizeValue(const PhysicalSize& anchor_size,
                                  CssValueId anchor_size_value,
                                  WritingMode container_writing_mode,
                                  WritingMode self_writing_mode) {
  const LogicalSize logical_size =
      ToLogicalSize(anchor_size, container_writing_mode);
  const bool is_parallel = IsHorizontalWritingMode(container_writing_mode) ==
                           IsHorizontalWritingMode(self_writing_mode);
  switch (anchor_size_value) {
    case CssValueId::kInline:
      return logical_size.inline_size;
    case CssValueId::kBlock:
      return logical_size.block_size;
    case CssValueId::kWidth:
      return anchor_size.width;
    case CssValueId::kHeight:
      return anchor_size.height;
    case CssValueId::kSelfInline:
      return is_parallel ? logical_size.inline_size : logical_size.block_size;
    case CssValueId::kSelfBlock:
      return is_parallel ? logical_size.block_size : logical_size.inline_size;
    default:
      NOTREACHED();
  }
}

// Whether something from `anchor` up to `ancestor` is on a motion path that the
// place of the anchor there does not follow as Chrome does.
bool IsOnKnownGapOfMotionPath(const LayoutObject& anchor,
                              const LayoutObject& ancestor) {
  for (const LayoutObject* object = &anchor; object && object != &ancestor;
       object = object->Container()) {
    if (HasKnownGapOfMotionPath(*object)) {
      return true;
    }
  }
  return false;
}

// LayoutObject::ContainingScrollContainerLayer() for an axis: the nearest
// container of `object` that scrolls along it, or null where a scroll of the
// view does not move it.
const LayoutObject* ContainingScrollContainer(const LayoutObject& object,
                                              PhysicalAxis axis) {
  for (const LayoutObject* container =
           ContainerIgnoreLayoutViewForFixedPos(object);
       container;
       container = ContainerIgnoreLayoutViewForFixedPos(*container)) {
    if (container->IsScrollContainer() &&
        (axis == PhysicalAxis::kVertical
             ? container->Style().IsOverflowValueScrollableY()
             : container->Style().IsOverflowValueScrollableX())) {
      return container;
    }
  }
  return nullptr;
}

}  // namespace

AnchorEvaluatorImpl::AnchorEvaluatorImpl(
    const LayoutBox& query_box,
    const AnchorMap* anchor_map,
    const LayoutObject& containing_block,
    const LayoutObject* actual_containing_block,
    const GridLayoutData* grid_layout_data,
    WritingDirectionMode container_writing_direction,
    const LogicalSize& container_size,
    const LogicalRect& container_rect,
    const std::optional<LogicalRect>& scroll_rect)
    : query_box_(query_box),
      anchor_map_(anchor_map),
      containing_block_(containing_block),
      actual_containing_block_(actual_containing_block),
      grid_layout_data_(grid_layout_data),
      container_writing_direction_(container_writing_direction),
      container_size_(container_size),
      container_rect_(container_rect),
      scroll_rect_(scroll_rect) {}

AnchorEvaluatorImpl::~AnchorEvaluatorImpl() = default;

std::optional<LayoutUnit> AnchorEvaluatorImpl::Evaluate(
    const CssAnchorQuery& query,
    StyleTreeId tree,
    float percentage,
    const DefaultAnchorData& default_anchor,
    const std::optional<PositionAreaOffsets>& area) {
  const auto* const ident =
      DynamicTo<CssCustomIdentValue>(query.anchor_specifier.get());
  std::optional<ScopedCssName> scoped_name;
  if (ident) {
    scoped_name = ScopedCssName{.name = ident->Value(), .tree = tree};
  }
  const ScopedCssName* const name = base::OptionalToPtr(scoped_name);
  const auto* const keyword = DynamicTo<CssIdentifierValue>(query.value.get());
  const CssValueId value = keyword ? keyword->value_id() : CssValueId::kInvalid;
  switch (query.type) {
    case CssAnchorQuery::Type::kAnchor:
      return EvaluateAnchor(name, value, percentage, default_anchor, area);
    case CssAnchorQuery::Type::kAnchorSize:
      return EvaluateAnchorSize(name, value, default_anchor);
  }
}

const AnchorReference* AnchorEvaluatorImpl::FindAnchor(
    const ScopedCssName* name,
    const DefaultAnchorData& default_anchor) const {
  if (!anchor_map_) {
    return nullptr;
  }
  if (!name) {
    switch (default_anchor.GetType()) {
      case DefaultAnchorData::Type::kNone:
        return nullptr;
      case DefaultAnchorData::Type::kAuto: {
        const Node* const node = query_box_.GetNode();
        const Element* const anchor =
            node && node->IsElementNode()
                ? static_cast<const Element*>(node)->ImplicitAnchorElement()
                : nullptr;
        return anchor ? FindAnchor(AnchorKey::ForImplicitAnchor(*anchor))
                      : nullptr;
      }
      case DefaultAnchorData::Type::kName:
        name = &default_anchor.Name();
        break;
    }
  }
  return FindAnchor(AnchorKey::ForName(*name, query_box_));
}

const AnchorReference* AnchorEvaluatorImpl::FindAnchor(
    const AnchorKey& key) const {
  const AnchorReference* const reference =
      anchor_map_->Find(query_box_, actual_containing_block_, key);
  did_resolve_anchor_with_running_transform_animation_ |=
      reference && reference->HasRunningTransformAnimation();
  if (reference &&
      query_box_.GetDocument().GetDisplayLockDocumentState() != nullptr) {
    // AnchorReference::GetDisplayLocks().
    for (const LayoutObject* object = reference->GetLayoutObject();
         object && object != &containing_block_; object = object->Container()) {
      Element* const element = object->GetElement();
      if (element && element->GetDisplayLockContext() &&
          std::none_of(elements_with_lock_of_anchors_.begin(),
                       elements_with_lock_of_anchors_.end(),
                       [element](const cppgc::Member<Element>& each) {
                         return each.Get() == element;
                       })) {
        elements_with_lock_of_anchors_.push_back(element);
      }
    }
  }
  return reference;
}

const AnchorReference* AnchorEvaluatorImpl::FindAnchorForPlace(
    const ScopedCssName* name,
    const DefaultAnchorData& default_anchor) const {
  const AnchorReference* const reference = FindAnchor(name, default_anchor);
  if (reference && IsOnKnownGapOfMotionPath(*reference->GetLayoutObject(),
                                            containing_block_)) {
    query_box_.View()->SetHasStandInLayout();
  }
  return reference;
}

const LayoutObject* AnchorEvaluatorImpl::DefaultAnchor(
    const DefaultAnchorData& default_anchor) const {
  const AnchorReference* const reference =
      FindAnchor(/*name=*/nullptr, default_anchor);
  return reference ? reference->GetLayoutObject() : nullptr;
}

bool AnchorEvaluatorImpl::AllowAnchor() const {
  switch (mode()) {
    case Mode::kLeft:
    case Mode::kRight:
    case Mode::kTop:
    case Mode::kBottom:
      return true;
    case Mode::kNone:
    case Mode::kWidth:
    case Mode::kHeight:
      return false;
  }
}

bool AnchorEvaluatorImpl::IsYAxis() const {
  return mode() == Mode::kTop || mode() == Mode::kBottom ||
         mode() == Mode::kHeight;
}

std::optional<LayoutUnit> AnchorEvaluatorImpl::EvaluateAnchor(
    const ScopedCssName* name,
    CssValueId side,
    float percentage,
    const DefaultAnchorData& default_anchor,
    const std::optional<PositionAreaOffsets>& area) {
  if (!AllowAnchor()) {
    return std::nullopt;
  }
  const AnchorReference* const reference =
      FindAnchorForPlace(name, default_anchor);
  if (!reference) {
    return std::nullopt;
  }

  const PhysicalRect containing_block_rect =
      WritingModeConverter(
          container_writing_direction_,
          ToPhysicalSize(container_size_,
                         container_writing_direction_.GetWritingMode()))
          .ToPhysical(AdjustedContainingBlockRect(
              area, /*has_default_anchor=*/DefaultAnchor(default_anchor)));
  const bool is_y_axis = IsYAxis();
  const std::optional<LayoutUnit> result = ResolveAnchorValue(
      CalculateAnchorRectWithScrollOffset(*reference), side, percentage,
      is_y_axis ? containing_block_rect.Height()
                : containing_block_rect.Width(),
      container_writing_direction_, query_box_.Style().GetWritingDirection(),
      containing_block_rect.offset, is_y_axis, IsRightOrBottom());
  bool& needs_scroll_adjustment =
      is_y_axis ? needs_scroll_adjustment_in_y_ : needs_scroll_adjustment_in_x_;
  if (result && !needs_scroll_adjustment) {
    needs_scroll_adjustment = ShouldUseScrollAdjustmentFor(
        *reference->GetLayoutObject(),
        is_y_axis ? PhysicalAxis::kVertical : PhysicalAxis::kHorizontal,
        default_anchor);
  }
  return result;
}

bool AnchorEvaluatorImpl::ShouldUseScrollAdjustmentFor(
    const LayoutObject& anchor,
    PhysicalAxis axis,
    const DefaultAnchorData& default_anchor) const {
  const LayoutObject* const default_anchor_object =
      DefaultAnchor(default_anchor);
  return &anchor == default_anchor_object ||
         ContainingScrollContainer(anchor, axis) ==
             (default_anchor_object
                  ? ContainingScrollContainer(*default_anchor_object, axis)
                  : nullptr);
}

PhysicalRect AnchorEvaluatorImpl::CalculateAnchorRectWithScrollOffset(
    const AnchorReference& reference) {
  const Element& anchor = reference.GetElement();
  std::optional<OutOfFlowData::ScrollOffsetPair> scroll_offsets;
  if (remembered_scroll_offsets_) {
    scroll_offsets = remembered_scroll_offsets_->GetOffsetsForAnchor(&anchor);
  }
  if (!scroll_offsets && used_scroll_offsets_) {
    scroll_offsets = used_scroll_offsets_->GetOffsetsForAnchor(&anchor);
  }
  if (!scroll_offsets) {
    const AnchorPositionScrollData::AdjustmentData data =
        AnchorPositionScrollData::ComputeAdjustmentContainersData(
            *query_box_.GetElement(), *reference.GetLayoutObject());
    scroll_offsets = OutOfFlowData::ScrollOffsetPair{
        .for_layout = data.accumulated_adjustment,
        .for_range_adjustment = data.accumulated_range_adjustment_offset};
  }

  if (!used_scroll_offsets_) {
    used_scroll_offsets_ = bindings::MakeGarbageCollected<
        OutOfFlowData::RememberedScrollOffsets>();
  }
  used_scroll_offsets_->SetOffsetsForAnchor(anchor, *scroll_offsets);

  PhysicalRect rect = reference.TransformedBoundingRect();
  rect.Move(-scroll_offsets->for_layout);
  return rect;
}

std::optional<LayoutUnit> AnchorEvaluatorImpl::EvaluateAnchorSize(
    const ScopedCssName* name,
    CssValueId size,
    const DefaultAnchorData& default_anchor) {
  if (!AllowAnchorSize()) {
    return std::nullopt;
  }
  const AnchorReference* const reference =
      FindAnchorForPlace(name, default_anchor);
  if (!reference) {
    return std::nullopt;
  }
  if (size == CssValueId::kInvalid) {
    size = IsYAxis() ? CssValueId::kHeight : CssValueId::kWidth;
  }
  return ResolveAnchorSizeValue(
      CalculateAnchorRectWithScrollOffset(*reference).size, size,
      container_writing_direction_.GetWritingMode(),
      query_box_.Style().GetWritingMode());
}

WritingDirectionMode AnchorEvaluatorImpl::ContainerWritingDirection() const {
  return container_writing_direction_;
}

std::optional<PhysicalOffset> AnchorEvaluatorImpl::ComputeAnchorCenterOffset(
    const DefaultAnchorData& default_anchor,
    const std::optional<PositionAreaOffsets>& area) {
  // It is not known yet whether anchor-center will be used at all.
  const base::AutoReset<bool> keep_x(&needs_scroll_adjustment_in_x_, true);
  const base::AutoReset<bool> keep_y(&needs_scroll_adjustment_in_y_, true);
  const auto center = [&](Mode side) {
    const Scope scope(side, this);
    return EvaluateAnchor(/*name=*/nullptr, CssValueId::kCenter,
                          /*percentage=*/0, default_anchor, area);
  };
  const std::optional<LayoutUnit> top = center(Mode::kTop);
  const std::optional<LayoutUnit> left = center(Mode::kLeft);
  CHECK_EQ(top.has_value(), left.has_value());
  if (!top) {
    return std::nullopt;
  }
  return PhysicalOffset(*left, *top);
}

PositionAreaOffsets::Side AnchorEvaluatorImpl::OffsetOfArea(
    Mode side,
    PositionAreaRegion region,
    PositionAreaRegion outer,
    PositionAreaRegion inner,
    const DefaultAnchorData& default_anchor) {
  if (region == PositionAreaRegion::kNone) {
    return {};
  }
  const auto value_of = [](PositionAreaRegion at) {
    switch (at) {
      case PositionAreaRegion::kTop:
        return CssValueId::kTop;
      case PositionAreaRegion::kBottom:
        return CssValueId::kBottom;
      case PositionAreaRegion::kLeft:
        return CssValueId::kLeft;
      case PositionAreaRegion::kRight:
        return CssValueId::kRight;
      default:
        NOTREACHED();
    }
  };
  PositionAreaOffsets::Side offset;
  offset.behaves_as_auto = region == outer;
  const Scope scope(side, this);
  const std::optional<LayoutUnit> value = EvaluateAnchor(
      /*name=*/nullptr, value_of(region == inner ? inner : outer),
      /*percentage=*/0, default_anchor, /*area=*/std::nullopt);
  // An area that goes out to the side takes in an anchor beyond it.
  if (value && (region != outer || *value <= LayoutUnit())) {
    offset.inset = *value;
  }
  return offset;
}

std::optional<PositionAreaOffsets>
AnchorEvaluatorImpl::ComputePositionAreaOffsets(
    const DefaultAnchorData& default_anchor) {
  DCHECK(!default_anchor.GetPositionArea().IsNone());
  if (!DefaultAnchor(default_anchor)) {
    return std::nullopt;
  }
  const PositionArea area = default_anchor.GetPositionArea().ToPhysical(
      container_writing_direction_, query_box_.Style().GetWritingDirection());
  using Region = PositionAreaRegion;
  return PositionAreaOffsets{
      .top = OffsetOfArea(Mode::kTop, area.First().start, Region::kTop,
                          Region::kBottom, default_anchor),
      .right = OffsetOfArea(Mode::kRight, area.Second().end, Region::kRight,
                            Region::kLeft, default_anchor),
      .bottom = OffsetOfArea(Mode::kBottom, area.First().end, Region::kBottom,
                             Region::kTop, default_anchor),
      .left = OffsetOfArea(Mode::kLeft, area.Second().start, Region::kLeft,
                           Region::kRight, default_anchor)};
}

LogicalRect AnchorEvaluatorImpl::AdjustedContainingBlockRect(
    const std::optional<PositionAreaOffsets>& area,
    bool has_default_anchor) const {
  LogicalRect rect =
      has_default_anchor && scroll_rect_ ? *scroll_rect_ : container_rect_;

  // Apply the grid area if needed.
  if (const auto* const grid = DynamicTo<LayoutGrid>(containing_block_)) {
    const ComputedStyle& style = grid->Style();
    rect = GridLayoutAlgorithm::ComputeOutOfFlowItemContainingRect(
        grid->CachedPlacementData(),
        grid_layout_data_ ? *grid_layout_data_ : *grid->LayoutData(), style,
        rect,
        bindings::MakeGarbageCollected<GridItemData>(
            BlockNode(const_cast<LayoutBox*>(&query_box_)), style));
  }

  // Reduce it to the part that position-area picks.
  if (area) {
    rect.Contract(PhysicalBoxStrut(area->top.inset, area->right.inset,
                                   area->bottom.inset, area->left.inset)
                      .ConvertToLogical(container_writing_direction_));
  }
  DCHECK_GE(rect.size.inline_size, LayoutUnit());
  DCHECK_GE(rect.size.block_size, LayoutUnit());
  return rect;
}

}  // namespace mitto
