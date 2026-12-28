// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a positioned box goes along with the scrollers around its default
// anchor: https://drafts.csswg.org/css-anchor-position-1/#scroll
//
// Upstream: third_party/blink/renderer/core/layout/anchor_position_scroll_data.h
// Upstream: third_party/blink/renderer/core/layout/anchor_position_scroll_data.cc

#ifndef MITTO_LAYOUT_ANCHOR_POSITION_SCROLL_DATA_H_
#define MITTO_LAYOUT_ANCHOR_POSITION_SCROLL_DATA_H_

#include <stdint.h>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/post_layout_snapshot_client.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/non_overflowing_scroll_range.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class LayoutObject;

// What moves the anchor of a box from its place in layout.
struct ScrollAdjustmentContainer {
  CPPGC_DISALLOW_NEW();

 public:
  // A box can be each of them.
  enum class Type : uint8_t { kScroller, kSticky, kAnchored };

  bool operator==(const ScrollAdjustmentContainer& other) const;
  void Trace(cppgc::Visitor* visitor) const;

  cppgc::Member<const LayoutObject> box;
  Type type = Type::kScroller;
  // The element of the box, and whether it is in hidden content that a read has
  // opened. Blink keeps such a box, which here is another after each change.
  cppgc::Member<const Element> element;
  bool is_in_hidden_content = false;
};

// Created for each anchor-positioned element.
//
// To adjust the location of the anchor-positioned element based on scroll,
// sticky and anchor-positioning offsets between this element and the anchor,
// this class stores a snapshot of all the scroll adjustment containers [1] of
// the anchor up to the containing block (exclusively) of the anchor-positioned
// element, along the containing block hierarchy. Note that "containing block"
// is in the spec meaning, which corresponds to LayoutObject::Container()
// instead of ContainingBlock().
//
// [1] An element is a scroll adjustment container if it is a scroll container,
// has sticky position, or is anchor-positioned.
//
// Also stores a snapshot of the scroll offset of the scroll container of the
// anchor-positioned element, which affects position fallback.
//
// A script's layout does not update the snapshot, to avoid layout cycling.
class AnchorPositionScrollData final
    : public cppgc::GarbageCollected<AnchorPositionScrollData>,
      public PostLayoutSnapshotClient {
 public:
  struct AdjustmentData {
    CPPGC_DISALLOW_NEW();

   public:
    AdjustmentData();
    AdjustmentData(const AdjustmentData&);
    AdjustmentData& operator=(const AdjustmentData&);
    ~AdjustmentData();

    void Trace(cppgc::Visitor* visitor) const;

    // What decides whether the box fits.
    PhysicalOffset TotalOffsetIncludingChained() const;

    // The anchor element used when calculating this data.
    cppgc::Member<const Element> anchor_element;

    // The ancestor scroll adjustment containers (see the class documentation)
    // of the anchor, up to the containing block of the anchored element
    // (exclusively), along the containing block hierarchy.
    HeapValueVector<ScrollAdjustmentContainer> containers;

    // Sum of the adjustment offsets of the above containers, but for the
    // anchored ones: scroll offsets of scroll containers, and the opposite of
    // sticky offsets.
    PhysicalOffset accumulated_adjustment;

    // That, and `accumulated_range_adjustment_offset` of the anchored ones.
    PhysicalOffset accumulated_range_adjustment_offset;

    // The scroll offset of the containing block of the anchored element if it's
    // a scroll container. The offset doesn't contribute to the adjustment, but
    // may affect the results of position fallback.
    PhysicalOffset anchored_element_container_scroll_offset;

    bool containers_include_viewport = false;

    // These are for the default anchor only, as DidLayout() was given them.
    bool needs_scroll_adjustment_in_x = false;
    bool needs_scroll_adjustment_in_y = false;
  };

  explicit AnchorPositionScrollData(Element& anchored_element);
  AnchorPositionScrollData(const AnchorPositionScrollData&) = delete;
  AnchorPositionScrollData& operator=(const AnchorPositionScrollData&) = delete;
  ~AnchorPositionScrollData();

  void Trace(cppgc::Visitor* visitor) const override;

  // The state for a box of `anchored_element` that has `anchor`.
  static AdjustmentData ComputeAdjustmentContainersData(
      Element& anchored_element,
      const LayoutObject& anchor);

  // What the layout of the box found, which Blink keeps in the layout's result:
  // whether it goes along with its default anchor along each axis, and where
  // the scrollers can be for the options that it looked at to fit, if it has
  // any.
  void DidLayout(bool needs_scroll_adjustment_in_x,
                 bool needs_scroll_adjustment_in_y,
                 const HeapValueVector<NonOverflowingScrollRange>& ranges);
  bool NeedsScrollAdjustmentSinceLayout() const {
    return layout_needs_scroll_adjustment_in_x_ ||
           layout_needs_scroll_adjustment_in_y_;
  }

  // Whether the snapshot has something that moves the anchor.
  bool NeedsScrollAdjustment() const { return !snapshot_.containers.empty(); }
  // TranslationAsPhysicalOffset(): how far the box is from where layout has
  // placed it, by the snapshot.
  PhysicalOffset Translation() const;

  // PostLayoutSnapshotClient:
  bool UpdateSnapshot() override;
  bool ShouldScheduleNextService() const override;

 private:
  enum class SnapshotDiff { kNone, kScrollersOrFallbackPosition, kOffsetOnly };

  // Returns whether `anchored_element_` is still an anchor-positioned element
  // using `this` as its AnchorPositionScrollData. Blink keeps the box of
  // hidden content, which waits here for a read to bring its box back.
  bool IsActive() const;

  AdjustmentData ComputeDefaultAnchorAdjustmentData() const;
  SnapshotDiff CompareSnapshot(const AdjustmentData& data) const;
  bool IsFallbackPositionValid(const AdjustmentData& data) const;

  void AddDependentAnchor(Element& element);
  void InvalidateLayoutOfDependentsAndAncestors();
  void InvalidateLayoutOfDependents();

  // The anchor-positioned element.
  const cppgc::Member<Element> anchored_element_;

  // default_anchor_adjustment_data_: the state at the last frame.
  AdjustmentData snapshot_;

  bool layout_needs_scroll_adjustment_in_x_ = false;
  bool layout_needs_scroll_adjustment_in_y_ = false;
  HeapValueVector<NonOverflowingScrollRange> non_overflowing_scroll_ranges_;

  // Those whose boxes have an anchor that goes along with this one's.
  WeakHeapVector<Element> dependent_anchors_;
};

// LayoutObject::Container(), or null where that is the view of a fixed box,
// which no scroll of the view moves.
const LayoutObject* ContainerIgnoreLayoutViewForFixedPos(
    const LayoutObject& object);

}  // namespace mitto

#endif  // MITTO_LAYOUT_ANCHOR_POSITION_SCROLL_DATA_H_
