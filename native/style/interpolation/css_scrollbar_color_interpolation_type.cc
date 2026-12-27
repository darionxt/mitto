// Copyright 2023 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_scrollbar_color_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_scrollbar_color.cc

#include "mitto/style/interpolation/css_scrollbar_color_interpolation_type.h"

#include <stddef.h>
#include <memory>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_color.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_color.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_color_types.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/system_colors.h"

namespace mitto {

namespace {

InterpolableColor& ToColor(InterpolableValue& value) {
  return static_cast<InterpolableColor&>(value);
}

const InterpolableList::Items& ColorsOf(const InterpolationValue& value) {
  return InterpolableList::From(*value.interpolable_value).items();
}

InterpolationValue ValueOf(const Color& thumb, const Color& track) {
  InterpolableList::Items colors;
  colors.push_back(std::make_unique<InterpolableColor>(thumb));
  colors.push_back(std::make_unique<InterpolableColor>(track));
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(colors)));
}

// As in Blink, where neither currentcolor nor a function of it has a color
// here.
Color ColorOf(const StyleColor& color) {
  return color.DependsOnCurrentColor() ? Color() : color.GetColor();
}

std::optional<Color> MaybeConvertColor(const CssValue& value,
                                       StyleResolverState& state) {
  if (const auto* const color = DynamicTo<CssColor>(&value)) {
    return color->Value();
  }
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (!identifier || !IsColorKeyword(identifier->value_id())) {
    return std::nullopt;
  }
  switch (const CssValueId keyword = identifier->value_id()) {
    // Those that Blink asks a theme for, which has no color for them.
    case CssValueId::kCurrentcolor:
    case CssValueId::kInternalQuirkInherit:
    case CssValueId::kWebkitActivelink:
    case CssValueId::kWebkitFocusRingColor:
    case CssValueId::kWebkitLink:
      return Color();
    default:
      // A system color is that of the light scheme, whatever the element's.
      return IsSystemColor(keyword)
                 ? SystemColor(keyword, /*is_dark=*/false, state.system_theme())
                 : ColorOf(style_builder_converter::ConvertStyleColor(state,
                                                                      value));
  }
}

}  // namespace

InterpolationValue CssScrollbarColorInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items colors;
  for (const std::unique_ptr<InterpolableValue>& color : ColorsOf(underlying)) {
    colors.push_back(ToColor(*color).CreateNeutral());
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(colors)));
}

InterpolationValue CssScrollbarColorInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const StyleScrollbarColor* const color = style.ScrollbarColor();
  return color ? ValueOf(ColorOf(color->GetThumbColor()),
                         ColorOf(color->GetTrackColor()))
               : InterpolationValue();
}

InterpolationValue CssScrollbarColorInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  // `auto` goes over into nothing.
  const auto* const colors = DynamicTo<CssValueList>(&value);
  if (!colors) {
    return {};
  }
  DCHECK_EQ(colors->size(), 2u);
  const std::optional<Color> thumb =
      MaybeConvertColor(colors->First(), environment.state());
  const std::optional<Color> track =
      MaybeConvertColor(colors->Last(), environment.state());
  return thumb && track ? ValueOf(*thumb, *track) : InterpolationValue();
}

PairwiseInterpolationValue
CssScrollbarColorInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  // Blink does not bring the colors of one to the space of the other.
  const InterpolableList::Items& start_colors = ColorsOf(start);
  const InterpolableList::Items& end_colors = ColorsOf(end);
  for (size_t i = 0; i < end_colors.size(); ++i) {
    ToColor(*end_colors[i]).AssumeSpaceOf(ToColor(*start_colors[i]));
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value));
}

void CssScrollbarColorInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  const InterpolableList::Items& underlying_colors = ColorsOf(underlying);
  const InterpolableList::Items& colors = ColorsOf(value);
  for (size_t i = 0; i < colors.size(); ++i) {
    ToColor(*underlying_colors[i])
        .Composite(underlying_fraction, ToColor(*colors[i]));
  }
}

void CssScrollbarColorInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const InterpolableList::Items& colors = ColorsOf(value);
  environment.state().builder().SetScrollbarColor(
      base::MakeRefCounted<StyleScrollbarColor>(
          StyleColor(ToColor(*colors[0]).Resolve()),
          StyleColor(ToColor(*colors[1]).Resolve())));
}

}  // namespace mitto
