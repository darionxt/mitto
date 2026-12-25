// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/font_features_test.cc

#include "mitto/fonts/font_features.h"

#include <hb.h>

#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

using LigaturesState = FontDescription::LigaturesState;
using VariantNumeric = FontDescription::VariantNumeric;
using VariantEastAsian = FontDescription::VariantEastAsian;

// The features in their order, each with its value unless it is 1.
std::string FeaturesOf(const FontDescription& description) {
  std::string features;
  for (const hb_feature_t& feature : GetFontFeatures(description)) {
    std::string tag(4, ' ');
    hb_tag_to_string(feature.tag, tag.data());
    base::StrAppend(&features, {features.empty() ? "" : " ", tag});
    if (feature.value != 1) {
      base::StrAppend(&features, {"=", base::NumberToString(feature.value)});
    }
  }
  return features;
}

TEST(FontFeaturesTest, OfFontVariant) {
  FontDescription description;
  description.text_spacing_trim = TextSpacingTrim::kSpaceAll;
  EXPECT_EQ(FeaturesOf(description), "");

  description.common_ligatures = LigaturesState::kDisabled;
  description.discretionary_ligatures = LigaturesState::kEnabled;
  description.historical_ligatures = LigaturesState::kEnabled;
  EXPECT_EQ(FeaturesOf(description), "liga=0 clig=0 dlig hlig");
  // No ligature bridges the spacing between letters.
  description.letter_spacing = 1;
  EXPECT_EQ(FeaturesOf(description), "liga=0 clig=0 calt=0");

  description = FontDescription();
  description.text_spacing_trim = TextSpacingTrim::kSpaceAll;
  description.width_variant = kThirdWidth;
  description.variant_east_asian = {
      .form = VariantEastAsian::Form::kTraditional,
      .width = VariantEastAsian::Width::kProportional,
      .ruby = true};
  description.variant_numeric = {.figure = VariantNumeric::Figure::kOldstyle,
                                 .spacing = VariantNumeric::Spacing::kTabular,
                                 .fraction = VariantNumeric::Fraction::kStacked,
                                 .ordinal = true,
                                 .slashed_zero = true};
  description.variant_position = FontDescription::VariantPosition::kSuper;
  description.feature_settings = {{"liga", 0}, {"ss01", -1}};
  EXPECT_EQ(FeaturesOf(description),
            "twid trad pwid ruby onum tnum afrc ordn zero liga=0 "
            "ss01=4294967295 sups");
}

// The style's own settings of the glyphs' widths replace those that trim the
// space between punctuation.
TEST(FontFeaturesTest, ContextualSpacing) {
  for (const FontOrientation orientation :
       {FontOrientation::kHorizontal, FontOrientation::kVerticalRotated,
        FontOrientation::kVerticalMixed, FontOrientation::kVerticalUpright}) {
    FontDescription description;
    description.orientation = orientation;
    const bool is_horizontal = !IsVerticalAnyUpright(orientation);
    const std::string contextual = is_horizontal ? "chws" : "vchw";
    EXPECT_EQ(FeaturesOf(description), contextual);
    description.feature_settings = {{contextual, 0}};
    EXPECT_EQ(FeaturesOf(description), base::StrCat({contextual, "=0"}));
    for (const std::string width :
         {is_horizontal ? "halt" : "vhal", is_horizontal ? "palt" : "vpal"}) {
      description.feature_settings = {{width, 1}};
      EXPECT_EQ(FeaturesOf(description), width);
      description.feature_settings = {{width, 0}};
      EXPECT_EQ(FeaturesOf(description),
                base::StrCat({width, "=0 ", contextual}));
    }
    // Several are all passed on.
    description.feature_settings = {
        {"chws", 1}, {"halt", 1}, {"vchw", 1}, {"vhal", 1}};
    EXPECT_EQ(FeaturesOf(description), "chws halt vchw vhal");
  }
}

}  // namespace

}  // namespace mitto::fonts
