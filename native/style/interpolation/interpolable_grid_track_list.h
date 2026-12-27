// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tracks of a grid, which go over into each other one by one.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_length.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_list.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_repeater.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_grid_track_size.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GRID_TRACK_LIST_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GRID_TRACK_LIST_H_

#include <memory>
#include <vector>

#include "mitto/css/css_property_id.h"
#include "mitto/style/interpolation/interpolable_value.h"

namespace mitto {

class CssLengthResolver;
class GridTrackList;

// What the content sizes, and a track of another kind than the one it meets,
// does not go over but changes halfway.
class InterpolableGridTrackList final : public InterpolableValue {
 public:
  ~InterpolableGridTrackList() override;

  // Null for a list that repeats its tracks as often as they fit.
  static std::unique_ptr<InterpolableGridTrackList>
  MaybeCreate(const GridTrackList& list, CssPropertyId property_id, float zoom);
  // `value` as the list that it is.
  static InterpolableGridTrackList& From(InterpolableValue& value);
  static const InterpolableGridTrackList& From(const InterpolableValue& value);

  // Whether both have as many tracks in the same parts, as two that meet in a
  // call of an InterpolableValue do.
  bool IsCompatibleWith(const InterpolableGridTrackList& other) const;

  // The list that adds nothing to this one.
  std::unique_ptr<InterpolableGridTrackList> CreateNeutral() const;

  GridTrackList CreateTrackList(const CssLengthResolver& resolver) const;

  // How far the last interpolation has come, or 0 without one.
  double progress() const { return progress_; }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  // Takes the progress of `other` too.
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  struct Repeater;

  InterpolableGridTrackList(std::vector<Repeater> repeaters, double progress);

  std::vector<Repeater> repeaters_;
  double progress_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GRID_TRACK_LIST_H_
