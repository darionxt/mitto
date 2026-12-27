// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/snap_selection_strategy.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mitto {
namespace {

using StopAlwaysFilter = SnapSelectionStrategy::StopAlwaysFilter;

// cc::kMinFractionToStepWhenSnapPaging.
constexpr float kMinFractionToStepWhenSnapPaging = 0.4f;

float Along(SearchAxis axis, const gfx::PointF& position) {
  return axis == SearchAxis::kX ? position.x() : position.y();
}

float Along(SearchAxis axis, const gfx::Vector2dF& vector) {
  return axis == SearchAxis::kX ? vector.x() : vector.y();
}

// Below 0, 0 or above 0, as `a` is less than `b`, the same or more.
int Compare(float a, float b) {
  if (a < b) {
    return -1;
  }
  return a > b ? 1 : 0;
}

class EndPositionStrategy final : public SnapSelectionStrategy {
 public:
  EndPositionStrategy(const gfx::PointF& position,
                      bool scrolled_x,
                      bool scrolled_y,
                      bool prioritizes_snap_targets)
      : SnapSelectionStrategy(position),
        scrolled_x_(scrolled_x),
        scrolled_y_(scrolled_y),
        prioritizes_snap_targets_(prioritizes_snap_targets) {}

  bool ShouldSnapOnX() const override { return scrolled_x_; }
  bool ShouldSnapOnY() const override { return scrolled_y_; }
  bool ShouldPrioritizeSnapTargets() const override {
    return prioritizes_snap_targets_;
  }
  gfx::PointF IntendedPosition() const override { return current_position(); }
  gfx::PointF BasePosition() const override { return current_position(); }
  bool IsPreferredSnapPosition(SearchAxis axis, float position) const override {
    return true;
  }
  bool IsValidSnapPosition(SearchAxis axis, float position) const override {
    return axis == SearchAxis::kX ? scrolled_x_ : scrolled_y_;
  }
  bool HasIntendedDirection() const override { return false; }
  const std::optional<SnapSearchResult>& PickBestResult(
      const std::optional<SnapSearchResult>& closest,
      const std::optional<SnapSearchResult>& covering) const override {
    return covering ? covering : closest;
  }

 private:
  // Which axes the scroll names.
  const bool scrolled_x_;
  const bool scrolled_y_;
  const bool prioritizes_snap_targets_;
};

class DirectionStrategy final : public SnapSelectionStrategy {
 public:
  enum class StepPreference {
    // The first position in the direction.
    kDirection,
    // The nearest one to the end of the step.
    kDistance,
  };

  // A preferred position is at least as far away as
  // `preferred_min_displacement` and no further than
  // `preferred_max_displacement`.
  DirectionStrategy(const gfx::PointF& current_position,
                    const gfx::Vector2dF& step,
                    StepPreference preferred_step,
                    const gfx::Vector2dF& preferred_min_displacement,
                    const gfx::Vector2dF& preferred_max_displacement,
                    StopAlwaysFilter filter,
                    bool uses_fractional_offsets = false)
      : SnapSelectionStrategy(current_position),
        step_(step),
        preferred_step_(preferred_step),
        preferred_min_displacement_(preferred_min_displacement),
        preferred_max_displacement_(preferred_max_displacement),
        filter_(filter),
        uses_fractional_offsets_(uses_fractional_offsets) {}

  bool ShouldSnapOnX() const override { return step_.x() != 0; }
  bool ShouldSnapOnY() const override { return step_.y() != 0; }

  gfx::PointF IntendedPosition() const override {
    return current_position() + step_;
  }
  gfx::PointF BasePosition() const override {
    return preferred_step_ == StepPreference::kDirection
               ? current_position()
               : current_position() + step_;
  }

  bool IsPreferredSnapPosition(SearchAxis axis, float position) const override {
    const float distance = std::abs(position - Along(axis, current_position()));
    return distance >= std::abs(Along(axis, preferred_min_displacement_)) &&
           distance <= std::abs(Along(axis, preferred_max_displacement_));
  }

  bool IsValidSnapPosition(SearchAxis axis, float position) const override {
    // The offset of the area that the container is snapped to may have a
    // fraction, which the container's own offset has not. So a position less
    // than 1 away counts as the one that the scroll starts from.
    float delta = position - Along(axis, current_position());
    if (!uses_fractional_offsets_) {
      delta = delta > 0 ? std::floor(delta) : std::ceil(delta);
    }
    const float step = Along(axis, step_);
    return (step > 0 && delta > 0) || (step < 0 && delta < 0);
  }

  bool IsValidSnapArea(SearchAxis axis,
                       const SnapAreaData& area) const override {
    return SnapSelectionStrategy::IsValidSnapArea(axis, area) &&
           (filter_ == StopAlwaysFilter::kIgnore || area.must_snap);
  }

  bool ShouldRespectSnapStop() const override { return true; }

  bool UsesFractionalOffsets() const override {
    return uses_fractional_offsets_;
  }

  const std::optional<SnapSearchResult>& PickBestResult(
      const std::optional<SnapSearchResult>& closest,
      const std::optional<SnapSearchResult>& covering) const override {
    if (!closest) {
      return covering;
    }
    if (!covering) {
      return closest;
    }
    // Of one area, the position at the scroll's own end is the better one.
    if (covering->id() == closest->id()) {
      return covering;
    }
    // Where only the direction counts, the nearer position is.
    if (preferred_step_ == StepPreference::kDirection) {
      const bool is_forward = step_.x() > 0 || step_.y() > 0;
      const bool is_backward = step_.x() < 0 || step_.y() < 0;
      if ((is_forward && closest->snap_offset() < covering->snap_offset()) ||
          (is_backward && closest->snap_offset() > covering->snap_offset())) {
        return closest;
      }
    }
    return covering;
  }

