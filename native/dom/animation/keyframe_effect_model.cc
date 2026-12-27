// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/keyframe_effect_model.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

namespace {

enum class OffsetType {
  // One that the keyframe has.
  kSpecified,
  // One in a named range of a timeline.
  kTimeline,
  // None, so that it goes by its neighbours'.
  kComputed,
};

OffsetType OffsetTypeOf(const Keyframe& keyframe) {
  if (keyframe.GetTimelineOffset()) {
    return OffsetType::kTimeline;
  }
  return keyframe.Offset() ? OffsetType::kSpecified : OffsetType::kComputed;
}

}  // namespace

struct KeyframeEffectModel::PropertyKeyframe {
  double offset;
  scoped_refptr<const TimingFunction> easing;
  KeyframeValue value;
};

struct KeyframeEffectModel::Interval {
  CssPropertyName property;
  PropertyKeyframe start;
  PropertyKeyframe end;
  // The progress that it is for, without the end.
  double apply_from = -std::numeric_limits<double>::infinity();
  double apply_to = std::numeric_limits<double>::infinity();
  // Whether the property has this one value all along.
  bool is_static = false;
};

KeyframeEffectModel::KeyframeEffectModel(
    KeyframeVector keyframes,
    CompositeOperation composite,
    scoped_refptr<const TimingFunction> default_easing)
    : keyframes_(std::move(keyframes)),
      composite_(composite),
      default_easing_(std::move(default_easing)) {
  DCHECK(default_easing_);
  ResolveComputedOffsets();
}

// static
std::unique_ptr<KeyframeEffectModel> KeyframeEffectModel::CreateForCss(
    KeyframeVector keyframes,
    CompositeOperation composite,
    scoped_refptr<const TimingFunction> default_easing) {
  auto model = std::make_unique<KeyframeEffectModel>(
      std::move(keyframes), composite, std::move(default_easing));
  model->is_css_ = true;
  return model;
}

KeyframeEffectModel::~KeyframeEffectModel() = default;

void KeyframeEffectModel::SetFrames(KeyframeVector keyframes) {
  keyframes_ = std::move(keyframes);
  ResolveComputedOffsets();
  intervals_.reset();
}

void KeyframeEffectModel::SetComposite(CompositeOperation composite) {
  composite_ = composite;
  intervals_.reset();
}

bool KeyframeEffectModel::HasLogicalProperty() const {
  return std::ranges::any_of(keyframes_,
                             [](const std::unique_ptr<Keyframe>& keyframe) {
                               return keyframe->HasLogicalProperty();
                             });
}

bool KeyframeEffectModel::SetLogicalPropertyResolutionContext(
    WritingDirectionMode writing_direction) {
  bool changed = false;
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    changed |= keyframe->SetLogicalPropertyResolutionContext(writing_direction);
  }
  if (changed) {
    intervals_.reset();
  }
  return changed;
}

std::vector<CssPropertyName> KeyframeEffectModel::Properties() const {
  std::vector<CssPropertyName> properties;
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    if (!keyframe->HasComputedOffset()) {
      continue;
    }
    for (const CssPropertyValue& property : keyframe->PropertyValues()) {
      if (!std::ranges::contains(properties, property.name())) {
        properties.push_back(property.name());
      }
    }
  }
  return properties;
}

std::vector<Interpolation> KeyframeEffectModel::Sample(
    double progress,
    TimingFunction::LimitDirection limit_direction) const {
  std::vector<Interpolation> result;
  for (const Interval& interval : EnsureIntervals()) {
    if (progress < interval.apply_from || progress >= interval.apply_to) {
      continue;
    }
    const PropertyKeyframe& start = interval.start;
    const double length = interval.end.offset - start.offset;
    const double fraction =
        length == 0 ? 0 : (progress - start.offset) / length;
    result.emplace_back(interval.property, start.value, interval.end.value,
                        start.easing->Evaluate(fraction, limit_direction));
  }
  return result;
}

