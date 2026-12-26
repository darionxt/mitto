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

#include "mitto/dom/animation/keyframe_effect_model.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include "base/check_op.h"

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

KeyframeEffectModel::KeyframeEffectModel(KeyframeVector keyframes,
                                         CompositeOperation composite)
    : keyframes_(std::move(keyframes)), composite_(composite) {
  ResolveComputedOffsets();
}

KeyframeEffectModel::~KeyframeEffectModel() = default;

void KeyframeEffectModel::SetFrames(KeyframeVector keyframes) {
  keyframes_ = std::move(keyframes);
  ResolveComputedOffsets();
}

std::vector<CssPropertyName> KeyframeEffectModel::Properties() const {
  std::vector<CssPropertyName> properties;
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    if (!keyframe->HasComputedOffset()) {
      continue;
    }
    for (CssPropertyName& property : keyframe->Properties()) {
      if (!std::ranges::contains(properties, property)) {
        properties.push_back(std::move(property));
      }
    }
  }
  return properties;
}

std::unique_ptr<KeyframeEffectModel> KeyframeEffectModel::Clone() const {
  KeyframeVector keyframes;
  keyframes.reserve(keyframes_.size());
  for (const std::unique_ptr<Keyframe>& keyframe : keyframes_) {
    keyframes.push_back(keyframe->Clone());
  }
  return std::make_unique<KeyframeEffectModel>(std::move(keyframes),
                                               composite_);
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

void KeyframeEffectModel::ResolveComputedOffsets() {
  const std::vector<double> offsets = GetComputedOffsets(keyframes_);
  for (size_t i = 0; i < keyframes_.size(); ++i) {
    keyframes_[i]->SetComputedOffset(offsets[i]);
  }
}

}  // namespace mitto
