// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_path_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/path_interpolation_functions.cc
// Upstream: third_party/blink/renderer/core/animation/svg_path_seg_interpolation_functions.cc

#include "mitto/style/interpolation/css_path_interpolation_type.h"

#include <stddef.h>

#include <memory>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/svg_path.h"
#include "mitto/css/wind_rule.h"
#include "mitto/style/interpolation/interpolable_shape.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/shape_interpolation_functions.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// What of a path does not go over.
class PathForm final : public NonInterpolableValue {
 public:
  // All of `commands` have absolute points.
  PathForm(std::vector<SvgPathCommand> commands,
           WindRule wind_rule,
           CssValueId box)
      : commands_(std::move(commands)), wind_rule_(wind_rule), box_(box) {}

  static const PathForm& Of(const InterpolationValue& value) {
    return static_cast<const PathForm&>(*value.non_interpolable_value);
  }

  bool operator==(const PathForm& other) const {
    return commands_ == other.commands_ && wind_rule_ == other.wind_rule_ &&
           box_ == other.box_;
  }

  const std::vector<SvgPathCommand>& commands() const { return commands_; }
  WindRule wind_rule() const { return wind_rule_; }
  CssValueId box() const { return box_; }

 private:
  ~PathForm() override = default;

  const std::vector<SvgPathCommand> commands_;
  const WindRule wind_rule_;
  const CssValueId box_;
};

// Takes in the numbers of a path's segments as those of absolute points.
class PathWriter {
 public:
  void Add(const SvgPathSegment& segment) {
    const double origin_x = IsRelative(segment.command) ? x_ : 0;
    const double origin_y = IsRelative(segment.command) ? y_ : 0;
    const auto add_point = [&](const SvgPathPoint& point) {
      numbers_.push_back(origin_x + point.x);
      numbers_.push_back(origin_y + point.y);
    };
    const SvgPathCommand command = AbsoluteCommand(segment.command);
    switch (command) {
      case SvgPathCommand::kClosePath:
        x_ = start_x_;
        y_ = start_y_;
        return;
      case SvgPathCommand::kLineToHorizontalAbs:
        x_ = origin_x + segment.target.x;
        numbers_.push_back(x_);
        return;
      case SvgPathCommand::kLineToVerticalAbs:
        y_ = origin_y + segment.target.y;
        numbers_.push_back(y_);
        return;
      case SvgPathCommand::kMoveToAbs:
      case SvgPathCommand::kLineToAbs:
      case SvgPathCommand::kCurveToQuadraticSmoothAbs:
        break;
      case SvgPathCommand::kCurveToCubicAbs:
        add_point(segment.point1);
        add_point(segment.point2);
        break;
      case SvgPathCommand::kCurveToQuadraticAbs:
        add_point(segment.point1);
        break;
      case SvgPathCommand::kCurveToCubicSmoothAbs:
        add_point(segment.point2);
        break;
      case SvgPathCommand::kArcAbs:
        numbers_.insert(
            numbers_.end(),
            {segment.point1.x, segment.point1.y, segment.point2.x,
             segment.arc_large ? 1.0 : 0.0, segment.arc_sweep ? 1.0 : 0.0});
        break;
      default:
        NOTREACHED();
    }
    add_point(segment.target);
    x_ = origin_x + segment.target.x;
    y_ = origin_y + segment.target.y;
    if (command == SvgPathCommand::kMoveToAbs) {
      start_x_ = x_;
      start_y_ = y_;
    }
  }

  std::vector<double> TakeNumbers() { return std::move(numbers_); }

 private:
  std::vector<double> numbers_;
  double x_ = 0;
  double y_ = 0;
  // Where the subpath starts, to which closing it goes back.
  double start_x_ = 0;
  double start_y_ = 0;
};

