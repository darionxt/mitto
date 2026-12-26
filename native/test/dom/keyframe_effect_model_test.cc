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
// Blink's own tests of the keyframes of an effect, as far as they are of what
// the keyframes set at a time of an iteration, with more of mitto's own about
// its ends. What the values between two keyframes come to is
// native/test/style/interpolation_test.cc's, and a Page's in
// tests/test_page_animated_styles.py.
//
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect_model_test.cc

#include "mitto/dom/animation/keyframe_effect_model.h"

#include <cmath>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/string_keyframe.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/timing_function.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr TimingFunction::LimitDirection kRight =
    TimingFunction::LimitDirection::kRight;

using Declarations =
    std::initializer_list<std::pair<std::string_view, std::string_view>>;

std::unique_ptr<StringKeyframe> MakeKeyframe(std::optional<double> offset,
                                             Declarations declarations) {
  auto keyframe = std::make_unique<StringKeyframe>();
  keyframe->SetOffset(offset);
  for (const auto& [property, value] : declarations) {
    keyframe->SetPropertyValue(
        *CssPropertyName::From(base::UTF8ToUTF16(property),
                               bindings::RuntimeFeatureSet::Stable()),
        base::UTF8ToUTF16(value), *MakeTestParserContext());
  }
  return keyframe;
}

template <typename... Keyframes>
KeyframeVector ToVector(Keyframes... keyframes) {
  KeyframeVector vector;
  (vector.push_back(std::move(keyframes)), ...);
  return vector;
}

KeyframeVector KeyframesAtZeroAndOne(std::string_view property,
                                     std::string_view zero_value,
                                     std::string_view one_value) {
  return ToVector(MakeKeyframe(0, {{property, zero_value}}),
                  MakeKeyframe(1, {{property, one_value}}));
}

Interpolation SampleOne(const KeyframeEffectModel& model,
                        double progress,
                        TimingFunction::LimitDirection direction = kRight) {
  const std::vector<Interpolation> values = model.Sample(progress, direction);
  CHECK_EQ(values.size(), 1u);
  return values[0];
}

std::string TextOf(const KeyframeValue& keyframe) {
  return keyframe.IsNeutral() ? "(neutral)"
                              : base::UTF16ToUTF8(keyframe.value->CssText());
}

// The value of the nearer keyframe, which one that does not go over into the
// other's holds.
std::string NearerValue(const Interpolation& interpolation) {
  return TextOf(interpolation.fraction < 0.5 ? interpolation.start
                                             : interpolation.end);
}

std::string NearerValue(const KeyframeEffectModel& model, double progress) {
  return NearerValue(SampleOne(model, progress));
}

bool IsNear(double expected, double value) {
  return std::abs(expected - value) <= 0.0000001;
}

}  // namespace

TEST(KeyframeEffectModelTest, BasicOperation) {
  const KeyframeEffectModel model(
      KeyframesAtZeroAndOne("font-family", "serif", "cursive"));
  const Interpolation value = SampleOne(model, 0.6);
  EXPECT_TRUE(value.property == CssPropertyName(CssPropertyId::kFontFamily));
  EXPECT_EQ(NearerValue(value), "cursive");
  EXPECT_FALSE(value.DependsOnUnderlyingValue());
}

TEST(KeyframeEffectModelTest, CompositeEaseIn) {
  KeyframeVector keyframes = KeyframesAtZeroAndOne("left", "3px", "5px");
  keyframes[0]->SetEasing(CubicBezierTimingFunction::Preset(
      CubicBezierTimingFunction::EaseType::kEaseIn));
  const KeyframeEffectModel model(std::move(keyframes));
  EXPECT_TRUE(IsNear(0.4291197695757142, SampleOne(model, 0.6).fraction));
}

TEST(KeyframeEffectModelTest, CompositeCubicBezier) {
  KeyframeVector keyframes = KeyframesAtZeroAndOne("left", "3px", "5px");
  keyframes[0]->SetEasing(CubicBezierTimingFunction::Create(0.42, 0, 0.58, 1));
  const KeyframeEffectModel model(std::move(keyframes));
  EXPECT_TRUE(IsNear(0.6681161300485039, SampleOne(model, 0.6).fraction));
}

TEST(KeyframeEffectModelTest, ExtrapolateReplaceNonInterpolable) {
  const KeyframeEffectModel model(
      KeyframesAtZeroAndOne("font-family", "serif", "cursive"));
  EXPECT_EQ(NearerValue(model, 1.6), "cursive");
}

