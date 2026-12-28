// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which snap positions a scroll takes: those of a scroll to a position, of one
// by a distance or a page, and of a layout.
//
// Upstream: cc/input/scroll_utils.cc
// Upstream: cc/input/scroll_utils.h
// Upstream: cc/input/snap_selection_strategy.cc
// Upstream: cc/input/snap_selection_strategy.h

#ifndef MITTO_LAYOUT_SNAP_SELECTION_STRATEGY_H_
#define MITTO_LAYOUT_SNAP_SELECTION_STRATEGY_H_

#include <memory>
#include <optional>

#include "mitto/layout/scroll_snap_data.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

class SnapSelectionStrategy {
 public:
  // Whether only the areas with `scroll-snap-stop: always` count.
  enum class StopAlwaysFilter { kIgnore, kRequire };

  SnapSelectionStrategy(const SnapSelectionStrategy&) = delete;
  SnapSelectionStrategy& operator=(const SnapSelectionStrategy&) = delete;
  virtual ~SnapSelectionStrategy();

  // A scroll to `position` along the axes that it names, wherever the container
  // is, such as scrollTo(): the nearest position to it.
  static std::unique_ptr<SnapSelectionStrategy> CreateForEndPosition(
      const gfx::PointF& position,
      bool scrolled_x,
      bool scrolled_y);
  // A small step from `current_position`: the first position on that way, or
  // one that is a whole pixel away at least, unless `uses_fractional_offsets`,
  // as the compositor's position does.
  static std::unique_ptr<SnapSelectionStrategy> CreateForDirection(
      const gfx::PointF& current_position,
      const gfx::Vector2dF& step,
      StopAlwaysFilter filter = StopAlwaysFilter::kIgnore,
      bool uses_fractional_offsets = false);
  // A scroll by a distance, such as scrollBy(): the nearest position to its end
  // on the same side of where it starts.
  static std::unique_ptr<SnapSelectionStrategy> CreateForDisplacement(
      const gfx::PointF& current_position,
      const gfx::Vector2dF& displacement);
  // A scroll by a page of `page_size`, which `displacement` is a step of: the
  // nearest position to its end among those at least 40% of a page and at most
  // a whole one away, or if there is none, among all in its direction.
  static std::unique_ptr<SnapSelectionStrategy> CreateForPageScroll(
      const gfx::PointF& current_position,
      const gfx::Vector2dF& displacement,
      const gfx::Size& page_size);
  // A layout: the areas that the container is snapped to, or if they are gone,
  // the nearest position.
  static std::unique_ptr<SnapSelectionStrategy> CreateForTargetElement(
      const gfx::PointF& current_position);

  const gfx::PointF& current_position() const { return current_position_; }

  virtual bool ShouldSnapOnX() const = 0;
  virtual bool ShouldSnapOnY() const = 0;
  // Whether the areas that the container is snapped to come first.
  virtual bool ShouldPrioritizeSnapTargets() const;
  // Where the scroll ends if nothing snaps.
  virtual gfx::PointF IntendedPosition() const = 0;
  // What the snap position is to be near to.
  virtual gfx::PointF BasePosition() const = 0;
  virtual bool IsPreferredSnapPosition(SearchAxis axis,
                                       float position) const = 0;
  virtual bool IsValidSnapPosition(SearchAxis axis, float position) const = 0;
  virtual bool IsValidSnapArea(SearchAxis axis, const SnapAreaData& area) const;
  virtual bool HasIntendedDirection() const;
  // Whether the scroll stops at an area with `scroll-snap-stop: always`.
  virtual bool ShouldRespectSnapStop() const;
  // Whether `current_position` has fractions of pixels.
  virtual bool UsesFractionalOffsets() const;
  // The final choice between the area that lines up the nearest and one that
  // covers the snapport where the scroll ends.
  virtual const std::optional<SnapSearchResult>& PickBestResult(
      const std::optional<SnapSearchResult>& closest,
      const std::optional<SnapSearchResult>& covering) const = 0;
  // Below 0 if `a` is the better one of two positions, above 0 if `b` is, and 0
  // if they are as good.
  virtual int Compare2dCandidates(const gfx::PointF& a,
                                  const gfx::PointF& b) const;

 protected:
  explicit SnapSelectionStrategy(const gfx::PointF& current_position);

 private:
  const gfx::PointF current_position_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SNAP_SELECTION_STRATEGY_H_
