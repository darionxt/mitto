// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the declarations that carry out the tactics of
// position-try-fallbacks, which are Blink's, and those of what they make of a
// value.
//
// Upstream: third_party/blink/renderer/core/css/try_value_flips_test.cc

#include "mitto/style/try_value_flips.h"

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_flip_revert_value.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/try_tactic_transform.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Tactics = PositionTryFallback::Tactics;

constexpr TryTactic kBlock = TryTactic::kFlipBlock;
constexpr TryTactic kInline = TryTactic::kFlipInline;
constexpr TryTactic kStart = TryTactic::kFlipStart;

// Where the value of `property` comes from with the tactics.
CssPropertyId SourceOf(CssPropertyId property, const Tactics& tactics) {
  TryValueFlips flips;
  const CssPropertyValueSet* const set =
      flips.FlipSet(tactics, WritingMode::kHorizontalTb);
  const CssValue* const value =
      set ? set->GetPropertyCssValue(CssPropertyName(property)) : nullptr;
  return value ? static_cast<const CssFlipRevertValue&>(*value).property_id()
               : property;
}

size_t CountOf(const Tactics& tactics) {
  TryValueFlips flips;
  return flips.FlipSet(tactics, WritingMode::kHorizontalTb)->size();
}

TEST(TryValueFlipsTest, None) {
  TryValueFlips flips;
  EXPECT_FALSE(flips.FlipSet({}, WritingMode::kHorizontalTb));
  EXPECT_FALSE(
      flips.FlipSet({kInline, TryTactic::kFlipX}, WritingMode::kHorizontalTb));
}

TEST(TryValueFlipsTest, FlipBlock) {
  const Tactics tactics = {kBlock};
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetBlockStart, tactics),
            CssPropertyId::kInsetBlockEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetBlockEnd, tactics),
            CssPropertyId::kInsetBlockStart);
  EXPECT_EQ(SourceOf(CssPropertyId::kMarginBlockStart, tactics),
            CssPropertyId::kMarginBlockEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kMarginBlockEnd, tactics),
            CssPropertyId::kMarginBlockStart);
  // And align-self, justify-self and position-area, each from itself.
  EXPECT_EQ(CountOf(tactics), 7u);
}

TEST(TryValueFlipsTest, FlipInline) {
  const Tactics tactics = {kInline};
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetInlineStart, tactics),
            CssPropertyId::kInsetInlineEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetInlineEnd, tactics),
            CssPropertyId::kInsetInlineStart);
  EXPECT_EQ(SourceOf(CssPropertyId::kMarginInlineStart, tactics),
            CssPropertyId::kMarginInlineEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kMarginInlineEnd, tactics),
            CssPropertyId::kMarginInlineStart);
  EXPECT_EQ(CountOf(tactics), 7u);
  EXPECT_EQ(CountOf({kBlock, kInline}), 11u);
}

TEST(TryValueFlipsTest, FlipStart) {
  const Tactics tactics = {kStart};
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetBlockStart, tactics),
            CssPropertyId::kInsetInlineStart);
  EXPECT_EQ(SourceOf(CssPropertyId::kMarginInlineEnd, tactics),
            CssPropertyId::kMarginBlockEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kAlignSelf, tactics),
            CssPropertyId::kJustifySelf);
  EXPECT_EQ(SourceOf(CssPropertyId::kJustifySelf, tactics),
            CssPropertyId::kAlignSelf);
  EXPECT_EQ(SourceOf(CssPropertyId::kBlockSize, tactics),
            CssPropertyId::kInlineSize);
  EXPECT_EQ(SourceOf(CssPropertyId::kMinInlineSize, tactics),
            CssPropertyId::kMinBlockSize);
  EXPECT_EQ(SourceOf(CssPropertyId::kMaxBlockSize, tactics),
            CssPropertyId::kMaxInlineSize);
  EXPECT_EQ(CountOf(tactics), 17u);
}

