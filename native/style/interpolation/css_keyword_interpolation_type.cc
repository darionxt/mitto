// Copyright 2015 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_content_visibility_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_display_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_overlay_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_visibility_interpolation_type.cc

#include "mitto/style/interpolation/css_keyword_interpolation_type.h"

#include <memory>
#include <utility>
#include <variant>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using Keyword =
    std::variant<EContentVisibility, EDisplay, EOverlay, EVisibility>;

// Whether an element with `keyword` does not show, as long as the property is
// not at the end that has it.
bool HidesElement(const Keyword& keyword) {
  return keyword == Keyword(EContentVisibility::kHidden) ||
         keyword == Keyword(EDisplay::kNone) ||
         keyword == Keyword(EOverlay::kNone);
}

// Two keywords, or one twice.
class KeywordPair final : public NonInterpolableValue {
 public:
  KeywordPair(Keyword start, Keyword end) : start_(start), end_(end) {}

  Keyword Only() const {
    DCHECK(start_ == end_);
    return start_;
  }

  Keyword At(double fraction) const {
    if (start_ == end_) {
      return start_;
    }
    if (std::holds_alternative<EVisibility>(start_)) {
      return fraction <= 0   ? start_
             : fraction >= 1 ? end_
                             : Keyword(EVisibility::kVisible);
    }
    if (HidesElement(start_)) {
      return fraction > 0 ? end_ : start_;
    }
    return fraction >= (HidesElement(end_) ? 1 : 0.5) ? end_ : start_;
  }

 private:
  ~KeywordPair() override = default;

  const Keyword start_;
  const Keyword end_;
};

const KeywordPair& PairOf(const InterpolationValue& value) {
  return static_cast<const KeywordPair&>(*value.non_interpolable_value);
}

Keyword CurrentKeyword(const InterpolationValue& value) {
  return PairOf(value).At(
      static_cast<const InterpolableNumber&>(*value.interpolable_value)
          .Value());
}

InterpolationValue ValueOf(Keyword keyword) {
  return InterpolationValue(
      std::make_unique<InterpolableNumber>(0),
      base::MakeRefCounted<KeywordPair>(keyword, keyword));
}

}  // namespace

bool CssKeywordInterpolationType::IsDiscrete(
    const PairwiseInterpolationValue& pair) const {
  return property_id_ != CssPropertyId::kVisibility;
}

InterpolationValue CssKeywordInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(CurrentKeyword(underlying));
}

InterpolationValue CssKeywordInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  switch (property_id_) {
    case CssPropertyId::kContentVisibility:
      return ValueOf(style.ContentVisibility());
    case CssPropertyId::kDisplay:
      return ValueOf(style.Display());
    case CssPropertyId::kOverlay:
      return ValueOf(style.Overlay());
    case CssPropertyId::kVisibility:
      return ValueOf(style.Visibility());
    default:
      NOTREACHED();
  }
}

InterpolationValue CssKeywordInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (!identifier) {
    return {};
  }
  const CssValueId keyword = identifier->value_id();
  switch (property_id_) {
    case CssPropertyId::kContentVisibility:
      return ValueOf(FromKeyword<EContentVisibility>(keyword));
    case CssPropertyId::kDisplay:
      break;
    case CssPropertyId::kOverlay:
      return ValueOf(FromKeyword<EOverlay>(keyword));
    case CssPropertyId::kVisibility:
      return ValueOf(FromKeyword<EVisibility>(keyword));
    default:
      NOTREACHED();
  }
  switch (keyword) {
    case CssValueId::kBlock:
    case CssValueId::kContents:
    case CssValueId::kFlex:
    case CssValueId::kFlowRoot:
    case CssValueId::kGrid:
    case CssValueId::kGridLanes:
    case CssValueId::kInline:
    case CssValueId::kInlineBlock:
    case CssValueId::kInlineFlex:
    case CssValueId::kInlineGrid:
    case CssValueId::kListItem:
    case CssValueId::kNone:
    case CssValueId::kTable:
    case CssValueId::kTableRow:
      return ValueOf(FromKeyword<EDisplay>(keyword));
    default:
      return {};
  }
}

PairwiseInterpolationValue CssKeywordInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  const Keyword start_keyword = PairOf(start).Only();
  const Keyword end_keyword = PairOf(end).Only();
  // https://drafts.csswg.org/web-animations-1/#animating-visibility
  if (property_id_ == CssPropertyId::kVisibility &&
      start_keyword != end_keyword &&
      start_keyword != Keyword(EVisibility::kVisible) &&
      end_keyword != Keyword(EVisibility::kVisible)) {
    return {};
  }
  return PairwiseInterpolationValue(
      std::make_unique<InterpolableNumber>(0),
      std::make_unique<InterpolableNumber>(1),
      base::MakeRefCounted<KeywordPair>(start_keyword, end_keyword));
}

void CssKeywordInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssKeywordInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const Keyword keyword = CurrentKeyword(value);
  ComputedStyleBuilder& builder = environment.state().builder();
  switch (property_id_) {
    case CssPropertyId::kContentVisibility:
      builder.SetContentVisibility(std::get<EContentVisibility>(keyword));
      return;
    case CssPropertyId::kDisplay:
      builder.SetDisplay(std::get<EDisplay>(keyword));
      return;
    case CssPropertyId::kOverlay:
      builder.SetOverlay(std::get<EOverlay>(keyword));
      return;
    case CssPropertyId::kVisibility:
      builder.SetVisibility(std::get<EVisibility>(keyword));
      return;
    default:
      NOTREACHED();
  }
}

}  // namespace mitto
