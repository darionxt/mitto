// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of what the tactics of position-try-fallbacks come to, which are
// Blink's, with each kind of them in one.
//
// Upstream: third_party/blink/renderer/core/css/try_tactic_transform_test.cc

#include "mitto/style/try_tactic_transform.h"

#include <array>
#include <string>

#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Tactics = PositionTryFallback::Tactics;

constexpr TryTactic kBlock = TryTactic::kFlipBlock;
constexpr TryTactic kInline = TryTactic::kFlipInline;
constexpr TryTactic kStart = TryTactic::kFlipStart;
constexpr TryTactic kX = TryTactic::kFlipX;
constexpr TryTactic kY = TryTactic::kFlipY;

constexpr auto kAllTactics =
    std::to_array<Tactics>({{},
                            {kBlock},
                            {kInline},
                            {kBlock, kInline},
                            {kStart},
                            {kBlock, kStart},
                            {kInline, kStart},
                            {kBlock, kInline, kStart}});

TryTacticTransform Of(const Tactics& tactics) {
  return TryTacticTransform(tactics, WritingMode::kHorizontalTb);
}

// Which side is at the block start, the inline end, the block end and the
// inline start, in that order, such as "bets" before any tactic.
std::string Sides(const TryTacticTransform& transform) {
  const auto sides = transform.Transform(TryTacticTransform::LogicalSides<char>{
      .inline_start = 's',
      .inline_end = 'e',
      .block_start = 'b',
      .block_end = 't',
  });
  return {sides.block_start, sides.inline_end, sides.block_end,
          sides.inline_start};
}

TEST(TryTacticTransformTest, Equality) {
  for (const Tactics& a : kAllTactics) {
    for (const Tactics& b : kAllTactics) {
      EXPECT_EQ(Of(a) == Of(b), a == b);
    }
  }
  EXPECT_TRUE(Of({kBlock, kInline}) == Of({kInline, kBlock}));
  EXPECT_TRUE(Of({kBlock, kStart}) == Of({kStart, kInline}));
  EXPECT_TRUE(Of({kInline, kStart}) == Of({kStart, kBlock}));
  EXPECT_TRUE(Of({kBlock, kStart, kInline}) == Of({kStart}));
  EXPECT_TRUE(Of({kBlock, kInline, kStart}) == Of({kStart, kBlock, kInline}));
}

TEST(TryTacticTransformTest, Transform) {
  EXPECT_EQ(Sides(Of({})), "bets");
  EXPECT_EQ(Sides(Of({kBlock})), "tebs");
  EXPECT_EQ(Sides(Of({kInline})), "bste");
  EXPECT_EQ(Sides(Of({kBlock, kInline})), "tsbe");
  EXPECT_EQ(Sides(Of({kStart})), "steb");
  EXPECT_EQ(Sides(Of({kBlock, kStart})), "etsb");
  EXPECT_EQ(Sides(Of({kInline, kStart})), "sbet");
  EXPECT_EQ(Sides(Of({kBlock, kInline, kStart})), "ebst");
}

TEST(TryTacticTransformTest, Inverse) {
  for (const Tactics& tactics : kAllTactics) {
    const TryTacticTransform transform = Of(tactics);
    const TryTacticTransform::LogicalSides<char> sides = {
        .inline_start = 's',
        .inline_end = 'e',
        .block_start = 'b',
        .block_end = 't',
    };
    const auto back = transform.Inverse().Transform(transform.Transform(sides));
    EXPECT_EQ(back.inline_start, 's');
    EXPECT_EQ(back.inline_end, 'e');
    EXPECT_EQ(back.block_start, 'b');
    EXPECT_EQ(back.block_end, 't');
  }
}

TEST(TryTacticTransformTest, PhysicalTactics) {
  EXPECT_TRUE(Of({kX}) == Of({kInline}));
  EXPECT_TRUE(Of({kY}) == Of({kBlock}));
  for (const WritingMode writing_mode :
       {WritingMode::kVerticalRl, WritingMode::kVerticalLr}) {
    EXPECT_TRUE(TryTacticTransform({kX}, writing_mode) == Of({kBlock}));
    EXPECT_TRUE(TryTacticTransform({kY}, writing_mode) == Of({kInline}));
  }
}

TEST(TryTacticTransformTest, Index) {
  EXPECT_EQ(Of({}).Index(), 0u);
  EXPECT_TRUE(Of({}).IsIdentity());
  for (const Tactics& tactics : kAllTactics) {
    EXPECT_TRUE(Of(tactics).Index() <= TryTacticTransform::kCount);
    EXPECT_EQ(Of(tactics).IsIdentity(), tactics == Tactics());
  }
}

}  // namespace

}  // namespace mitto