TEST(TryValueFlipsTest, FlipStartBlock) {
  const Tactics tactics = {kStart, kBlock};
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetBlockStart, tactics),
            CssPropertyId::kInsetInlineEnd);
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetBlockEnd, tactics),
            CssPropertyId::kInsetInlineStart);
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetInlineStart, tactics),
            CssPropertyId::kInsetBlockStart);
  EXPECT_EQ(SourceOf(CssPropertyId::kInsetInlineEnd, tactics),
            CssPropertyId::kInsetBlockEnd);
}

TEST(TryValueFlipsTest, SameSetForSameTransform) {
  TryValueFlips flips;
  const WritingMode horizontal = WritingMode::kHorizontalTb;
  EXPECT_EQ(flips.FlipSet({kBlock, kInline}, horizontal),
            flips.FlipSet({kInline, kBlock}, horizontal));
  EXPECT_EQ(flips.FlipSet({kInline, kStart}, horizontal),
            flips.FlipSet({kStart, kBlock}, horizontal));
  EXPECT_NE(flips.FlipSet({kInline, kStart}, horizontal),
            flips.FlipSet({kStart, kInline}, horizontal));
}

// What `value` of `property` is once the tactics have turned it.
std::string Flipped(CssPropertyId property,
                    std::u16string_view value,
                    const Tactics& tactics) {
  const WritingDirectionMode writing_direction(WritingMode::kHorizontalTb,
                                               TextDirection::kLtr);
  const scoped_refptr<const CssValue> parsed =
      ParseTestValue(property, value, *MakeTestParserContext());
  CHECK(parsed);
  return base::UTF16ToUTF8(
      TryValueFlips::FlipValue(
          property, *parsed,
          TryTacticTransform(tactics, writing_direction.GetWritingMode()),
          writing_direction)
          ->CssText());
}

TEST(TryValueFlipsTest, Anchors) {
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"anchor(--a top)", {kBlock}),
            "anchor(--a bottom)");
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"anchor(--a top)", {kInline}),
            "anchor(--a top)");
  EXPECT_EQ(Flipped(CssPropertyId::kLeft, u"anchor(right)", {kStart}),
            "anchor(bottom)");
  // Sides that go by the property stay, and a percentage goes to the other
  // end.
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"anchor(inside)", {kBlock}),
            "anchor(inside)");
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"anchor(20%)", {kBlock}),
            "anchor(80%)");
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"calc(anchor(--a top, 5px) + 10px)",
                    {kBlock}),
            "calc(10px + anchor(--a bottom, 5px))");
  EXPECT_EQ(Flipped(CssPropertyId::kWidth, u"anchor-size(width)", {kStart}),
            "anchor-size(height)");
  EXPECT_EQ(Flipped(CssPropertyId::kWidth, u"anchor-size(width)", {kBlock}),
            "anchor-size(width)");
}

TEST(TryValueFlipsTest, Alignment) {
  EXPECT_EQ(Flipped(CssPropertyId::kAlignSelf, u"start", {kBlock}), "end");
  EXPECT_EQ(Flipped(CssPropertyId::kAlignSelf, u"start", {kInline}), "start");
  EXPECT_EQ(Flipped(CssPropertyId::kJustifySelf, u"left", {kInline}), "right");
  EXPECT_EQ(Flipped(CssPropertyId::kAlignSelf, u"anchor-center", {kBlock}),
            "anchor-center");
}

TEST(TryValueFlipsTest, PositionArea) {
  EXPECT_EQ(Flipped(CssPropertyId::kPositionArea, u"top left", {kBlock}),
            "left bottom");
  EXPECT_EQ(Flipped(CssPropertyId::kPositionArea, u"top left", {kInline}),
            "right top");
}

TEST(TryValueFlipsTest, OtherValues) {
  EXPECT_EQ(Flipped(CssPropertyId::kTop, u"10px", {kBlock}), "10px");
  EXPECT_EQ(Flipped(CssPropertyId::kWidth, u"auto", {kStart}), "auto");
}

}  // namespace

}  // namespace mitto