// The segment of `command` whose numbers start at `index`, which goes on to the
// next segment's.
SvgPathSegment ReadSegment(SvgPathCommand command,
                           const std::vector<double>& numbers,
                           size_t& index) {
  const auto next = [&] { return ClampToFloat(numbers[index++]); };
  const auto next_point = [&] {
    const float x = next();
    const float y = next();
    return SvgPathPoint{.x = x, .y = y};
  };
  SvgPathSegment segment{.command = command};
  switch (command) {
    case SvgPathCommand::kClosePath:
      return segment;
    case SvgPathCommand::kLineToHorizontalAbs:
      segment.target.x = next();
      return segment;
    case SvgPathCommand::kLineToVerticalAbs:
      segment.target.y = next();
      return segment;
    case SvgPathCommand::kCurveToCubicAbs:
      segment.point1 = next_point();
      segment.point2 = next_point();
      break;
    case SvgPathCommand::kCurveToQuadraticAbs:
      segment.point1 = next_point();
      break;
    case SvgPathCommand::kCurveToCubicSmoothAbs:
      segment.point2 = next_point();
      break;
    case SvgPathCommand::kArcAbs:
      segment.point1 = next_point();
      segment.point2.x = next();
      segment.arc_large = next() >= 0.5;
      segment.arc_sweep = next() >= 0.5;
      break;
    default:
      break;
  }
  segment.target = next_point();
  return segment;
}

// The last number of a path, after those of its segments, is how much of what
// is underneath stays: all of it for a neutral keyframe, and nothing for any
// other, as paths do not add up.
double UnderlyingFractionOf(const InterpolationValue& value) {
  return InterpolableShape::From(*value.interpolable_value).numbers().back();
}

}  // namespace

InterpolationValue CssPathInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  std::vector<double> numbers(
      InterpolableShape::From(*underlying.interpolable_value).numbers().size());
  numbers.back() = 1;
  return InterpolationValue(
      std::make_unique<InterpolableShape>(InterpolableShape::Lengths(),
                                          std::move(numbers)),
      underlying.non_interpolable_value);
}

InterpolationValue CssPathInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const ShapeInBox shape = ShapeInBoxOf(environment.property().id(), value);
  const auto* const path = DynamicTo<CssPathValue>(shape.shape.get());
  if (!path) {
    return {};
  }
  PathWriter writer;
  std::vector<SvgPathCommand> commands;
  for (const SvgPathSegment& segment : path->path()) {
    writer.Add(segment);
    commands.push_back(AbsoluteCommand(segment.command));
  }
  std::vector<double> numbers = writer.TakeNumbers();
  numbers.push_back(0);
  return InterpolationValue(
      std::make_unique<InterpolableShape>(InterpolableShape::Lengths(),
                                          std::move(numbers)),
      base::MakeRefCounted<PathForm>(std::move(commands), path->wind_rule(),
                                     shape.box));
}

PairwiseInterpolationValue CssPathInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (PathForm::Of(start).commands().empty() ||
      !(PathForm::Of(start) == PathForm::Of(end))) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(end.non_interpolable_value));
}

void CssPathInterpolationType::Composite(InterpolationValue& underlying,
                                         double underlying_fraction,
                                         InterpolationValue value,
                                         double interpolation_fraction) const {
  const double fraction = UnderlyingFractionOf(value);
  if (fraction == 0) {
    underlying = std::move(value);
    return;
  }
  DCHECK(PathForm::Of(underlying) == PathForm::Of(value));
  underlying.interpolable_value->ScaleAndAdd(fraction,
                                             *value.interpolable_value);
}

void CssPathInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const std::vector<double>& numbers =
      InterpolableShape::From(*value.interpolable_value).numbers();
  const PathForm& form = PathForm::Of(value);
  SvgPath path;
  size_t index = 0;
  for (const SvgPathCommand command : form.commands()) {
    path.push_back(ReadSegment(command, numbers, index));
  }
  DCHECK_EQ(index + 1, numbers.size());
  const CssPropertyId property_id = environment.property().id();
  ApplyProperty(
      environment.property(),
      *ValueOfShape(property_id, {.shape = base::MakeRefCounted<CssPathValue>(
                                      std::move(path), form.wind_rule()),
                                  .box = form.box()}),
      environment.state());
}

}  // namespace mitto