  int Compare2dCandidates(const gfx::PointF& a,
                          const gfx::PointF& b) const override {
    const gfx::Vector2dF to_a = a - BasePosition();
    const gfx::Vector2dF to_b = b - BasePosition();
    const float squared_length_a = to_a.LengthSquared();
    const float squared_length_b = to_b.LengthSquared();
    // The one whose direction is nearer to the step's.
    if (squared_length_a > 0 && squared_length_b > 0) {
      const float cosine_a =
          gfx::DotProduct(step_, to_a) / std::sqrt(squared_length_a);
      const float cosine_b =
          gfx::DotProduct(step_, to_b) / std::sqrt(squared_length_b);
      if (cosine_a != cosine_b) {
        return Compare(cosine_b, cosine_a);
      }
    }
    return Compare(squared_length_a, squared_length_b);
  }

 private:
  const gfx::Vector2dF step_;
  const StepPreference preferred_step_;
  const gfx::Vector2dF preferred_min_displacement_;
  const gfx::Vector2dF preferred_max_displacement_;
  const StopAlwaysFilter filter_;
  const bool uses_fractional_offsets_;
};

}  // namespace

SnapSelectionStrategy::SnapSelectionStrategy(
    const gfx::PointF& current_position)
    : current_position_(current_position) {}

SnapSelectionStrategy::~SnapSelectionStrategy() = default;

// static
std::unique_ptr<SnapSelectionStrategy>
SnapSelectionStrategy::CreateForEndPosition(const gfx::PointF& position,
                                            bool scrolled_x,
                                            bool scrolled_y) {
  return std::make_unique<EndPositionStrategy>(
      position, scrolled_x, scrolled_y, /*prioritizes_snap_targets=*/false);
}

// static
std::unique_ptr<SnapSelectionStrategy>
SnapSelectionStrategy::CreateForDirection(const gfx::PointF& current_position,
                                          const gfx::Vector2dF& step,
                                          StopAlwaysFilter filter,
                                          bool uses_fractional_offsets) {
  return std::make_unique<DirectionStrategy>(
      current_position, step, DirectionStrategy::StepPreference::kDirection,
      gfx::Vector2dF(), gfx::Vector2dF(), filter, uses_fractional_offsets);
}

// static
std::unique_ptr<SnapSelectionStrategy>
SnapSelectionStrategy::CreateForDisplacement(
    const gfx::PointF& current_position,
    const gfx::Vector2dF& displacement) {
  constexpr float kMax = std::numeric_limits<float>::max();
  return std::make_unique<DirectionStrategy>(
      current_position, displacement,
      DirectionStrategy::StepPreference::kDistance, gfx::Vector2dF(),
      gfx::Vector2dF(kMax, kMax), StopAlwaysFilter::kIgnore);
}

// static
std::unique_ptr<SnapSelectionStrategy>
SnapSelectionStrategy::CreateForPageScroll(const gfx::PointF& current_position,
                                           const gfx::Vector2dF& displacement,
                                           const gfx::Size& page_size) {
  // cc::ScrollUtils::CalculateMinPageSnap() and CalculateMaxPageSnap(). No
  // limit to the maximum displacement of preferred snap areas in the other
  // axis.
  const auto min_page_snap = [](float step, int length) {
    return step == 0 ? 0
                     : std::max(static_cast<int>(
                                    length * kMinFractionToStepWhenSnapPaging),
                                1);
  };
  const auto max_page_snap = [](float step, int length) {
    return step == 0 ? std::numeric_limits<float>::max()
                     : static_cast<float>(std::max(length, 1));
  };
  return std::make_unique<DirectionStrategy>(
      current_position, displacement,
      DirectionStrategy::StepPreference::kDistance,
      gfx::Vector2dF(min_page_snap(displacement.x(), page_size.width()),
                     min_page_snap(displacement.y(), page_size.height())),
      gfx::Vector2dF(max_page_snap(displacement.x(), page_size.width()),
                     max_page_snap(displacement.y(), page_size.height())),
      StopAlwaysFilter::kIgnore);
}

// static
std::unique_ptr<SnapSelectionStrategy>
SnapSelectionStrategy::CreateForTargetElement(
    const gfx::PointF& current_position) {
  return std::make_unique<EndPositionStrategy>(
      current_position, /*scrolled_x=*/true, /*scrolled_y=*/true,
      /*prioritizes_snap_targets=*/true);
}

bool SnapSelectionStrategy::ShouldPrioritizeSnapTargets() const {
  return false;
}

bool SnapSelectionStrategy::IsValidSnapArea(SearchAxis axis,
                                            const SnapAreaData& area) const {
  return (axis == SearchAxis::kX ? area.align.inline_ : area.align.block) !=
         SnapAlignment::kNone;
}

bool SnapSelectionStrategy::HasIntendedDirection() const {
  return true;
}

bool SnapSelectionStrategy::ShouldRespectSnapStop() const {
  return false;
}

bool SnapSelectionStrategy::UsesFractionalOffsets() const {
  return false;
}

int SnapSelectionStrategy::Compare2dCandidates(const gfx::PointF& a,
                                               const gfx::PointF& b) const {
  return Compare((a - BasePosition()).LengthSquared(),
                 (b - BasePosition()).LengthSquared());
}

}  // namespace mitto
