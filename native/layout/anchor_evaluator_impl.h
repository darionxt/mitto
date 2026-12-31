// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_evaluator_impl.h

#ifndef MITTO_LAYOUT_ANCHOR_EVALUATOR_IMPL_H_
#define MITTO_LAYOUT_ANCHOR_EVALUATOR_IMPL_H_

#include <optional>
#include <string>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/style/anchor_evaluator.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class AnchorKey;
class AnchorMap;
class AnchorReference;
enum class CssValueId : uint16_t;
struct CssAnchorQuery;
class Element;
class GridLayoutData;
class LayoutBox;
class LayoutObject;

// Answers the anchor queries in the style of a positioned box, for which layout
// knows the anchors that its containing block holds.
class AnchorEvaluatorImpl final : public AnchorEvaluator {
  CPPGC_STACK_ALLOCATED();

 public:
  // `anchor_map` is that of the containing block, whose border box is as large
  // as `container_size`, or null. `grid_layout_data` is of a grid whose layout
  // goes on, or null. `container_rect` is the padding box of the containing
  // block, and `scroll_rect` what can be scrolled to of it, if it scrolls.
  // `actual_containing_block` is that of a box in columns, for AnchorMap::Find.
  AnchorEvaluatorImpl(const LayoutBox& query_box,
                      const AnchorMap* anchor_map,
                      const LayoutObject& containing_block,
                      const LayoutObject* actual_containing_block,
                      const GridLayoutData* grid_layout_data,
                      WritingDirectionMode container_writing_direction,
                      const LogicalSize& container_size,
                      const LogicalRect& container_rect,
                      const std::optional<LogicalRect>& scroll_rect);
  ~AnchorEvaluatorImpl();

  // Returns true if any anchor reference in the axis is in the same scroll
  // container for that axis as the default anchor, in which case we need scroll
  // adjustment in the axis after layout.
  bool NeedsScrollAdjustmentInX() const {
    return needs_scroll_adjustment_in_x_;
  }
  bool NeedsScrollAdjustmentInY() const {
    return needs_scroll_adjustment_in_y_;
  }

  // The scroll offsets by which it takes the place of an anchor, or null for
  // those of now.
  void SetRememberedScrollOffsets(
      const OutOfFlowData::RememberedScrollOffsets* offsets) {
    remembered_scroll_offsets_ = offsets;
  }
  // Those that it went by, or null for none.
  OutOfFlowData::RememberedScrollOffsets* UsedScrollOffsets() const {
    return used_scroll_offsets_;
  }
  void SetUsedScrollOffsets(OutOfFlowData::RememberedScrollOffsets* offsets) {
    used_scroll_offsets_ = offsets;
  }

  // AnchorEvaluator:
  std::optional<LayoutUnit> Evaluate(
      const CssAnchorQuery& query,
      StyleTreeId tree,
      float percentage,
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) override;
  std::optional<PositionAreaOffsets> ComputePositionAreaOffsets(
      const DefaultAnchorData& default_anchor) override;
  WritingDirectionMode ContainerWritingDirection() const override;
  std::optional<PhysicalOffset> ComputeAnchorCenterOffset(
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) override;

  // The box of the default anchor, or null for none.
  const LayoutObject* DefaultAnchor(
      const DefaultAnchorData& default_anchor) const;

  // Whether an anchor that it found so far has a transform that an animation
  // has, or is in a box that does.
  bool DidResolveAnchorWithRunningTransformAnimation() const {
    return did_resolve_anchor_with_running_transform_animation_;
  }

  // GetDisplayLocksAffectedByAnchors(): the elements with a DisplayLockContext
  // that an anchor which it found so far is in, or is, below the containing
  // block, each once.
  const HeapValueVector<cppgc::Member<Element>>& ElementsWithLockOfAnchors()
      const {
    return elements_with_lock_of_anchors_;
  }

  // The containing block of the box, which in a grid is the area that its lines
  // give, in the part that position-area picks.
  // See: https://drafts.csswg.org/css-position/#original-cb
  LogicalRect AdjustedContainingBlockRect(
      const std::optional<PositionAreaOffsets>& area,
      bool has_default_anchor) const;

 private:
  // The anchor of a name, or the default one for null.
  const AnchorReference* FindAnchor(
      const ScopedCssName* name,
      const DefaultAnchorData& default_anchor) const;
  const AnchorReference* FindAnchor(const AnchorKey& key) const;
  // The same to go by its place, which a motion path may keep from being
  // Chrome's.
  const AnchorReference* FindAnchorForPlace(
      const ScopedCssName* name,
      const DefaultAnchorData& default_anchor) const;
  // `side` is kInvalid for a percentage.
  std::optional<LayoutUnit> EvaluateAnchor(
      const ScopedCssName* name,
      CssValueId side,
      float percentage,
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area);
  // `size` is kInvalid where the query names none.
  std::optional<LayoutUnit> EvaluateAnchorSize(
      const ScopedCssName* name,
      CssValueId size,
      const DefaultAnchorData& default_anchor);
  bool ShouldUseScrollAdjustmentFor(
      const LayoutObject& anchor,
      PhysicalAxis axis,
      const DefaultAnchorData& default_anchor) const;
  // Where the anchor is with the scrollers around it scrolled as far as the
  // layout goes by.
  PhysicalRect CalculateAnchorRectWithScrollOffset(
      const AnchorReference& reference);
  // How far the area is from a side of the containing block: `outer` is the
  // region at that side, and `inner` the one at the other.
  PositionAreaOffsets::Side OffsetOfArea(
      Mode side,
      PositionAreaRegion region,
      PositionAreaRegion outer,
      PositionAreaRegion inner,
      const DefaultAnchorData& default_anchor);

  bool AllowAnchor() const;
  bool AllowAnchorSize() const { return mode() != Mode::kNone; }
  bool IsYAxis() const;
  bool IsRightOrBottom() const {
    return mode() == Mode::kRight || mode() == Mode::kBottom;
  }

  const LayoutBox& query_box_;
  const AnchorMap* const anchor_map_;
  const LayoutObject& containing_block_;
  const LayoutObject* const actual_containing_block_;
  const GridLayoutData* const grid_layout_data_;
  const WritingDirectionMode container_writing_direction_;
  const LogicalSize container_size_;
  const LogicalRect container_rect_;
  const std::optional<LogicalRect> scroll_rect_;
  mutable bool did_resolve_anchor_with_running_transform_animation_ = false;
  bool needs_scroll_adjustment_in_x_ = false;
  bool needs_scroll_adjustment_in_y_ = false;
  const OutOfFlowData::RememberedScrollOffsets* remembered_scroll_offsets_ =
      nullptr;
  OutOfFlowData::RememberedScrollOffsets* used_scroll_offsets_ = nullptr;
  mutable HeapValueVector<cppgc::Member<Element>>
      elements_with_lock_of_anchors_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_ANCHOR_EVALUATOR_IMPL_H_