std::unique_ptr<KeyframeEffectModel> KeyframeEffectModel::Clone() const {
  KeyframeVector keyframes;
  keyframes.reserve(keyframes_.size());
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    keyframes.push_back(keyframe->Clone());
  }
  return std::make_unique<KeyframeEffectModel>(std::move(keyframes), composite_,
                                               default_easing_);
}

// static
std::vector<double> KeyframeEffectModel::GetComputedOffsets(
    const KeyframeVector& keyframes) {
  double last_offset = -std::numeric_limits<double>::max();
  // With NaN for one that is not known.
  std::vector<double> result;
  std::vector<OffsetType> types;
  result.reserve(keyframes.size());
  types.reserve(keyframes.size());
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes) {
    const OffsetType type = OffsetTypeOf(*keyframe);
    if (type == OffsetType::kSpecified) {
      DCHECK_GE(*keyframe->Offset(), last_offset);
      last_offset = *keyframe->Offset();
    }
    types.push_back(type);
    result.push_back(
        keyframe->Offset().value_or(std::numeric_limits<double>::quiet_NaN()));
  }

  // The last one without an offset is at 1 if none after it has one.
  for (size_t i = result.size(); i-- > 0;) {
    if (types[i] == OffsetType::kSpecified) {
      break;
    }
    if (types[i] == OffsetType::kComputed) {
      result[i] = 1;
      break;
    }
  }

  // The first one without an offset is at 0 if none before it has one.
  size_t last_index = 0;
  for (size_t i = 0; i < result.size(); ++i) {
    if (types[i] == OffsetType::kSpecified) {
      last_offset = result[i];
      last_index = i;
      break;
    }
    if (types[i] == OffsetType::kComputed && result[i] != 1) {
      last_offset = 0;
      last_index = i;
      result[i] = 0;
      break;
    }
  }
  if (last_offset < 0) {
    // Every offset is one of a timeline's range, or the only other is at 1.
    return result;
  }

  // The others are spaced evenly between those that have an offset, without
  // the keyframes at offsets of a timeline's range.
  size_t skipped_since_last_index = 0;
  for (size_t i = last_index + 1; i < result.size(); ++i) {
    if (types[i] == OffsetType::kTimeline) {
      ++skipped_since_last_index;
      continue;
    }
    const double offset = result[i];
    if (std::isnan(offset)) {
      continue;
    }
    size_t skipped_during_fill = 0;
    for (size_t j = 1; j < i - last_index; ++j) {
      if (types[last_index + j] == OffsetType::kTimeline) {
        ++skipped_during_fill;
        continue;
      }
      result[last_index + j] =
          last_offset + (offset - last_offset) * (j - skipped_during_fill) /
                            (i - last_index - skipped_since_last_index);
    }
    last_index = i;
    last_offset = offset;
    skipped_since_last_index = 0;
  }
  return result;
}

std::vector<CssPropertyName> KeyframeEffectModel::ChangingProperties() const {
  std::vector<CssPropertyName> result;
  // Those of one property follow one another.
  for (const Interval& interval : EnsureIntervals()) {
    if (!interval.is_static &&
        (result.empty() || result.back() != interval.property)) {
      result.push_back(interval.property);
    }
  }
  return result;
}

const std::vector<KeyframeEffectModel::Interval>&
KeyframeEffectModel::EnsureIntervals() const {
  if (intervals_) {
    return *intervals_;
  }

  // The properties as they come first.
  struct Group {
    CssPropertyName property;
    std::vector<PropertyKeyframe> keyframes;
  };
  std::vector<Group> groups;
  // By the names that the keyframes keep.
  absl::flat_hash_map<std::pair<CssPropertyId, std::u16string_view>, size_t>
      places;
  scoped_refptr<const TimingFunction> easing_at_start = default_easing_;
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    if (!keyframe->HasComputedOffset()) {
      continue;
    }
    const auto easing = base::WrapRefCounted(&keyframe->Easing());
    if (keyframe->ComputedOffset() == 0) {
      easing_at_start = easing;
    }
    const CompositeOperation composite =
        keyframe->Composite().value_or(composite_);
    for (const CssPropertyValue& property : keyframe->PropertyValues()) {
      const CssPropertyName& name = property.name();
      const auto [place, is_new] = places.try_emplace(
          std::pair(name.id(),
                    std::u16string_view(name.custom_property_name())),
          groups.size());
      if (is_new) {
        groups.push_back({.property = name});
      }
      KeyframeValue value(property.ValueRef(), composite, keyframe->Tree(),
                          keyframe->StyleOfValues(), keyframe->ControlsStyle());
      value.jumps_halfway = keyframe->JumpsHalfway();
      value.type = keyframe->TypeOfValues();
      value.is_attr_tainted = keyframe->IsAttrTainted();
      groups[place->second].keyframes.push_back(
          {.offset = keyframe->ComputedOffset(),
           .easing = easing,
           .value = std::move(value)});
    }
  }

  intervals_.emplace();
  for (Group& group : groups) {
    AddIntervals(group.property, std::move(group.keyframes), *easing_at_start,
                 *intervals_);
  }
  return *intervals_;
}

