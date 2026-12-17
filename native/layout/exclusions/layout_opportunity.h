// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A place beside floats that a line or another float can go to.
//
// Upstream: third_party/blink/renderer/core/layout/exclusions/layout_opportunity.h
// Upstream: third_party/blink/renderer/core/layout/exclusions/layout_opportunity.cc

#ifndef MITTO_LAYOUT_EXCLUSIONS_LAYOUT_OPPORTUNITY_H_
#define MITTO_LAYOUT_EXCLUSIONS_LAYOUT_OPPORTUNITY_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/exclusions/exclusion_area.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/bfc_rect.h"

namespace mitto {

class ConstraintSpace;

// This struct represents an 2D-area where a LogicalFragment can fit within the
// exclusion space. A layout opportunity is produced by the exclusion space by
// calling FindLayoutOpportunity, or AllLayoutOpportunities.
//
// Its coordinates are relative to the BFC.
struct LayoutOpportunity {
  LayoutOpportunity();
  explicit LayoutOpportunity(
      const BfcRect& rect,
      scoped_refptr<const ShapeExclusions> shape_exclusions = nullptr);
  LayoutOpportunity(const LayoutOpportunity&);
  LayoutOpportunity(LayoutOpportunity&&) noexcept;
  LayoutOpportunity& operator=(const LayoutOpportunity&);
  LayoutOpportunity& operator=(LayoutOpportunity&&) noexcept;
  ~LayoutOpportunity();

  // Rectangle in BFC coordinates that represents this opportunity.
  BfcRect rect;

  // The shape exclusions hold all of the adjacent exclusions which may affect
  // the line layout opportunity when queried. May be null if no shapes are
  // present.
  scoped_refptr<const ShapeExclusions> shape_exclusions;

  // Returns if the opportunity has any shapes which may affect a line layout
  // opportunity.
  bool HasShapeExclusions() const { return shape_exclusions != nullptr; }

  // Returns if the given delta (relative to the start of the opportunity) will
  // be below any shapes.
  bool IsBlockDeltaBelowShapes(LayoutUnit block_delta) const;

  // Calculates a line layout opportunity which takes into account any shapes
  // which may affect the available inline size for the line breaker.
  LineLayoutOpportunity ComputeLineLayoutOpportunity(
      const ConstraintSpace& space,
      LayoutUnit line_block_size,
      LayoutUnit block_delta) const;

 private:
  LayoutUnit ComputeLineLeftOffset(const ConstraintSpace& space,
                                   LayoutUnit line_block_size,
                                   LayoutUnit block_delta) const;
  LayoutUnit ComputeLineRightOffset(const ConstraintSpace& space,
                                    LayoutUnit line_block_size,
                                    LayoutUnit block_delta) const;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_EXCLUSIONS_LAYOUT_OPPORTUNITY_H_
