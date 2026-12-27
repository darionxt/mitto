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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/css_keyframes.h"

#include <stddef.h>

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/animation/css_animation_data.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/dom/animation/string_keyframe.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_animation_data.h"

namespace mitto {

namespace {

using StringKeyframes = std::vector<std::unique_ptr<StringKeyframe>>;

void SetOffset(StringKeyframe& keyframe, const CssKeyframeOffset& offset) {
  if (offset.range == CssValueId::kInvalid) {
    keyframe.SetOffset(offset.fraction);
    keyframe.SetTimelineOffset(std::nullopt);
    return;
  }
  keyframe.SetOffset(std::nullopt);
  keyframe.SetTimelineOffset(TimelineOffset{
      .range_name =
          computed_value_conversion::KeywordValue(offset.range)->CssText(),
      .percent = static_cast<float>(100 * offset.fraction)});
}

// The easing that `value` of animation-timing-function gives a keyframe.
scoped_refptr<const TimingFunction> EasingOf(
    const CssValue& value,
    const Document& document,
    const ComputedStyle& parent_style,
    const scoped_refptr<const TimingFunction>& default_easing) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  if (keyword && keyword->value_id() == CssValueId::kInherit &&
      parent_style.Animations()) {
    return CssAnimationData(parent_style.Animations()).Easing(0);
  }
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    Window* const window = document.DefaultView();
    const MediaValues media_values =
        window ? MediaValuesFor(*window) : MediaValues();
    return TimingFunction::FromCssValue(
        CssFixedLengthResolver(media_values.LengthSizes()), list->First());
  }
  if (keyword) {
    return CssAnimationData(/*data=*/nullptr).Easing(0);
  }
  // As var() is not resolved in it.
  return default_easing;
}

// ProcessKeyframesRule(): a keyframe for each selector of each block, by their
// offsets.
StringKeyframes ProcessKeyframesRule(
    const StyleRuleKeyframes& rule,
    StyleTreeId tree,
    const Document& document,
    const ComputedStyle& parent_style,
    WritingDirectionMode writing_direction,
    const scoped_refptr<const TimingFunction>& default_easing) {
  StringKeyframes keyframes;
  for (const scoped_refptr<const StyleRuleKeyframe>& block : rule.Keyframes()) {
    auto keyframe = std::make_unique<StringKeyframe>();
    keyframe->SetTree(tree);
    keyframe->SetEasing(default_easing);
    for (const CssPropertyValue& declaration :
         block->Properties().Properties()) {
      const CssPropertyName& name = declaration.name();
      const CssValue& value = *declaration.ValueRef();
      if (name.IsCustomProperty()) {
        keyframe->SetPropertyValue(name, declaration.ValueRef());
        continue;
      }
      const CssProperty& property = CssProperty::Get(name.id());
      if (name.id() == CssPropertyId::kAnimationComposition) {
        const auto* const list = DynamicTo<CssValueList>(&value);
        if (list && CssIdentifierValue::Is(list->First())) {
          keyframe->SetComposite(ToCompositeOperation(list->First()));
        }
      } else if (name.id() == CssPropertyId::kAnimationTimingFunction) {
        keyframe->SetEasing(
            EasingOf(value, document, parent_style, default_easing));
      } else if (!property.IsAnimationAffecting()) {
        const CssPropertyId physical =
            property.IsLogical()
                ? ResolveSurrogate(property, writing_direction.GetWritingMode(),
                                   writing_direction.Direction())
                : name.id();
        keyframe->SetPropertyValue(CssPropertyName(physical),
                                   declaration.ValueRef());
      }
    }
    const std::vector<CssKeyframeOffset>& offsets = block->Keys();
    SetOffset(*keyframe, offsets.front());
    const StringKeyframe& first = *keyframe;
    keyframes.push_back(std::move(keyframe));
    for (size_t i = 1; i < offsets.size(); ++i) {
      std::unique_ptr<StringKeyframe> clone = first.CloneAsString();
      SetOffset(*clone, offsets[i]);
      keyframes.push_back(std::move(clone));
    }
  }
  for (size_t i = 0; i < keyframes.size(); ++i) {
    keyframes[i]->SetIndex(i);
  }
  // Those at an offset of a timeline's range come first.
  std::ranges::stable_sort(keyframes, std::less<>(),
                           [](const std::unique_ptr<StringKeyframe>& keyframe) {
                             return keyframe->Offset();
                           });
  return keyframes;
}

