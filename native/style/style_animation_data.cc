// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_animation_data.h"

#include <algorithm>
#include <utility>

#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_value_conversion.h"

namespace mitto {

StyleAnimationData::StyleAnimationData(Values values, StyleTreeId name_tree)
    : values_(std::move(values)), name_tree_(name_tree) {}

StyleAnimationData::~StyleAnimationData() = default;

// static
scoped_refptr<const StyleAnimationData> StyleAnimationData::With(
    const StyleAnimationData* data,
    Part part,
    scoped_refptr<const CssValue> value,
    StyleTreeId tree) {
  if (!data && !value) {
    return nullptr;
  }
  Values values = data ? data->values_ : Values();
  values[static_cast<size_t>(part)] = std::move(value);
  return base::WrapRefCounted(new StyleAnimationData(
      std::move(values), part == Part::kName ? tree : NameTree(data)));
}

scoped_refptr<const StyleAnimationData> StyleAnimationData::WithInherited(
    const StyleAnimationData* data,
    Part part,
    const StyleAnimationData* parent_data) {
  if (!parent_data) {
    return With(data, part, /*value=*/nullptr);
  }
  Values values = data ? data->values_ : Values();
  values[static_cast<size_t>(part)] =
      parent_data->values_[static_cast<size_t>(part)];
  return base::WrapRefCounted(new StyleAnimationData(
      std::move(values), NameTree(part == Part::kName ? parent_data : data)));
}

bool StyleAnimationData::operator==(const StyleAnimationData& other) const {
  return name_tree_ == other.name_tree_ &&
         std::ranges::equal(values_, other.values_,
                            [](const auto& a, const auto& b) {
                              return base::ValuesEquivalent(a, b);
                            });
}

scoped_refptr<const CssValue> InitialAnimationPart(
    StyleAnimationData::Part part) {
  using computed_value_conversion::AutoValue;
  using computed_value_conversion::KeywordValue;
  using Part = StyleAnimationData::Part;
  switch (part) {
    case Part::kDelayStart:
    case Part::kTransitionDuration:
      return CssNumericLiteralValue::Create(0, CssUnit::kSeconds);
    case Part::kDuration:
    case Part::kTimeline:
    case Part::kTimelineTriggerActiveRangeEnd:
    case Part::kTimelineTriggerActiveRangeStart:
    case Part::kTimelineTriggerSource:
      return AutoValue();
    case Part::kTimingFunction:
      return KeywordValue(CssValueId::kEase);
    case Part::kComposition:
      return KeywordValue(CssValueId::kReplace);
    case Part::kBehavior:
    case Part::kDirection:
    case Part::kRangeEnd:
    case Part::kRangeStart:
    case Part::kTimelineTriggerActivationRangeEnd:
    case Part::kTimelineTriggerActivationRangeStart:
      return KeywordValue(CssValueId::kNormal);
    case Part::kFillMode:
    case Part::kName:
    case Part::kTimelineTriggerName:
    case Part::kTriggerAttachments:
      return KeywordValue(CssValueId::kNone);
    case Part::kIterationCount:
      return computed_value_conversion::NumberValue(1);
    case Part::kPlayState:
      return KeywordValue(CssValueId::kRunning);
    case Part::kProperty:
      return base::MakeRefCounted<CssCustomIdentValue>(CssPropertyId::kAll);
  }
  NOTREACHED();
}

size_t AnimationParts::Count(Part part) const {
  const CssValue* const list = StyleAnimationData::ValueOf(data_, part);
  return list ? To<CssValueList>(*list).size() : 1;
}

scoped_refptr<const CssValue> AnimationParts::Item(Part part,
                                                   size_t index) const {
  const CssValue* const value = StyleAnimationData::ValueOf(data_, part);
  if (!value) {
    return InitialAnimationPart(part);
  }
  const auto& list = To<CssValueList>(*value);
  return base::WrapRefCounted(&list.Item(index % list.size()));
}

bool AnimationParts::IsInitial(Part part, size_t index) const {
  return *Item(part, index) == *InitialAnimationPart(part);
}

bool AnimationParts::HasSingleInitial(Part part) const {
  return Count(part) == 1 && IsInitial(part, 0);
}

}  // namespace mitto
