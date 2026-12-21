// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/font_features.cc

#include "mitto/fonts/font_features.h"

namespace mitto::fonts {

namespace {

constexpr hb_feature_t ForWholeText(hb_tag_t tag, uint32_t value) {
  return {.tag = tag,
          .value = value,
          .start = HB_FEATURE_GLOBAL_START,
          .end = HB_FEATURE_GLOBAL_END};
}

}  // namespace

std::vector<hb_feature_t> GetFontFeatures(const FontDescription& description) {
  using LigaturesState = FontDescription::LigaturesState;
  std::vector<hb_feature_t> features;
  const bool is_horizontal = !description.IsVerticalAnyUpright();

  // kern/vkrn are enabled by default in HarfBuzz
  if (description.kerning == FontDescription::Kerning::kNone) {
    features.push_back(ForWholeText(
        is_horizontal ? HB_TAG('k', 'e', 'r', 'n') : HB_TAG('v', 'k', 'r', 'n'),
        0));
  }

  const bool letter_spacing = description.letter_spacing != 0;
  const auto is_off = [&](LigaturesState state) {
    return letter_spacing || state == LigaturesState::kDisabled ||
           (state == LigaturesState::kNormal && description.optimizes_speed);
  };
  // clig and liga are on by default in HarfBuzz
  if (is_off(description.common_ligatures)) {
    features.push_back(ForWholeText(HB_TAG('l', 'i', 'g', 'a'), 0));
    features.push_back(ForWholeText(HB_TAG('c', 'l', 'i', 'g'), 0));
  }
  // calt is on by default in HarfBuzz
  if (is_off(description.contextual_ligatures)) {
    features.push_back(ForWholeText(HB_TAG('c', 'a', 'l', 't'), 0));
  }

  switch (description.width_variant) {
    case kHalfWidth:
      features.push_back(ForWholeText(HB_TAG('h', 'w', 'i', 'd'), 1));
      break;
    case kThirdWidth:
      features.push_back(ForWholeText(HB_TAG('t', 'w', 'i', 'd'), 1));
      break;
    case kQuarterWidth:
      features.push_back(ForWholeText(HB_TAG('q', 'w', 'i', 'd'), 1));
      break;
    case kRegularWidth:
      break;
  }

  if (ShouldTrimAdjacent(description.text_spacing_trim)) {
    features.push_back(ForWholeText(
        is_horizontal ? HB_TAG('c', 'h', 'w', 's') : HB_TAG('v', 'c', 'h', 'w'),
        1));
  }
  return features;
}

}  // namespace mitto::fonts