TEST(KeyframeEffectModelTest, ExtrapolateReplace) {
  const KeyframeEffectModel model(KeyframesAtZeroAndOne("left", "3px", "5px"));
  EXPECT_TRUE(IsNear(1.6, SampleOne(model, 1.6).fraction));
  EXPECT_TRUE(IsNear(-0.5, SampleOne(model, -0.5).fraction));
}

TEST(KeyframeEffectModelTest, ZeroKeyframes) {
  const KeyframeEffectModel model{KeyframeVector()};
  EXPECT_TRUE(model.Sample(0.5, kRight).empty());
}

TEST(KeyframeEffectModelTest, SingleKeyframeAtOffsetZero) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(0, {{"font-family", "serif"}})));
  const Interpolation value = SampleOne(model, 0.6);
  EXPECT_EQ(TextOf(value.start), "serif");
  EXPECT_EQ(TextOf(value.end), "(neutral)");
  EXPECT_TRUE(value.DependsOnUnderlyingValue());
}

TEST(KeyframeEffectModelTest, SingleKeyframeAtOffsetOne) {
  const KeyframeEffectModel model(ToVector(MakeKeyframe(1, {{"left", "5px"}})));
  const Interpolation value = SampleOne(model, 0.6);
  EXPECT_EQ(TextOf(value.start), "(neutral)");
  EXPECT_EQ(TextOf(value.end), "5px");
  EXPECT_TRUE(IsNear(0.6, value.fraction));
}

TEST(KeyframeEffectModelTest, MoreThanTwoKeyframes) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(0, {{"font-family", "serif"}}),
               MakeKeyframe(0.5, {{"font-family", "sans-serif"}}),
               MakeKeyframe(1, {{"font-family", "cursive"}})));
  EXPECT_EQ(NearerValue(model, 0.3), "sans-serif");
  EXPECT_EQ(NearerValue(model, 0.8), "cursive");
}

TEST(KeyframeEffectModelTest, EndKeyframeOffsetsUnspecified) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(std::nullopt, {{"font-family", "serif"}}),
               MakeKeyframe(0.5, {{"font-family", "cursive"}}),
               MakeKeyframe(std::nullopt, {{"font-family", "serif"}})));
  EXPECT_EQ(NearerValue(model, 0.1), "serif");
  EXPECT_EQ(NearerValue(model, 0.6), "cursive");
  EXPECT_EQ(NearerValue(model, 0.9), "serif");
}

TEST(KeyframeEffectModelTest, SampleOnKeyframe) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(0, {{"font-family", "serif"}}),
               MakeKeyframe(0.5, {{"font-family", "cursive"}}),
               MakeKeyframe(1, {{"font-family", "serif"}})));
  EXPECT_EQ(NearerValue(model, 0), "serif");
  EXPECT_EQ(NearerValue(model, 0.5), "cursive");
  EXPECT_EQ(NearerValue(model, 1), "serif");
}

TEST(KeyframeEffectModelTest, MultipleKeyframesWithSameOffset) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(0, {{"font-family", "serif"}}),
               MakeKeyframe(0.1, {{"font-family", "sans-serif"}}),
               MakeKeyframe(0.1, {{"font-family", "monospace"}}),
               MakeKeyframe(0.5, {{"font-family", "cursive"}}),
               MakeKeyframe(0.5, {{"font-family", "fantasy"}}),
               MakeKeyframe(0.5, {{"font-family", "system-ui"}}),
               MakeKeyframe(0.9, {{"font-family", "serif"}}),
               MakeKeyframe(0.9, {{"font-family", "sans-serif"}}),
               MakeKeyframe(1, {{"font-family", "monospace"}})));
  EXPECT_EQ(NearerValue(model, 0), "serif");
  EXPECT_EQ(NearerValue(model, 0.2), "monospace");
  EXPECT_EQ(NearerValue(model, 0.4), "cursive");
  EXPECT_EQ(NearerValue(model, 0.5), "system-ui");
  EXPECT_EQ(NearerValue(model, 0.6), "system-ui");
  EXPECT_EQ(NearerValue(model, 0.8), "serif");
  EXPECT_EQ(NearerValue(model, 1), "monospace");
}

TEST(KeyframeEffectModelTest, MultipleKeyframesAtTheEnds) {
  // The outer one of two holds beyond the iteration, and the other from there
  // inwards.
  const KeyframeEffectModel model(ToVector(
      MakeKeyframe(0, {{"order", "1"}}), MakeKeyframe(0, {{"order", "2"}}),
      MakeKeyframe(1, {{"order", "3"}}), MakeKeyframe(1, {{"order", "4"}})));
  EXPECT_EQ(NearerValue(model, -0.1), "1");
  EXPECT_EQ(NearerValue(model, 0), "2");
  EXPECT_EQ(NearerValue(model, 0.9), "3");
  EXPECT_EQ(NearerValue(model, 1), "4");
  EXPECT_EQ(NearerValue(model, 2), "4");
}

