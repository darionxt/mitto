// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/font_features.cc

#include "mitto/fonts/font_features.h"

#include <stddef.h>
#include <stdint.h>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::fonts {

namespace {

constexpr hb_feature_t ForWholeText(hb_tag_t tag, uint32_t value) {
  return {.tag = tag,
          .value = value,
          .start = HB_FEATURE_GLOBAL_START,
          .end = HB_FEATURE_GLOBAL_END};
}

// The feature that asks for `value`, one of the values of a property of
// `font-variant`, and none for `normal`.
template <typename T>
struct VariantFeature {
  T value;
  hb_tag_t tag;
};

template <typename T, size_t N>
void AddFeatureOf(T value,
                  const VariantFeature<T> (&variants)[N],
                  std::vector<hb_feature_t>& features) {
  for (const VariantFeature<T>& variant : variants) {
    if (variant.value == value) {
      features.push_back(ForWholeText(variant.tag, 1));
    }
  }
}

void AddEastAsianFeatures(const FontDescription::VariantEastAsian& variant,
                          std::vector<hb_feature_t>& features) {
  using Form = FontDescription::VariantEastAsian::Form;
  using Width = FontDescription::VariantEastAsian::Width;
  static constexpr VariantFeature<Form> kForms[] = {
      {Form::kJis78, HB_TAG('j', 'p', '7', '8')},
      {Form::kJis83, HB_TAG('j', 'p', '8', '3')},
      {Form::kJis90, HB_TAG('j', 'p', '9', '0')},
      {Form::kJis04, HB_TAG('j', 'p', '0', '4')},
      {Form::kSimplified, HB_TAG('s', 'm', 'p', 'l')},
      {Form::kTraditional, HB_TAG('t', 'r', 'a', 'd')}};
  static constexpr VariantFeature<Width> kWidths[] = {
      {Width::kFull, HB_TAG('f', 'w', 'i', 'd')},
      {Width::kProportional, HB_TAG('p', 'w', 'i', 'd')}};
  AddFeatureOf(variant.form, kForms, features);
  AddFeatureOf(variant.width, kWidths, features);
  if (variant.ruby) {
    features.push_back(ForWholeText(HB_TAG('r', 'u', 'b', 'y'), 1));
  }
}

void AddNumericFeatures(const FontDescription::VariantNumeric& variant,
                        std::vector<hb_feature_t>& features) {
  using Figure = FontDescription::VariantNumeric::Figure;
  using Spacing = FontDescription::VariantNumeric::Spacing;
  using Fraction = FontDescription::VariantNumeric::Fraction;
  static constexpr VariantFeature<Figure> kFigures[] = {
      {Figure::kLining, HB_TAG('l', 'n', 'u', 'm')},
      {Figure::kOldstyle, HB_TAG('o', 'n', 'u', 'm')}};
  static constexpr VariantFeature<Spacing> kSpacings[] = {
      {Spacing::kProportional, HB_TAG('p', 'n', 'u', 'm')},
      {Spacing::kTabular, HB_TAG('t', 'n', 'u', 'm')}};
  static constexpr VariantFeature<Fraction> kFractions[] = {
      {Fraction::kStacked, HB_TAG('a', 'f', 'r', 'c')},
      {Fraction::kDiagonal, HB_TAG('f', 'r', 'a', 'c')}};
  AddFeatureOf(variant.figure, kFigures, features);
  AddFeatureOf(variant.spacing, kSpacings, features);
  AddFeatureOf(variant.fraction, kFractions, features);
  if (variant.ordinal) {
    features.push_back(ForWholeText(HB_TAG('o', 'r', 'd', 'n'), 1));
  }
  if (variant.slashed_zero) {
    features.push_back(ForWholeText(HB_TAG('z', 'e', 'r', 'o'), 1));
  }
}

std::vector<hb_feature_t> ToFeatures(
    base::span<const FontSetting<int>> settings) {
  std::vector<hb_feature_t> features;
  for (const FontSetting<int>& setting : settings) {
    features.push_back(ForWholeText(
        hb_tag_from_string(setting.tag.data(),
                           base::checked_cast<int>(setting.tag.size())),
        static_cast<uint32_t>(setting.value)));
  }
  return features;
}

}  // namespace

std::vector<hb_feature_t> GetFontFeatures(const FontDescription& description) {
  using LigaturesState = FontDescription::LigaturesState;
  using VariantPosition = FontDescription::VariantPosition;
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
  // dlig is off by default in HarfBuzz
  if (!letter_spacing &&
      description.discretionary_ligatures == LigaturesState::kEnabled) {
    features.push_back(ForWholeText(HB_TAG('d', 'l', 'i', 'g'), 1));
  }
  // hlig is off by default in HarfBuzz
  if (!letter_spacing &&
      description.historical_ligatures == LigaturesState::kEnabled) {
    features.push_back(ForWholeText(HB_TAG('h', 'l', 'i', 'g'), 1));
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

  AddEastAsianFeatures(description.variant_east_asian, features);
  AddNumericFeatures(description.variant_numeric, features);

  const hb_tag_t chws_or_vchw =
      is_horizontal ? HB_TAG('c', 'h', 'w', 's') : HB_TAG('v', 'c', 'h', 'w');
  const hb_tag_t halt_or_vhal =
      is_horizontal ? HB_TAG('h', 'a', 'l', 't') : HB_TAG('v', 'h', 'a', 'l');
  const hb_tag_t palt_or_vpal =
      is_horizontal ? HB_TAG('p', 'a', 'l', 't') : HB_TAG('v', 'p', 'a', 'l');
  bool default_enable_chws = ShouldTrimAdjacent(description.text_spacing_trim);
  for (const hb_feature_t& feature : ToFeatures(description.feature_settings)) {
    features.push_back(feature);
    // `chws` should not be appended if other glyph-width GPOS feature exists.
    if (feature.tag == chws_or_vchw ||
        (feature.value &&
         (feature.tag == halt_or_vhal || feature.tag == palt_or_vpal))) {
      default_enable_chws = false;
    }
  }
  if (default_enable_chws) {
    features.push_back(ForWholeText(chws_or_vchw, 1));
  }

  static constexpr VariantFeature<VariantPosition> kPositions[] = {
      {VariantPosition::kSub, HB_TAG('s', 'u', 'b', 's')},
      {VariantPosition::kSuper, HB_TAG('s', 'u', 'p', 's')}};
  AddFeatureOf(description.variant_position, kPositions, features);
  return features;
}

}  // namespace mitto::fonts
