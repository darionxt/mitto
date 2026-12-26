// Copyright 2023 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What anchor(), anchor-size(), position-area and anchor-center come to. Only
// layout knows where an anchor is, so it hands one of these to the cascade,
// and resolves the style of a box once more that is placed by an anchor.
//
// Upstream: third_party/blink/renderer/core/css/anchor_evaluator.h

#ifndef MITTO_STYLE_ANCHOR_EVALUATOR_H_
#define MITTO_STYLE_ANCHOR_EVALUATOR_H_

#include <optional>

#include "base/auto_reset.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_id.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

struct CssAnchorQuery;

class AnchorEvaluator {
 public:
  // What the property that a query stands in is: an inset takes a side of its
  // own axis and any size, what sizes a box or is a margin only a size, and
  // any other property neither of them.
  enum class Mode {
    kNone,
    kLeft,
    kRight,
    kTop,
    kBottom,
    kWidth,
    kHeight,
  };

  // Sets the mode while it lives. `evaluator` may be null.
  class Scope {
    STACK_ALLOCATED();

   public:
    Scope(Mode mode, AnchorEvaluator* evaluator);
    Scope(CssPropertyId property, AnchorEvaluator* evaluator);
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope();

   private:
    std::optional<base::AutoReset<Mode>> reset_;
  };

  AnchorEvaluator(const AnchorEvaluator&) = delete;
  AnchorEvaluator& operator=(const AnchorEvaluator&) = delete;

  // In layout's pixels, or nullopt where the query is invalid, so that its
  // fallback counts. `tree` is that of the sheet with the query, and
  // `percentage` that of an anchor() whose side is one.
  virtual std::optional<LayoutUnit> Evaluate(
      const CssAnchorQuery& query,
      StyleTreeId tree,
      float percentage,
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) = 0;

  // ComputePositionAreaOffsetsForLayout(): nullopt without a default anchor.
  // It has an area.
  virtual std::optional<PositionAreaOffsets> ComputePositionAreaOffsets(
      const DefaultAnchorData& default_anchor) = 0;

  virtual WritingDirectionMode ContainerWritingDirection() const = 0;

  // Where the center of the default anchor is, or nullopt without one.
  virtual std::optional<PhysicalOffset> ComputeAnchorCenterOffset(
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) = 0;

 protected:
  AnchorEvaluator() = default;
  ~AnchorEvaluator() = default;

  Mode mode() const { return mode_; }

 private:
  Mode mode_ = Mode::kNone;
};

}  // namespace mitto

#endif  // MITTO_STYLE_ANCHOR_EVALUATOR_H_