TEST(KeyframeEffectModelTest, MultipleProperties) {
  const KeyframeEffectModel model(ToVector(
      MakeKeyframe(
          0, {{"font-family", "serif"}, {"font-synthesis-weight", "auto"}}),
      MakeKeyframe(
          1, {{"font-family", "cursive"}, {"font-synthesis-weight", "none"}})));
  const std::vector<Interpolation> values = model.Sample(0.6, kRight);
  ASSERT_EQ(values.size(), 2u);
  for (const Interpolation& value : values) {
    if (value.property == CssPropertyName(CssPropertyId::kFontFamily)) {
      EXPECT_EQ(NearerValue(value), "cursive");
    } else {
      EXPECT_TRUE(value.property ==
                  CssPropertyName(CssPropertyId::kFontSynthesisWeight));
      EXPECT_EQ(NearerValue(value), "none");
    }
  }
}

TEST(KeyframeEffectModelTest, AddSyntheticKeyframes) {
  const KeyframeEffectModel model(
      ToVector(MakeKeyframe(0.5, {{"left", "4px"}})));
  EXPECT_EQ(TextOf(SampleOne(model, 0.25).start), "(neutral)");
  EXPECT_EQ(TextOf(SampleOne(model, 0.25).end), "4px");
  EXPECT_EQ(TextOf(SampleOne(model, 0.75).start), "4px");
  EXPECT_EQ(TextOf(SampleOne(model, 0.75).end), "(neutral)");
  EXPECT_TRUE(IsNear(0.5, SampleOne(model, 0.25).fraction));
}

TEST(KeyframeEffectModelTest, SyntheticKeyframeHasTheEasingOfItsOffset) {
  // The keyframe at 0 has no `left`, but its easing goes for that too.
  KeyframeVector keyframes = ToVector(MakeKeyframe(0, {{"order", "1"}}),
                                      MakeKeyframe(1, {{"left", "4px"}}));
  keyframes[0]->SetEasing(
      StepsTimingFunction::Create(1, StepsTimingFunction::StepPosition::kEnd));
  const KeyframeEffectModel model(std::move(keyframes));
  for (const Interpolation& value : model.Sample(0.9, kRight)) {
    EXPECT_EQ(value.fraction, 0.0);
  }
}

TEST(KeyframeEffectModelTest, CompositeOfTheEffectAndOfAKeyframe) {
  KeyframeVector keyframes = KeyframesAtZeroAndOne("order", "3", "5");
  keyframes[1]->SetComposite(CompositeOperation::kReplace);
  KeyframeEffectModel model(std::move(keyframes), CompositeOperation::kAdd);
  EXPECT_TRUE(SampleOne(model, 0.5).start.composite ==
              CompositeOperation::kAdd);
  EXPECT_TRUE(SampleOne(model, 0.5).end.composite ==
              CompositeOperation::kReplace);

  model.SetComposite(CompositeOperation::kReplace);
  EXPECT_FALSE(SampleOne(model, 0.5).DependsOnUnderlyingValue());
}

TEST(KeyframeEffectModelTest, RejectInvalidPropertyValue) {
  EXPECT_TRUE(MakeKeyframe(0, {{"background-color", "not a valid color"}})
                  ->PropertyValues()
                  .empty());
  EXPECT_EQ(
      MakeKeyframe(0, {{"background-color", "blue"}})->PropertyValues().size(),
      1u);
}

TEST(KeyframeEffectModelTest, StaticProperty) {
  const KeyframeEffectModel model(KeyframesAtZeroAndOne("left", "3px", "3px"));
  EXPECT_EQ(SampleOne(model, 0.6).fraction, 0.0);
  EXPECT_EQ(TextOf(SampleOne(model, 0.6).end), "3px");
  EXPECT_EQ(SampleOne(model, 7).fraction, 0.0);

  // Even one image makes a cross-fade of the two.
  const KeyframeEffectModel images(
      KeyframesAtZeroAndOne("list-style-image", "url(a.png)", "url(a.png)"));
  EXPECT_TRUE(IsNear(0.6, SampleOne(images, 0.6).fraction));
}

TEST(KeyframeEffectModelTest, NewKeyframesTakeThePlaceOfTheOld) {
  KeyframeEffectModel model(KeyframesAtZeroAndOne("left", "3px", "5px"));
  EXPECT_EQ(TextOf(SampleOne(model, 0.5).start), "3px");
  model.SetFrames(KeyframesAtZeroAndOne("order", "1", "2"));
  EXPECT_EQ(TextOf(SampleOne(model, 0.5).start), "1");
}

}  // namespace mitto