// The first from `start` on that `keyframe` can go into, or nullopt.
std::optional<size_t> FindIndexOfMatchingKeyframe(
    const StringKeyframes& keyframes,
    size_t start,
    const StringKeyframe& keyframe) {
  for (size_t i = start; i < keyframes.size(); ++i) {
    const StringKeyframe& other = *keyframes[i];
    if (keyframe.Offset() && other.Offset() &&
        *keyframe.Offset() < *other.Offset()) {
      break;
    }
    // Those at an offset of a timeline's range need not be in a row.
    if (keyframe.GetTimelineOffset() == other.GetTimelineOffset() &&
        keyframe.Easing().ToString() == other.Easing().ToString() &&
        keyframe.Composite() == other.Composite()) {
      return i;
    }
  }
  return std::nullopt;
}

// The style that `target` or its pseudo-element has a box by, or null.
const ComputedStyle* StyleOf(Element& target, PseudoId pseudo_id) {
  const ComputedStyle* const style = target.GetComputedStyle();
  if (!style || pseudo_id == kPseudoIdNone) {
    return style;
  }
  const ComputedStyle* const pseudo_style =
      target.GetDocument().GetStyleEngine()->EnsurePseudoElementStyle(
          target, pseudo_id, /*argument=*/{});
  return pseudo_style && !pseudo_style->IsEnsuredInDisplayNone() ? pseudo_style
                                                                 : nullptr;
}

// ResolveComputedValues(): without custom properties, as those are not in the
// specification either: https://github.com/w3c/csswg-drafts/issues/5126
void ResolveComputedValues(Element& target,
                           PseudoId pseudo_id,
                           const ComputedStyle& style,
                           StringKeyframe& keyframe) {
  const base::span<const CssPropertyValue> values = keyframe.PropertyValues();
  const std::vector<CssPropertyValue> properties(values.begin(), values.end());
  for (const CssPropertyValue& property : properties) {
    if (property.name().IsCustomProperty()) {
      keyframe.RemoveCustomProperty(property.name());
    } else if (scoped_refptr<const CssValue> computed =
                   target.GetDocument().GetStyleEngine()->ComputeValue(
                       target, pseudo_id, style, property)) {
      keyframe.SetPropertyValue(property.name(), std::move(computed));
    }
  }
}

StringKeyframe& FindOrInsertKeyframe(
    StringKeyframes& keyframes,
    double offset,
    const scoped_refptr<const TimingFunction>& default_easing) {
  auto place = keyframes.begin();
  for (; place != keyframes.end(); ++place) {
    StringKeyframe& keyframe = **place;
    if (!keyframe.Offset()) {
      continue;
    }
    if (*keyframe.Offset() == offset && keyframe.Easing() == *default_easing &&
        keyframe.Composite().value_or(CompositeOperation::kReplace) ==
            CompositeOperation::kReplace) {
      return keyframe;
    }
    if (*keyframe.Offset() > offset) {
      break;
    }
  }
  auto missing = std::make_unique<StringKeyframe>();
  missing->SetOffset(offset);
  missing->SetEasing(default_easing);
  missing->SetComposite(CompositeOperation::kReplace);
  return **keyframes.insert(place, std::move(missing));
}

// The keyframes of `model` with the computed values of `target`, and those that
// it has at the start and at the end.
StringKeyframes ComputeKeyframes(const KeyframeEffectModel& model,
                                 Element& target,
                                 PseudoId pseudo_id) {
  const ComputedStyle* const style = StyleOf(target, pseudo_id);
  const scoped_refptr<const TimingFunction>& default_easing =
      model.DefaultEasing();
  const std::vector<CssPropertyName> all_properties = model.Properties();
  const std::vector<double> offsets =
      KeyframeEffectModel::GetComputedOffsets(model.Frames());
  // Those that a keyframe at the start sets, and one at the end.
  std::vector<CssPropertyName> from_properties;
  std::vector<CssPropertyName> to_properties;
  StringKeyframes keyframes;
  for (size_t i = 0; i < model.Frames().size(); ++i) {
    std::unique_ptr<StringKeyframe> keyframe =
        static_cast<const StringKeyframe&>(*model.Frames()[i]).CloneAsString();
    if (style) {
      ResolveComputedValues(target, pseudo_id, *style, *keyframe);
    }
    std::vector<CssPropertyName>* const at_end =
        offsets[i] <= 0   ? &from_properties
        : offsets[i] >= 1 ? &to_properties
                          : nullptr;
    if (at_end) {
      for (const CssPropertyValue& property : keyframe->PropertyValues()) {
        if (!std::ranges::contains(*at_end, property.name())) {
          at_end->push_back(property.name());
        }
      }
    }
    keyframes.push_back(std::move(keyframe));
  }

  // Null without a style.
  scoped_refptr<const ComputedStyle> underlying;
  const auto add_missing = [&](double offset,
                               const std::vector<CssPropertyName>& present) {
    if (keyframes.empty() || present.size() >= all_properties.size()) {
      return;
    }
    StringKeyframe& keyframe =
        FindOrInsertKeyframe(keyframes, offset, default_easing);
    if (!style) {
      return;
    }
    if (!underlying) {
      underlying =
          target.GetDocument().GetStyleEngine()->StyleForInterpolations(
              target, pseudo_id, ActiveInterpolations());
    }
    for (const CssPropertyName& property : all_properties) {
      if (property.IsCustomProperty() ||
          std::ranges::contains(present, property)) {
        continue;
      }
      if (const scoped_refptr<const CssValue> value = ComputedValue(
              property.id(), *underlying, CssValuePhase::kComputedValue)) {
        keyframe.SetPropertyValue(property, value->CssText(),
                                  *DefaultCssParserContext());
      }
    }
  };
  add_missing(0, from_properties);
  add_missing(1, to_properties);
  return keyframes;
}

}  // namespace

