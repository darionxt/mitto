// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_grid_template_property_interpolation_type.cc

#include "mitto/style/interpolation/css_grid_template_property_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_grid_track_list.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_layout_converter.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// The lists whose names the lines have. The names of one change halfway to
// those of the other.
class GridLineNames final : public NonInterpolableValue {
 public:
  GridLineNames(scoped_refptr<const ComputedGridTrackList> start,
                scoped_refptr<const ComputedGridTrackList> end)
      : start_(std::move(start)), end_(std::move(end)) {}

  static const GridLineNames& From(const InterpolationValue& value) {
    return static_cast<const GridLineNames&>(*value.non_interpolable_value);
  }

  const scoped_refptr<const ComputedGridTrackList>& start() const {
    return start_;
  }
  const ComputedGridTrackList& At(double progress) const {
    return progress < 0.5 ? *start_ : *end_;
  }

 private:
  ~GridLineNames() override = default;

  const scoped_refptr<const ComputedGridTrackList> start_;
  const scoped_refptr<const ComputedGridTrackList> end_;
};

bool IsForColumns(const InterpolationEnvironment& environment) {
  const CssPropertyId property_id = environment.property().id();
  DCHECK(property_id == CssPropertyId::kGridTemplateColumns ||
         property_id == CssPropertyId::kGridTemplateRows);
  return property_id == CssPropertyId::kGridTemplateColumns;
}

// `list` is null for none, which goes over to nothing. Neither does a subgrid,
// whose tracks are its parent's.
InterpolationValue ValueOf(scoped_refptr<const ComputedGridTrackList> list,
                           CssPropertyId property_id,
                           float zoom) {
  if (!list || list->is_subgrid) {
    return {};
  }
  std::unique_ptr<InterpolableGridTrackList> tracks =
      InterpolableGridTrackList::MaybeCreate(list->track_list, property_id,
                                             zoom);
  if (!tracks) {
    return {};
  }
  auto names = base::MakeRefCounted<GridLineNames>(list, list);
  return InterpolationValue(std::move(tracks), std::move(names));
}

}  // namespace

InterpolationValue
CssGridTemplatePropertyInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  return InterpolationValue(
      InterpolableGridTrackList::From(*underlying.interpolable_value)
          .CreateNeutral(),
      underlying.non_interpolable_value);
}

InterpolationValue CssGridTemplatePropertyInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(IsForColumns(environment)
                     ? style.SpecifiedGridTemplateColumns()
                     : style.SpecifiedGridTemplateRows(),
                 environment.property().id(), style.EffectiveZoom());
}

InterpolationValue CssGridTemplatePropertyInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  return ValueOf(style_builder_converter::ConvertGridTrackList(state, value),
                 environment.property().id(), state.builder().EffectiveZoom());
}

PairwiseInterpolationValue
CssGridTemplatePropertyInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (!InterpolableGridTrackList::From(*start.interpolable_value)
           .IsCompatibleWith(
               InterpolableGridTrackList::From(*end.interpolable_value))) {
    return {};
  }
  auto names = base::MakeRefCounted<GridLineNames>(
      GridLineNames::From(start).start(), GridLineNames::From(end).start());
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(names));
}

void CssGridTemplatePropertyInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  auto& list = InterpolableGridTrackList::From(*underlying.interpolable_value);
  const auto& other =
      InterpolableGridTrackList::From(*value.interpolable_value);
  if (!list.IsCompatibleWith(other)) {
    underlying = std::move(value);
    return;
  }
  list.ScaleAndAdd(underlying_fraction, other);
  underlying.non_interpolable_value = std::move(value.non_interpolable_value);
}

void CssGridTemplatePropertyInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const auto& tracks =
      InterpolableGridTrackList::From(*value.interpolable_value);
  const ComputedGridTrackList& names =
      GridLineNames::From(value).At(tracks.progress());
  auto list = base::MakeRefCounted<ComputedGridTrackList>();
  list->track_list = tracks.CreateTrackList(state.LengthConversionData());
  list->named_lines = names.named_lines;
  list->ordered_named_lines = names.ordered_named_lines;
  if (IsForColumns(environment)) {
    state.builder().SetGridTemplateColumns(std::move(list));
  } else {
    state.builder().SetGridTemplateRows(std::move(list));
  }
}

}  // namespace mitto