// static
void KeyframeEffectModel::AddIntervals(const CssPropertyName& property,
                                       std::vector<PropertyKeyframe> keyframes,
                                       const TimingFunction& easing_at_start,
                                       std::vector<Interval>& intervals) {
  // https://drafts.csswg.org/web-animations-1/#the-effect-value-of-a-keyframe-animation-effect
  // has a neutral keyframe at either end that has none.
  if (keyframes.front().offset > 0) {
    keyframes.insert(
        keyframes.begin(),
        PropertyKeyframe{.offset = 0,
                         .easing = base::WrapRefCounted(&easing_at_start)});
  }
  if (keyframes.back().offset < 1) {
    keyframes.push_back(PropertyKeyframe{
        .offset = 1, .easing = LinearTimingFunction::Shared()});
  }

  // PropertySpecificKeyframeGroup::CheckIfStatic(): one value holds all along,
  // but a list-style-image is a cross-fade even of two that are the same, and a
  // transition always goes from one to another, whatever their text is.
  const KeyframeValue& first = keyframes.front().value;
  if (property.id() != CssPropertyId::kListStyleImage && !first.style &&
      std::ranges::all_of(keyframes, [&](const PropertyKeyframe& keyframe) {
        return !keyframe.value.IsNeutral() &&
               keyframe.value.composite == first.composite &&
               *keyframe.value.value == *first.value;
      })) {
    // Blink reads it at its start whatever the easing, which may jump there.
    PropertyKeyframe only = keyframes.front();
    only.easing = LinearTimingFunction::Shared();
    intervals.push_back(
        {.property = property, .start = only, .end = only, .is_static = true});
    return;
  }

  // Of several keyframes at one offset, those between the first and the last
  // never count.
  for (size_t i = keyframes.size() - 2; i > 0; --i) {
    if (keyframes[i - 1].offset == keyframes[i].offset &&
        keyframes[i + 1].offset == keyframes[i].offset) {
      keyframes.erase(keyframes.begin() + i);
    }
  }

  const size_t last = keyframes.size() - 1;
  for (size_t i = 0; i < last; ++i) {
    size_t start = i;
    size_t end = i + 1;
    Interval interval = {.property = property};
    // The first and the last one go on beyond the iteration, unless two
    // keyframes are at its end: then the outer one holds from there on.
    if (i == 0) {
      if (keyframes[end].offset == 0) {
        end = start;
      }
    } else {
      interval.apply_from = keyframes[start].offset;
    }
    if (i == last - 1) {
      if (keyframes[start].offset == 1) {
        start = end;
      }
    } else {
      interval.apply_to = keyframes[i + 1].offset;
    }
    if (interval.apply_from == interval.apply_to) {
      continue;
    }
    interval.start = keyframes[start];
    interval.end = keyframes[end];
    intervals.push_back(std::move(interval));
  }
}

void KeyframeEffectModel::ResolveComputedOffsets() {
  const std::vector<double> offsets = GetComputedOffsets(keyframes_);
  for (size_t i = 0; i < keyframes_.size(); ++i) {
    keyframes_[i]->SetComputedOffset(offsets[i]);
  }
}

}  // namespace mitto