std::unique_ptr<KeyframeEffectModel> CreateCssKeyframeEffectModel(
    const StyleRuleKeyframes& rule,
    StyleTreeId tree,
    const Document& document,
    const ComputedStyle& parent_style,
    WritingDirectionMode writing_direction,
    scoped_refptr<const TimingFunction> default_easing,
    CompositeOperation composite) {
  StringKeyframes keyframes = ProcessKeyframesRule(
      rule, tree, document, parent_style, writing_direction, default_easing);

  // From the last on, each goes into one that is there with the same offset,
  // easing and operation, but for the properties that a later one has set at
  // the offset.
  using Properties = std::vector<CssPropertyName>;
  Properties properties_at_offset;
  std::map<std::pair<std::u16string, float>, Properties>
      properties_at_timeline_offsets;
  std::optional<double> last_offset;
  size_t merged_count = 0;
  for (size_t source = keyframes.size(); source-- > 0;) {
    std::unique_ptr<StringKeyframe> keyframe = std::move(keyframes[source]);
    const std::optional<TimelineOffset>& timeline_offset =
        keyframe->GetTimelineOffset();
    if (!timeline_offset && last_offset != keyframe->Offset()) {
      properties_at_offset.clear();
      last_offset = keyframe->Offset();
    }
    Properties& set_properties =
        timeline_offset
            ? properties_at_timeline_offsets[{timeline_offset->range_name,
                                              timeline_offset->percent}]
            : properties_at_offset;
    const std::optional<size_t> match = FindIndexOfMatchingKeyframe(
        keyframes, source + merged_count + 1, *keyframe);
    for (const CssPropertyValue& property : keyframe->PropertyValues()) {
      if (std::ranges::contains(set_properties, property.name())) {
        continue;
      }
      if (match) {
        keyframes[*match]->SetPropertyValue(property.name(),
                                            property.ValueRef());
      }
      set_properties.push_back(property.name());
    }
    if (match) {
      ++merged_count;
    } else {
      keyframes[source + merged_count] = std::move(keyframe);
    }
  }
  // KeyframeEffectModel adds the neutral keyframes at the ends.
  return KeyframeEffectModel::CreateForCss(
      KeyframeVector(std::make_move_iterator(keyframes.begin() + merged_count),
                     std::make_move_iterator(keyframes.end())),
      composite, std::move(default_easing));
}

KeyframeVector GetComputedCssKeyframes(const KeyframeEffectModel& model,
                                       Element* target,
                                       PseudoId pseudo_id) {
  DCHECK(model.IsCss());
  KeyframeVector result;
  if (target) {
    StringKeyframes keyframes = ComputeKeyframes(model, *target, pseudo_id);
    std::ranges::move(keyframes, std::back_inserter(result));
  } else {
    std::ranges::transform(model.Frames(), std::back_inserter(result),
                           &Keyframe::Clone);
  }
  const std::vector<double> offsets =
      KeyframeEffectModel::GetComputedOffsets(result);
  for (size_t i = 0; i < result.size(); ++i) {
    result[i]->SetComputedOffset(offsets[i]);
  }

  // CalculateKeyframeOrdering(): those at an offset of a timeline's range come
  // last.
  std::ranges::stable_sort(result, [](const std::unique_ptr<Keyframe>& first,
                                      const std::unique_ptr<Keyframe>& second) {
    const bool is_in_range = first->GetTimelineOffset().has_value();
    if (is_in_range != second->GetTimelineOffset().has_value()) {
      return !is_in_range;
    }
    return is_in_range ? first->Index() < second->Index()
                       : first->Offset() < second->Offset();
  });
  return result;
}

}  // namespace mitto
